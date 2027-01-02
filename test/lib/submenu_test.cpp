/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Submenus: a menu item with a menu of its own. In a row of items, a menu
   bar, the menu opens below the item; in a menu, to its right. While one is
   open, pointing at another item beside it switches to that item's menu.
   Choosing an item closes every menu it was reached through.
=============================================================================*/
#include "drop_test_support.hpp"
#include <chrono>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace cycfi::elements;
using namespace cycfi::elements::test;
using namespace std::chrono_literals;

namespace
{
   void poll_thrice(view& v)
   {
      for (int i = 0; i != 3; ++i)
      {
         std::this_thread::sleep_for(1ms);
         v.poll();
      }
   }

   void click(view& v, point p)
   {
      v.click(left(p, true));
      v.click(left(p, false));
      poll_thrice(v);
   }

   void point_at(view& v, point p)
   {
      v.cursor(p, cursor_tracking::hovering);
      poll_thrice(v);
   }

   rect bounds_of(view& v, element& e)
   {
      rect r;
      v.in_context_do(e, [&](context const& ctx) { r = ctx.bounds; });
      return r;
   }

   point center(rect r)
   {
      return {(r.left + r.right) / 2, (r.top + r.bottom) / 2};
   }

   using item_ptr = std::shared_ptr<basic_menu_item_element>;

   // A bar of File, Edit and Help. File has Open (with a shortcut) and
   // Recent, whose submenu has One; Edit has Copy; Help is a plain item.
   struct fixture
   {
      fixture()
       : tv{extent{400, 300}}
      {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         headless::open(tv.view_);
#endif
         file = share(menu_item("File"));
         edit = share(menu_item("Edit"));
         help = share(menu_item("Help"));
         auto const sko = shortcut_key{key_code::o, mod_action};
         open_ = share(menu_item("Open", sko));
         recent = share(menu_item("Recent"));
         one = share(menu_item("One"));
         copy = share(menu_item("Copy"));

         open_->on_click = [this]{ ++opened; };
         one->on_click = [this]{ ++chose_one; };
         help->on_click = [this]{ ++helped; };

         auto file_menu = vtile(hold(open_), hold(recent));
         recent->menu(hsize(120, layer(vtile(hold(one)), panel{})));
         file->menu(hsize(150, layer(file_menu, panel{})));
         edit->menu(hsize(150, layer(vtile(hold(copy)), panel{})));

         auto bar =
            htile(hmin(hold(file)), hmin(hold(edit)), hmin(hold(help)));
         tv.view_.content(align_left_top(bar), box(colors::black));
         tv.view_.layout();
         tv.draw();
      }

      std::size_t layers() { return tv.view_.layers().size(); }
      rect top_layer()
      {
         auto top = std::dynamic_pointer_cast<basic_popup_element>(
            tv.view_.layers().back());
         return top? top->bounds() : rect{};
      }

      test_view tv;
      item_ptr file, edit, help, open_, recent, one, copy;
      int opened = 0, chose_one = 0, helped = 0;
   };

#if defined(__APPLE__)
   constexpr int action_mods = mod_action | mod_command;
#else
   constexpr int action_mods = mod_action | mod_control;
#endif
}

TEST_CASE("submenu: a bar item opens its menu below it", "[submenu]")
{
   fixture f;
   auto const base = f.layers();
   auto const fb = bounds_of(f.tv.view_, *f.file);

   click(f.tv.view_, center(fb));
   REQUIRE(f.layers() == base + 1);
   CHECK(f.file->is_selected());
   auto const m = f.top_layer();
   CHECK(m.top == fb.bottom);
   CHECK(m.left == fb.left);

   // Pressed again, the title closes its menu.
   click(f.tv.view_, center(fb));
   CHECK(f.layers() == base);
   CHECK(!f.file->is_selected());
}

TEST_CASE("submenu: pointing at another title switches menus", "[submenu]")
{
   fixture f;
   auto const base = f.layers();
   auto const fb = bounds_of(f.tv.view_, *f.file);
   auto const eb = bounds_of(f.tv.view_, *f.edit);

   click(f.tv.view_, center(fb));
   REQUIRE(f.layers() == base + 1);

   point_at(f.tv.view_, center(eb));
   CHECK(f.layers() == base + 1);
   CHECK(f.edit->is_selected());
   CHECK(!f.file->is_selected());
   CHECK(f.top_layer().left == eb.left);

   // A plain item in the bar does not take the open menu's place.
   point_at(f.tv.view_, center(bounds_of(f.tv.view_, *f.help)));
   CHECK(f.layers() == base + 1);
   CHECK(f.edit->is_selected());
}

TEST_CASE("submenu: in a menu, a submenu opens to the right", "[submenu]")
{
   fixture f;
   auto const base = f.layers();
   click(f.tv.view_, center(bounds_of(f.tv.view_, *f.file)));
   REQUIRE(f.layers() == base + 1);

   auto const rb = bounds_of(f.tv.view_, *f.recent);
   point_at(f.tv.view_, center(rb));
   REQUIRE(f.layers() == base + 2);
   CHECK(f.recent->is_selected());
   auto const sub = f.top_layer();
   CHECK(sub.left == rb.right);
   CHECK(sub.top == rb.top);

   // Back on a plain item of the menu, the submenu closes.
   point_at(f.tv.view_, center(bounds_of(f.tv.view_, *f.open_)));
   CHECK(f.layers() == base + 1);
   CHECK(!f.recent->is_selected());
}

TEST_CASE("submenu: choosing an item closes every menu", "[submenu]")
{
   fixture f;
   auto const base = f.layers();
   click(f.tv.view_, center(bounds_of(f.tv.view_, *f.file)));
   point_at(f.tv.view_, center(bounds_of(f.tv.view_, *f.recent)));
   REQUIRE(f.layers() == base + 2);

   click(f.tv.view_, center(bounds_of(f.tv.view_, *f.one)));
   CHECK(f.chose_one == 1);
   CHECK(f.layers() == base);
   CHECK(!f.file->is_selected());
   CHECK(!f.recent->is_selected());
}

TEST_CASE("submenu: a plain bar item acts once per click", "[submenu]")
{
   fixture f;
   click(f.tv.view_, center(bounds_of(f.tv.view_, *f.help)));
   CHECK(f.helped == 1);
}

TEST_CASE("submenu: shortcuts work with the menus closed", "[submenu]")
{
   fixture f;
   auto const k = key_info{key_code::o, key_action::press, action_mods};
   CHECK(f.tv.view_.key(k));
   CHECK(f.opened == 1);
}

TEST_CASE("submenu: Left and Right move across the bar", "[submenu]")
{
   fixture f;
   auto const base = f.layers();
   click(f.tv.view_, center(bounds_of(f.tv.view_, *f.file)));
   REQUIRE(f.layers() == base + 1);

   // Into the menu, then to the next menu in the bar, and back, wrapping.
   f.tv.view_.key(key_info{key_code::down, key_action::press, 0});
   f.tv.view_.key(key_info{key_code::right, key_action::press, 0});
   poll_thrice(f.tv.view_);
   CHECK(f.edit->is_selected());
   CHECK(!f.file->is_selected());
   CHECK(f.layers() == base + 1);

   f.tv.view_.key(key_info{key_code::down, key_action::press, 0});
   f.tv.view_.key(key_info{key_code::right, key_action::press, 0});
   poll_thrice(f.tv.view_);
   CHECK(f.file->is_selected());
   CHECK(f.layers() == base + 1);
}

TEST_CASE("submenu: Left closes a submenu and keeps its item", "[submenu]")
{
   fixture f;
   auto& v = f.tv.view_;
   auto const base = f.layers();
   auto press = [&](key_code k)
   {
      v.key(key_info{k, key_action::press, 0});
      poll_thrice(v);
   };

   click(v, center(bounds_of(v, *f.file)));
   REQUIRE(f.layers() == base + 1);

   press(key_code::down);           // Open
   press(key_code::down);           // Recent
   INFO("open " << f.open_->is_selected() << " recent " << f.recent->is_selected());
   REQUIRE(f.recent->is_selected());

   press(key_code::right);          // Recent's submenu
   CHECK(f.layers() == base + 2);

   press(key_code::left);           // back to File's menu, on Recent
   CHECK(f.layers() == base + 1);
   CHECK(f.recent->is_selected());

   press(key_code::up);             // the keys still reach File's menu
   CHECK(f.open_->is_selected());
   CHECK(!f.recent->is_selected());

   press(key_code::left);           // the bar's previous menu: Help has
   CHECK(f.layers() == base + 1);   // none, so Edit's, wrapping around
   CHECK(f.edit->is_selected());
   CHECK(!f.file->is_selected());

   press(key_code::down);           // the keys reach Edit's menu
   CHECK(f.copy->is_selected());
}

TEST_CASE("submenu: Escape closes one menu, Enter picks", "[submenu]")
{
   fixture f;
   auto& v = f.tv.view_;
   auto const base = f.layers();
   auto press = [&](key_code k)
   {
      v.key(key_info{k, key_action::press, 0});
      poll_thrice(v);
   };

   click(v, center(bounds_of(v, *f.file)));
   press(key_code::down);           // Open
   press(key_code::down);           // Recent

   press(key_code::enter);          // Enter on Recent opens its submenu
   CHECK(f.layers() == base + 2);

   press(key_code::escape);         // closes the submenu alone
   CHECK(f.layers() == base + 1);
   CHECK(f.recent->is_selected());

   press(key_code::right);          // into the submenu again
   press(key_code::down);           // One
   press(key_code::enter);          // picks it, closing every menu
   CHECK(f.chose_one == 1);
   CHECK(f.layers() == base);
   CHECK(!f.file->is_selected());
}

namespace
{
   // A bar with menus two levels deep and a disabled item. File: New,
   // Disabled, Recent (Alpha, Deep (Beta, Gamma)), Save. Edit: Cut, Copy.
   // Help is a plain item.
   struct deep_fixture
   {
      deep_fixture()
       : tv{extent{500, 400}}
      {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         headless::open(tv.view_);
#endif
         for (auto* p : {&file, &edit, &help, &new_, &disabled, &recent,
            &alpha, &deep, &beta, &gamma, &save, &cut, &copy})
            *p = share(menu_item("Item"));
         bar_g    = {file, edit, help};
         file_g   = {new_, disabled, recent, save};
         recent_g = {alpha, deep};
         deep_g   = {beta, gamma};
         edit_g   = {cut, copy};
         disabled->is_enabled = []{ return false; };
         for (auto& i : {new_, save, alpha, beta, gamma, cut, copy, help})
            i->on_click = [this]{ ++picks; };

         auto menu = [](auto... items)
         {
            return hsize(140, layer(vtile(hold(items)...), panel{}));
         };
         deep->menu(menu(beta, gamma));
         recent->menu(menu(alpha, deep));
         file->menu(menu(new_, disabled, recent, save));
         edit->menu(menu(cut, copy));

         auto bar =
            htile(hmin(hold(file)), hmin(hold(edit)), hmin(hold(help)));
         tv.view_.content(align_left_top(bar), box(colors::black));
         tv.view_.layout();
         tv.draw();
         base = tv.view_.layers().size();
      }

      using group = std::vector<item_ptr>;

      int open() const;
      static int selected(group const& g);
      group const* top() const;

      mutable test_view tv;
      item_ptr file, edit, help, new_, disabled, recent, alpha, deep;
      item_ptr beta, gamma, save, cut, copy;
      group bar_g, file_g, recent_g, deep_g, edit_g;
      std::size_t base = 0;
      int picks = 0;
   };

   int deep_fixture::open() const
   {
      return int(tv.view_.layers().size()) - int(base);
   }

   int deep_fixture::selected(group const& g)
   {
      int n = 0;
      for (auto& i : g)
         n += i->is_selected();
      return n;
   }

   // The menu the keys go to: the deepest one open.
   deep_fixture::group const* deep_fixture::top() const
   {
      switch (open())
      {
         case 1:  return file->is_selected()? &file_g : &edit_g;
         case 2:  return &recent_g;
         case 3:  return &deep_g;
         default: return nullptr;
      }
   }

   void settle(view& v)
   {
      for (int i = 0; i != 3; ++i)
         v.poll();
   }
}

TEST_CASE("submenu: keys open a submenu on its first item", "[submenu]")
{
   deep_fixture f;
   auto& v = f.tv.view_;
   auto press = [&](key_code k)
   {
      v.key(key_info{k, key_action::press, 0});
      settle(v);
   };

   click(v, center(bounds_of(v, *f.file)));
   press(key_code::down);           // New
   press(key_code::down);           // Recent: Disabled is skipped
   REQUIRE(f.recent->is_selected());

   press(key_code::right);
   CHECK(f.open() == 2);
   CHECK(f.alpha->is_selected());

   press(key_code::down);           // Deep
   press(key_code::enter);          // Enter opens it, on Beta
   CHECK(f.open() == 3);
   CHECK(f.beta->is_selected());

   press(key_code::escape);
   press(key_code::left);           // back to File's menu, on Recent
   CHECK(f.open() == 1);
   CHECK(f.recent->is_selected());

   press(key_code::right);          // Recent again: no stale selection
   CHECK(f.alpha->is_selected());
   CHECK(!f.deep->is_selected());
}

namespace
{
   // Random keys on the deep menus, each step checked.
   struct random_keys : deep_fixture
   {
      explicit random_keys(unsigned seed_);

      void run();
      void step_once();
      void open_file();
      void press(key_code k);
      bool on_plain_item() const;
      void check_one_selected() const;
      void check_chain(int now) const;
      void check_first_item(
         int now, int before, group const* before_top) const;

      view&          v;
      std::mt19937   rng;
      unsigned       seed;
      int            step = 0;
      std::string    log;
   };

   random_keys::random_keys(unsigned seed_)
    : v{tv.view_}
    , rng{seed_}
    , seed{seed_}
   {}

   void random_keys::run()
   {
      open_file();
      for (step = 0; step != 400; ++step)
         step_once();

      // Escape, enough times, closes them all.
      for (int i = 0; i != 4; ++i)
         press(key_code::escape);
      CHECK(open() == 0);
   }

   void random_keys::open_file()
   {
      click(v, center(bounds_of(v, *file)));
   }

   void random_keys::press(key_code k)
   {
      v.key(key_info{k, key_action::press, 0});
      settle(v);
   }

   void random_keys::step_once()
   {
      static key_code const keys[] = {
         key_code::up, key_code::down, key_code::left, key_code::right,
         key_code::enter, key_code::escape
      };
      static char const* const names[] =
         {"Up ", "Down ", "Left ", "Right ", "Enter ", "Esc "};

      auto const ki = rng() % 6;
      auto const before = open();
      auto const* before_top = top();
      bool const picks_one = keys[ki] == key_code::enter && on_plain_item();
      auto const picks_before = picks;

      press(keys[ki]);
      log += names[ki];
      INFO("seed " << seed << ", step " << step << ": " << log);

      auto const now = open();
      check_one_selected();
      check_chain(now);
      check_first_item(now, before, before_top);

      // Enter on a plain item picks it once and closes every menu.
      if (picks_one)
      {
         REQUIRE(picks == picks_before + 1);
         REQUIRE(now == 0);
      }

      // The keys reach the menu on top: Down selects in it.
      if (now > 0 && step % 20 == 0)
      {
         press(key_code::down);
         log += "(Down) ";
         REQUIRE(selected(*top()) == 1);
      }

      // Closed, start again.
      if (now == 0 && step % 7 == 0)
      {
         open_file();
         log += "(File) ";
      }
   }

   // An item with no submenu is selected in the menu on top.
   bool random_keys::on_plain_item() const
   {
      auto const* g = top();
      if (!g || selected(*g) != 1)
         return false;
      return *g == edit_g
         || (selected(file_g) == 1 && !recent->is_selected())
         || g == &deep_g
         || (g == &recent_g && alpha->is_selected());
   }

   // At most one item is selected in each menu.
   void random_keys::check_one_selected() const
   {
      REQUIRE(selected(bar_g) <= 1);
      REQUIRE(selected(file_g) <= 1);
      REQUIRE(selected(recent_g) <= 1);
      REQUIRE(selected(deep_g) <= 1);
      REQUIRE(selected(edit_g) <= 1);
   }

   // The menus open are a chain from one bar title.
   void random_keys::check_chain(int now) const
   {
      REQUIRE(now >= 0);
      REQUIRE(now <= 3);
      if (now > 0)
         REQUIRE((file->is_selected() || edit->is_selected()));
      if (now >= 2)
         REQUIRE((file->is_selected() && recent->is_selected()));
      if (now == 3)
         REQUIRE(deep->is_selected());
   }

   // A submenu the keys open starts on its first item; a menu the keys
   // move to across the bar starts on none, as a click does.
   void random_keys::check_first_item(
      int now, int before, group const* before_top) const
   {
      if (now > before && before > 0)
         REQUIRE(selected(*top()) == 1);
      else if (now == before && now == 1 && top() != before_top)
         REQUIRE(selected(*top()) == 0);
   }
}

TEST_CASE("submenu: random keys keep the menus consistent", "[submenu]")
{
   for (unsigned seed : {1u, 2u, 3u, 4u})
      random_keys{seed}.run();
}

namespace
{
   // A bar with File (Open) above a text box and a button with a menu of
   // its own (Paste).
   struct focus_fixture
   {
      focus_fixture()
       : tv{extent{400, 300}}
      {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         headless::open(tv.view_);
#endif
         file = share(menu_item("File"));
         open_ = share(menu_item("Open"));
         paste = share(menu_item("Paste"));
         text = share(basic_input_box("Name"));
         button = share(button_menu("Actions"));

         open_->on_click = [this]{ ++opened; };
         file->menu(hsize(150, layer(vtile(hold(open_)), panel{})));
         button->menu(hsize(150, layer(vtile(hold(paste)), panel{})));

         tv.view_.content(
            align_left_top(
               vtile(
                  htile(hmin(hold(file)), element{}),
                  hsize(200, hold(text)),
                  hsize(200, hold(button))
               )
            ),
            box(colors::black)
         );
         tv.view_.layout();
         tv.draw();
      }

      std::size_t layers() { return tv.view_.layers().size(); }

      void press(key_code k);
      void type(char32_t ch);
      std::u32string typed() { return std::u32string{text->get_text()}; }

      test_view tv;
      item_ptr file, open_, paste;
      std::shared_ptr<basic_input_box> text;
      std::shared_ptr<basic_button_menu> button;
      int opened = 0;
   };

   void focus_fixture::press(key_code k)
   {
      tv.view_.key(key_info{k, key_action::press, 0});
      poll_thrice(tv.view_);
   }

   void focus_fixture::type(char32_t ch)
   {
      tv.view_.text(text_info{ch, 0});
      poll_thrice(tv.view_);
   }
}

TEST_CASE("submenu: the focus goes back when a bar's menu closes", "[submenu]")
{
   focus_fixture f;
   auto& v = f.tv.view_;
   auto const base = f.layers();

   click(v, center(bounds_of(v, *f.text)));
   f.type('a');
   REQUIRE(f.typed() == U"a");

   // Escape closes the menu: typing goes to the text box again.
   click(v, center(bounds_of(v, *f.file)));
   REQUIRE(f.layers() == base + 1);
   f.press(key_code::escape);
   REQUIRE(f.layers() == base);
   f.type('b');
   CHECK(f.typed() == U"ab");

   // So does choosing an item.
   click(v, center(bounds_of(v, *f.file)));
   REQUIRE(f.layers() == base + 1);
   f.press(key_code::down);
   f.press(key_code::enter);
   CHECK(f.opened == 1);
   REQUIRE(f.layers() == base);
   f.type('c');
   CHECK(f.typed() == U"abc");
}

TEST_CASE("submenu: the focus goes back when a button's menu closes", "[submenu]")
{
   focus_fixture f;
   auto& v = f.tv.view_;
   auto const base = f.layers();

   click(v, center(bounds_of(v, *f.text)));
   f.type('a');

   click(v, center(bounds_of(v, *f.button)));
   REQUIRE(f.layers() == base + 1);
   f.press(key_code::escape);
   REQUIRE(f.layers() == base);
   f.type('b');
   CHECK(f.typed() == U"ab");
}

TEST_CASE("submenu: with nothing focused, nothing is after a menu closes", "[submenu]")
{
   focus_fixture f;
   auto& v = f.tv.view_;
   auto const base = f.layers();

   click(v, center(bounds_of(v, *f.file)));
   REQUIRE(f.layers() == base + 1);
   f.press(key_code::escape);
   REQUIRE(f.layers() == base);

   // The title did not keep the focus: the bar's row has no focused
   // child, and typing reaches nothing.
   int bar_focus = 0;
   v.in_context_do(*f.file,
      [&](context const& ctx)
      {
         if (auto [c, cctx] = find_composite(ctx); c)
            bar_focus = c->focus_index();
      }
   );
   CHECK(bar_focus == -1);
   f.type('x');
   CHECK(f.typed().empty());
}

TEST_CASE("submenu: with no menu open, a bar leaves Escape and Enter alone"
   , "[submenu]")
{
   for (auto key : {key_code::escape, key_code::enter})
   {
      INFO("key " << int(key));
      focus_fixture f;
      auto& v = f.tv.view_;
      auto const base = f.layers();
      auto const k = key_info{key, key_action::press, 0};

      // Tab to File, the bar's title, and open nothing: the key goes on,
      // to the window, as any key the view does not take. (B19)
      f.press(key_code::tab);
      int bar_focus = -1;
      v.in_context_do(*f.file,
         [&](context const& ctx)
         {
            if (auto [c, cctx] = find_composite(ctx); c)
               bar_focus = c->focus_index();
         }
      );
      REQUIRE(bar_focus == 0);
      REQUIRE(f.layers() == base);
      CHECK(!v.key(k));
      CHECK(f.layers() == base);

      // With its menu open, the bar takes the key, and the menu closes.
      click(v, center(bounds_of(v, *f.file)));
      REQUIRE(f.layers() == base + 1);
      CHECK(v.key(k));
      poll_thrice(v);
      CHECK(f.layers() == base);
      CHECK(f.opened == 0);
   }
}

namespace
{
   // A bar with one title, Makers, whose menu is a list of `n` makers
   // taller than the menu, as Ascend's plugin menu: a vertical scroller of
   // a row of the items and something narrow. Each maker has a submenu.
   // `others`: with two items above the list, and one below it.
   struct long_menu_fixture
   {
      explicit long_menu_fixture(int n = 20, bool others = false)
       : tv{extent{400, 300}}
      {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         headless::open(tv.view_);
#endif
         title = share(menu_item("Makers"));
         vector_composite<vtile_element> list;
         for (int i = 0; i != n; ++i)
         {
            auto m = share(menu_item("Maker " + std::to_string(i)));
            m->menu(hsize(100, layer(vtile(menu_item("Plugin")), panel{})));
            makers.push_back(m);
            list.push_back(share(hold(m)));
         }
         auto s = share(
            vscroller(htile(list, hsize(4, box(colors::black)))));
         sc = s;
         if (others)
            title->menu(hsize(150, layer(
               vtile(
                  menu_item("FX 1"), menu_item("FX 2")
                , vsize(150, hold(s)), menu_item("Rescan Plugins")
               )
             , panel{})));
         else
            title->menu(hsize(150, layer(vsize(150, hold(s)), panel{})));
         tv.view_.content(
            align_left_top(hmin(hold(title))), box(colors::black));
         tv.view_.layout();
         tv.draw();
      }

      std::size_t layers() { return tv.view_.layers().size(); }

      test_view tv;
      item_ptr title;
      std::vector<item_ptr> makers;
      std::shared_ptr<scroller_base> sc;
   };
}

TEST_CASE("submenu: the wheel scrolls a menu while its submenu is open"
   , "[submenu]")
{
   long_menu_fixture f;
   auto& v = f.tv.view_;
   auto const base = f.layers();
   click(v, center(bounds_of(v, *f.title)));
   REQUIRE(f.layers() == base + 1);

   auto const p = center(bounds_of(v, *f.makers[2]));
   point_at(v, p);
   REQUIRE(f.layers() == base + 2);          // its submenu, beside it

   // A new wheel gesture: longer than 100 ms since the last event.
   std::this_thread::sleep_for(std::chrono::milliseconds{150});
   v.scroll({0, -20}, p);
   poll_thrice(v);
   CHECK(f.sc->valign() > 0);
   CHECK(f.layers() == base + 1);            // no longer beside its item
}

TEST_CASE("submenu: a click in a scrolled list of a menu leaves the list"
   , "[submenu]")
{
   // As Ascend's plugin menu: two items, a list that scrolls, another
   // item. The menu's focus starts on the first item, not in the list.
   long_menu_fixture f{72, true};
   auto& v = f.tv.view_;
   auto const base = f.layers();
   click(v, center(bounds_of(v, *f.title)));
   REQUIRE(f.layers() == base + 1);

   // Scroll the list, then click a maker in view without pointing first.
   auto const list_bounds = bounds_of(v, *f.sc);
   v.scroll({0, -300}, center(list_bounds));
   poll_thrice(v);
   f.tv.draw();
   auto const scrolled = f.sc->valign();
   REQUIRE(scrolled > 0);

   item_ptr m;
   for (auto& x : f.makers)
   {
      if (bounds_of(v, *x).includes(center(list_bounds)))
         m = x;
   }
   REQUIRE(m);
   auto const before = bounds_of(v, *m);
   click(v, center(before));
   CHECK(f.layers() == base + 2);            // its submenu
   CHECK(f.sc->valign() == scrolled);
   CHECK(bounds_of(v, *m) == before);
}

namespace
{
   // Ascend's plugin menu: FX 1 and FX 2, a list of 72 makers that
   // scrolls, a spacer, Rescan Plugins. Each maker has a submenu of two
   // plugins.
   struct nested_menu
   {
      nested_menu();

      std::size_t layers() { return tv.view_.layers().size(); }
      bool open() { return layers() > base; }

      bool press(key_code k);
      std::string selected(bool outer_only = false);
      rect list_bounds() { return bounds_of(tv.view_, *sc); }
      rect row(int i) { return bounds_of(tv.view_, *makers[i]); }

      test_view tv;
      std::size_t base = 0;
      item_ptr title, fx1, fx2, rescan;
      std::vector<item_ptr> makers, firsts;
      std::shared_ptr<scroller_base> sc;
      int picked = -1;
   };

   nested_menu::nested_menu()
    : tv{extent{400, 300}}
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      headless::open(tv.view_);
#endif
      title = share(menu_item("Slot"));
      fx1 = share(menu_item("FX 1"));
      fx2 = share(menu_item("FX 2"));
      rescan = share(menu_item("Rescan Plugins"));
      vector_composite<vtile_element> list;
      for (int i = 0; i != 72; ++i)
      {
         auto m = share(menu_item("Maker " + std::to_string(i)));
         auto a = share(menu_item("Plugin A"));
         a->on_click = [this, i]{ picked = i; };
         m->menu(hsize(100, layer(
            vtile(hold(a), menu_item("Plugin B")), panel{})));
         makers.push_back(m);
         firsts.push_back(a);
         list.push_back(share(hold(m)));
      }
      sc = share(vscroller(htile(list, hsize(4, box(colors::black)))));
      title->menu(hsize(150, layer(
         vtile(
            hold(fx1), hold(fx2), vsize(150, hold(sc))
          , menu_item_spacer(), hold(rescan)
         )
       , panel{})));
      tv.view_.content(
         align_left_top(hmin(hold(title))), box(colors::black));
      tv.view_.layout();
      tv.draw();
      base = layers();
      click(tv.view_, center(bounds_of(tv.view_, *title)));
   }

   bool nested_menu::press(key_code k)
   {
      bool r = tv.view_.key(key_info{k, key_action::press, 0});
      poll_thrice(tv.view_);
      tv.draw();
      return r;
   }

   // The selected rows, by name: F1, F2, M<i>, R, and P<i> for a
   // first plugin unless outer_only. A closed submenu may keep its
   // selection: it is cleared when the submenu opens.
   std::string nested_menu::selected(bool outer_only)
   {
      std::string s;
      auto add = [&](std::string n) { s += (s.empty()? "" : " ") + n; };
      if (fx1->is_selected())
         add("F1");
      if (fx2->is_selected())
         add("F2");
      for (std::size_t i = 0; i != makers.size(); ++i)
         if (makers[i]->is_selected())
            add("M" + std::to_string(i));
      for (std::size_t i = 0; !outer_only && i != firsts.size(); ++i)
         if (firsts[i]->is_selected())
            add("P" + std::to_string(i));
      if (rescan->is_selected())
         add("R");
      return s;
   }
}

TEST_CASE("menu keys: down from FX 2 into the list, and up out of it"
   , "[menu_keys]")
{
   nested_menu m;
   REQUIRE(m.open());
   m.press(key_code::down);
   CHECK(m.selected() == "F1");
   m.press(key_code::down);
   CHECK(m.selected() == "F2");
   m.press(key_code::down);
   CHECK(m.selected() == "M0");
   m.press(key_code::up);
   CHECK(m.selected() == "F2");
}

TEST_CASE("menu keys: up from Rescan into the list's end, and down out of it"
   , "[menu_keys]")
{
   nested_menu m;
   REQUIRE(m.open());
   m.press(key_code::up);                    // from nothing: the last row
   CHECK(m.selected() == "R");
   m.press(key_code::up);                    // over the spacer
   CHECK(m.selected() == "M71");
   CHECK(m.row(71).bottom <= m.list_bounds().bottom + 0.5);
   m.press(key_code::down);
   CHECK(m.selected() == "R");
}

namespace
{
   // Into the list by the mouse: a click on a maker opens its submenu,
   // and Escape closes it, leaving the maker selected and the keys in the
   // list.
   void enter_list(nested_menu& m, int i)
   {
      click(m.tv.view_, center(m.row(i)));
      REQUIRE(m.layers() == m.base + 2);
      m.press(key_code::escape);
      REQUIRE(m.layers() == m.base + 1);
      REQUIRE(m.selected() == "M" + std::to_string(i));
   }
}

TEST_CASE(
   "menu keys: a row reached by key scrolls into view, no more than it needs"
   , "[menu_keys]")
{
   nested_menu m;
   REQUIRE(m.open());
   auto const lb = m.list_bounds();
   int i = 0;
   while (m.row(i + 1).bottom <= lb.bottom)
      ++i;
   // Maker i is the last wholly in view. Down goes to i + 1, below it.
   enter_list(m, i);
   m.press(key_code::down);
   CHECK(m.selected() == "M" + std::to_string(i + 1));
   CHECK(m.row(i + 1).bottom == Approx(lb.bottom).margin(0.5));
   CHECK(m.row(i).bottom == Approx(m.row(i + 1).top).margin(0.5));
   m.press(key_code::up);
   CHECK(m.selected() == "M" + std::to_string(i));
   CHECK(m.row(i + 1).bottom == Approx(lb.bottom).margin(0.5));   // no move
}

TEST_CASE("menu keys: right opens a maker's submenu, left comes back"
   , "[menu_keys]")
{
   nested_menu m;
   REQUIRE(m.open());
   m.tv.view_.scroll({0, -100}, center(m.list_bounds()));
   poll_thrice(m.tv.view_);
   m.tv.draw();
   int i = 0;
   while (!m.row(i).includes(center(m.list_bounds())))
      ++i;
   enter_list(m, i);
   auto const at = m.sc->valign();
   REQUIRE(at > 0);

   auto const n = std::to_string(i);
   m.press(key_code::right);
   CHECK(m.layers() == m.base + 2);
   CHECK(m.selected() == "M" + n + " P" + n);
   m.press(key_code::left);
   CHECK(m.layers() == m.base + 1);
   CHECK(m.selected(true) == "M" + n);
   CHECK(m.sc->valign() == at);
}

TEST_CASE("menu keys: return on a maker opens it, on a plugin picks it"
   , "[menu_keys]")
{
   nested_menu m;
   REQUIRE(m.open());
   enter_list(m, 0);
   m.press(key_code::enter);
   CHECK(m.layers() == m.base + 2);
   CHECK(m.selected() == "M0 P0");
   m.press(key_code::enter);
   CHECK(m.picked == 0);
   CHECK(!m.open());
}

TEST_CASE("menu keys: after the wheel, from the selected row", "[menu_keys]")
{
   nested_menu m;
   REQUIRE(m.open());
   enter_list(m, 0);
   m.tv.view_.scroll({0, -300}, center(m.list_bounds()));
   poll_thrice(m.tv.view_);
   m.tv.draw();
   REQUIRE(m.sc->valign() > 0);
   m.press(key_code::down);
   CHECK(m.selected() == "M1");
   CHECK(m.row(1).top >= m.list_bounds().top - 0.5);   // back in view
}

TEST_CASE(
   "menu keys: right and return on a maker the wheel moved out of view"
   , "[menu_keys]")
{
   for (auto k : {key_code::right, key_code::enter})
   {
      nested_menu m;
      REQUIRE(m.open());
      enter_list(m, 0);
      m.tv.view_.scroll({0, -300}, center(m.list_bounds()));
      poll_thrice(m.tv.view_);
      m.tv.draw();
      REQUIRE(m.sc->valign() > 0);
      m.press(k);
      CHECK(m.layers() == m.base + 2);      // its submenu opens
      CHECK(m.sc->valign() == 0);           // by the maker, back in view
   }
}

TEST_CASE("menu keys: after the pointer chose another row, from that row"
   , "[menu_keys]")
{
   nested_menu m;
   REQUIRE(m.open());
   enter_list(m, 0);
   point_at(m.tv.view_, center(m.row(5)));
   CHECK(m.selected() == "M5");
   CHECK(m.layers() == m.base + 2);          // its submenu
   m.press(key_code::escape);
   CHECK(m.layers() == m.base + 1);
   m.press(key_code::down);
   CHECK(m.selected() == "M6");
   CHECK(m.open());
}

TEST_CASE("menu keys: escape closes the menu, and only the menu"
   , "[menu_keys]")
{
   nested_menu m;
   REQUIRE(m.open());
   m.press(key_code::down);
   CHECK(m.press(key_code::escape));         // taken: not the window's
   CHECK(!m.open());
   CHECK(m.tv.view_.layers().size() == m.base);
}

// The same keys in a menu that is only the scrolled list (B13's), where
// the focused row and the selected one share a composite.
TEST_CASE("menu keys, one list: down scrolls a row into view, no more"
   , "[menu_keys]")
{
   long_menu_fixture f;
   auto& v = f.tv.view_;
   click(v, center(bounds_of(v, *f.title)));
   auto press = [&](key_code k)
   {
      v.key(key_info{k, key_action::press, 0});
      poll_thrice(v);
      f.tv.draw();
   };
   auto const lb = bounds_of(v, *f.sc);
   press(key_code::down);
   REQUIRE(f.makers[0]->is_selected());
   int i = 0;
   while (bounds_of(v, *f.makers[i + 1]).bottom <= lb.bottom)
   {
      press(key_code::down);
      ++i;
   }
   REQUIRE(f.makers[i]->is_selected());
   CHECK(f.sc->valign() == 0);
   press(key_code::down);
   CHECK(f.makers[i + 1]->is_selected());
   CHECK(bounds_of(v, *f.makers[i + 1]).bottom
      == Approx(lb.bottom).margin(0.5));
   press(key_code::up);
   CHECK(f.makers[i]->is_selected());
   CHECK(bounds_of(v, *f.makers[i + 1]).bottom
      == Approx(lb.bottom).margin(0.5));

   // Right opens its submenu, Left comes back, the list stays.
   auto const at = f.sc->valign();
   auto const base = v.layers().size();
   press(key_code::right);
   CHECK(v.layers().size() == base + 1);
   press(key_code::left);
   CHECK(v.layers().size() == base);
   CHECK(f.makers[i]->is_selected());
   CHECK(f.sc->valign() == at);

   // Return opens it too.
   press(key_code::enter);
   CHECK(v.layers().size() == base + 1);
}
