/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/app.hpp>
#include "x11_host.hpp"

#include <X11/Xlib.h>

// Thin standalone event pump. All per-event handling and shared state live in
// base_view.cpp (the self-contained core), so this file knows nothing about
// views or windows — mirroring the Windows host's GetMessage loop. In the
// windowless/plugin case this file is not used at all; the host drives the loop
// and calls dispatch_event()/poll_views() directly.

namespace cycfi::elements
{
   app::app(std::string name)
    : _app_name(std::move(name))
   {
      get_display();   // ensure the platform layer is initialised
   }

   app::~app()
   {
   }

   void app::run()
   {
      on_start();
      _running = true;
      Display* d = get_display();

      while (_running)
      {
         while (XPending(d))
         {
            XEvent ev;
            XNextEvent(d, &ev);
            dispatch_event(ev);
         }

         // Drive each view's asio io_context (deferred refresh, animation).
         poll_views();

         // Block until the next event, or a poll a view asked for.
         wait_events();
      }
   }

   void app::stop()
   {
      on_stop();
      _running = false;
   }
}
