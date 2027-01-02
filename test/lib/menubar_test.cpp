/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include "test_support.hpp"
#include <elements/app.hpp>

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
# include <AppKit/AppKit.h>   // built as Objective-C++ on macOS
# include <elements/view.hpp>
# include <elements/window.hpp>
#elif defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
# include <elements/headless.hpp>
#elif defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
# include <elements/window.hpp>
# include <string>
#endif

using namespace cycfi::elements;

// The app's menu bar, the operating system's own. Every host keeps the
// menus given. On macOS the test reads the bar back from AppKit, on
// Windows from a window's menu, and on the headless host it chooses
// items by their titles; each works the bar as a click would: an item
// runs its function, and enabled and checked are asked as the menu
// opens.

#if defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
namespace
{
   std::wstring item_text(HMENU m, int i)
   {
      wchar_t text[128] = {};
      GetMenuStringW(m, i, text, 128, MF_BYPOSITION);
      return text;
   }

   // As a click on the item does.
   void choose(HWND hwnd, HMENU m, int i)
   {
      SendMessageW(hwnd, WM_COMMAND
       , MAKEWPARAM(GetMenuItemID(m, i), 0), 0);
   }

   // As the menu opening does.
   UINT state(HWND hwnd, HMENU m, int i)
   {
      SendMessageW(hwnd, WM_INITMENUPOPUP, WPARAM(m), 0);
      return GetMenuState(m, i, MF_BYPOSITION);
   }
}
#endif
TEST_CASE("The app's menu bar is the platform's own with the menus given")
{
   app a{"menubar test"};
#if defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
   // A window made before the menus are given takes them, and its
   // content keeps its size.
   window w{"menubar test", window::standard, rect{20, 20, 420, 320}};
   auto const content = w.size();
#endif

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
#elif defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
   CHECK(w.size().x == content.x);
   CHECK(w.size().y == content.y);

   // Windows has no application menu: its items go to the end of File,
   // before Exit.
   HWND hwnd = w.host();
   HMENU bar = GetMenu(hwnd);
   REQUIRE(bar != nullptr);
   REQUIRE(GetMenuItemCount(bar) == 3);
   CHECK(item_text(bar, 0) == L"File");
   CHECK(item_text(bar, 1) == L"Edit");
   CHECK(item_text(bar, 2) == L"Window");

   HMENU file = GetSubMenu(bar, 0);
   REQUIRE(GetMenuItemCount(file) == 9);
   CHECK(item_text(file, 0) == L"Open...\tCtrl+O");
   CHECK(item_text(file, 6) == L"Settings...\tCtrl+,");
   CHECK(item_text(file, 8) == L"Exit");

   choose(hwnd, file, 0);
   CHECK(opened == 1);
   choose(hwnd, file, 6);
   CHECK(settings == 1);

   CHECK(GetMenuState(file, 1, MF_BYPOSITION) & MF_SEPARATOR);
   CHECK(state(hwnd, file, 2) & MF_GRAYED);
   can_reset = true;
   CHECK(!(state(hwnd, file, 2) & MF_GRAYED));

   CHECK(state(hwnd, file, 3) & MF_CHECKED);
   choose(hwnd, file, 3);
   CHECK(!(state(hwnd, file, 3) & MF_CHECKED));

   HMENU recent_menu = GetSubMenu(file, 4);
   REQUIRE(recent_menu != nullptr);
   choose(hwnd, recent_menu, 0);
   CHECK(recent == 1);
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
#elif defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
   window w{"menubar default"};
   HMENU bar = GetMenu(w.host());
   REQUIRE(bar != nullptr);
   REQUIRE(GetMenuItemCount(bar) == 3);
   CHECK(item_text(bar, 0) == L"File");
   CHECK(item_text(bar, 1) == L"Edit");
   CHECK(item_text(bar, 2) == L"Window");
   HMENU file = GetSubMenu(bar, 0);
   REQUIRE(GetMenuItemCount(file) == 1);
   CHECK(item_text(file, 0) == L"Exit");
#endif
}

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
// The Edit menu's Undo and Redo are enabled only while the view has a
// step to undo or redo, as AppKit asks the view each time a menu opens.
TEST_CASE("Undo and Redo are enabled only with a step to undo or redo")
{
   app a{"menubar undo"};
   window w{"menubar undo"};
   view v{w};
   id nsview = (__bridge id) v.host();
   auto item = [](SEL action)
   {
      return [[NSMenuItem alloc]
         initWithTitle : @"" action : action keyEquivalent : @""];
   };
   NSMenuItem* undo = item(@selector(undo:));
   NSMenuItem* redo = item(@selector(redo:));
   auto enabled = [&](NSMenuItem* i)
   {
      return bool([nsview validateMenuItem : i]);
   };

   CHECK(!enabled(undo));
   CHECK(!enabled(redo));

   int value = 1;
   v.add_undo({
      [&] { value = 0; return true; },
      [&] { value = 1; return true; }
   });
   CHECK(enabled(undo));
   CHECK(!enabled(redo));

   CHECK(v.undo());
   CHECK(value == 0);
   CHECK(!enabled(undo));
   CHECK(enabled(redo));

   // After the last Redo there is nothing left to redo.
   CHECK(v.redo());
   CHECK(value == 1);
   CHECK(enabled(undo));
   CHECK(!enabled(redo));
}
#endif
