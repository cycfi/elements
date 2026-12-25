/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements/app.hpp>
#include <elements/view.hpp>
#include <elements/support/perf.hpp>
#include <infra/filesystem.hpp>
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>
#include <ole2.h>

#include "utils.hpp"

#ifndef ELEMENTS_HOST_ONLY_WIN7
#include <shellscalingapi.h>
#endif


namespace cycfi::elements
{
   // Defined in base_view.cpp
   std::wstring utf8_decode(std::string const& str);

   namespace
   {
      using menu_items = std::vector<app::item>;

      // The app's menu bar, the one every titled window shows: the app it
      // is of, the windows that show it, its items' commands, by id less
      // first_command, and its shortcuts.
      app*                             the_app = nullptr;
      std::vector<HWND>                bar_windows;
      std::vector<app::item const*>    commands;
      HACCEL                           shortcuts = nullptr;

      // The ids of the items the system's menus have, then the app's own.
      enum : UINT
      {
         exit_command = 0x100
       , undo_command
       , redo_command
       , cut_command
       , copy_command
       , paste_command
       , delete_command
       , select_all_command
       , minimize_command
       , maximize_command
       , first_command = 0x1000
      };

      // The virtual key of a shortcut's key, and its name in a menu: zero
      // and nothing for a key it has none for.
      WORD virtual_key(key_code k, std::string& name)
      {
         auto const code = int(k);
         if ((k >= key_code::a && k <= key_code::z)
            || (k >= key_code::_0 && k <= key_code::_9))
         {
            name = char(code);
            return WORD(code);
         }
         if (k >= key_code::f1 && k <= key_code::f12)
         {
            name = "F" + std::to_string(code - int(key_code::f1) + 1);
            return WORD(VK_F1 + (code - int(key_code::f1)));
         }

         struct entry { key_code key; WORD vk; char const* name; };
         static entry const table[] =
         {
            {key_code::space, VK_SPACE, "Space"}
          , {key_code::apostrophe, VK_OEM_7, "'"}
          , {key_code::comma, VK_OEM_COMMA, ","}
          , {key_code::minus, VK_OEM_MINUS, "-"}
          , {key_code::period, VK_OEM_PERIOD, "."}
          , {key_code::slash, VK_OEM_2, "/"}
          , {key_code::semicolon, VK_OEM_1, ";"}
          , {key_code::equal, VK_OEM_PLUS, "="}
          , {key_code::left_bracket, VK_OEM_4, "["}
          , {key_code::backslash, VK_OEM_5, "\\"}
          , {key_code::right_bracket, VK_OEM_6, "]"}
          , {key_code::grave_accent, VK_OEM_3, "`"}
          , {key_code::escape, VK_ESCAPE, "Esc"}
          , {key_code::enter, VK_RETURN, "Enter"}
          , {key_code::tab, VK_TAB, "Tab"}
          , {key_code::backspace, VK_BACK, "Backspace"}
          , {key_code::insert, VK_INSERT, "Ins"}
          , {key_code::_delete, VK_DELETE, "Del"}
          , {key_code::right, VK_RIGHT, "Right"}
          , {key_code::left, VK_LEFT, "Left"}
          , {key_code::down, VK_DOWN, "Down"}
          , {key_code::up, VK_UP, "Up"}
          , {key_code::page_up, VK_PRIOR, "PgUp"}
          , {key_code::page_down, VK_NEXT, "PgDn"}
          , {key_code::home, VK_HOME, "Home"}
          , {key_code::end, VK_END, "End"}
         };
         for (auto const& e : table)
         {
            if (e.key == k)
            {
               name = e.name;
               return e.vk;
            }
         }
         return 0;
      }

      // A shortcut as a menu spells it, Ctrl+Shift+O, and as an
      // accelerator. The Windows key has no accelerator, so a shortcut
      // with it has neither.
      bool shortcut(shortcut_key k, std::string& text, ACCEL& accel)
      {
         std::string name;
         auto const vk = virtual_key(k.key, name);
         if (!vk || (k.modifiers & mod_super))
            return false;

         accel = {FVIRTKEY, vk, 0};
         text.clear();
         if (k.modifiers & mod_control)
         {
            accel.fVirt |= FCONTROL;
            text += "Ctrl+";
         }
         if (k.modifiers & mod_alt)
         {
            accel.fVirt |= FALT;
            text += "Alt+";
         }
         if (k.modifiers & mod_shift)
         {
            accel.fVirt |= FSHIFT;
            text += "Shift+";
         }
         text += name;
         return true;
      }

      void append(HMENU menu, UINT id, std::string const& title
       , std::string const& key = "")
      {
         auto const text = key.empty()? title : title + "\t" + key;
         AppendMenuW(menu, MF_STRING, id, utf8_decode(text).c_str());
      }

      void add_items(HMENU menu, menu_items const& items
       , std::vector<ACCEL>& accels)
      {
         for (auto const& it : items)
         {
            if (it.is_separator)
            {
               AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
               continue;
            }

            if (!it.submenu.empty())
            {
               HMENU sub = CreatePopupMenu();
               add_items(sub, it.submenu, accels);
               AppendMenuW(menu, MF_POPUP, UINT_PTR(sub)
                , utf8_decode(it.title).c_str());
               continue;
            }

            auto const id = UINT(first_command + commands.size());
            commands.push_back(&it);
            std::string key;
            ACCEL accel;
            if (shortcut(it.key, key, accel))
            {
               accel.cmd = WORD(id);
               accels.push_back(accel);
            }
            append(menu, id, it.title, key);
         }
      }

      // Windows has no application menu: its items go to the File menu,
      // made if the app has none, after the File menu's own, and Exit
      // ends it, as Quit ends the application menu on macOS.
      HMENU make_file_menu(menu_items const* file, menu_items const* extra
       , std::vector<ACCEL>& accels)
      {
         HMENU m = CreatePopupMenu();
         if (file)
            add_items(m, *file, accels);
         if (extra && !extra->empty())
         {
            if (GetMenuItemCount(m) > 0)
               AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
            add_items(m, *extra, accels);
         }
         if (GetMenuItemCount(m) > 0)
            AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
         append(m, exit_command, "Exit");
         return m;
      }

      // The keys of these go to the focused window as they are typed; the
      // menu names them.
      HMENU make_edit_menu()
      {
         HMENU m = CreatePopupMenu();
         append(m, undo_command, "Undo", "Ctrl+Z");
         append(m, redo_command, "Redo", "Ctrl+Shift+Z");
         AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
         append(m, cut_command, "Cut", "Ctrl+X");
         append(m, copy_command, "Copy", "Ctrl+C");
         append(m, paste_command, "Paste", "Ctrl+V");
         append(m, delete_command, "Delete", "Del");
         AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
         append(m, select_all_command, "Select All", "Ctrl+A");
         return m;
      }

      HMENU make_window_menu()
      {
         HMENU m = CreatePopupMenu();
         append(m, minimize_command, "Minimize");
         append(m, maximize_command, "Maximize");
         return m;
      }

      // The bar of the app's menus, and their shortcuts. Each window has
      // its own: a window takes its menu with it when it goes. The
      // commands are made anew, the same for every bar of the same menus.
      HMENU make_bar(std::vector<ACCEL>& accels)
      {
         commands.clear();
         accels.clear();
         auto const& menus = the_app->menus();

         menu_items const* extra = nullptr;
         menu_items const* file = nullptr;
         for (auto const& m : menus)
         {
            if (m.kind == app::menu::application)
               extra = &m.items;
            else if (m.kind == app::menu::custom && m.title == "File"
               && !file)
               file = &m.items;
         }

         HMENU bar = CreateMenu();
         AppendMenuW(bar, MF_POPUP
          , UINT_PTR(make_file_menu(file, extra, accels)), L"File");

         for (auto const& m : menus)
         {
            HMENU sub = nullptr;
            switch (m.kind)
            {
               case app::menu::application:
                  continue;
               case app::menu::edit:
                  sub = make_edit_menu();
                  break;
               case app::menu::window:
                  sub = make_window_menu();
                  break;
               case app::menu::custom:
                  if (&m.items == file)
                     continue;
                  sub = CreatePopupMenu();
                  add_items(sub, m.items, accels);
                  break;
            }
            AppendMenuW(bar, MF_POPUP, UINT_PTR(sub)
             , utf8_decode(m.title).c_str());
         }
         return bar;
      }

      // The window takes the bar, and keeps its content's size: the bar's
      // height comes out of the frame, not the content.
      void set_bar(HWND hwnd, HMENU bar)
      {
         RECT before;
         GetClientRect(hwnd, &before);
         HMENU old = GetMenu(hwnd);
         SetMenu(hwnd, bar);
         if (old)
            DestroyMenu(old);

         RECT after, frame;
         GetClientRect(hwnd, &after);
         GetWindowRect(hwnd, &frame);
         auto const grow = before.bottom - after.bottom;
         if (grow != 0)
         {
            SetWindowPos(hwnd, nullptr, 0, 0
             , frame.right - frame.left, frame.bottom - frame.top + grow
             , SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
         }
      }

      // Every window takes a new bar, and the shortcuts are the new bar's.
      void update_bars()
      {
         std::vector<ACCEL> accels;
         if (bar_windows.empty())
            DestroyMenu(make_bar(accels));
         for (auto hwnd : bar_windows)
            set_bar(hwnd, make_bar(accels));

         if (shortcuts)
            DestroyAcceleratorTable(shortcuts);
         shortcuts = accels.empty()? nullptr
            : CreateAcceleratorTableW(accels.data(), int(accels.size()));
      }

      // A shortcut of the app's, typed in a window that shows the bar, or
      // in one within it. Typed elsewhere, it is the window's own key.
      bool translate_shortcut(MSG& msg)
      {
         if (!shortcuts || !msg.hwnd)
            return false;
         HWND root = GetAncestor(msg.hwnd, GA_ROOT);
         if (std::find(bar_windows.begin(), bar_windows.end(), root)
            == bar_windows.end())
            return false;
         return TranslateAcceleratorW(root, shortcuts, &msg) != 0;
      }

      // Edit's items act on a native edit control with the focus, as one
      // in a plugin's editor, or else on the window's view, as its keys.
      HWND focused_edit()
      {
         HWND f = GetFocus();
         if (!f)
            return nullptr;
         wchar_t name[32] = {};
         GetClassNameW(f, name, 32);
         std::wstring n = name;
         for (auto& c : n)
            c = wchar_t(std::towlower(c));
         return (n == L"edit" || n.rfind(L"richedit", 0) == 0)? f : nullptr;
      }

      BOOL CALLBACK find_view(HWND child, LPARAM lparam)
      {
         if (!detail::is_view(child))
            return true;
         *reinterpret_cast<HWND*>(lparam) = child;
         return false;
      }

      // The view with the focus, else the window's first view.
      HWND edit_view(HWND hwnd)
      {
         HWND f = GetFocus();
         if (detail::is_view(f) && GetAncestor(f, GA_ROOT) == hwnd)
            return f;
         HWND v = nullptr;
         EnumChildWindows(hwnd, find_view, reinterpret_cast<LPARAM>(&v));
         return v;
      }
   }

   namespace detail
   {
      void show_menubar(HWND hwnd)
      {
         bar_windows.push_back(hwnd);
         if (the_app)
         {
            std::vector<ACCEL> accels;
            set_bar(hwnd, make_bar(accels));
         }
      }

      void hide_menubar(HWND hwnd)
      {
         bar_windows.erase(
            std::remove(bar_windows.begin(), bar_windows.end(), hwnd)
          , bar_windows.end());
      }

      bool menu_command(HWND hwnd, UINT id)
      {
         auto edit = [hwnd](UINT message, key_code key, int mods
          , WPARAM w = 0, LPARAM l = 0)
         {
            if (auto f = focused_edit())
               SendMessageW(f, message, w, l);
            else if (auto v = edit_view(hwnd))
               detail::view_key(v, key, mods);
         };
         auto const action = mod_control | mod_action;

         switch (id)
         {
            case exit_command:
               if (the_app)
                  the_app->stop();
               return true;
            case undo_command:
               edit(WM_UNDO, key_code::z, action);
               return true;
            case redo_command:
               // A native edit control has one level of undo, no redo.
               if (!focused_edit())
                  edit(0, key_code::z, action | mod_shift);
               return true;
            case cut_command:
               edit(WM_CUT, key_code::x, action);
               return true;
            case copy_command:
               edit(WM_COPY, key_code::c, action);
               return true;
            case paste_command:
               edit(WM_PASTE, key_code::v, action);
               return true;
            case delete_command:
               edit(WM_CLEAR, key_code::backspace, 0);
               return true;
            case select_all_command:
               edit(EM_SETSEL, key_code::a, action, 0, -1);
               return true;
            case minimize_command:
               ShowWindow(hwnd, SW_MINIMIZE);
               return true;
            case maximize_command:
               ShowWindow(hwnd, IsZoomed(hwnd)? SW_RESTORE : SW_MAXIMIZE);
               return true;
         }

         if (id < first_command || id - first_command >= commands.size())
            return false;

         // A copy: the function may give the app new menus, and so end
         // the item it is of.
         if (auto f = commands[id - first_command]->on_select)
            f();
         return true;
      }

      void update_menu(HWND hwnd, HMENU popup)
      {
         auto const style = GetWindowLongW(hwnd, GWL_STYLE);
         auto const edit = focused_edit();
         auto const v = edit? nullptr : detail::as_view(edit_view(hwnd));
         bool const can_edit = edit || v;

         // Undo and Redo, only with a change to undo or redo. A native
         // edit control has one level of undo, and no redo.
         bool const can_undo = edit?
            SendMessageW(edit, EM_CANUNDO, 0, 0) != 0 : v && v->has_undo();
         bool const can_redo = v && v->has_redo();
         auto const n = GetMenuItemCount(popup);
         for (int i = 0; i != n; ++i)
         {
            auto const id = GetMenuItemID(popup, i);
            bool enabled = true;
            switch (id)
            {
               case UINT(-1):    // a submenu
               case 0:           // a separator
               case exit_command:
                  continue;
               case minimize_command:
                  enabled = (style & WS_MINIMIZEBOX) != 0;
                  break;
               case maximize_command:
                  enabled = (style & WS_MAXIMIZEBOX) != 0;
                  break;
               case undo_command:
                  enabled = can_undo;
                  break;
               case redo_command:
                  enabled = can_redo;
                  break;
               case cut_command:
               case copy_command:
               case paste_command:
               case delete_command:
               case select_all_command:
                  enabled = can_edit;
                  break;
               default:
               {
                  if (id < first_command
                     || id - first_command >= commands.size())
                     continue;
                  auto const c = commands[id - first_command];
                  enabled = c->is_enabled? c->is_enabled() : true;
                  if (c->is_checked)
                  {
                     CheckMenuItem(popup, i, MF_BYPOSITION
                      | (c->is_checked()? MF_CHECKED : MF_UNCHECKED));
                  }
               }
            }
            EnableMenuItem(popup, i, MF_BYPOSITION
             | (enabled? MF_ENABLED : MF_GRAYED));
         }
      }
   }

   app::app(std::string name)
   {
      _app_name = name;
      the_app = this;

#if !defined(ELEMENTS_HOST_ONLY_WIN7)
      // Measuring (ELEMENTS_PERF) runs DPI-unaware, at 1x, so the pixel count
      // matches a scale-1 display on the other machines.
      SetProcessDpiAwareness(perf::enabled()?
         PROCESS_DPI_UNAWARE : PROCESS_PER_MONITOR_DPI_AWARE);
#endif

      OleInitialize(nullptr);
      update_bars();
   }

   app::~app()
   {
      if (the_app == this)
         the_app = nullptr;
      if (shortcuts)
         DestroyAcceleratorTable(shortcuts);
      shortcuts = nullptr;
      commands.clear();
   }

   // The bars are made anew. The commands point into _menus, which stays
   // as it is until the next call.
   void app::menubar(std::vector<menu> menus)
   {
      _menus = std::move(menus);
      update_bars();
   }

   void app::run()
   {
      on_start();
      MSG messages;
      while (_running && GetMessage(&messages, nullptr, 0, 0) > 0)
      {
         if (translate_shortcut(messages))
            continue;
         TranslateMessage(&messages);
         DispatchMessage(&messages);
      }
   }

   void app::stop()
   {
      on_stop();
      _running = false;
      OleUninitialize();
   }

   fs::path app_data_path()
   {
      LPWSTR path = nullptr;
      SHGetKnownFolderPath(FOLDERID_ProgramData, KF_FLAG_CREATE, nullptr, &path);
      return fs::path{path};
   }
}

