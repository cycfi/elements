/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman. All rights reserved.

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#if !defined(CYCFI_ELEMENTS_BASE_VIEW_AUGUST_20_2016)
#define CYCFI_ELEMENTS_BASE_VIEW_AUGUST_20_2016

#include <utility>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <functional>
#include <optional>

#include <infra/support.hpp>
#include <artist/point.hpp>
#include <artist/rect.hpp>
#include <artist/canvas.hpp>
#include <infra/filesystem.hpp>
#include <elements/support/payload.hpp>

#if defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
# include <windows.h>
#endif

namespace cycfi::elements
{
   using artist::canvas;
   using artist::point;
   using artist::rect;
   using artist::extent;

   ////////////////////////////////////////////////////////////////////////////
   // Mouse Button
   ////////////////////////////////////////////////////////////////////////////
   struct mouse_button
   {
      enum what { left, middle, right };

      bool     down;
      int      num_clicks;
      what     state;
      int      modifiers;
      point    pos;
   };

   ////////////////////////////////////////////////////////////////////////////
   // Cursor tracking
   ////////////////////////////////////////////////////////////////////////////
   enum class cursor_tracking
   {
      entering,   // Sent when the cursor is entering
      hovering,   // Sent when the cursor is hovering
      leaving     // Sent when the cursor is leaving
   };

   ////////////////////////////////////////////////////////////////////////////
   // View Limits
   ////////////////////////////////////////////////////////////////////////////
   constexpr float full_extent    = 1E30;

   struct view_limits
   {
      point    min = {0.0, 0.0};
      point    max = {full_extent, full_extent};
   };

   constexpr view_limits full_limits = {
      {0.0, 0.0}
    , {full_extent, full_extent}
   };

   ////////////////////////////////////////////////////////////////////////////
   // View stretch
   ////////////////////////////////////////////////////////////////////////////
   using artist::axis;

   struct view_stretch
   {
      float    x = 1.0;
      float    y = 1.0;

      constexpr float&  operator[](axis a);
      constexpr float   operator[](axis a) const;
   };

   ////////////////////////////////////////////////////////////////////////////
   // Text info
   ////////////////////////////////////////////////////////////////////////////
   struct text_info
   {
      uint32_t codepoint;
      int      modifiers;
   };

   ////////////////////////////////////////////////////////////////////////////
   // Composition info: the text an input method is composing, before it
   // is committed as text, and the cursor's place in it, in characters.
   // Empty text ends the composition.
   ////////////////////////////////////////////////////////////////////////////
   struct composition_info
   {
      std::u32string text;
      std::size_t    cursor = 0;
   };

   ////////////////////////////////////////////////////////////////////////////
   // Keyboard information
   //
   // Key mapping ported to C++ from GLFW3
   //
   // Copyright (c) 2009-2016 Camilla Berglund <elmindreda@glfw.org>
   //
   // This software is provided 'as-is', without any express or implied
   // warranty. In no event will the authors be held liable for any damages
   // arising from the use of this software.
   //
   // Permission is granted to anyone to use this software for any purpose,
   // including commercial applications, and to alter it and redistribute it
   // freely, subject to the following restrictions:
   //
   // 1. The origin of this software must not be misrepresented; you must not
   //    claim that you wrote the original software. If you use this software
   //    in a product, an acknowledgment in the product documentation would
   //    be appreciated but is not required.
   //
   // 2. Altered source versions must be plainly marked as such, and must not
   //    be misrepresented as being the original software.
   //
   // 3. This notice may not be removed or altered from any source
   //    distribution.
   //
   ////////////////////////////////////////////////////////////////////////////
   enum class key_action
   {
      unknown           = -1,
      release           = 0,
      press             = 1,
      repeat            = 2,
   };

   enum : uint16_t
   {
      mod_shift         = 0x0001,
      mod_control       = 0x0002,

      // mod_alt (alias mod_option) maps to the Alt key on PC keyboards
      // and maps to the Option key on MacOS
      mod_alt           = 0x0004,
      mod_option        = mod_alt,     // synonym for mod_alt

      // mod_super maps to the Windows key on PC keyboards
      // and maps to the Command key on MacOS
      mod_super         = 0x0008,
      mod_command       = mod_super,   // synonym for MacOS

      // mod_action maps to mod_control on Windows and Linux
      // and maps to mod_super on MacOS
      mod_action        = 0x0010,
   };

   enum class key_code : int16_t
   {
      unknown           = -1,

      // Printable keys
      space             = 32,
      apostrophe        = 39,    // '
      comma             = 44,    // ,
      minus             = 45,    // -
      period            = 46,    // .
      slash             = 47,    // /
      _0                = 48,
      _1                = 49,
      _2                = 50,
      _3                = 51,
      _4                = 52,
      _5                = 53,
      _6                = 54,
      _7                = 55,
      _8                = 56,
      _9                = 57,
      semicolon         = 59,    // ;
      equal             = 61,    // =
      a                 = 65,
      b                 = 66,
      c                 = 67,
      d                 = 68,
      e                 = 69,
      f                 = 70,
      g                 = 71,
      h                 = 72,
      i                 = 73,
      j                 = 74,
      k                 = 75,
      l                 = 76,
      m                 = 77,
      n                 = 78,
      o                 = 79,
      p                 = 80,
      q                 = 81,
      r                 = 82,
      s                 = 83,
      t                 = 84,
      u                 = 85,
      v                 = 86,
      w                 = 87,
      x                 = 88,
      y                 = 89,
      z                 = 90,
      left_bracket      = 91,    // [
      backslash         = 92,    // \ (back-slash)
      right_bracket     = 93,    // ]
      grave_accent      = 96,    // `
      world_1           = 161,   // non-US #1
      world_2           = 162,   // non-US #2

      // Function keys
      escape            = 256,
      enter             = 257,
      tab               = 258,
      backspace         = 259,
      insert            = 260,
      _delete           = 261,
      right             = 262,
      left              = 263,
      down              = 264,
      up                = 265,
      page_up           = 266,
      page_down         = 267,
      home              = 268,
      end               = 269,
      caps_lock         = 280,
      scroll_lock       = 281,
      num_lock          = 282,
      print_screen      = 283,
      pause             = 284,
      f1                = 290,
      f2                = 291,
      f3                = 292,
      f4                = 293,
      f5                = 294,
      f6                = 295,
      f7                = 296,
      f8                = 297,
      f9                = 298,
      f10               = 299,
      f11               = 300,
      f12               = 301,
      f13               = 302,
      f14               = 303,
      f15               = 304,
      f16               = 305,
      f17               = 306,
      f18               = 307,
      f19               = 308,
      f20               = 309,
      f21               = 310,
      f22               = 311,
      f23               = 312,
      f24               = 313,
      f25               = 314,
      kp_0              = 320,
      kp_1              = 321,
      kp_2              = 322,
      kp_3              = 323,
      kp_4              = 324,
      kp_5              = 325,
      kp_6              = 326,
      kp_7              = 327,
      kp_8              = 328,
      kp_9              = 329,
      kp_decimal        = 330,
      kp_divide         = 331,
      kp_multiply       = 332,
      kp_subtract       = 333,
      kp_add            = 334,
      kp_enter          = 335,
      kp_equal          = 336,
      left_shift        = 340,
      left_control      = 341,
      left_alt          = 342,
      left_super        = 343,
      right_shift       = 344,
      right_control     = 345,
      right_alt         = 346,
      right_super       = 347,
      menu              = 348,

      last              = menu,
   };

   struct key_info
   {
      key_code          key;
      key_action        action;
      int               modifiers;
   };

   /**
    * \struct shortcut_key
    * \brief
    *    Represents a keyboard shortcut key combination.
    *
    *    Encapsulates a keyboard shortcut, consisting of a key code and
    *    modifier keys. Modifiers are adjusted based on the platform,
    *    automatically including platform-specific modifiers for action
    *    commands.
    */
   struct shortcut_key
   {
                  shortcut_key(key_code key_, int modifiers_);
                  shortcut_key() = default;

      key_code    key = key_code::unknown;
      int         modifiers = 0; // same as modifiers in key_info (see base_view.hpp)
   };

   /**
    * \brief
    *    Constructs a shortcut_key with specified key and modifiers.
    *
    *    Initializes the shortcut with a key code and modifier keys. If the
    *    action modifier is present, it automatically adds the
    *    platform-specific command (macOS) or control (other platforms)
    *    modifier.
    *
    * \param key_
    *    The primary key code of the shortcut.
    *
    * \param modifiers_
    *    Bitwise combination of modifier keys.
    */
   inline shortcut_key:: shortcut_key(key_code key_, int modifiers_)
    : key(key_)
    , modifiers(modifiers_)
   {
      if (modifiers & mod_action)
#if defined(__APPLE__)
         modifiers |= mod_command;
#else
         modifiers |= mod_control;
#endif
   }

   /**
    * \struct drop_info
    *
    * \brief
    *    A structure encapsulating information about a drag-and-drop
    *    operation.
    *
    *    The `drop_info` structure contains information about a drop
    *    operation, including the payload data and the drop location.
    *
    * \var payload data
    *    The payload that is being transferred during the drag-and-drop
    *    operation (see payload for more info).
    *
    * \var mutable point where
    *    The location where the drop operation takes place.
    */
   struct drop_info
   {
      payload           data;
      mutable point     where;
   };

   ////////////////////////////////////////////////////////////////////////////
   // The base view base class
   ////////////////////////////////////////////////////////////////////////////

#if defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
   using host_view_handle = HWND;
   using host_window_handle = HWND;
#else
   struct host_view;
   using host_view_handle = host_view*;
   struct host_window;
   using host_window_handle = host_window*;
#endif

   class subview;

   class base_view : non_copyable
   {
   public:

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA) || defined(ELEMENTS_HOST_UI_LIBRARY_GTK) \
    || defined(ELEMENTS_HOST_UI_LIBRARY_X11) || defined(ELEMENTS_HOST_UI_LIBRARY_WAYLAND) \
    || defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
                           base_view(host_view_handle h);
#endif
#if defined(ELEMENTS_HOST_UI_LIBRARY_X11)
                           // A view inside a window someone else owns. The
                           // parent is an X11 Window, spelled as its
                           // underlying type to keep Xlib out of this header.
                           base_view(unsigned long parent);
#endif
                           base_view(extent size_);
                           base_view(host_window_handle h);
      virtual              ~base_view();

      virtual void         draw(canvas& cnv);
      virtual void         click(mouse_button btn);
      virtual void         drag(mouse_button btn);
      virtual void         cursor(point p, cursor_tracking status);
      virtual void         scroll(point dir, point p);
      virtual bool         key(key_info const& k);
      virtual bool         text(text_info const& info);
      virtual void         composition(composition_info const& info);
      virtual void         begin_focus();
      virtual void         end_focus();
      virtual void         track_drop(drop_info const& info, cursor_tracking status);
      virtual bool         drop(drop_info const& info);
      virtual void         poll();

      virtual void         refresh();
      virtual void         refresh(rect area);

      virtual void         on_open(extent size_, float scale);
      virtual void         on_size_change(extent size_);
      virtual void         on_scale_change(float scale);
      virtual void         on_close();

      point                cursor_pos() const;
      extent               size() const;
      void                 size(extent size_);
      host_view_handle     host() const { return _view; }

      // The MIME types the view takes drops of. The host takes a drag only
      // if it offers one of them, and reads only those on the drop. Until
      // it is told, a view takes drops of any type; elements' view tells it
      // the types its content takes (see element::drop_types).
      void                 accept_drop_types(mime_types const& types);
      std::optional<mime_types> const&
                           accepted_drop_types() const { return _drop_types; }

      // Where the text caret is, in view coordinates. A text box being
      // edited tells the host, so the input method's composition and
      // candidate windows can sit at the caret.
      void                 text_caret(rect bounds);

      // Whether p, in view coordinates, is on a visible subview. A host
      // keeps the view's own pointer events off them.
      bool                 on_subview(point p) const;

   private:

      friend class subview;
      friend class view;

      // Has the host call poll() as soon as it can, from any thread, with
      // at most one call on its way: for view::post. Each host defines it.
      void                 poll_asap();

      // Forgets its subviews when it goes, for the hosts that do not
      // detach them first (see detach_subviews).
      struct subview_list : std::vector<subview*>
      {
                           ~subview_list();
      };

      void                 detach_subviews();

      host_view_handle     _view;
      std::optional<mime_types> _drop_types;
      subview_list         _subviews;
   };

   ////////////////////////////////////////////////////////////////////////////
   inline void base_view::draw(canvas& /* ctx */) {}
   inline void base_view::click(mouse_button /* btn */) {}
   inline void base_view::drag(mouse_button /* btn */) {}
   inline void base_view::cursor(point /* p */, cursor_tracking /* status */) {}
   inline void base_view::scroll(point /* dir */, point /* p */) {}
   inline bool base_view::key(key_info const& /* k */) { return false; }
   inline bool base_view::text(text_info const& /* info */) { return false; }
   inline void base_view::composition(composition_info const& /* info */) {}
   inline void base_view::begin_focus() {}
   inline void base_view::end_focus() {}
   inline void base_view::track_drop(drop_info const& /*info*/, cursor_tracking /* status */) {}
   inline bool base_view::drop(drop_info const& /*info*/)
   {
      return false;
   }
   inline void base_view::poll() {}
   inline void base_view::on_open(extent /* size_ */, float /* scale */) {}
   inline void base_view::on_size_change(extent /* size_ */) {}
   inline void base_view::on_scale_change(float /* scale */) {}
   inline void base_view::on_close() {}

   ////////////////////////////////////////////////////////////////////////////
   // Set up the resources a view needs: the search path its images are
   // found on, and the fonts it draws with, registered with the system.
   // Done once per process, on the first view if nothing does it sooner.
   //
   // Registering a font is a round trip to the system's font service, and
   // in some hosts a slow one: a plugin that calls this when it is loaded
   // pays it there rather than when its window opens, which is the moment
   // someone is waiting. Idempotent, and safe to call more than once.
   void init_resources();

   ////////////////////////////////////////////////////////////////////////////
   // The clipboard
   //
   // The clipboard holds a payload, the same as a drop does: one entry per
   // format, keyed by MIME type. Copy puts every format the data has on the
   // clipboard; paste asks for the formats it can use and gets the ones
   // that are there. The common types are "text/plain" (UTF-8 text),
   // "text/uri-list" (files, as file:// URIs), "text/html" and "image/png";
   // each host maps them to and from its own formats. Any other MIME type
   // is passed through as is, for data exchanged between applications that
   // know it.
   ////////////////////////////////////////////////////////////////////////////

   // The MIME types the clipboard holds now. No data is fetched.
   std::vector<std::string> clipboard_types();

   // Whether the clipboard holds data of the MIME type. No data is fetched.
   bool clipboard_contains(std::string_view mime_type);

   // The data of each of the MIME types the clipboard holds now. Types the
   // clipboard does not hold are left out: an empty payload means there is
   // nothing there that the caller can use.
   payload get_clipboard(mime_types const& types);

   // Replace what the clipboard holds with the payload, every entry in it.
   void set_clipboard(payload const& data);

   [[deprecated("Use get_plain_text(get_clipboard({\"text/plain\"})) instead.")]]
   inline std::string clipboard()
   {
      return get_plain_text(get_clipboard({"text/plain"}));
   }

   [[deprecated("Use set_clipboard({{\"text/plain\", text}}) instead.")]]
   inline void clipboard(std::string_view text)
   {
      set_clipboard({{"text/plain", std::string{text}}});
   }

   ////////////////////////////////////////////////////////////////////////////
   // The Cursor
   enum class cursor_type
   {
      arrow,
      ibeam,
      cross_hair,
      hand,
      h_resize,
      v_resize
   };

   void set_cursor(cursor_type type);

   ////////////////////////////////////////////////////////////////////////////
   // Scroll direction
   point scroll_direction();

   ////////////////////////////////////////////////////////////////////////////
   // For an event loop not the app's (a plugin host's): readable when a view
   // asks to be polled. X11 and Wayland only; -1 elsewhere.
   int poll_fd();

   ////////////////////////////////////////////////////////////////////////////
   constexpr float& view_stretch::operator[](axis a)
   {
      return a==axis::x ? x : y;
   }

   constexpr float view_stretch::operator[](axis a) const
   {
     return a==axis::x ? x : y;
   }
}

#endif
