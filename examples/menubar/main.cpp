/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements.hpp>
#include <functional>
#include <string>

using namespace cycfi::elements;
using cycfi::artist::rgba;

namespace
{
   // Main window background color
   auto constexpr bkd_color = rgba(35, 35, 37, 255);
   auto background = box(bkd_color);

   // Makes an item's function: it shows the text given.
   using say_function = std::function<app::item::function(std::string)>;

   say_function say_in(basic_label& status, view& view_)
   {
      return [&](std::string what)
      {
         return [&, what]
         {
            // A new text has a new size: lay out and redraw the view.
            status.set_text(what);
            view_.layout();
            view_.refresh();
         };
      };
   }

   // An item's shortcut is optional; mod_action is Cmd on macOS and Ctrl
   // elsewhere. Close is enabled while `open`.
   auto file_menu(say_function say, bool& open)
   {
      return app::menu("File",
         app::item("New", {key_code::n, mod_action}
          , [say, &open] { open = true; say("New")(); }),
         app::item("Open...", {key_code::o, mod_action}
          , [say, &open] { open = true; say("Open")(); }),
         app::menu("Open Recent",
            app::item("Nebula", say("Open Recent: Nebula")),
            app::item("Quasar", say("Open Recent: Quasar"))
         ),
         app::separator(),
         app::item("Close", {key_code::w, mod_action}
          , [say, &open] { open = false; say("Close")(); })
            .enabled([&open] { return open; })
      );
   }

   // Show Grid is checked while `grid`.
   auto view_menu(say_function say, bool& grid)
   {
      return app::menu("View",
         app::item("Show Grid"
          , [say, &grid]
            {
               grid = !grid;
               say(grid? "Grid on" : "Grid off")();
            })
            .checked([&grid] { return grid; })
      );
   }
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
   auto say = say_in(*status, _view);

   bool open = false;
   bool grid = true;

   // About goes in the application menu on macOS, in File on Windows.
   // enabled and checked are asked each time the menu opens. The menus
   // follow the platform's order: File, Edit, View, Window.
   _app.menubar(
      app::app_menu(
         app::item("About Menubar", say("About"))
      ),
      file_menu(say, open),
      app::edit_menu(),
      view_menu(say, grid),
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
