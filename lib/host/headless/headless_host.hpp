/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   The headless host's window and view: plain state, with no windowing
   system under them. Shared by its base_view.cpp and window.cpp.
=============================================================================*/
#if !defined(ELEMENTS_HEADLESS_HOST_SEPTEMBER_13_2026)
#define ELEMENTS_HEADLESS_HOST_SEPTEMBER_13_2026

#include <elements/base_view.hpp>
#include <optional>
#include <vector>

namespace cycfi::elements
{
   struct host_window
   {
      rect              bounds;
      view_limits       limits;
      base_view*        view = nullptr;   // the view made on it, if any
   };

   struct host_view
   {
      using view_list = std::vector<host_view*>;

      extent               size;
      float                scale = 1;
      point                cursor_position;
      std::vector<rect>    invalidated;      // refresh areas, in order asked
      std::optional<rect>  text_caret;       // the caret last reported
      host_window*         window = nullptr;

      // Native views (see native_view.hpp): a child keeps its parent and
      // frame, a parent its children in the order made.
      host_view*           parent = nullptr;
      view_list            children;
      rect                 frame;
   };
}

#endif
