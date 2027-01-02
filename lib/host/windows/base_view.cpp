/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)

   Key mapping ported to C++ from GLFW3

   Copyright (c) 2009-2016 Camilla Berglund <elmindreda@glfw.org>

   This software is provided 'as-is', without any express or implied
   warranty. In no event will the authors be held liable for any damages
   arising from the use of this software.

   Permission is granted to anyone to use this software for any purpose,
   including commercial applications, and to alter it and redistribute it
   freely, subject to the following restrictions:

   1. The origin of this software must not be misrepresented; you must not
      claim that you wrote the original software. If you use this software
      in a product, an acknowledgment in the product documentation would
      be appreciated but is not required.

   2. Altered source versions must be plainly marked as such, and must not
      be misrepresented as being the original software.

   3. This notice may not be removed or altered from any source
      distribution.
=============================================================================*/
#include <elements/base_view.hpp>
#include <elements/subview.hpp>
#include <elements/view.hpp>
#include <elements/support/error_handler.hpp>
#include <artist/canvas.hpp>
#include <artist/resources.hpp>
#include <system_error>
#include <imm.h>
#include "drag_and_drop.hpp"
#include "transfer.hpp"

#ifndef UNICODE
# define UNICODE
#endif

#include <SDKDDKVer.h>
#include <windows.h>

#include <ShellScalingAPI.h>
#include <Windowsx.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <atomic>
#include <map>
#include <vector>

#if defined(ARTIST_SKIA)
# include <gl/gl.h>

// Windows' <GL/gl.h> is frozen at OpenGL 1.1, so tokens introduced in later
// versions are absent. Define the few we need (constant args to glGetIntegerv /
// Skia's GrGLFramebufferInfo) rather than pull in <GL/glext.h>.
# ifndef GL_RGBA8
#  define GL_RGBA8 0x8058
# endif
# ifndef GL_FRAMEBUFFER_BINDING
#  define GL_FRAMEBUFFER_BINDING 0x8CA6
# endif

# include <SkImage.h>
# include <SkColorSpace.h>
# include <SkSurface.h>
# include <SkCanvas.h>
# include <ganesh/GrDirectContext.h>
# include <ganesh/GrBackendSurface.h>
# include <ganesh/SkSurfaceGanesh.h>
# include <ganesh/gl/GrGLInterface.h>
# include <ganesh/gl/GrGLDirectContext.h>
# include <ganesh/gl/GrGLBackendSurface.h>
# include <ganesh/gl/GrGLTypes.h>

// WGL ARB context-creation bits (avoid depending on <GL/wglext.h>).
# define WGL_CONTEXT_MAJOR_VERSION_ARB    0x2091
# define WGL_CONTEXT_MINOR_VERSION_ARB    0x2092
# define WGL_CONTEXT_PROFILE_MASK_ARB     0x9126
# define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
using PFNWGLCREATECONTEXTATTRIBSARBPROC =
   HGLRC (WINAPI*)(HDC, HGLRC, const int*);
#elif defined(ARTIST_CAIRO)
# include <cairo.h>
# include <cairo-win32.h>
#elif defined(ARTIST_DIRECT2D)
// The backend's own header: it hands us d2d::context (the canvas_impl) and the
// factory the HWND render target is created from.
# include <context.hpp>
#endif

#include "utils.hpp"

#include <elements/support/perf.hpp>
#include <chrono>
#include <cstdio>
#include <cstdlib>

// On a hybrid-graphics laptop the driver picks the integrated GPU unless the
// process asks for the discrete one. Exporting these two symbols is the
// documented way to ask: NVIDIA Optimus and AMD PowerXpress both look them up
// in the executable. Without this, a GPU backend quietly renders on the
// integrated chip, which is several times slower.
extern "C"
{
   __declspec(dllexport) unsigned long NvOptimusEnablement = 1;
   __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

namespace cycfi::artist
{
   namespace
   {
      // The module that holds this code: the executable for an
      // application, its own library for a plugin. A null handle names
      // the process executable instead, which for a plugin is the host.
      fs::path module_path()
      {
         wchar_t path[MAX_PATH];
         HMODULE hm = nullptr;
         constexpr auto flags =
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;

         if (GetModuleHandleExW(flags, (LPCWSTR) &module_path, &hm))
            if (GetModuleFileNameW(hm, path, MAX_PATH))
               return path;
         return {};
      }

      // Where the fonts and images sit, which differs with what is being
      // built. An application keeps them beside itself. A plugin in a
      // bundle, as the VST3 spec lays one out, keeps them beside the
      // architecture directory holding the library. A plugin that is a
      // bare library, as a CLAP is here, keeps them in a directory named
      // after itself.
      fs::path find_resources()
      {
         auto const module = module_path();
         if (!module.empty())
         {
            auto const dir = module.parent_path();
            fs::path const candidates[] =
            {
               dir / "resources",
               dir.parent_path() / "Resources",
               dir / (module.stem().string() + " Resources")
            };

            std::error_code ec;
            for (auto const& path : candidates)
               if (fs::is_directory(path, ec))
                  return path;
         }
         return fs::current_path() / "resources";
      }
   }

   void init_paths()
   {
      add_search_path(find_resources());
   }

   fs::path get_user_fonts_directory()
   {
      return find_resources();
   }
}

namespace cycfi::elements
{
   key_code translate_key(WPARAM wparam, LPARAM lparam);

   // Convert a wide Unicode string to an UTF8 string
   std::string utf8_encode(std::wstring const& wstr)
   {
      if (wstr.empty())
         return {};
      int size = WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), nullptr, 0, nullptr, nullptr);
      std::string result(size, 0);
      WideCharToMultiByte(CP_UTF8, 0, &wstr[0], (int)wstr.size(), &result[0], size, nullptr, nullptr);
      return result;
   }

   // Convert an UTF8 string to a wide Unicode String
   std::wstring utf8_decode(std::string const& str)
   {
      if (str.empty())
         return {};
      int size = MultiByteToWideChar(CP_UTF8, 0, &str[0], (int)str.size(), nullptr, 0);
      std::wstring result(size, 0);
      MultiByteToWideChar(CP_UTF8, 0, &str[0], (int)str.size(), &result[0], size);
      return result;
   }

   namespace
   {
      constexpr unsigned IDT_TIMER1 = 100;

      constexpr UINT WM_ELEMENTS_ON_OPEN = WM_APP + 1;
      constexpr UINT WM_ELEMENTS_POLL = WM_APP + 2;   // see poll_asap
      HCURSOR current_cursor = nullptr;

      struct view_info
      {
         using time_point = std::chrono::time_point<std::chrono::steady_clock>;
         using key_map = std::map<key_code, key_action>;

         base_view*     _vptr = nullptr;
         bool           _is_dragging = false;
         HDC            _hdc = nullptr;
         bool           _mouse_in_window = false;
         time_point     _click_start = {};
         int            _click_count = 0;
         time_point     _scroll_start = {};
         double         _velocity = 0;
         point          _scroll_dir = {};
         key_map        _keys = {};

         std::atomic<bool> _poll_posted = false; // see poll_asap

#if defined(ARTIST_SKIA)
         HDC                        _gl_dc = nullptr;   // device context for GL
         HGLRC                      _gl_rc = nullptr;   // WGL OpenGL context
         sk_sp<const GrGLInterface> _xface;             // Skia GL interface
         sk_sp<GrDirectContext>     _ctx;               // Skia GL context
         sk_sp<SkSurface>           _surface;           // Skia surface
         sk_sp<SkSurface>           _kept;              // the view's picture
         int                        _surface_w = 0;
         int                        _surface_h = 0;
#elif defined(ARTIST_DIRECT2D)
         // Device-dependent, so it is dropped and rebuilt on device loss.
         ID2D1HwndRenderTarget*     _target = nullptr;

         // What every canvas on the target is made on. It lasts as long as
         // the target, so the device objects it keeps last between paints.
         cycfi::artist::d2d::context _context;
#endif
      };

      view_info* get_view_info(HWND hwnd)
      {
         auto param = GetWindowLongPtrW(hwnd, GWLP_USERDATA);
         return reinterpret_cast<view_info*>(param);
      }

#if defined(ARTIST_DIRECT2D)
      // The view's render target, made with its window, as the Skia host
      // makes its GL context: making it, and the Direct3D device under it,
      // takes about 0.1 s, which a first paint would spend with the loop
      // running. A paint makes it again after a device loss, or where the
      // window had no size yet.
      //
      // Direct2D maps DIPs to pixels by DPI, so a render target DPI of 96 *
      // scale makes one DIP one logical pixel and the view draws in logical
      // coordinates. That is why there is no canvas scale in on_paint,
      // unlike the Skia and Cairo paths.
      void make_target(HWND hwnd, view_info* info)
      {
         RECT cr;
         GetClientRect(hwnd, &cr);
         auto px = D2D1::SizeU(cr.right - cr.left, cr.bottom - cr.top);
         if (px.width == 0 || px.height == 0)
            return;

         auto const scale = get_scale_for_window(hwnd);
         auto props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(
               DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f * scale, 96.0f * scale
         );

         // Benchmarking measures render cost, so it must not be quantised
         // by the vblank wait EndDraw does by default. This is the
         // Direct2D counterpart of the Skia host's wglSwapIntervalEXT(0).
         //
         // The frame is retained: a paint draws only its dirty areas over
         // the last one, which PRESENT_OPTIONS_NONE may discard.
         auto present = D2D1_PRESENT_OPTIONS(
            D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS
          | (perf::enabled()?
            D2D1_PRESENT_OPTIONS_IMMEDIATELY
            : D2D1_PRESENT_OPTIONS_NONE));

         cycfi::artist::d2d::get_factory().CreateHwndRenderTarget(
            props, D2D1::HwndRenderTargetProperties(hwnd, px, present),
            &info->_target);
         info->_context.target(info->_target);
      }
#endif

#if defined(ARTIST_SKIA)
      // Create a WGL OpenGL context on the window's DC: a double-buffered RGBA
      // pixel format, a legacy context, then an upgrade to a core-profile 3.3
      // context via wglCreateContextAttribsARB when available. Mirrors
      // lib/artist/examples/host/windows/skia_app.cpp.
      //
      // Where OpenGL cannot be had (no desktop, as over ssh, or no driver),
      // the failure is reported to the error handler, what was made is let
      // go, and the view stays empty. Nothing is thrown: an exception here
      // would end the program, which for a plugin is its host.
      bool make_gl_context(HWND hwnd, view_info* info)
      {
         auto error = [hwnd, info](char const* msg)
         {
            error_handler::get().on_render_error(error_id::graphics_context_failed, msg);
            info->_ctx.reset();
            info->_xface.reset();
            wglMakeCurrent(nullptr, nullptr);
            if (info->_gl_rc)
               wglDeleteContext(info->_gl_rc);
            info->_gl_rc = nullptr;
            if (info->_gl_dc)
               ReleaseDC(hwnd, info->_gl_dc);
            info->_gl_dc = nullptr;
            return false;
         };

         info->_gl_dc = GetDC(hwnd);
         if (!info->_gl_dc)
            return error("Error: GetDC failed.");

         PIXELFORMATDESCRIPTOR pfd = {};
         pfd.nSize = sizeof(pfd);
         pfd.nVersion = 1;
         pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
         pfd.iPixelType = PFD_TYPE_RGBA;
         pfd.cColorBits = 32;
         pfd.cAlphaBits = 8;
         pfd.cDepthBits = 24;
         pfd.cStencilBits = 8;
         pfd.iLayerType = PFD_MAIN_PLANE;

         int pf = ChoosePixelFormat(info->_gl_dc, &pfd);
         if (pf == 0 || !SetPixelFormat(info->_gl_dc, pf, &pfd))
            return error("Error: SetPixelFormat failed.");

         HGLRC legacy = wglCreateContext(info->_gl_dc);
         if (!legacy)
            return error("Error: wglCreateContext failed.");
         wglMakeCurrent(info->_gl_dc, legacy);

         auto wglCreateContextAttribsARB =
            reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
               wglGetProcAddress("wglCreateContextAttribsARB"));

         if (wglCreateContextAttribsARB)
         {
            const int attribs[] =
            {
               WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
               WGL_CONTEXT_MINOR_VERSION_ARB, 3,
               WGL_CONTEXT_PROFILE_MASK_ARB,  WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
               0
            };
            if (HGLRC core = wglCreateContextAttribsARB(info->_gl_dc, nullptr, attribs))
            {
               wglMakeCurrent(info->_gl_dc, core);
               wglDeleteContext(legacy);
               info->_gl_rc = core;
            }
         }
         if (!info->_gl_rc)
            info->_gl_rc = legacy;   // fall back to the legacy context

         // For benchmarking, take vsync out of the picture. Left on, the driver
         // applies back-pressure and the wait surfaces inside the flush, so the
         // measured draw time absorbs it instead of reflecting render cost.
         if (perf::enabled())
         {
            using PFNWGLSWAPINTERVALEXTPROC = BOOL (WINAPI*)(int);
            if (auto swap_interval = reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(
                  wglGetProcAddress("wglSwapIntervalEXT")))
               swap_interval(0);
         }

         if (info->_xface = GrGLMakeNativeInterface(); info->_xface == nullptr)
            return error("Error: GrGLMakeNativeInterface failed.");
         if (info->_ctx = GrDirectContexts::MakeGL(info->_xface); info->_ctx == nullptr)
            return error("Error: GrDirectContexts::MakeGL failed.");

         if (std::getenv("ELEMENTS_GL_INFO"))
         {
            auto s = [](GLenum e)
            {
               auto* p = glGetString(e);
               return p? reinterpret_cast<char const*>(p) : "?";
            };
            std::fprintf(stderr, "[gl] renderer=%s | vendor=%s | version=%s\n",
               s(GL_RENDERER), s(GL_VENDOR), s(GL_VERSION));
         }
         return true;
      }
#endif // ARTIST_SKIA

      // A physical pixel rect of the window, in the logical units the
      // canvas draws in on every backend below (Skia and Cairo scale the
      // canvas, Direct2D scales through the target's DPI).
      rect logical(RECT const& r, float scale)
      {
         return {r.left / scale, r.top / scale,
            r.right / scale, r.bottom / scale};
      }

      // The rects of the window's update region, in logical units, or
      // none when the region is one rect, or too many to draw one by one:
      // the paint's bounding rect is drawn then. Meters spread across a
      // console are redrawn alone, not with the knobs and faders that lie
      // in the bounding box of them all.
      std::vector<rect> dirty_rects(HWND hwnd, float scale)
      {
         constexpr DWORD max_rects = 32;
         std::vector<rect> rects;
         HRGN rgn = CreateRectRgn(0, 0, 0, 0);
         if (rgn && GetUpdateRgn(hwnd, rgn, false) == COMPLEXREGION)
         {
            DWORD const size = GetRegionData(rgn, 0, nullptr);
            std::vector<DWORD> buf(
               (size + sizeof(DWORD) - 1) / sizeof(DWORD));
            auto* data = reinterpret_cast<RGNDATA*>(buf.data());
            if (size != 0
               && GetRegionData(rgn, size, data) == size
               && data->rdh.nCount <= max_rects)
            {
               auto const* r = reinterpret_cast<RECT const*>(data->Buffer);
               for (DWORD i = 0; i != data->rdh.nCount; ++i)
                  rects.push_back(logical(r[i], scale));
            }
         }
         if (rgn)
            DeleteObject(rgn);
         return rects;
      }

      LRESULT on_paint(HWND hwnd, view_info* info)
      {
         if (base_view* view = info->_vptr)
         {
            auto scale = get_scale_for_window(hwnd);

            // BeginPaint empties the update region, so read it first.
            auto dirty = dirty_rects(hwnd, scale);

            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            SetBkMode(hdc, TRANSPARENT);

            if (dirty.empty())
               dirty.push_back(logical(ps.rcPaint, scale));

            // Each dirty rect is clipped to and drawn on its own, and the
            // view culls what lies outside the clip, so refreshing a few
            // small areas costs only what they hold.
            auto draw_dirty = [&dirty, view](canvas& cnv)
            {
               for (auto const& r : dirty)
               {
                  auto state = cnv.new_state();
                  cnv.add_rect(r);
                  cnv.clip();
                  view->draw(cnv);
               }
            };

#if defined(ARTIST_SKIA)
            RECT cr;
            GetClientRect(hwnd, &cr);
            // GetClientRect already returns physical pixels (the process is
            // per-monitor DPI aware), which is exactly the GL framebuffer size.
            // Do NOT multiply by scale here (that double-counts DPI and makes
            // the surface taller than the framebuffer, clipping the top under
            // kBottomLeft). The canvas->scale(scale) below maps the view's
            // logical coordinates onto these physical pixels.
            int w = int(cr.right - cr.left);
            int h = int(cr.bottom - cr.top);

            if (info->_gl_rc)
               wglMakeCurrent(info->_gl_dc, info->_gl_rc);

            if (info->_surface_w != w || info->_surface_h != h)
            {
               info->_kept.reset();
               info->_surface.reset();
               info->_surface_w = w;
               info->_surface_h = h;
            }
            if (!info->_surface && info->_ctx && w > 0 && h > 0)
            {
               GrGLint buffer = 0;
               glGetIntegerv(GL_FRAMEBUFFER_BINDING, &buffer);
               GrGLFramebufferInfo fb;
               fb.fFBOID = (GrGLuint) buffer;
               fb.fFormat = GL_RGBA8;
               auto target = GrBackendRenderTargets::MakeGL(w, h, 0, 8, fb);
               info->_surface = SkSurfaces::WrapBackendRenderTarget(
                  info->_ctx.get(), target, kBottomLeft_GrSurfaceOrigin,
                  kRGBA_8888_SkColorType, nullptr, nullptr);
            }
            if (info->_surface)
            {
               auto _perf_t0 = std::chrono::steady_clock::now();
               // SwapBuffers leaves the back buffer undefined, so drawing
               // only the dirty areas into it would leave the rest of every
               // other picture blank. They are drawn into a picture of the
               // view that is kept instead, and each paint shows all of it.
               if (!info->_kept || info->_kept->width() != w
                  || info->_kept->height() != h)
               {
                  info->_kept = info->_surface->makeSurface(w, h);
                  dirty.assign(
                     1, rect{0, 0, float(w / scale), float(h / scale)});
               }
               auto& drawn = info->_kept? info->_kept : info->_surface;
               SkCanvas* gpu_canvas = drawn->getCanvas();
               gpu_canvas->save();
               gpu_canvas->scale(scale, scale);
               auto cnv = canvas{gpu_canvas};
               draw_dirty(cnv);
               gpu_canvas->restore();
               if (info->_kept)
                  info->_kept->draw(info->_surface->getCanvas(), 0, 0);
               info->_ctx->flushAndSubmit(info->_surface.get(),
                  perf::enabled()? GrSyncCpu::kYes : GrSyncCpu::kNo);
               double _perf_ms = std::chrono::duration<double, std::milli>(
                  std::chrono::steady_clock::now() - _perf_t0).count();
               SwapBuffers(info->_gl_dc);
               RECT client;
               GetClientRect(hwnd, &client);
               perf::set_pixel_size(
                  int(client.right - client.left), int(client.bottom - client.top));
               cycfi::elements::perf::record(_perf_ms);
            }
#elif defined(ARTIST_CAIRO)
            cairo_surface_t* surface = cairo_win32_surface_create(hdc);
            cairo_t* context = cairo_create(surface);
            cairo_scale(context, scale, scale);
            auto _perf_t0 = std::chrono::steady_clock::now();
            {
               auto cnv = canvas{context};
               draw_dirty(cnv);
            }
            cairo_destroy(context);
            cairo_surface_flush(surface);
            double _perf_ms = std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - _perf_t0).count();
            cairo_surface_destroy(surface);
            RECT client;
            GetClientRect(hwnd, &client);
            perf::set_pixel_size(
               int(client.right - client.left), int(client.bottom - client.top));
            cycfi::elements::perf::record(_perf_ms);
#elif defined(ARTIST_DIRECT2D)
            namespace d2d = cycfi::artist::d2d;

            if (!info->_target)
               make_target(hwnd, info);

            if (info->_target)
            {
               // The target follows the client size here as well as in
               // WM_SIZE. A view can change its own size while it draws, as
               // when a zoom changes its limits, and a Resize made between
               // BeginDraw and EndDraw fails (D2DERR_WRONG_STATE), which
               // leaves the old size stretched into the new client area.
               RECT cr;
               GetClientRect(hwnd, &cr);
               auto const client = D2D1::SizeU(cr.right - cr.left, cr.bottom - cr.top);
               auto const target = info->_target->GetPixelSize();
               if (client.width != target.width || client.height != target.height)
                  info->_target->Resize(client);

               // The target follows the DPI here too. A child window gets no
               // WM_DPICHANGED under per-monitor (v1) awareness, nor inside a
               // plugin host that chose its own awareness, so a move to a
               // monitor of a different scale shows up only as a new DPI.
               float dpi_x, dpi_y;
               info->_target->GetDpi(&dpi_x, &dpi_y);
               if (dpi_x != 96.0f * scale || dpi_y != 96.0f * scale)
                  info->_target->SetDpi(96.0f * scale, 96.0f * scale);

               info->_target->BeginDraw();
               info->_target->SetTransform(D2D1::Matrix3x2F::Identity());

               auto _perf_t0 = std::chrono::steady_clock::now();
               {
                  auto cnv = canvas{&info->_context};
                  draw_dirty(cnv);
               }
               info->_target->Flush();
               double _perf_ms = std::chrono::duration<double, std::milli>(
                  std::chrono::steady_clock::now() - _perf_t0).count();
               auto hr = info->_target->EndDraw();

               // The DPI scale lives in the render target, not the canvas
               // transform, so the view's own probe (which reads the
               // transform, as fits Skia and Cairo) under-reports here.
               // Overrule it with the target's pixel size after the draw.
               auto px = info->_target->GetPixelSize();
               perf::set_pixel_size(int(px.width), int(px.height));

               // Device loss: drop the device-dependent target. The next
               // WM_PAINT recreates it and redraws from scratch.
               if (hr == D2DERR_RECREATE_TARGET)
               {
                  info->_context.target(nullptr);
                  d2d::release(info->_target);
               }

               cycfi::elements::perf::record(_perf_ms);
            }
#endif
            EndPaint(hwnd, &ps);
         }
         return 0;
      }

      int get_mods()
      {
         int mods = 0;

         auto&& test = [](int key)
         {
            return GetAsyncKeyState(key) & 0x8000;
         };

         if (test(VK_SHIFT))
            mods |= mod_shift;
         if (test(VK_CONTROL))
            mods |= mod_control | mod_action;
         if (test(VK_MENU))
            mods |= mod_alt;
         if (test(VK_LWIN) || test(VK_RWIN))
            mods |= mod_super;

         return mods;
      }

      mouse_button get_button(
         HWND hwnd, view_info* info, UINT message
       , WPARAM /* wparam */, LPARAM lparam)
      {
         float pos_x = GET_X_LPARAM(lparam);
         float pos_y = GET_Y_LPARAM(lparam);

         auto scale = get_scale_for_window(hwnd);
         pos_x /= scale;
         pos_y /= scale;

         bool down = info->_is_dragging;
         switch (message)
         {
            case WM_LBUTTONDOWN:
            case WM_MBUTTONDOWN:
            case WM_RBUTTONDOWN:
               {
                  auto now = std::chrono::steady_clock::now();
                  auto elapsed = now - info->_click_start;
                  info->_click_start = now;
                  if (elapsed > std::chrono::milliseconds(GetDoubleClickTime()))
                     info->_click_count = 1;
                  else
                     ++info->_click_count;
                  if (!info->_is_dragging)
                  {
                     info->_is_dragging = true;
                     SetCapture(hwnd);
                  }
                  down = true;
               }
               break;

            case WM_LBUTTONUP:
            case WM_MBUTTONUP:
            case WM_RBUTTONUP:
               down = false;
               if (info->_is_dragging)
               {
                  info->_is_dragging = false;
                  ReleaseCapture();
               }
               break;
         }

         auto const which =
             [message]()
             {
                 switch (message)
                 {
                     case WM_LBUTTONDOWN:
                     case WM_LBUTTONUP:
                         return mouse_button::left;

                     case WM_MBUTTONDOWN:
                     case WM_MBUTTONUP:
                         return mouse_button::middle;

                     case WM_RBUTTONDOWN:
                     case WM_RBUTTONUP:
                         return mouse_button::right;

                     default:
                         return mouse_button::left;
                 }
             }();

         return {
            down,
            info->_click_count,
            which,
            get_mods(),
            {pos_x, pos_y}
         };
      }

      bool handle_key(base_view& _view, view_info::key_map& keys, key_info k)
      {
         bool repeated = false;

         if (k.action == key_action::release
            && keys[k.key] == key_action::release)
            return false;

         if (k.action == key_action::press
            && keys[k.key] == key_action::press)
            repeated = true;

         keys[k.key] = k.action;

         if (repeated)
            k.action = key_action::repeat;

         return _view.key(k);
      }

      bool on_key(HWND /* hwnd */, view_info* info, WPARAM wparam, LPARAM lparam)
      {
         auto const key = translate_key(wparam, lparam);
         auto const action = ((lparam >> 31) & 1) ? key_action::release : key_action::press;
         auto const mods = get_mods();

         if (key == key_code::unknown)
            return false;

         if (action == key_action::release && wparam == VK_SHIFT)
         {
            // HACK: Release both Shift keys on Shift up event, as when both
            //       are pressed the first release does not emit any event
            bool r1 = handle_key(*info->_vptr, info->_keys, {key_code::left_shift, action, mods});
            bool r2 = handle_key(*info->_vptr, info->_keys, {key_code::right_shift, action, mods});
            return r1 || r2;
         }
         else if (wparam == VK_SNAPSHOT)
         {
            // HACK: Key down is not reported for the Print Screen key
            bool r1 = handle_key(*info->_vptr, info->_keys, {key, key_action::press, mods});
            bool r2 = handle_key(*info->_vptr, info->_keys, {key, key_action::release, mods});
            return r1 || r2;
         }

         return handle_key(*info->_vptr, info->_keys, {key, action, mods});
      }

      void on_cursor(HWND hwnd, base_view* view, LPARAM lparam, cursor_tracking state)
      {
         float pos_x = GET_X_LPARAM(lparam);
         float pos_y = GET_Y_LPARAM(lparam);

         auto scale = get_scale_for_window(hwnd);
         pos_x /= scale;
         pos_y /= scale;

         view->cursor({pos_x, pos_y}, state);
      }

      namespace
      {
         static auto mouse_wheel_line_delta =
            []{
               UINT wheel_scroll_lines;
               SystemParametersInfoA(SPI_GETWHEELSCROLLLINES, 0, &wheel_scroll_lines, 0);
               return float(WHEEL_DELTA) / wheel_scroll_lines;
            }();
      }

      void on_scroll(HWND hwnd, view_info* info, LPARAM lparam, point dir)
      {
         static constexpr auto accel_weight = 0.1;
         auto acceleration = 1 + (std::max(std::abs(dir.x), std::abs(dir.y)) * accel_weight);
         auto now = std::chrono::steady_clock::now();
         auto elapsed = now - info->_scroll_start;
         info->_scroll_start = now;

         std::chrono::duration<double, std::milli> fp_ms = elapsed;

         bool reset_accel =
            elapsed > std::chrono::milliseconds(250) ||
            ((info->_scroll_dir.x > 0) != (dir.x > 0)) ||
            ((info->_scroll_dir.y > 0) != (dir.y > 0))
            ;
         info->_scroll_dir = dir;

         if (reset_accel)
            info->_velocity = 1.0;
         else
            info->_velocity *= acceleration;

         static constexpr auto max_velocity = 100.0;
         dir.x *= std::min(info->_velocity, max_velocity);
         dir.y *= std::min(info->_velocity, max_velocity);

         POINT pos;
         pos.x = GET_X_LPARAM(lparam);
         pos.y = GET_Y_LPARAM(lparam);
         ScreenToClient(hwnd, &pos);

         // A subview that does not take the wheel passes it up to its
         // parent, here. It is not the elements' to take.
         float scale = get_scale_for_window(hwnd);
         point const p{pos.x / scale, pos.y / scale};
         if (!info->_vptr->on_subview(p))
            info->_vptr->scroll(dir, p);
      }

      bool on_text(base_view& view, UINT message, WPARAM wparam)
      {
         if (message == WM_UNICHAR && wparam == UNICODE_NOCHAR)
         {
            // WM_UNICHAR is not sent by Windows, but is sent by some
            // third-party input method engine Returning true here announces
            // support for this message
            return true;
         }

         bool const plain = message != WM_SYSCHAR;
         uint32_t codepoint = wparam;
         if (codepoint < 32 || (codepoint > 126 && codepoint < 160))
            return 0;

         if (plain)
            return view.text({codepoint, get_mods()});
         return false;
      }

      LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
      {
         auto* info = get_view_info(hwnd);

         // A window with no view: while CreateWindowW runs, before the view
         // is stored, and after the view is gone. Nothing below can run then.
         if (!info)
            return DefWindowProcW(hwnd, message, wparam, lparam);

         switch (message)
         {
            case WM_PAINT:
               return on_paint(hwnd, info);

            case WM_ERASEBKGND:
               return true;

            case WM_LBUTTONDOWN:
            case WM_MBUTTONDOWN:
            case WM_RBUTTONDOWN:
               SetFocus(hwnd);
               [[fallthrough]];

            case WM_LBUTTONUP: case WM_MBUTTONUP: case WM_RBUTTONUP:
               // $$$ JDG $$$ todo: prevent double btn up and down
               info->_vptr->click(get_button(hwnd, info, message, wparam, lparam));
               break;

            case WM_MOUSEMOVE:
               if (info->_is_dragging)
               {
                  info->_vptr->drag(get_button(hwnd, info, message, wparam, lparam));
               }
               else
               {
                  if (!info->_mouse_in_window)
                  {
                     on_cursor(hwnd, info->_vptr, lparam, cursor_tracking::entering);
                     info->_mouse_in_window = true;
                  }
                  TRACKMOUSEEVENT tme;
                  tme.cbSize = sizeof(tme);
                  tme.hwndTrack = hwnd;
                  tme.dwFlags = TME_HOVER | TME_LEAVE;
                  tme.dwHoverTime = 16;
                  TrackMouseEvent(&tme);
               }
               break;

            case WM_MOUSELEAVE:
               info->_mouse_in_window = false;
               on_cursor(hwnd, info->_vptr, lparam, cursor_tracking::leaving);
               break;

            case WM_MOUSEHOVER:
               on_cursor(hwnd, info->_vptr, lparam, cursor_tracking::hovering);
               break;

            case WM_MOUSEWHEEL:
               {
                  float delta = GET_WHEEL_DELTA_WPARAM(wparam);
                  on_scroll(hwnd, info, lparam, {0, delta / mouse_wheel_line_delta});
               }
               break;

            case WM_MOUSEHWHEEL:
               {
                  float delta = -GET_WHEEL_DELTA_WPARAM(wparam);
                  on_scroll(hwnd, info, lparam, {delta / mouse_wheel_line_delta, 0});
               }
               break;

            case WM_SETCURSOR:
               if (LOWORD(lparam) == HTCLIENT && current_cursor != GetCursor())
                  SetCursor(current_cursor);
               break;

            case WM_TIMER:
               if (wparam == IDT_TIMER1)
                  info->_vptr->poll();
               break;

            case WM_ELEMENTS_POLL:
               info->_poll_posted = false;
               info->_vptr->poll();
               break;

            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
            case WM_KEYUP:
            case WM_SYSKEYUP:
               {
                  bool handled = on_key(hwnd, info, wparam, lparam);
                  if (!handled)
                  {
                     HWND rootHWnd = GetAncestor(hwnd, GA_ROOT);
                     SendMessage(rootHWnd, message, wparam, lparam);
                     return DefWindowProc(hwnd, message, wparam, lparam);
                  }
                  return handled;
               }
               break;

            case WM_CHAR:
            case WM_SYSCHAR:
            case WM_UNICHAR:
               return on_text(*info->_vptr, message, wparam);

            case WM_SETFOCUS:
               info->_vptr->begin_focus();
               break;

            case WM_KILLFOCUS:
               info->_vptr->end_focus();
               break;

            case WM_SIZE:
               if (info && info->_vptr)
               {
                  auto scale = get_scale_for_window(hwnd);
#if defined(ARTIST_DIRECT2D)
                  // Resize the back buffer to the new client size, or Direct2D
                  // keeps the old one and bitmap-stretches it: blurry rather
                  // than redrawn as vectors at the new resolution.
                  if (info->_target)
                     info->_target->Resize(D2D1::SizeU(LOWORD(lparam), HIWORD(lparam)));
#endif
                  info->_vptr->on_size_change(
                     {LOWORD(lparam) / scale, HIWORD(lparam) / scale});
               }
               break;

            case WM_DPICHANGED:
               if (info && info->_vptr)
               {
                  auto scale = get_scale_for_window(hwnd);
#if defined(ARTIST_DIRECT2D)
                  // Keep one DIP one logical pixel on the new monitor.
                  if (info->_target)
                     info->_target->SetDpi(96.0f * scale, 96.0f * scale);
#endif
                  info->_vptr->on_scale_change(scale);
               }
               break;

            case WM_ELEMENTS_ON_OPEN:
               if (info && info->_vptr)
               {
                  RECT r;
                  GetClientRect(hwnd, &r);
                  auto scale = get_scale_for_window(hwnd);
                  info->_vptr->on_open(
                     {(r.right - r.left) / scale, (r.bottom - r.top) / scale}, scale);
               }
               break;

            case WM_CLOSE:
               if (info && info->_vptr)
                  info->_vptr->on_close();
               return DefWindowProcW(hwnd, message, wparam, lparam);

            default:
               return DefWindowProcW(hwnd, message, wparam, lparam);
         }
         return 0;
      }

      // The module that holds this code: the executable for an application,
      // its own library for a plugin.
      HINSTANCE this_module()
      {
         HMODULE hm = nullptr;
         GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR) &WndProc, &hm
         );
         return hm;
      }

      // Windows keys a window class by name and module. Registering it under
      // this module, not the process executable, gives each plugin loaded in
      // one host a class of its own, with its own WndProc. A plugin library
      // can be unloaded and loaded again, so the class goes with it.
      struct init_view_class
      {
         init_view_class()
         {
            WNDCLASSW windowClass = {};
            windowClass.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); ;
            windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
            windowClass.hInstance = module;
            windowClass.lpfnWndProc = WndProc;
            windowClass.lpszClassName = L"ElementsView";
            windowClass.style = CS_HREDRAW | CS_VREDRAW;
            if (!RegisterClassW(&windowClass))
               MessageBoxW(nullptr, L"Could not register class", L"Error", MB_OK);

            auto pwd = fs::current_path();
            artist::add_search_path(pwd / "resources");
         }

         ~init_view_class()
         {
            UnregisterClassW(L"ElementsView", module);
         }

         HINSTANCE module = this_module();
      };
   }

   namespace detail
   {
      bool is_view(HWND hwnd)
      {
         return hwnd && GetWindowLongPtrW(hwnd, GWLP_WNDPROC)
            == reinterpret_cast<LONG_PTR>(&WndProc);
      }

      view* as_view(HWND hwnd)
      {
         if (!is_view(hwnd))
            return nullptr;
         auto* info = get_view_info(hwnd);
         return info? dynamic_cast<view*>(info->_vptr) : nullptr;
      }

      // A press with no release, as the menu sends no key up: the key is
      // marked up so the next press is not taken for a repeat.
      void view_key(HWND hwnd, key_code key, int mods)
      {
         if (!is_view(hwnd))
            return;
         if (auto* info = get_view_info(hwnd); info && info->_vptr)
         {
            handle_key(*info->_vptr, info->_keys
             , {key, key_action::press, mods});
            info->_keys[key] = key_action::release;
         }
      }
   }

   namespace
   {
      HWND make_window(base_view* _this, host_window_handle parent, RECT bounds)
      {
         static init_view_class init;

         // A view on a window is its child. A view made with only a size has
         // no window to be a child of, and Windows will not create a child
         // without a parent, so it gets a hidden top-level window of its own.
         // Its subviews are child windows, which it does not draw over.
         auto style = (parent? WS_CHILD | WS_VISIBLE : WS_POPUP)
            | WS_CLIPCHILDREN;

         HWND hwnd = CreateWindowW(
            L"ElementsView",
            nullptr,
            style,
            CW_USEDEFAULT, CW_USEDEFAULT, // position x, y
            1, 1,                         // width, height
            parent, nullptr,              // parent window, menu
            init.module, nullptr          // instance, param
         );

         auto dpi = GetDpiForWindow(hwnd);
         AdjustWindowRectExForDpi(&bounds, style, false, WS_EX_APPWINDOW, dpi);

         MoveWindow(
            hwnd, bounds.left, bounds.top,
            bounds.right - bounds.left,
            bounds.bottom - bounds.top,
            false
         );

         view_info* info = new view_info{_this};
         SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(info));

#if defined(ARTIST_SKIA)
         make_gl_context(hwnd, info);
#elif defined(ARTIST_DIRECT2D)
         make_target(hwnd, info);
#endif

         // The view is polled when it asks to be (see poll_asap), and, for
         // what is given to its io context directly, by this timer too.
         // Windows raises the 1 ms asked for to its minimum, and fires it
         // on the system's timer tick: 64 times a second.
         SetTimer(hwnd, IDT_TIMER1, 1, (TIMERPROC) nullptr);

         // Create and register the drop target
         if (IDropTarget* pDropTarget = DropTarget::CreateInstance(_this, hwnd))
         {
            RegisterDragDrop(hwnd, pDropTarget);
            pDropTarget->Release();
         }

         SetFocus(hwnd);

         PostMessageW(hwnd, WM_ELEMENTS_ON_OPEN, 0, 0);
         return hwnd;
      }
   }

   base_view::base_view(extent size_)
   {
      // Size is in logical units: size() applies the window's DPI scale.
      _view = make_window(this, nullptr, {0, 0, 1, 1});
      size(size_);
   }

   base_view::base_view(host_window_handle h)
   {
      RECT bounds;
      GetClientRect(h, &bounds);
      _view = make_window(this, h, bounds);
   }

   void base_view::poll_asap()
   {
      auto* info = get_view_info(_view);
      if (info && !info->_poll_posted.exchange(true))
         PostMessageW(_view, WM_ELEMENTS_POLL, 0, 0);
   }

   base_view::~base_view()
   {
      // Take the view off the window first, so whatever arrives while it is
      // torn down, focus leaving, a paint, the mouse, finds no view rather
      // than one that is gone. A plugin's editor is closed while its host
      // carries on, so this happens every time, not only at exit.
      detach_subviews();
      auto info = get_view_info(_view);
      SetWindowLongPtrW(_view, GWLP_USERDATA, 0);
      KillTimer(_view, IDT_TIMER1);
      RevokeDragDrop(_view);
#if defined(ARTIST_SKIA)
      if (info)
      {
         // Skia frees its GPU objects through the context that is current,
         // which with several views open may be another view's; make it
         // this view's own first.
         if (info->_gl_dc && info->_gl_rc)
            wglMakeCurrent(info->_gl_dc, info->_gl_rc);
         info->_kept.reset();
         info->_surface.reset();
         info->_ctx.reset();
         info->_xface.reset();
         wglMakeCurrent(nullptr, nullptr);
         if (info->_gl_rc)
            wglDeleteContext(info->_gl_rc);
         if (info->_gl_dc)
            ReleaseDC(_view, info->_gl_dc);
      }
#elif defined(ARTIST_DIRECT2D)
      if (info)
      {
         info->_context.target(nullptr);
         cycfi::artist::d2d::release(info->_target);
      }
#endif
      delete info;
      DestroyWindow(_view);
   }

   point base_view::cursor_pos() const
   {
      POINT pos;
      GetCursorPos(&pos);
      ScreenToClient(_view, &pos);
      float scale = get_scale_for_window(_view);
      return {float(pos.x) / scale, float(pos.y) / scale};
   }

   elements::extent base_view::size() const
   {
      float scale = get_scale_for_window(_view);
      RECT r;
      // Client area, not GetWindowRect: the view is laid out to fill the same
      // area the GL/Cairo surface covers (the window's client area). Using the
      // window rect (caption + borders) made the layout taller than the
      // framebuffer, shifting all drawing up by the caption height.
      GetClientRect(_view, &r);
      // Truncate to whole logical pixels. At fractional DPI scales (e.g. 1.25)
      // physical/scale is fractional (1106/1.25 = 884.8); offscreen images
      // store an integer-sized bitmap, so a fractional view size never equals
      // image::size() and code like rain's `offscreen->size() != size` re-inits
      // every frame. Integer logical sizes round-trip through the bitmap.
      return {float(int((r.right-r.left) / scale)), float(int((r.bottom-r.top) / scale))};
   }

   void base_view::size(elements::extent p)
   {
      auto scale = get_scale_for_window(_view);
      RECT bounds = {0, 0, 0, 0};
      if (auto parent = GetParent(_view))
         GetClientRect(parent, &bounds);

      MoveWindow(
         _view, bounds.left, bounds.top,
         p.x * scale, p.y * scale,
         true // repaint
      );
   }

   void base_view::refresh()
   {
      RECT bounds;
      GetClientRect(_view, &bounds);
      InvalidateRect(_view, &bounds, false);
   }

   // Windows takes integer pixels. Clip the area to the window first, as
   // the GTK host does: an unbounded or NaN extent would not convert, and
   // left nothing to repaint. Round outward, so a fraction of a pixel at a
   // scale such as 1.25 is repainted too.
   void base_view::refresh(rect area)
   {
      double const scale = get_scale_for_window(_view);
      RECT c;
      GetClientRect(_view, &c);
      auto const s = [scale](float v) { return v * scale; };
      double const l = std::floor(std::max(s(area.left), double(c.left)));
      double const t = std::floor(std::max(s(area.top), double(c.top)));
      double const r = std::ceil(std::min(s(area.right), double(c.right)));
      double const b = std::ceil(std::min(s(area.bottom), double(c.bottom)));
      if (!(r > l && b > t))   // empty, or NaN
         return;
      RECT pixels{LONG(l), LONG(t), LONG(r), LONG(b)};
      InvalidateRect(_view, &pixels, false);
   }

   void base_view::accept_drop_types(mime_types const& types)
   {
      _drop_types = types;
   }

   // Place the input method's composition window at the caret, and keep
   // its candidate list from covering the caret's line.
   void base_view::text_caret(rect bounds)
   {
      HIMC imc = ImmGetContext(_view);
      if (!imc)
         return;

      auto scale = get_scale_for_window(_view);
      RECT r;
      r.left = LONG(bounds.left * scale);
      r.top = LONG(bounds.top * scale);
      r.right = LONG(bounds.right * scale);
      r.bottom = LONG(bounds.bottom * scale);

      COMPOSITIONFORM composition = {};
      composition.dwStyle = CFS_POINT;
      composition.ptCurrentPos = {r.left, r.top};
      ImmSetCompositionWindow(imc, &composition);

      CANDIDATEFORM candidate = {};
      candidate.dwIndex = 0;
      candidate.dwStyle = CFS_EXCLUDE;
      candidate.ptCurrentPos = {r.left, r.bottom};
      candidate.rcArea = r;
      ImmSetCandidateWindow(imc, &candidate);

      ImmReleaseContext(_view, imc);
   }

   // Nothing to do here: this host finds its resources by path and needs
   // no registration step. Declared for every platform so a plugin may
   // call it at load time without knowing which one it is on.
   void init_resources()
   {
   }

   ////////////////////////////////////////////////////////////////////////////
   // The clipboard
   ////////////////////////////////////////////////////////////////////////////
   namespace
   {
      // The clipboard is opened by one application at a time: wait a little
      // for another to be done with it.
      bool open_clipboard(HWND owner)
      {
         for (int i = 0; i != 20; ++i)
         {
            if (OpenClipboard(owner))
               return true;
            Sleep(5);
         }
         return false;
      }

      // Setting the clipboard needs a window to own what is put on it.
      HWND clipboard_owner()
      {
         static HWND const owner = CreateWindowExW(
            0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
            GetModuleHandleW(nullptr), nullptr);
         return owner;
      }

      std::vector<UINT> clipboard_formats()
      {
         std::vector<UINT> formats;
         if (!open_clipboard(nullptr))
            return formats;
         for (UINT f = EnumClipboardFormats(0); f; f = EnumClipboardFormats(f))
            formats.push_back(f);
         CloseClipboard();
         return formats;
      }
   }

   std::vector<std::string> clipboard_types()
   {
      return transfer::mime_types_of(clipboard_formats());
   }

   payload get_clipboard(mime_types const& types)
   {
      auto available = clipboard_formats();
      if (!open_clipboard(nullptr))
         return {};
      auto result = transfer::read(available, types,
         [](UINT format)
         {
            return transfer::global_bytes(GetClipboardData(format));
         });
      CloseClipboard();
      return result;
   }

   void set_clipboard(payload const& data)
   {
      if (!open_clipboard(clipboard_owner()))
         return;
      EmptyClipboard();
      for (auto const& [mime, entry] : data)
      {
         UINT format = transfer::format(mime);
         auto bytes = transfer::to_bytes(format, mime, entry);
         if (bytes.empty() && format == CF_HDROP)
            continue;                  // no files to put there
         if (HGLOBAL global = transfer::make_global(bytes))
         {
            if (!SetClipboardData(format, global))
               GlobalFree(global);      // still ours if the clipboard did not take it
         }
      }
      CloseClipboard();
   }

   void set_cursor(cursor_type type)
   {
      struct cursors
      {
         cursors()
         {
            _cursors[cursor_type::arrow]        = LoadCursor(nullptr, IDC_ARROW);
            _cursors[cursor_type::ibeam]        = LoadCursor(nullptr, IDC_IBEAM);
            _cursors[cursor_type::cross_hair]   = LoadCursor(nullptr, IDC_CROSS);
            _cursors[cursor_type::hand]         = LoadCursor(nullptr, IDC_HAND);
            _cursors[cursor_type::h_resize]     = LoadCursor(nullptr, IDC_SIZEWE);
            _cursors[cursor_type::v_resize]     = LoadCursor(nullptr, IDC_SIZENS);
         }

         std::map<cursor_type, HCURSOR> _cursors;
      };
      static cursors data;

      HCURSOR cursor = data._cursors[type];
      if (cursor != GetCursor())
      {
         current_cursor = cursor;
         SetCursor(cursor);
         ShowCursor(true);
      }
   }

   namespace
   {
      int get_scroll_direction()
      {
         const wchar_t* path = L"Software\\Microsoft\\Windows\\CurrentVersion\\PrecisionTouchPad";
         const wchar_t* name = L"ScrollDirection";

         HKEY hkey;

         // Open the registry key
         LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, KEY_READ, &hkey);

         if (result == ERROR_SUCCESS)
         {
            // Read the specified value from the registry
            DWORD value;
            DWORD dataSize = sizeof(value);

            result = RegQueryValueExW(hkey, name, nullptr, nullptr, reinterpret_cast<LPBYTE>(&value), &dataSize);

            // Close the registry key
            RegCloseKey(hkey);

            if (result == ERROR_SUCCESS)
               return value == 0? 1 : -1;
         }
         // Return default 1 if there was an error or the value was not found
         return 1;
      }
   }

   point scroll_direction()
   {
      // Read again at most every 10 seconds, in case the user changes it,
      // as the Linux hosts do.
      using namespace std::chrono;
      static auto last_call = steady_clock::now();
      static int scroll_dir = get_scroll_direction();

      auto const now = steady_clock::now();
      if (now - last_call >= seconds(10))
      {
         scroll_dir = get_scroll_direction();
         last_call = now;
      }
      return {1.0f, 1.0f * scroll_dir};
   }

   int poll_fd()
   {
      return -1;
   }
}


// A subview's native window: a plain child of the view's window. Windows
// makes no child without a parent, so a subview no view holds is a hidden
// top-level window, there for content all the same. Its bounds are kept in
// logical units and put in pixels at its parent's scale, and again when
// that scale changes.
namespace cycfi::elements::detail
{
   namespace
   {
      struct subview_info
      {
         rect  bounds;
         bool  visible = true;
      };

      HWND get_subview(host_view_handle sv)
      {
         return sv;
      }

      subview_info* get_subview_info(HWND hwnd)
      {
         return reinterpret_cast<subview_info*>(
            GetWindowLongPtrW(hwnd, GWLP_USERDATA));
      }

      bool is_attached(HWND hwnd)
      {
         return GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_CHILD;
      }

      void place(HWND hwnd)
      {
         auto const& b = get_subview_info(hwnd)->bounds;
         auto const scale = get_scale_for_window(hwnd);
         SetWindowPos(hwnd, nullptr
          , int(b.left * scale), int(b.top * scale)
          , int(b.width() * scale), int(b.height() * scale)
          , SWP_NOZORDER | SWP_NOACTIVATE);
      }

      LRESULT CALLBACK subview_proc(
         HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
      {
         if (message == WM_DPICHANGED_AFTERPARENT && get_subview_info(hwnd))
            place(hwnd);
         return DefWindowProcW(hwnd, message, wparam, lparam);
      }

      constexpr auto detached_style = WS_POPUP | WS_CLIPCHILDREN;
      constexpr auto attached_style =
         WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;

      // Registered under this module, as the view's class is.
      struct init_subview_class
      {
         init_subview_class()
         {
            WNDCLASSW subview_class = {};
            subview_class.hCursor = LoadCursor(nullptr, IDC_ARROW);
            subview_class.hInstance = module;
            subview_class.lpfnWndProc = subview_proc;
            subview_class.lpszClassName = L"ElementsSubview";
            RegisterClassW(&subview_class);
         }

         ~init_subview_class()
         {
            UnregisterClassW(L"ElementsSubview", module);
         }

         HINSTANCE module = this_module();
      };
   }

   // The handle owns the native window until destroy_subview.
   host_view_handle make_subview(rect bounds)
   {
      static init_subview_class init;
      HWND hwnd = CreateWindowExW(
         0, L"ElementsSubview", nullptr, detached_style
       , 0, 0, 1, 1, nullptr, nullptr, init.module, nullptr);
      if (!hwnd)
         return nullptr;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA
       , reinterpret_cast<LONG_PTR>(new subview_info{bounds}));
      place(hwnd);
      return hwnd;
   }

   void destroy_subview(host_view_handle sv)
   {
      auto hwnd = get_subview(sv);
      auto* info = get_subview_info(hwnd);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
      delete info;
      DestroyWindow(hwnd);
   }

   // Windows asks for the child style before a window gets a parent.
   void attach_subview(host_view_handle parent, host_view_handle sv)
   {
      auto hwnd = get_subview(sv);
      SetWindowLongPtrW(hwnd, GWL_STYLE, attached_style);
      SetParent(hwnd, parent);
      SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0
       , SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
      place(hwnd);
      if (get_subview_info(hwnd)->visible)
         ShowWindow(hwnd, SW_SHOWNA);
   }

   // And for the popup style after it has none.
   void detach_subview(host_view_handle sv)
   {
      auto hwnd = get_subview(sv);
      if (!is_attached(hwnd))
         return;
      ShowWindow(hwnd, SW_HIDE);
      SetParent(hwnd, nullptr);
      SetWindowLongPtrW(hwnd, GWL_STYLE, detached_style);
      place(hwnd);
   }

   void subview_bounds(host_view_handle sv, rect bounds)
   {
      auto hwnd = get_subview(sv);
      get_subview_info(hwnd)->bounds = bounds;
      place(hwnd);
   }

   void subview_visible(host_view_handle sv, bool visible)
   {
      auto hwnd = get_subview(sv);
      get_subview_info(hwnd)->visible = visible;
      if (is_attached(hwnd))
         ShowWindow(hwnd, visible? SW_SHOWNA : SW_HIDE);
   }
}
