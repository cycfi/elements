/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/app.hpp>
#include <elements/view.hpp>
//#include <elements/support/font.hpp>
#include <artist/resources.hpp>
#include <infra/filesystem.hpp>
#include <algorithm>
#include <string>
#include <functional>
#include <vector>
#include <gtk/gtk.h>

namespace cycfi::elements
{
   // Some app globals
   GtkApplication* the_app = nullptr;
   bool is_activated = false;

   std::vector<std::function<void()>> on_activate;

   GtkApplication* get_app()
   {
      return the_app;
   }

   bool app_is_activated()
   {
      return is_activated;
   }

   void activate(GtkApplication* /* app */, gpointer /* user_data */)
   {
      is_activated = true;
      for (auto f : on_activate)
         f();
      on_activate.clear();
   }


   // Defined in key.cpp
   key_code translate_key(unsigned key);

   namespace detail
   {
      // The view made on a window, and a key it takes as if typed: the
      // Edit menu's items reach a view so, as on macOS. See base_view.cpp.
      view* window_view(GtkWidget* window);
      void  view_key(GtkWidget* window, key_code key, int mods);

      int   menubar_height(GtkWidget* window);
   }

   namespace
   {
      using menu_items = std::vector<app::item>;

      // The app's menu bar, the one every titled window shows: the app it
      // is of, and the windows that show it. A window holds its bar and
      // its view, in that order, in a box.
      app*                    bar_app = nullptr;
      std::vector<GtkWidget*> bar_windows;

      // The commands of the standard items.
      enum command : int
      {
         no_command
       , quit_command
       , undo_command
       , redo_command
       , cut_command
       , copy_command
       , paste_command
       , delete_command
       , select_all_command
       , minimize_command
       , maximize_command
      };

      // What a menu item is: an app's item or a standard command.
      constexpr char const* item_data = "elements-menu-item";
      constexpr char const* command_data = "elements-menu-command";

      // The GDK key of a shortcut's key: zero for a key it has none for.
      guint keyval(key_code k)
      {
         auto const code = int(k);
         if (k >= key_code::a && k <= key_code::z)
            return GDK_KEY_a + (code - int(key_code::a));
         if (k >= key_code::_0 && k <= key_code::_9)
            return GDK_KEY_0 + (code - int(key_code::_0));
         if (k >= key_code::f1 && k <= key_code::f12)
            return GDK_KEY_F1 + (code - int(key_code::f1));

         struct entry { key_code key; guint keyval; };
         static entry const table[] =
         {
            {key_code::space, GDK_KEY_space}
          , {key_code::apostrophe, GDK_KEY_apostrophe}
          , {key_code::comma, GDK_KEY_comma}
          , {key_code::minus, GDK_KEY_minus}
          , {key_code::period, GDK_KEY_period}
          , {key_code::slash, GDK_KEY_slash}
          , {key_code::semicolon, GDK_KEY_semicolon}
          , {key_code::equal, GDK_KEY_equal}
          , {key_code::left_bracket, GDK_KEY_bracketleft}
          , {key_code::backslash, GDK_KEY_backslash}
          , {key_code::right_bracket, GDK_KEY_bracketright}
          , {key_code::grave_accent, GDK_KEY_grave}
          , {key_code::escape, GDK_KEY_Escape}
          , {key_code::enter, GDK_KEY_Return}
          , {key_code::tab, GDK_KEY_Tab}
          , {key_code::backspace, GDK_KEY_BackSpace}
          , {key_code::insert, GDK_KEY_Insert}
          , {key_code::_delete, GDK_KEY_Delete}
          , {key_code::right, GDK_KEY_Right}
          , {key_code::left, GDK_KEY_Left}
          , {key_code::down, GDK_KEY_Down}
          , {key_code::up, GDK_KEY_Up}
          , {key_code::page_up, GDK_KEY_Page_Up}
          , {key_code::page_down, GDK_KEY_Page_Down}
          , {key_code::home, GDK_KEY_Home}
          , {key_code::end, GDK_KEY_End}
         };
         for (auto const& e : table)
         {
            if (e.key == k)
               return e.keyval;
         }
         return 0;
      }

      GdkModifierType modifier_mask(int mods)
      {
         int m = 0;
         if (mods & mod_shift)
            m |= GDK_SHIFT_MASK;
         if (mods & (mod_control | mod_action))
            m |= GDK_CONTROL_MASK;
         if (mods & mod_alt)
            m |= GDK_MOD1_MASK;
         if (mods & mod_super)
            m |= GDK_SUPER_MASK;
         return GdkModifierType(m);
      }

      // Control and the action modifier are one key here.
      bool same_key(shortcut_key a, shortcut_key b)
      {
         return a.key == b.key
            && modifier_mask(a.modifiers) == modifier_mask(b.modifiers);
      }

      shortcut_key const quit_key{key_code::q, mod_action};

      std::vector<GtkWidget*> children(GtkWidget* w)
      {
         std::vector<GtkWidget*> r;
         GList* list = gtk_container_get_children(GTK_CONTAINER(w));
         for (GList* i = list; i; i = i->next)
            r.push_back(GTK_WIDGET(i->data));
         g_list_free(list);
         return r;
      }

      // The item shows its shortcut, if GTK can name its key.
      GtkWidget* make_item(std::string const& title, shortcut_key key
       , bool check = false)
      {
         GtkWidget* mi = check?
            gtk_check_menu_item_new_with_label(title.c_str())
          : gtk_menu_item_new_with_label(title.c_str());
         if (auto const k = keyval(key.key))
         {
            gtk_accel_label_set_accel(
               GTK_ACCEL_LABEL(gtk_bin_get_child(GTK_BIN(mi)))
             , k, modifier_mask(key.modifiers));
         }
         return mi;
      }

      void on_item(GtkMenuItem* mi, gpointer /* user_data */)
      {
         auto const* it = static_cast<app::item const*>(
            g_object_get_data(G_OBJECT(mi), item_data));

         if (!it)
            return;

         // A copy: the function may give the app new menus, and so end
         // the item it is of.
         if (auto f = it->on_select)
            f();
      }

      void run_command(GtkWidget* window, int id)
      {
         auto const action = mod_control | mod_action;
         switch (id)
         {
            case quit_command:
               if (bar_app)
                  bar_app->stop();
               break;
            case undo_command:
               detail::view_key(window, key_code::z, action);
               break;
            case redo_command:
               detail::view_key(window, key_code::z, action | mod_shift);
               break;
            case cut_command:
               detail::view_key(window, key_code::x, action);
               break;
            case copy_command:
               detail::view_key(window, key_code::c, action);
               break;
            case paste_command:
               detail::view_key(window, key_code::v, action);
               break;
            case delete_command:
               detail::view_key(window, key_code::backspace, 0);
               break;
            case select_all_command:
               detail::view_key(window, key_code::a, action);
               break;
            case minimize_command:
               gtk_window_iconify(GTK_WINDOW(window));
               break;
            case maximize_command:
               if (gtk_window_is_maximized(GTK_WINDOW(window)))
                  gtk_window_unmaximize(GTK_WINDOW(window));
               else
                  gtk_window_maximize(GTK_WINDOW(window));
               break;
         }
      }

      void on_command(GtkMenuItem* mi, gpointer window)
      {
         auto const id = GPOINTER_TO_INT(
            g_object_get_data(G_OBJECT(mi), command_data));
         run_command(GTK_WIDGET(window), id);
      }

      // Checked as the app says, with the item's function held back:
      // GTK activates a check item whose state it sets.
      void set_checked(GtkWidget* mi, bool checked)
      {
         g_signal_handlers_block_by_func(mi
          , reinterpret_cast<gpointer>(on_item), nullptr);
         gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(mi), checked);
         g_signal_handlers_unblock_by_func(mi
          , reinterpret_cast<gpointer>(on_item), nullptr);
      }

      bool command_enabled(GtkWidget* window, int id)
      {
         auto* v = detail::window_view(window);
         switch (id)
         {
            case undo_command:
               return v && v->has_undo();
            case redo_command:
               return v && v->has_redo();
            case cut_command:
            case copy_command:
            case paste_command:
            case delete_command:
            case select_all_command:
               return v != nullptr;
            case maximize_command:
               return gtk_window_get_resizable(GTK_WINDOW(window));
            default:
               return true;
         }
      }

      // A menu is shown each time it pops up: its items are enabled and
      // checked as the app says, and as the window's view can do.
      void on_menu_show(GtkWidget* menu, gpointer window)
      {
         for (auto mi : children(menu))
         {
            auto const* it = static_cast<app::item const*>(
               g_object_get_data(G_OBJECT(mi), item_data));
            auto const id = GPOINTER_TO_INT(
               g_object_get_data(G_OBJECT(mi), command_data));
            if (it)
            {
               gtk_widget_set_sensitive(mi
                , it->is_enabled? it->is_enabled() : true);
               if (it->is_checked && GTK_IS_CHECK_MENU_ITEM(mi))
                  set_checked(mi, it->is_checked());
            }
            else if (id != no_command)
            {
               gtk_widget_set_sensitive(mi
                , command_enabled(GTK_WIDGET(window), id));
            }
         }
      }

      GtkWidget* make_menu(GtkWidget* window)
      {
         GtkWidget* m = gtk_menu_new();
         g_signal_connect(m, "show", G_CALLBACK(on_menu_show), window);
         return m;
      }

      void append(GtkWidget* menu, GtkWidget* mi)
      {
         gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
      }

      void add_separator(GtkWidget* menu)
      {
         append(menu, gtk_separator_menu_item_new());
      }

      void add_command(GtkWidget* menu, GtkWidget* window
       , std::string const& title, int id, shortcut_key key = {})
      {
         GtkWidget* mi = make_item(title, key);
         g_object_set_data(G_OBJECT(mi), command_data, GINT_TO_POINTER(id));
         g_signal_connect(mi, "activate", G_CALLBACK(on_command), window);
         append(menu, mi);
      }

      void add_items(GtkWidget* menu, GtkWidget* window
       , menu_items const& items)
      {
         for (auto const& it : items)
         {
            if (it.is_separator)
            {
               add_separator(menu);
               continue;
            }

            if (!it.submenu.empty())
            {
               GtkWidget* mi = make_item(it.title, {});
               GtkWidget* sub = make_menu(window);
               add_items(sub, window, it.submenu);
               gtk_menu_item_set_submenu(GTK_MENU_ITEM(mi), sub);
               append(menu, mi);
               continue;
            }

            GtkWidget* mi = make_item(it.title, it.key, bool(it.is_checked));
            g_object_set_data(G_OBJECT(mi), item_data
             , const_cast<app::item*>(&it));
            g_signal_connect(mi, "activate", G_CALLBACK(on_item), nullptr);
            append(menu, mi);
         }
      }

      // GNOME has no application menu: its items go to the File menu,
      // made if the app has none, after the File menu's own, and Quit
      // ends it, as Quit ends the application menu on macOS.
      GtkWidget* make_file_menu(GtkWidget* window, menu_items const* file
       , menu_items const* extra)
      {
         GtkWidget* m = make_menu(window);
         if (file)
            add_items(m, window, *file);
         if (extra && !extra->empty())
         {
            if (!children(m).empty())
               add_separator(m);
            add_items(m, window, *extra);
         }
         if (!children(m).empty())
            add_separator(m);
         add_command(m, window, "Quit", quit_command, quit_key);
         return m;
      }

      // The keys of these go to the view as they are typed; the menu
      // names them.
      GtkWidget* make_edit_menu(GtkWidget* window)
      {
         auto const action = mod_action;
         GtkWidget* m = make_menu(window);
         add_command(m, window, "Undo", undo_command
          , {key_code::z, action});
         add_command(m, window, "Redo", redo_command
          , {key_code::z, action | mod_shift});
         add_separator(m);
         add_command(m, window, "Cut", cut_command, {key_code::x, action});
         add_command(m, window, "Copy", copy_command, {key_code::c, action});
         add_command(m, window, "Paste", paste_command
          , {key_code::v, action});
         add_command(m, window, "Delete", delete_command
          , {key_code::_delete, 0});
         add_separator(m);
         add_command(m, window, "Select All", select_all_command
          , {key_code::a, action});
         return m;
      }

      GtkWidget* make_window_menu(GtkWidget* window)
      {
         GtkWidget* m = make_menu(window);
         add_command(m, window, "Minimize", minimize_command);
         add_command(m, window, "Maximize", maximize_command);
         return m;
      }

      void add_menu(GtkWidget* bar, std::string const& title
       , GtkWidget* menu)
      {
         GtkWidget* mi = gtk_menu_item_new_with_label(title.c_str());
         gtk_menu_item_set_submenu(GTK_MENU_ITEM(mi), menu);
         append(bar, mi);
      }

      // The bar of the app's menus, for the window. Each window has its
      // own, made anew with the menus.
      GtkWidget* make_bar(GtkWidget* window)
      {
         auto const& menus = bar_app->menus();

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

         GtkWidget* bar = gtk_menu_bar_new();
         add_menu(bar, "File", make_file_menu(window, file, extra));

         for (auto const& m : menus)
         {
            GtkWidget* sub = nullptr;
            switch (m.kind)
            {
               case app::menu::application:
                  continue;
               case app::menu::edit:
                  sub = make_edit_menu(window);
                  break;
               case app::menu::window:
                  sub = make_window_menu(window);
                  break;
               case app::menu::custom:
                  if (&m.items == file)
                     continue;
                  sub = make_menu(window);
                  add_items(sub, window, m.items);
                  break;
            }
            add_menu(bar, m.title, sub);
         }
         return bar;
      }

      GtkWidget* bar_of(GtkWidget* window)
      {
         GtkWidget* box = gtk_bin_get_child(GTK_BIN(window));
         if (!box || !GTK_IS_BOX(box))
            return nullptr;
         auto const in = children(box);
         return (!in.empty() && GTK_IS_MENU_BAR(in.front()))?
            in.front() : nullptr;
      }

      // The window takes a new bar, and keeps its content's size: the
      // bar's height comes out of the window, not the content.
      void set_bar(GtkWidget* window)
      {
         int const before = detail::menubar_height(window);
         if (auto old = bar_of(window))
            gtk_widget_destroy(old);

         if (bar_app)
         {
            GtkWidget* box = gtk_bin_get_child(GTK_BIN(window));
            GtkWidget* bar = make_bar(window);
            gtk_box_pack_start(GTK_BOX(box), bar, false, false, 0);
            gtk_box_reorder_child(GTK_BOX(box), bar, 0);
            gtk_widget_show_all(bar);
         }

         int const grow = detail::menubar_height(window) - before;
         if (grow != 0)
         {
            gint w, h;
            gtk_window_get_size(GTK_WINDOW(window), &w, &h);
            gtk_window_resize(GTK_WINDOW(window), w, h + grow);
         }
      }

      void update_bars()
      {
         for (auto window : bar_windows)
            set_bar(window);
      }

      app::item const* find_shortcut(menu_items const& items
       , shortcut_key typed)
      {
         for (auto const& it : items)
         {
            if (!it.submenu.empty())
            {
               if (auto found = find_shortcut(it.submenu, typed))
                  return found;
            }
            else if (!it.is_separator && it.key.key != key_code::unknown
               && same_key(it.key, typed))
            {
               return &it;
            }
         }
         return nullptr;
      }

      int typed_mods(guint state)
      {
         int mods = 0;
         if (state & GDK_SHIFT_MASK)
            mods |= mod_shift;
         if (state & GDK_CONTROL_MASK)
            mods |= mod_control | mod_action;
         if (state & GDK_MOD1_MASK)
            mods |= mod_alt;
         if (state & GDK_SUPER_MASK)
            mods |= mod_super;
         return mods;
      }

      // A shortcut of the app's, typed in a window that shows the bar,
      // before the window's view takes the key. A disabled item's key
      // is the view's.
      gboolean on_shortcut(GtkWidget* window, GdkEventKey* event, gpointer)
      {
         if (!bar_app)
            return false;

         // The key without Shift, as the view takes it.
         guint k = 0;
         gdk_keymap_translate_keyboard_state(
            gdk_keymap_get_for_display(gtk_widget_get_display(window))
          , event->hardware_keycode
          , GdkModifierType(event->state & ~GDK_SHIFT_MASK)
          , event->group, &k, nullptr, nullptr, nullptr);
         shortcut_key const typed{
            translate_key(k), typed_mods(event->state)};
         if (typed.key == key_code::unknown)
            return false;

         for (auto const& m : bar_app->menus())
         {
            auto const* it = find_shortcut(m.items, typed);
            if (!it)
               continue;
            if (it->is_enabled && !it->is_enabled())
               return false;

            // A copy, as in on_item.
            if (auto f = it->on_select)
               f();
            return true;
         }

         if (same_key(typed, quit_key))
         {
            run_command(window, quit_command);
            return true;
         }
         return false;
      }
   }

   namespace detail
   {
      // A titled window holds its bar and its view in a box, and its
      // shortcuts go to the bar first.
      void show_menubar(GtkWidget* window)
      {
         GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
         gtk_container_add(GTK_CONTAINER(window), box);
         gtk_widget_show(box);
         g_signal_connect(window, "key-press-event"
          , G_CALLBACK(on_shortcut), nullptr);
         bar_windows.push_back(window);
         set_bar(window);
      }

      void hide_menubar(GtkWidget* window)
      {
         bar_windows.erase(
            std::remove(bar_windows.begin(), bar_windows.end(), window)
          , bar_windows.end());
      }

      // The bar's height, zero for a window with none.
      int menubar_height(GtkWidget* window)
      {
         GtkWidget* bar = GTK_IS_WINDOW(window)? bar_of(window) : nullptr;
         if (!bar)
            return 0;
         gint min = 0, natural = 0;
         gtk_widget_get_preferred_height(bar, &min, &natural);
         return natural;
      }
   }

   struct init_app
   {
      init_app()
      {
         the_app = gtk_application_new(nullptr, G_APPLICATION_FLAGS_NONE);
         g_signal_connect(the_app, "activate", G_CALLBACK(activate), nullptr);
      }
   };

   app::app(std::string name)
    : _app_name(name)
   {
      static init_app init{};
      // the_app outlives every app; each holds its own reference
      _app = GTK_APPLICATION(g_object_ref(the_app));
      bar_app = this;
      update_bars();
   }

   app::~app()
   {
      if (bar_app == this)
      {
         bar_app = nullptr;
         update_bars();
      }
      g_object_unref(_app);
   }

   // The bars are made anew. Their items point into _menus, which stays
   // as it is until the next call.
   void app::menubar(std::vector<menu> menus)
   {
      _menus = std::move(menus);
      update_bars();
   }

   void app::run()
   {
      // g_application_run is intended to be run from main() and its return value is intended to
      // be returned by main(). It is possible to pass nullptr if argv since commandline handling
      // is not required. Also, on Windows, argc and argv are ignored.
      //
      // Given this, we will not pass argc and argv anymore. If you need to process these, you can
      // do so somewhere in main.

      on_start();
      g_application_run(G_APPLICATION(_app), 0, nullptr);
   }

   void app::stop()
   {
      on_stop();
      g_application_release(G_APPLICATION(_app));
   }
}

