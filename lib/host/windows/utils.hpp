/*=============================================================================
   Copyright (c) 2020 Michał Urbański

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#if !defined(ELEMENTS_WINDOWS_UTILS_MAY_07_2020)
#define ELEMENTS_WINDOWS_UTILS_MAY_07_2020

#include <Windows.h>
#include <elements/base_view.hpp>

namespace cycfi::elements
{
   class view;

   inline float get_scale_for_window(HWND hwnd)
   {
      #ifdef ELEMENTS_HOST_ONLY_WIN7
      (void) hwnd;
      return 1.0f;
      #else
      return GetDpiForWindow(hwnd) / 96.0f;
      #endif
   }

   // The app's menu bar on a titled window: see app.cpp. A window shows
   // the bar from its making to its end; the window's procedure passes
   // the bar's commands, and its popups as they open, to the app.
   namespace detail
   {
      void  show_menubar(HWND hwnd);
      void  hide_menubar(HWND hwnd);
      bool  menu_command(HWND hwnd, UINT id);
      void  update_menu(HWND hwnd, HMENU popup);

      // A view's window, and a key it takes as if typed: the Edit menu's
      // items reach a view so, as on macOS. See base_view.cpp.
      bool  is_view(HWND hwnd);
      view* as_view(HWND hwnd);
      void  view_key(HWND hwnd, key_code key, int mods);
   }
}

#endif
