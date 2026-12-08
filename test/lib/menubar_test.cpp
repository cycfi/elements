/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include "test_support.hpp"
#include <elements/app.hpp>

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
# include <AppKit/AppKit.h>   // built as Objective-C++ on macOS
#elif defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
# include <elements/headless.hpp>
#endif

using namespace cycfi::elements;

// The app's menu bar, the operating system's own. Every host keeps the
// menus given. On macOS the test reads the bar back from AppKit, and on
// the headless host it chooses items by their titles; both work the bar
// as a click would: an item runs its function, and enabled and checked
// are asked as the menu opens.
TEST_CASE("The app's menu bar is the platform's own with the menus given")
{
   app a{"menubar test"};

   int opened = 0;
   int settings = 0;
   int recent = 0;
   bool can_reset = false;
   bool restore = true;

   a.menubar(
      app::app_menu(
         app::item("Settings...", {key_code::comma, mod_action}
          , [&]{ ++settings; })
      ),
      app::menu("File",
         app::item("Open...", {key_code::o, mod_action}, [&]{ ++opened; }),
         app::separator(),
         app::item("Reset", []{}).enabled([&]{ return can_reset; }),
         app::item("Restore Last Session", [&]{ restore = !restore; })
            .checked([&]{ return restore; }),
         app::menu("Open Recent",
            app::item("Nebula", [&]{ ++recent; })
         )
      ),
      app::edit_menu(),
      app::window_menu()
   );

   auto const& menus = a.menus();
   REQUIRE(menus.size() == 4);
   CHECK(menus[0].kind == app::menu::application);
   CHECK(menus[1].title == "File");
   CHECK(menus[1].items.size() == 5);
   CHECK(menus[1].items[1].is_separator);
   CHECK(menus[1].items[4].submenu.size() == 1);
   CHECK(menus[2].kind == app::menu::edit);
   CHECK(menus[3].kind == app::menu::window);

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
   NSMenu* bar = [NSApp mainMenu];
   REQUIRE([bar numberOfItems] == 4);
   CHECK([[[bar itemAtIndex : 1] title] isEqualToString : @"File"]);
   CHECK([[[bar itemAtIndex : 2] title] isEqualToString : @"Edit"]);
   CHECK([[[bar itemAtIndex : 3] title] isEqualToString : @"Window"]);

   // The application menu: About, then the items given, then the rest.
   NSMenu* app_menu = [[bar itemAtIndex : 0] submenu];
   NSInteger const at = [app_menu indexOfItemWithTitle : @"Settings..."];
   REQUIRE(at == 2);
   [app_menu performActionForItemAtIndex : at];
   CHECK(settings == 1);
   CHECK([app_menu indexOfItemWithTitle : @"Quit menubar test"] >= 0);

   NSMenu* file = [[bar itemAtIndex : 1] submenu];
   NSMenuItem* open = [file itemAtIndex : 0];
   CHECK([[open keyEquivalent] isEqualToString : @"o"]);
   CHECK([open keyEquivalentModifierMask] == NSEventModifierFlagCommand);
   [file performActionForItemAtIndex : 0];
   CHECK(opened == 1);

   CHECK([[file itemAtIndex : 1] isSeparatorItem]);

   NSMenuItem* reset = [file itemAtIndex : 2];
   [file update];
   CHECK(![reset isEnabled]);
   can_reset = true;
   [file update];
   CHECK([reset isEnabled]);

   NSMenuItem* restore_item = [file itemAtIndex : 3];
   CHECK([restore_item state] == NSControlStateValueOn);
   [file performActionForItemAtIndex : 3];
   [file update];
   CHECK([restore_item state] == NSControlStateValueOff);

   NSMenu* recent_menu = [[file itemAtIndex : 4] submenu];
   REQUIRE(recent_menu != nil);
   [recent_menu performActionForItemAtIndex : 0];
   CHECK(recent == 1);
#elif defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
   CHECK(headless::choose(a, {"", "Settings..."}));
   CHECK(settings == 1);
   CHECK(headless::choose(a, {"File", "Open..."}));
   CHECK(opened == 1);
   CHECK(!headless::choose(a, {"File", "Reset"}));       // disabled
   can_reset = true;
   CHECK(headless::choose(a, {"File", "Reset"}));
   CHECK(headless::choose(a, {"File", "Open Recent", "Nebula"}));
   CHECK(recent == 1);
   CHECK(!headless::choose(a, {"File", "Close"}));       // not there
   CHECK(menus[1].items[3].is_checked());
#endif
}

TEST_CASE("An app starts with the platform's standard menus")
{
   app a{"menubar default"};
   REQUIRE(a.menus().size() == 2);
   CHECK(a.menus()[0].kind == app::menu::edit);
   CHECK(a.menus()[1].kind == app::menu::window);
#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
   NSMenu* bar = [NSApp mainMenu];
   REQUIRE([bar numberOfItems] == 3);
   CHECK([[[bar itemAtIndex : 1] title] isEqualToString : @"Edit"]);
   CHECK([[[bar itemAtIndex : 2] title] isEqualToString : @"Window"]);
#endif
}
