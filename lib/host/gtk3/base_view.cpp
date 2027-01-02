/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements/app.hpp>
#include <infra/assert.hpp>
#include <elements/base_view.hpp>
#include <elements/support/error_handler.hpp>
#include <elements/window.hpp>
#include <elements/view.hpp>
#include <artist/resources.hpp>
#include <artist/canvas.hpp>
#include <elements/support/perf.hpp>
#include <infra/utf8_utils.hpp>
#include "../common/transfer.hpp"
#include "../common/scroll_direction.hpp"
#include <elements/host/wake_fd.hpp>
#include <glib-unix.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <limits.h>
#include <unistd.h>
#include <gtk/gtk.h>

#if defined(_WIN32)
# define WIN32_LEAN_AND_MEAN
# define NOMINMAX
# include <windows.h>
#endif

#if defined(ARTIST_SKIA)
# include <GL/gl.h>
# include <SkImage.h>
# include <SkColorSpace.h>
# include <SkCanvas.h>
# include <SkSurface.h>
# include <ganesh/GrDirectContext.h>
# include <ganesh/GrBackendSurface.h>
# include <ganesh/SkSurfaceGanesh.h>
# include <ganesh/gl/GrGLInterface.h>
# include <ganesh/gl/GrGLDirectContext.h>
# include <ganesh/gl/GrGLBackendSurface.h>
# include <ganesh/gl/GrGLTypes.h>
# include <ganesh/gl/egl/GrGLMakeEGLInterface.h>
#elif defined(ARTIST_CAIRO)
# include <cairo.h>
#endif

#include <map>
#include <string>

namespace cycfi::artist
{
   namespace
   {
      // The running executable's path, or empty if it cannot be found.
      // GTK also builds on Windows (MinGW), which has no /proc.
      fs::path exe_path()
      {
#if defined(_WIN32)
         wchar_t result[MAX_PATH];
         DWORD count = GetModuleFileNameW(nullptr, result, MAX_PATH);
         return std::wstring(result, (count > 0 && count < MAX_PATH)? count : 0);
#else
         char result[PATH_MAX];
         ssize_t count = readlink("/proc/self/exe", result, PATH_MAX);
         return std::string(result, (count > 0)? count : 0);
#endif
      }

      fs::path find_resources()
      {
         fs::path const app_path = exe_path();
         fs::path const app_dir = app_path.parent_path();

         if (app_dir.filename() == "bin")
         {
            fs::path const path = app_dir.parent_path() / "share" / app_path.filename() / "resources";
            if (fs::is_directory(path))
               return path;
         }

         fs::path const app_resources_dir = app_dir / "resources";
         if (fs::is_directory(app_resources_dir))
            return app_resources_dir;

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
   struct host_view
   {
      host_view();
      ~host_view();

      using key_map = std::map<key_code, key_action>;

      GtkWidget*                 _widget = nullptr;   // The GTK widget
      std::uint32_t              _click_time = 0;     // Mouse button click tracking
      std::uint32_t              _click_count = 0;    // Mouse clicks count
      std::uint32_t              _scroll_time = 0;    // Scroll acceleration tracking
      point                      _cursor_position;    // Current cursor position
      key_map                    _keys;               // The key map
      int                        _modifiers = 0;      // the latest modifiers
      GtkIMContext*              _im_context;         // GTK input method context
      bool                       _composing = false;  // the input method is composing
      GdkCursorType              _active_cursor_type; // The cursor type

      point                      _size;               // The current view size
#if defined(ARTIST_SKIA)
      sk_sp<const GrGLInterface> _xface;              // Skia Open GL Interface
      sk_sp<GrDirectContext>     _ctx;                // Skia Open GL context
      sk_sp<SkSurface>           _surface;            // Skia surface
#elif defined(ARTIST_CAIRO)
      cairo_surface_t*           _cairo_surface = nullptr; // Cairo backing surface
#endif
      cairo_t*                   _cr;                 // The current cairo context

      std::unique_ptr<drop_info> _drop_info;          // For drag and drop

      // The types of a drop still to come in: MIME type and native name.
      std::map<GdkAtom, std::pair<std::string, std::string>> _drop_pending;

      // What holds the base_view, cut when it goes: the idle on_open, the
      // poll timer, and the signals on the widget and its parent. Both
      // widgets may outlive the view (a plugin's host window does); GTK
      // clears these pointers if it destroys them first.
      guint                      _on_open_source = 0;
      guint                      _poll_source = 0;
      GtkWidget*                 _parent = nullptr;

      // Readable when the view asked to be polled. See poll_asap.
      linux_host::wake_fd        _wake;
      guint                      _wake_source = 0;

      // make_view deferred until the app activates skips itself if the
      // view is gone by then.
      std::shared_ptr<bool>      _alive = std::make_shared<bool>(true);
   };

   struct platform_access
   {
      inline static host_view* get_host_view(base_view& view)
      {
         return view.host();
      }
   };

   // Defined in app.cpp
   float get_scale(GtkWidget* widget);

   host_view::host_view()
    : _im_context(gtk_im_multicontext_new())
    , _active_cursor_type(GDK_ARROW)
   {
   }

   host_view::~host_view()
   {
#if defined(ARTIST_CAIRO)
      if (_cairo_surface)
      {
         cairo_surface_destroy(_cairo_surface);
         _cairo_surface = nullptr;
      }
#endif
      _widget = nullptr;
   }

   namespace
   {
      // Some globals
      host_view* host_view_under_cursor = nullptr;
      GdkCursorType view_cursor_type = GDK_ARROW;

      inline base_view& get(gpointer user_data)
      {
         return *reinterpret_cast<base_view*>(user_data);
      }

      gboolean on_draw(GtkWidget* /*widget*/, cairo_t* cr, gpointer user_data)
      {
         auto& view = get(user_data);
         auto* host_view_h = platform_access::get_host_view(view);
         host_view_h->_cr = cr;

#if defined(ARTIST_CAIRO)
         // Cairo renders here directly: blit the backing surface, then draw the
         // view into the widget's cairo context (GTK has already applied the
         // device/HiDPI scale to cr and clipped it to the exposed region).
         if (host_view_h->_cairo_surface)
         {
            cairo_set_source_surface(cr, host_view_h->_cairo_surface, 0, 0);
            cairo_paint(cr);
         }

         auto cnv = canvas{cr};

         auto _perf_t0 = std::chrono::steady_clock::now();
         view.draw(cnv);
         cairo_surface_flush(cairo_get_target(cr));
         {
            auto* w = host_view_h->_widget;
            auto const s = get_scale(w);
            cycfi::elements::perf::set_pixel_size(
               int(gtk_widget_get_allocated_width(w) * s + 0.5f),
               int(gtk_widget_get_allocated_height(w) * s + 0.5f));
         }
         cycfi::elements::perf::record(
            std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - _perf_t0).count());
#endif // ARTIST_CAIRO
         return false;
      }

#if defined(ARTIST_CAIRO)
      gboolean on_configure(GtkWidget* widget, GdkEventConfigure*, gpointer user_data)
      {
         auto& view = get(user_data);
         auto* host_view_h = platform_access::get_host_view(view);

         if (host_view_h->_cairo_surface)
            cairo_surface_destroy(host_view_h->_cairo_surface);

         host_view_h->_cairo_surface = gdk_window_create_similar_surface(
            gtk_widget_get_window(widget),
            CAIRO_CONTENT_COLOR,
            gtk_widget_get_allocated_width(widget),
            gtk_widget_get_allocated_height(widget)
         );
         return true;
      }
#endif // ARTIST_CAIRO

#if defined(ARTIST_SKIA)
      void realize(GtkGLArea* area, gpointer user_data)
      {
         auto error = [](char const* msg)
         {
            error_handler::get().on_render_error(error_id::graphics_context_failed, msg);
            throw std::runtime_error(msg);
         };

         gtk_gl_area_make_current(area);
         if (gtk_gl_area_get_error(area) != nullptr)
            error("Error. gtk_gl_area_get_error failed");

         auto& view = get(user_data);
         auto* host_view_h = platform_access::get_host_view(view);

         // m148: prefer the native GL interface, fall back to EGL (Mesa/Wayland
         // and X11/EGL both work via GtkGLArea).
         if (host_view_h->_xface = GrGLMakeNativeInterface(); host_view_h->_xface == nullptr)
         {
            host_view_h->_xface = GrGLInterfaces::MakeEGL();
            if (host_view_h->_xface == nullptr)
               error("Error. GrGLMakeNativeInterface / MakeEGL failed");
         }
         if (host_view_h->_ctx = GrDirectContexts::MakeGL(host_view_h->_xface); host_view_h->_ctx == nullptr)
            error("Error. GrDirectContexts::MakeGL failed");
      }

      // Benchmarking free-runs the render stream: a GtkGLArea will not repaint
      // from a queue issued inside its own render handler, so ask the main loop
      // to queue the next render instead.
      void _perf_queue_render(GtkWidget* widget)
      {
         if (!cycfi::elements::perf::enabled())
            return;
         auto again = [](gpointer d) -> gboolean
         {
            gtk_gl_area_queue_render(GTK_GL_AREA(d));
            return G_SOURCE_REMOVE;
         };
         g_idle_add(again, widget);
      }

      gboolean render(GtkGLArea* /*area*/, GdkGLContext* /*context*/, gpointer user_data)
      {
         auto& view = get(user_data);
         auto* host_view_h = platform_access::get_host_view(view);
         auto error = [](char const* msg)
         {
            error_handler::get().on_render_error(error_id::render_surface_failed, msg);
            throw std::runtime_error(msg);
         };

         auto w = gtk_widget_get_allocated_width(host_view_h->_widget);
         auto h = gtk_widget_get_allocated_height(host_view_h->_widget);
         if (host_view_h->_size.x != w || host_view_h->_size.y != h)
         {
            host_view_h->_surface.reset();
            host_view_h->_size.x = w;
            host_view_h->_size.y = h;
         }

         auto scale = get_scale(host_view_h->_widget);

         if (!host_view_h->_surface)
         {
            GrGLint buffer;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &buffer);
            GrGLFramebufferInfo info;
            info.fFBOID = (GrGLuint) buffer;
            SkColorType colorType = kRGBA_8888_SkColorType;

            info.fFormat = GL_RGBA8;
            auto target = GrBackendRenderTargets::MakeGL(
                w * scale,
                h * scale,
                0, 8, info
            );

            host_view_h->_surface =
               SkSurfaces::WrapBackendRenderTarget(
                  host_view_h->_ctx.get(), target,
                  kBottomLeft_GrSurfaceOrigin, colorType, nullptr, nullptr
               );

            if (!host_view_h->_surface)
               error("Error: SkSurfaces::WrapBackendRenderTarget returned null");

            gtk_widget_draw(host_view_h->_widget, host_view_h->_cr);
            _perf_queue_render(host_view_h->_widget);
            return true;
         }

         SkCanvas* gpu_canvas = host_view_h->_surface->getCanvas();
         gpu_canvas->save();

         // Note that cr (cairo_t) is already clipped to only draw the
         // exposed areas of the widget.
         gpu_canvas->scale(scale, scale);
         auto cnv = canvas{gpu_canvas};

         auto _perf_t0 = std::chrono::steady_clock::now();
         view.draw(cnv);
         gpu_canvas->restore();
         host_view_h->_ctx->flushAndSubmit(host_view_h->_surface.get(),
            cycfi::elements::perf::enabled()? GrSyncCpu::kYes : GrSyncCpu::kNo);
         {
            auto* w = host_view_h->_widget;
            auto const s = get_scale(w);
            cycfi::elements::perf::set_pixel_size(
               int(gtk_widget_get_allocated_width(w) * s + 0.5f),
               int(gtk_widget_get_allocated_height(w) * s + 0.5f));
         }
         cycfi::elements::perf::record(
            std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - _perf_t0).count());

         _perf_queue_render(host_view_h->_widget);
         return true;
      }
#endif // ARTIST_SKIA

      template <typename Event>
      bool get_mouse(Event* event, mouse_button& btn, host_view* view)
      {
         btn.modifiers = 0;
         if (event->state & GDK_SHIFT_MASK)
            btn.modifiers |= mod_shift;
         if (event->state & GDK_CONTROL_MASK)
            btn.modifiers |= mod_control | mod_action;
         if (event->state & GDK_MOD1_MASK)
            btn.modifiers |= mod_alt;
         if (event->state & GDK_SUPER_MASK)
            btn.modifiers |= mod_action;

         btn.num_clicks = view->_click_count;
         btn.pos = {float(event->x), float(event->y)};
         return true;
      }

      bool get_button(GdkEventButton* event, mouse_button& btn, host_view* view)
      {
         if (event->button > 4)
            return false;

         gint dbl_click_time;
         g_object_get(
            gtk_settings_get_default()
          , "gtk-double-click-time", &dbl_click_time
          , nullptr
         );

         switch (event->type)
         {
            case GDK_BUTTON_PRESS:
               btn.down = true;
               if ((event->time - view->_click_time) < guint32(dbl_click_time))
                  ++view->_click_count;
               else
                  view->_click_count = 1;
               view->_click_time = event->time;
               break;

            case GDK_BUTTON_RELEASE:
               btn.down = false;
               break;

            default:
               return false;
         }

         switch (event->button)
         {
            case 1:
               btn.state = mouse_button::left;
               break;
            case 2:
               btn.state = mouse_button::middle;
               break;
            case 3:
               btn.state = mouse_button::right;
               break;
            default:
               return false;
         }

         if (!get_mouse(event, btn, view))
            return false;
         return true;
      }

      gboolean on_button(GtkWidget* /* widget */, GdkEventButton* event, gpointer user_data)
      {
         auto& view = get(user_data);
         mouse_button btn;
         if (get_button(event, btn, platform_access::get_host_view(view)))
            view.click(btn);
         return true;
      }

      gboolean on_motion(GtkWidget* /* widget */, GdkEventMotion* event, gpointer user_data)
      {
         auto& base_view = get(user_data);
         host_view* view = platform_access::get_host_view(base_view);
         mouse_button btn;
         if (get_mouse(event, btn, view))
         {
            view->_cursor_position = btn.pos;

            if (event->state & GDK_BUTTON1_MASK)
            {
               btn.down = true;
               btn.state = mouse_button::left;
            }
            else if (event->state & GDK_BUTTON2_MASK)
            {
               btn.down = true;
               btn.state = mouse_button::middle;
            }
            else if (event->state & GDK_BUTTON3_MASK)
            {
               btn.down = true;
               btn.state = mouse_button::right;
            }
            else
            {
               btn.down = false;
            }

            if (btn.down)
               base_view.drag(btn);
            else
               base_view.cursor(view->_cursor_position, cursor_tracking::hovering);
         }
         return true;
      }

      gboolean on_scroll(GtkWidget* /* widget */, GdkEventScroll* event, gpointer user_data)
      {
         auto& base_view = get(user_data);
         auto* host_view_h = platform_access::get_host_view(base_view);
         auto elapsed = std::max<float>(10.0f, event->time - host_view_h->_scroll_time);
         static constexpr float _1s = 100;
         host_view_h->_scroll_time = event->time;
         static constexpr float smooth_speed = 10.0f;

         float dx = 0;
         float dy = 0;
         float step = _1s / elapsed;

         switch (event->direction)
         {
            case GDK_SCROLL_UP:
               dy = step;
               break;
            case GDK_SCROLL_DOWN:
               dy = -step;
               break;
            case GDK_SCROLL_LEFT:
               dx = step;
               break;
            case GDK_SCROLL_RIGHT:
               dx = -step;
               break;
            case GDK_SCROLL_SMOOTH:
               dx = -event->delta_x * smooth_speed;
               dy = -event->delta_y * smooth_speed;
               break;
            default:
               break;
         }

         base_view.scroll(
            {dx, dy},
            {float(event->x), float(event->y)}
         );
         return true;
      }
   }

   static void change_window_cursor(GtkWidget* widget, GdkCursorType type)
   {
      GdkDisplay* display = gtk_widget_get_display(widget);
      GdkWindow* window = gtk_widget_get_window(widget);
      GdkCursor* cursor = gdk_cursor_new_for_display(display, type);
      gdk_window_set_cursor(window, cursor);
      g_object_unref(cursor);
   }

   gboolean on_event_crossing(GtkWidget* widget, GdkEventCrossing* event, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(base_view);
      host_view_h->_cursor_position = point{float(event->x), float(event->y)};
      if (event->type == GDK_ENTER_NOTIFY)
      {
         base_view.cursor(host_view_h->_cursor_position, cursor_tracking::entering);
         host_view_under_cursor = host_view_h;
         if (host_view_h->_active_cursor_type != view_cursor_type)
         {
            change_window_cursor(widget, view_cursor_type);
            host_view_h->_active_cursor_type = view_cursor_type;
         }
      }
      else
      {
         base_view.cursor(host_view_h->_cursor_position, cursor_tracking::leaving);
         host_view_under_cursor = nullptr;
      }
      return true;
   }

   // Defined in key.cpp
   key_code translate_key(unsigned key);

   static void on_text_entry(GtkIMContext* /* context */, const gchar* str, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(base_view);
      for (auto cp : to_utf32(str))
         base_view.text({cp, host_view_h->_modifiers});
   }

   // The input method's composition, shown in the text box until it is
   // committed.
   static void on_preedit_changed(GtkIMContext* context, gpointer user_data)
   {
      auto& base_view = get(user_data);
      gchar* str = nullptr;
      gint cursor = 0;
      gtk_im_context_get_preedit_string(context, &str, nullptr, &cursor);
      composition_info info;
      info.text = to_utf32(str? str : "");
      info.cursor = std::size_t(std::max(cursor, 0));
      g_free(str);
      platform_access::get_host_view(base_view)->_composing = !info.text.empty();
      base_view.composition(info);
   }

   static void on_preedit_end(GtkIMContext* /* context */, gpointer user_data)
   {
      auto& base_view = get(user_data);
      platform_access::get_host_view(base_view)->_composing = false;
      base_view.composition({});
   }

   // The input method draws its windows over this widget's window.
   static void on_im_realize(GtkWidget* widget, gpointer user_data)
   {
      auto& base_view = get(user_data);
      gtk_im_context_set_client_window(
         platform_access::get_host_view(base_view)->_im_context,
         gtk_widget_get_window(widget)
      );
   }

   static void on_im_unrealize(GtkWidget* /* widget */, gpointer user_data)
   {
      auto& base_view = get(user_data);
      gtk_im_context_set_client_window(
         platform_access::get_host_view(base_view)->_im_context, nullptr);
   }

   int get_mods(int state)
   {
      int mods = 0;
      if (state & GDK_SHIFT_MASK)
         mods |= mod_shift;
      if (state & GDK_CONTROL_MASK)
         mods |= mod_control | mod_action;
      if (state & GDK_MOD1_MASK)
         mods |= mod_alt;
      if (state & GDK_SUPER_MASK)
         mods |= mod_super;

      return mods;
   }

   void handle_key(base_view& _view, host_view::key_map& keys, key_info k)
   {
      bool repeated = false;

      if (k.action == key_action::release)
      {
         keys.erase(k.key);
         _view.key(k);
         return;
      }

      if (k.action == key_action::press
         && keys[k.key] == key_action::press)
         repeated = true;

      keys[k.key] = k.action;

      if (repeated)
         k.action = key_action::repeat;

      _view.key(k);
   }

   gboolean on_key(GtkWidget* widget, GdkEventKey* event, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(base_view);

      // While the input method composes, its keys are its own: Return,
      // the arrows and Backspace work on the composition, not the text.
      bool const was_composing = host_view_h->_composing;
      if (gtk_im_context_filter_keypress(host_view_h->_im_context, event)
         && (was_composing || host_view_h->_composing))
         return true;

      int modifiers = get_mods(event->state);
      auto const action = event->type == GDK_KEY_PRESS? key_action::press : key_action::release;
      host_view_h->_modifiers = modifiers;

      // We don't want the shift key handled when obtaining the keyval,
      // so we do this again here, instead of relying on event->keyval
      guint keyval = 0;
      gdk_keymap_translate_keyboard_state(
         gdk_keymap_get_for_display(gtk_widget_get_display(widget)),
         event->hardware_keycode,
         GdkModifierType(event->state & ~GDK_SHIFT_MASK),
         event->group,
         &keyval,
         nullptr, nullptr, nullptr);

      auto const key = translate_key(keyval);
      if (key == key_code::unknown)
         return false;

      handle_key(base_view, host_view_h->_keys, {key, action, modifiers});
      return true;
   }

   void on_focus(GtkWidget* /* widget */, GdkEventFocus* event, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* im = platform_access::get_host_view(base_view)->_im_context;
      if (event->in)
      {
         gtk_im_context_focus_in(im);
         base_view.begin_focus();
      }
      else
      {
         gtk_im_context_focus_out(im);
         base_view.end_focus();
      }
   }

   int poll_function(gpointer user_data)
   {
      auto& base_view = get(user_data);
      base_view.poll();
      return true;
   }

   // Polls the view when it asked to be. Not before it has its widget:
   // make_view starts its polling.
   gboolean on_wake(gint /* fd */, GIOCondition, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* h = platform_access::get_host_view(base_view);
      h->_wake.clear();
      if (h->_widget)
         base_view.poll();
      return true;
   }

   ////////////////////////////////////////////////////////////////////////////
   // Drag and drop: while the drag hovers, the payload names the types on
   // offer with no data; on the drop, each is asked for and the drop is
   // made when all of them are in.
   ////////////////////////////////////////////////////////////////////////////
   std::vector<std::string> offered_names(GdkDragContext* context)
   {
      std::vector<std::string> names;
      for (GList* i = gdk_drag_context_list_targets(context); i; i = i->next)
      {
         if (gchar* name = gdk_atom_name(GDK_POINTER_TO_ATOM(i->data)))
         {
            names.push_back(name);
            g_free(name);
         }
      }
      return names;
   }

   gboolean on_drag_motion(GtkWidget* /* widget */, GdkDragContext* context, gint x, gint y, guint time, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(base_view);
      point pos{float(x), float(y)};
      host_view_h->_cursor_position = pos;

      if (!host_view_h->_drop_info)
      {
         auto types = transfer::accepted_types(
            transfer::mime_types_of(offered_names(context)), base_view.accepted_drop_types());
         if (types.empty())
         {
            gdk_drag_status(context, GdkDragAction(0), time);
            return true;
         }
         host_view_h->_drop_info = std::make_unique<drop_info>();
         for (auto const& type : types)
            host_view_h->_drop_info->data[type] = std::string{};   // no data yet
         host_view_h->_drop_info->where = pos;
         base_view.track_drop(*host_view_h->_drop_info, cursor_tracking::entering);
      }
      else
      {
         host_view_h->_drop_info->where = pos;
         base_view.track_drop(*host_view_h->_drop_info, cursor_tracking::hovering);
      }

      gdk_drag_status(context, GDK_ACTION_COPY, time);
      return true;
   }

   // GTK leaves before it drops, too.
   void on_drag_leave(GtkWidget* /* widget */, GdkDragContext* /* context */, guint /* time */, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(base_view);
      if (host_view_h->_drop_info && host_view_h->_drop_pending.empty())
      {
         base_view.track_drop(*host_view_h->_drop_info, cursor_tracking::leaving);
         host_view_h->_drop_info.reset();
      }
   }

   gboolean on_drag_drop(GtkWidget* widget, GdkDragContext* context, gint x, gint y, guint time, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(base_view);

      auto names = offered_names(context);
      host_view_h->_drop_info = std::make_unique<drop_info>();
      host_view_h->_drop_info->where = point{float(x), float(y)};
      host_view_h->_drop_pending.clear();
      auto types = transfer::accepted_types(
         transfer::mime_types_of(names), base_view.accepted_drop_types());
      for (auto const& mime : types)
      {
         if (auto name = transfer::best_name(mime, names))
            host_view_h->_drop_pending[gdk_atom_intern(name->c_str(), false)] = {mime, *name};
      }
      if (host_view_h->_drop_pending.empty())
      {
         host_view_h->_drop_info.reset();
         gtk_drag_finish(context, false, false, time);
         return true;
      }

      // Copy the targets first: the data may come back before the loop is
      // done, and each reply takes its target off the pending list.
      std::vector<GdkAtom> targets;
      for (auto const& [target, type] : host_view_h->_drop_pending)
         targets.push_back(target);
      for (auto target : targets)
         gtk_drag_get_data(widget, context, target, time);
      return true;
   }

   void on_drag_data_received(
      GtkWidget* /* widget */, GdkDragContext* context, gint /* x */, gint /* y */
    , GtkSelectionData* data, guint /* info */, guint time, gpointer user_data)
   {
      auto& base_view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(base_view);
      auto& pending = host_view_h->_drop_pending;

      auto i = pending.find(gtk_selection_data_get_target(data));
      if (!host_view_h->_drop_info || i == pending.end())
         return;

      auto [mime, name] = i->second;
      pending.erase(i);
      gint length = gtk_selection_data_get_length(data);
      if (length >= 0)
      {
         auto const* bytes = reinterpret_cast<char const*>(gtk_selection_data_get_data(data));
         host_view_h->_drop_info->data[mime] =
            transfer::from_wire(name, mime, std::string_view(bytes, std::size_t(length)));
      }

      if (pending.empty())
      {
         bool success = !host_view_h->_drop_info->data.empty()
            && base_view.drop(*host_view_h->_drop_info);
         host_view_h->_drop_info.reset();
         gtk_drag_finish(context, success, false, time);
      }
   }

   void on_size_allocate(GtkWidget* /*widget*/, GdkRectangle* alloc, gpointer user_data)
   {
      get(user_data).on_size_change({float(alloc->width), float(alloc->height)});
   }

   void on_scale_factor(GObject* /*obj*/, GParamSpec* /*pspec*/, gpointer user_data)
   {
      auto& view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(view);
      view.on_scale_change(get_scale(host_view_h->_widget));
   }

   gboolean on_delete(GtkWidget* /*widget*/, GdkEvent* /*event*/, gpointer user_data)
   {
      get(user_data).on_close();
      return false; // let the default handler proceed with the close
   }

   gboolean fire_on_open(gpointer user_data)
   {
      auto& view = get(user_data);
      auto* host_view_h = platform_access::get_host_view(view);
      auto w = gtk_widget_get_allocated_width(host_view_h->_widget);
      auto h = gtk_widget_get_allocated_height(host_view_h->_widget);
      host_view_h->_on_open_source = 0;
      view.on_open({float(w), float(h)}, get_scale(host_view_h->_widget));
      return G_SOURCE_REMOVE;
   }

   // The view made on a window, kept on the window.
   constexpr char const* window_view_data = "elements-view";

   GtkWidget* make_view(base_view& view, GtkWidget* parent)
   {
#if defined(ARTIST_SKIA)
      // Skia renders into a GtkGLArea via Ganesh GL.
      auto* content_view = gtk_gl_area_new();

      g_signal_connect(content_view, "render",
         G_CALLBACK(render), &view);
      g_signal_connect(content_view, "realize",
         G_CALLBACK(realize), &view);
      g_signal_connect(content_view, "draw",
         G_CALLBACK(on_draw), &view);
#elif defined(ARTIST_CAIRO)
      // Cairo renders directly into the widget's cairo_t on the "draw" signal,
      // backed by an offscreen surface recreated on "configure-event".
      auto* content_view = gtk_drawing_area_new();

      g_signal_connect(content_view, "configure-event",
         G_CALLBACK(on_configure), &view);
      g_signal_connect(content_view, "draw",
         G_CALLBACK(on_draw), &view);
#endif

      // Subscribe to content_view events
      g_signal_connect(content_view, "button-press-event",
         G_CALLBACK(on_button), &view);
      g_signal_connect (content_view, "button-release-event",
         G_CALLBACK(on_button), &view);
      g_signal_connect(content_view, "motion-notify-event",
         G_CALLBACK(on_motion), &view);
      g_signal_connect(content_view, "scroll-event",
         G_CALLBACK(on_scroll), &view);
      g_signal_connect(content_view, "enter-notify-event",
         G_CALLBACK(on_event_crossing), &view);
      g_signal_connect(content_view, "leave-notify-event",
         G_CALLBACK(on_event_crossing), &view);

      g_signal_connect(content_view, "drag-motion",
         G_CALLBACK(on_drag_motion), &view);
      g_signal_connect(content_view, "drag-leave",
         G_CALLBACK(on_drag_leave), &view);
      g_signal_connect(content_view, "drag-drop",
         G_CALLBACK(on_drag_drop), &view);
      g_signal_connect(content_view, "drag-data-received",
         G_CALLBACK(on_drag_data_received), &view);

      g_signal_connect(content_view, "size-allocate",
         G_CALLBACK(on_size_allocate), &view);
      g_signal_connect(content_view, "notify::scale-factor",
         G_CALLBACK(on_scale_factor), &view);

      // Take drops of any type: the view's elements decide what they
      // accept, so the motion, drop and data are handled here, not by GTK.
      gtk_drag_dest_set(content_view, GtkDestDefaults(0), nullptr, 0, GDK_ACTION_COPY);

      // Add to the event masks rather than set them: the window may be
      // realized already, and GTK refuses a new mask on a realized widget.
      gtk_widget_add_events(content_view,
         GDK_BUTTON_PRESS_MASK
         | GDK_BUTTON_RELEASE_MASK
         | GDK_POINTER_MOTION_MASK
         | GDK_SCROLL_MASK
         | GDK_ENTER_NOTIFY_MASK
         | GDK_LEAVE_NOTIFY_MASK
         | GDK_SMOOTH_SCROLL_MASK
      );

      // Subscribe to parent events
      g_signal_connect(parent, "key-press-event",
         G_CALLBACK(on_key), &view);
      g_signal_connect(parent, "key-release-event",
         G_CALLBACK(on_key), &view);
      g_signal_connect(parent, "focus-in-event",
         G_CALLBACK(on_focus), &view);
      g_signal_connect(parent, "focus-out-event",
         G_CALLBACK(on_focus), &view);
      g_signal_connect(parent, "delete-event",
         G_CALLBACK(on_delete), &view);

      gtk_widget_add_events(parent,
         GDK_KEY_PRESS_MASK
         | GDK_FOCUS_CHANGE_MASK
      );

      // Subscribe to text entry commit and the input method's composition
      g_signal_connect(view.host()->_im_context, "commit",
         G_CALLBACK(on_text_entry), &view);
      g_signal_connect(view.host()->_im_context, "preedit-changed",
         G_CALLBACK(on_preedit_changed), &view);
      g_signal_connect(view.host()->_im_context, "preedit-end",
         G_CALLBACK(on_preedit_end), &view);
      g_signal_connect(content_view, "realize",
         G_CALLBACK(on_im_realize), &view);
      g_signal_connect(content_view, "unrealize",
         G_CALLBACK(on_im_unrealize), &view);

      auto* host_view_h = view.host();
      host_view_h->_on_open_source = g_idle_add(fire_on_open, &view);

      // The view is polled when it asks to be (see on_wake), and, for
      // what is given to its io context directly, at 60 Hz, as on the Mac.
      host_view_h->_poll_source = g_timeout_add(16, poll_function, &view);
      host_view_h->_wake.wake();

      host_view_h->_parent = parent;
      g_object_add_weak_pointer(G_OBJECT(parent)
         , reinterpret_cast<gpointer*>(&host_view_h->_parent));
      g_object_add_weak_pointer(G_OBJECT(content_view)
         , reinterpret_cast<gpointer*>(&host_view_h->_widget));

      // The Edit menu's items find the window's view. See detail below.
      g_object_set_data(G_OBJECT(parent), window_view_data, &view);

      // Add the view to its window last. A window made once the app is
      // running is realized and shown already: adding a child realizes it
      // at once, before any later "realize" handler, and leaves it hidden
      // until shown itself. A titled window holds its menu bar and its
      // view in a box: the view takes the space below the bar.
      GtkWidget* into = parent;
      if (GTK_IS_WINDOW(parent))
      {
         auto box = gtk_bin_get_child(GTK_BIN(parent));
         if (box && GTK_IS_BOX(box))
         {
            into = box;
            gtk_widget_set_hexpand(content_view, true);
            gtk_widget_set_vexpand(content_view, true);
         }
      }
      gtk_container_add(GTK_CONTAINER(into), content_view);
      gtk_widget_show(content_view);

      // $$$ TODO: do this $$$
      // host_view_h->_scale = gdk_window_get_scale_factor(w);
      return content_view;
   }

   // Defined in window.cpp
   GtkWidget* get_window(host_window& h);
   void on_window_activate(host_window& h, std::function<void()> f);

   // Defined in app.cpp
   bool app_is_activated();

   std::filesystem::path get_app_path()
   {
      // The full path to the executable file of the current process.
      if (auto path = artist::exe_path(); !path.empty())
         return path;
      throw std::runtime_error("Fatal Error: Failed to get application path");
   }

   fs::path find_resources()
   {
      fs::path const app_path = get_app_path();
      fs::path const app_dir = app_path.parent_path();

      if (app_dir.filename() == "bin")
      {
         fs::path path = app_dir.parent_path() / "share" / app_path.filename() / "resources";
         if (fs::is_directory(path))
            return path;
      }

      const fs::path app_resources_dir = app_dir / "resources";
      if (fs::is_directory(app_resources_dir))
         return app_resources_dir;

      return fs::current_path() / "resources";
   }

   struct init_view_class
   {
      init_view_class()
      {
         auto resource_path = find_resources();
         artist::add_search_path(resource_path);
      }
   };

   base_view::base_view(extent /* size_ */)
    : base_view(new host_view)
   {
      // $$$ FIXME: Implement Me $$$
      CYCFI_ASSERT(false, "Unimplemented");
   }

   base_view::base_view(host_view_handle h)
    : _view(h)
   {
      _view->_wake_source = g_unix_fd_add(
         _view->_wake.fd(), G_IO_IN, on_wake, this);
   }

   base_view::base_view(host_window_handle h)
    : base_view(new host_view)
   {
      auto make_view =
         [this, h, alive = std::weak_ptr<bool>{_view->_alive}]()
         {
            if (alive.expired())
               return;
            _view->_widget = elements::make_view(*this, get_window(*h));
         };

      if (app_is_activated())
         make_view();
      else
         on_window_activate(*h, make_view);
   }

   void base_view::poll_asap()
   {
      _view->_wake.wake();
   }

   base_view::~base_view()
   {
      if (host_view_under_cursor == _view)
         host_view_under_cursor = nullptr;

      if (_view->_on_open_source)
         g_source_remove(_view->_on_open_source);
      if (_view->_poll_source)
         g_source_remove(_view->_poll_source);
      if (_view->_wake_source)
         g_source_remove(_view->_wake_source);

      if (_view->_widget)
      {
         g_signal_handlers_disconnect_by_data(_view->_widget, this);
         g_object_remove_weak_pointer(G_OBJECT(_view->_widget)
            , reinterpret_cast<gpointer*>(&_view->_widget));
         gtk_widget_destroy(_view->_widget);   // out of the parent, as on macOS
      }
      if (_view->_parent)
      {
         auto parent = G_OBJECT(_view->_parent);
         if (g_object_get_data(parent, window_view_data) == this)
            g_object_set_data(parent, window_view_data, nullptr);
         g_signal_handlers_disconnect_by_data(_view->_parent, this);
         g_object_remove_weak_pointer(G_OBJECT(_view->_parent)
            , reinterpret_cast<gpointer*>(&_view->_parent));
      }
      g_signal_handlers_disconnect_by_data(_view->_im_context, this);
      g_object_unref(_view->_im_context);

      delete _view;
      _view = nullptr;
   }

   point base_view::cursor_pos() const
   {
      return _view->_cursor_position;
   }

   elements::extent base_view::size() const
   {
      auto x = gtk_widget_get_allocated_width(_view->_widget);
      auto y = gtk_widget_get_allocated_height(_view->_widget);
      return {float(x), float(y)};
   }

   namespace detail
   {
      // Defined in app.cpp
      int menubar_height(GtkWidget* window);
   }

   // The view's window is sized: the view is its content, below the
   // window's menu bar.
   void base_view::size(elements::extent p)
   {
      auto top = gtk_widget_get_toplevel(_view->_widget);
      gtk_window_resize(GTK_WINDOW(top), p.x
       , p.y + detail::menubar_height(top));
   }

   void base_view::refresh()
   {
      gtk_widget_queue_draw(_view->_widget);
   }

   void base_view::refresh(rect area)
   {
      // GTK uses int coordinates, widget-local (the drawing area is
      // windowless, so no allocation offset is added). Clip the area to the
      // widget first: an unbounded or NaN extent would not convert to int,
      // and GTK rejects the negative width that results.
      float const w = gtk_widget_get_allocated_width(_view->_widget);
      float const h = gtk_widget_get_allocated_height(_view->_widget);
      float const l = std::floor(std::max(area.left, 0.0f));
      float const t = std::floor(std::max(area.top, 0.0f));
      float const r = std::ceil(std::min(area.right, w));
      float const b = std::ceil(std::min(area.bottom, h));
      if (!(r > l && b > t))   // empty, or NaN
         return;
      gtk_widget_queue_draw_area(_view->_widget, l, t, r - l, b - t);
   }

   void base_view::accept_drop_types(mime_types const& types)
   {
      _drop_types = types;
   }

   void base_view::text_caret(rect bounds)
   {
      GdkRectangle r{
         int(bounds.left), int(bounds.top)
       , int(bounds.width()), int(bounds.height())
      };
      gtk_im_context_set_cursor_location(_view->_im_context, &r);
   }

   // Nothing to do here: this host finds its resources by path and needs
   // no registration step. Declared for every platform so a plugin may
   // call it at load time without knowing which one it is on.
   namespace detail
   {
      // The view made on a window, and a key it takes as if typed: the
      // Edit menu's items reach a view so. See app.cpp.
      view* window_view(GtkWidget* window)
      {
         auto* v = static_cast<base_view*>(
            g_object_get_data(G_OBJECT(window), window_view_data));
         return dynamic_cast<view*>(v);
      }

      // A press with no release, as the menu sends no key up: the key is
      // marked up so the next press is not taken for a repeat.
      void view_key(GtkWidget* window, key_code key, int mods)
      {
         auto* v = static_cast<base_view*>(
            g_object_get_data(G_OBJECT(window), window_view_data));
         if (!v)
            return;
         auto& keys = platform_access::get_host_view(*v)->_keys;
         handle_key(*v, keys, {key, key_action::press, mods});
         keys[key] = key_action::release;
      }
   }

   void init_resources()
   {
   }

   ////////////////////////////////////////////////////////////////////////////
   // The clipboard
   ////////////////////////////////////////////////////////////////////////////
   namespace
   {
      payload  the_clip_data;          // the clipboard, while we own it
      bool     own_clip = false;

      GtkClipboard* the_clipboard()
      {
         return gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
      }

      std::string atom_name(GdkAtom atom)
      {
         std::string name;
         if (gchar* n = gdk_atom_name(atom))
         {
            name = n;
            g_free(n);
         }
         return name;
      }

      // The native names of the types the clipboard's owner offers.
      std::vector<std::string> clipboard_names()
      {
         GdkAtom* targets = nullptr;
         gint n = 0;
         std::vector<std::string> names;
         if (gtk_clipboard_wait_for_targets(the_clipboard(), &targets, &n))
         {
            for (gint i = 0; i != n; ++i)
               names.push_back(atom_name(targets[i]));
            g_free(targets);
         }
         return names;
      }

      void clip_get(GtkClipboard*, GtkSelectionData* selection, guint, gpointer)
      {
         GdkAtom target = gtk_selection_data_get_target(selection);
         std::string name = atom_name(target);
         if (auto mime = transfer::mime_type(name))
         {
            if (auto i = the_clip_data.find(*mime); i != the_clip_data.end())
            {
               auto bytes = transfer::to_wire(name, *mime, i->second);
               gtk_selection_data_set(selection, target, 8,
                  reinterpret_cast<guchar const*>(bytes.data()), gint(bytes.size()));
            }
         }
      }

      // Someone else's clipboard now, or ours replaced.
      void clip_clear(GtkClipboard*, gpointer)
      {
         own_clip = false;
         the_clip_data.clear();
      }
   }

   std::vector<std::string> clipboard_types()
   {
      if (own_clip)
      {
         std::vector<std::string> types;
         for (auto const& [type, data] : the_clip_data)
            types.push_back(type);
         return types;
      }
      return transfer::mime_types_of(clipboard_names());
   }

   payload get_clipboard(mime_types const& types)
   {
      payload result;
      if (own_clip)
      {
         for (auto const& type : types)
         {
            if (auto i = the_clip_data.find(type); i != the_clip_data.end())
               result[type] = transfer::as_received(type, i->second);
         }
         return result;
      }

      auto offered = clipboard_names();
      for (auto const& mime : types)
      {
         auto name = transfer::best_name(mime, offered);
         if (!name)
         {
            // GTK converts text from encodings we do not read ourselves.
            if (mime == "text/plain")
            {
               if (gchar* text = gtk_clipboard_wait_for_text(the_clipboard()))
               {
                  result[mime] = std::string{text};
                  g_free(text);
               }
            }
            continue;
         }
         GtkSelectionData* selection = gtk_clipboard_wait_for_contents(
            the_clipboard(), gdk_atom_intern(name->c_str(), false));
         if (!selection)
            continue;
         gint length = gtk_selection_data_get_length(selection);
         if (length >= 0)
         {
            auto const* bytes = reinterpret_cast<char const*>(gtk_selection_data_get_data(selection));
            result[mime] = transfer::from_wire(*name, mime, std::string_view(bytes, std::size_t(length)));
         }
         gtk_selection_data_free(selection);
      }
      return result;
   }

   void set_clipboard(payload const& data)
   {
      if (data.empty())
      {
         gtk_clipboard_clear(the_clipboard());
         return;
      }

      GtkTargetList* list = gtk_target_list_new(nullptr, 0);
      for (auto const& [type, entry] : data)
      {
         for (auto const& name : transfer::native_names(type))
            gtk_target_list_add(list, gdk_atom_intern(name.c_str(), false), 0, 0);
      }
      gint n = 0;
      GtkTargetEntry* targets = gtk_target_table_new_from_list(list, &n);

      // Taking the clipboard clears what we held before (clip_clear), so
      // the new payload is kept only after.
      if (gtk_clipboard_set_with_data(the_clipboard(), targets, guint(n), clip_get, clip_clear, nullptr))
      {
         the_clip_data = data;
         own_clip = true;
         gtk_clipboard_set_can_store(the_clipboard(), nullptr, 0);
      }
      gtk_target_table_free(targets, n);
      gtk_target_list_unref(list);
   }

   void set_cursor(cursor_type type)
   {
      switch (type)
      {
         case cursor_type::arrow:
            view_cursor_type = GDK_ARROW;
            break;
         case cursor_type::ibeam:
            view_cursor_type = GDK_XTERM;
            break;
         case cursor_type::cross_hair:
            view_cursor_type = GDK_CROSSHAIR;
            break;
         case cursor_type::hand:
            view_cursor_type = GDK_HAND2;
            break;
         case cursor_type::h_resize:
            view_cursor_type = GDK_SB_H_DOUBLE_ARROW;
            break;
         case cursor_type::v_resize:
            view_cursor_type = GDK_SB_V_DOUBLE_ARROW;
            break;
      }

      auto* host_view_h = host_view_under_cursor;
      if (host_view_h && host_view_h->_active_cursor_type != view_cursor_type)
      {
         change_window_cursor(host_view_under_cursor->_widget, view_cursor_type);
         host_view_h->_active_cursor_type = view_cursor_type;
      }
   }

   point scroll_direction()
   {
      return linux_host::scroll_direction();
   }

   // Each view is woken through its own fd, on GLib's loop. See on_wake.
   int poll_fd()
   {
      return -1;
   }

}

