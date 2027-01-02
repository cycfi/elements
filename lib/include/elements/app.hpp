/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#if !defined(ELEMENTS_APP_MARCH_6_2019)
#define ELEMENTS_APP_MARCH_6_2019

#include <elements/base_view.hpp>
#include <infra/support.hpp>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#if defined(ELEMENTS_HOST_UI_LIBRARY_GTK)
using GtkApplication = struct _GtkApplication;
#endif

namespace cycfi::elements
{
   ////////////////////////////////////////////////////////////////////////////
   // Application class
   //
   // The app owns the one menu bar of the program, the operating system's
   // own: macOS's at the top of the screen, the one every window shows on
   // Windows and Linux. An app starts with the platform's standard menus:
   // the application menu (About, Hide, Quit), Edit and Window. menubar
   // replaces what follows the application menu with the menus given, in
   // order, edit_menu and window_menu standing for the standard ones.
   // app_menu adds items to the application menu itself.
   //
   //    _app.menubar(
   //       app::menu("File",
   //          app::item("Open...", {key_code::o, mod_action}, open),
   //          app::separator(),
   //          app::item("Reset", reset).enabled(can_reset)
   //       ),
   //       app::edit_menu(),
   //       app::window_menu()
   //    );
   //
   // An item calls its function when chosen. enabled and checked are asked
   // each time the menu opens. Main thread.
   ////////////////////////////////////////////////////////////////////////////
   class app : non_copyable
   {
   public:

      struct menu;

      struct item
      {
         using function = std::function<void()>;
         using query = std::function<bool()>;

                           item(std::string title_, function on_select_);
                           item(std::string title_, shortcut_key key_
                            , function on_select_);
                           item(menu const& submenu_);

         item              enabled(query q) const;
         item              checked(query q) const;

         std::string       title;
         shortcut_key      key;
         function          on_select;
         query             is_enabled;
         query             is_checked;
         std::vector<item> submenu;
         bool              is_separator = false;

      private:

         friend class app;
                           item() = default;
      };

      struct menu
      {
         enum kind_type { custom, application, edit, window };

                           template <typename... Items>
                           menu(std::string title_, Items&&... items_);

         std::string       title;
         std::vector<item> items;
         kind_type         kind = custom;
      };

      static item          separator();
                           template <typename... Items>
      static menu          app_menu(Items&&... items);
      static menu          edit_menu();
      static menu          window_menu();

                           [[deprecated("We no longer use argc, argv and the app id")]]
                           app(int /*argc*/, char* /*argv*/[], std::string name, std::string /*id*/)
                            : app{name}
                           {}

                           app(std::string name);
                           ~app();

      std::string const&   name() const { return _app_name; }
      void                 run();
      void                 stop();

                           template <typename... Menus>
      void                 menubar(Menus&&... menus);
      void                 menubar(std::vector<menu> menus);
      std::vector<menu> const& menus() const { return _menus; }

   private:

      void                 on_start();
      void                 on_stop();

      std::vector<menu>    _menus = {edit_menu(), window_menu()};

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
      void* _menubar;
      void* _menu_target = nullptr;
#elif defined(ELEMENTS_HOST_UI_LIBRARY_GTK)
      GtkApplication* _app;
#elif defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
      bool  _running = true;
#elif defined(ELEMENTS_HOST_UI_LIBRARY_X11) || defined(ELEMENTS_HOST_UI_LIBRARY_WAYLAND) \
   || defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      bool  _running = true;
#endif

      std::string          _app_name;
   };

   ////////////////////////////////////////////////////////////////////////////
   // Inline implementation
   ////////////////////////////////////////////////////////////////////////////
   inline app::item::item(std::string title_, function on_select_)
    : title(std::move(title_))
    , on_select(std::move(on_select_))
   {}

   inline app::item::item(std::string title_, shortcut_key key_
    , function on_select_)
    : title(std::move(title_))
    , key(key_)
    , on_select(std::move(on_select_))
   {}

   inline app::item::item(menu const& submenu_)
    : title(submenu_.title)
    , submenu(submenu_.items)
   {}

   inline app::item app::item::enabled(query q) const
   {
      item r = *this;
      r.is_enabled = std::move(q);
      return r;
   }

   inline app::item app::item::checked(query q) const
   {
      item r = *this;
      r.is_checked = std::move(q);
      return r;
   }

   template <typename... Items>
   inline app::menu::menu(std::string title_, Items&&... items_)
    : title(std::move(title_))
    , items{item(std::forward<Items>(items_))...}
   {}

   inline app::item app::separator()
   {
      item r;
      r.is_separator = true;
      return r;
   }

   template <typename... Items>
   inline app::menu app::app_menu(Items&&... items)
   {
      menu r{"", std::forward<Items>(items)...};
      r.kind = menu::application;
      return r;
   }

   inline app::menu app::edit_menu()
   {
      menu r{"Edit"};
      r.kind = menu::edit;
      return r;
   }

   inline app::menu app::window_menu()
   {
      menu r{"Window"};
      r.kind = menu::window;
      return r;
   }

   template <typename... Menus>
   inline void app::menubar(Menus&&... menus)
   {
      menubar(std::vector<menu>{menu(std::forward<Menus>(menus))...});
   }
}

#endif

