/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements.hpp>

using namespace cycfi::elements;
using cycfi::artist::rgba;

namespace
{
   // Main window background color
   auto constexpr bkd_color = rgba(35, 35, 37, 255);
   auto background = box(bkd_color);
}

int main(int argc, char* argv[])
{
   app _app("Menubar");

   init_resources();
   window _win(_app.name());
   _win.on_close = [&_app]() { _app.stop(); };

   view _view(_win);

   // The window shows the last item chosen.
   auto status = share(label("Choose an item from the menu bar"));
   auto say = [&](std::string what)
   {
      return [&, what]
      {
         // A new text has a new size: lay out and redraw the view.
         status->set_text(what);
         _view.layout();
         _view.refresh();
      };
   };

   bool open = false;
   bool grid = true;

   // About goes in the application menu on macOS, in File on Windows.
   // An item's shortcut is optional; mod_action is Cmd on macOS and Ctrl
   // elsewhere. enabled and checked are asked each time the menu opens.
   // The menus follow the platform's order: File, Edit, View, Window.
   _app.menubar(
      app::app_menu(
         app::item("About Menubar", say("About"))
      ),
      app::menu("File",
         app::item("New", {key_code::n, mod_action}
          , [&] { open = true; say("New")(); }),
         app::item("Open...", {key_code::o, mod_action}
          , [&] { open = true; say("Open")(); }),
         app::menu("Open Recent",
            app::item("Nebula", say("Open Recent: Nebula")),
            app::item("Quasar", say("Open Recent: Quasar"))
         ),
         app::separator(),
         app::item("Close", {key_code::w, mod_action}
          , [&] { open = false; say("Close")(); })
            .enabled([&] { return open; })
      ),
      app::edit_menu(),
      app::menu("View",
         app::item("Show Grid"
          , [&] { grid = !grid; say(grid? "Grid on" : "Grid off")(); })
            .checked([&] { return grid; })
      ),
      app::window_menu()
   );

   // Edit's items act on what has the focus, as their keys: try them on
   // this text.
   auto text = input_box("Text");
   text.second->set_text("Select this text, then use the Edit menu");

   _view.content(
      margin({40, 40, 40, 40},
         vtile(
            text.first,
            align_center_middle(hold(status))
         )
      ),
      background
   );

   _app.run();
   return 0;
}
