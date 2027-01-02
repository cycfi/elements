/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Asserts the claims of docs/modules/ROOT/pages/elements/menus.adoc and
   draws its figures. The figures land in the build's results directory;
   copy them to docs/modules/ROOT/images/elements/ to update the page.
=============================================================================*/
#include "test_support.hpp"
#include <chrono>
#include <string>
#include <thread>

using namespace cycfi::elements;
using namespace cycfi::elements::test;
using namespace std::chrono_literals;

namespace
{
   auto constexpr bkd_color = rgba(35, 35, 37, 255);

   void open(test_view& tv)
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      headless::open(tv.view_);
#endif
   }

   void wait(view& v, std::chrono::milliseconds t = 1ms)
   {
      std::this_thread::sleep_for(t);
      v.poll();
   }

   mouse_button left(point p, bool down)
   {
      mouse_button b{};
      b.state = mouse_button::left;
      b.down = down;
      b.num_clicks = 1;
      b.pos = p;
      return b;
   }

   void click(view& v, point p)
   {
      v.click(left(p, true));
      v.click(left(p, false));
   }

   bool press(view& v, key_code k, int mods = 0)
   {
      return v.key(key_info{k, key_action::press, mods});
   }

#if defined(__APPLE__)
   constexpr int action_mods = mod_action | mod_command;
#else
   constexpr int action_mods = mod_action | mod_control;
#endif

   auto const cmd_f = shortcut_key{key_code::f, mod_action};

   // A menu button of one item, Alpha, with `sk` for its shortcut.
   auto one_item_menu(shortcut_key sk, int& count)
   {
      auto btn = share(button_menu("Menu"));
      auto item = menu_item("Alpha", sk);
      item.on_click = [&count]{ ++count; };
      btn->menu(layer(item, panel{}));
      return btn;
   }

   std::shared_ptr<basic_popup_menu_element> menu_of(view& v)
   {
      return std::dynamic_pointer_cast<basic_popup_menu_element>(
         v.layers().back());
   }

   // A menu button of three items: Alpha, with a shortcut, Beta and Gamma.
   struct fixture
   {
      fixture(
         menu_position pos = menu_position::bottom_right
       , point at = {20, 20});

      void open_menu();
      void click_and_wait(point at);
      void settle();

      point at_btn() const { return {30, 30}; }
      point on_beta();

      test_view tv;
      decltype(share(button_menu("x"))) btn;
      std::shared_ptr<basic_menu_item_element> a, b, c;
      int clicked_a = 0, clicked_b = 0;
      bool gamma_enabled = true;
   };

   fixture::fixture(menu_position pos, point at)
    : tv{extent{400, 300}}
   {
      open(tv);
      btn = share(button_menu("Menu", pos));
      auto a_ = share(
         menu_item("Alpha", shortcut_key{key_code::f, mod_action}));
      auto b_ = share(menu_item("Beta"));
      auto c_ = share(menu_item("Gamma"));
      a = a_; b = b_; c = c_;
      a->on_click = [this]{ ++clicked_a; };
      b->on_click = [this]{ ++clicked_b; };
      c->is_enabled = [this]{ return gamma_enabled; };
      auto items = vtile(hold(a_), hold(b_), hold(c_));
      btn->menu(hsize(150, layer(items, panel{})));
      tv.view_.content(
         margin({at.x, at.y, 0, 0}, align_left_top(hsize(100, hold(btn)))),
         box(bkd_color)
      );
      tv.view_.layout();
      tv.draw();
   }

   void fixture::open_menu()
   {
      click_and_wait(at_btn());
   }

   void fixture::click_and_wait(point at)
   {
      click(tv.view_, at);
      settle();
   }

   void fixture::settle()
   {
      wait(tv.view_);
      wait(tv.view_);
   }

   // The middle of the open menu: on Beta, the second of its three.
   point fixture::on_beta()
   {
      auto m = menu_of(tv.view_)->bounds();
      return {m.left + 30, m.top + m.height() / 2};
   }
}

TEST_CASE("menus page: a menu opens below its button", "[menus_page]")
{
   fixture f;
   f.open_menu();
   auto m = menu_of(f.tv.view_);
   REQUIRE(m);
   INFO(m->bounds().left << " " << m->bounds().top);
   CHECK(f.btn->value());
   CHECK(m->bounds().top >= 20);
}

TEST_CASE("menus page: a menu is kept inside the view", "[menus_page]")
{
   SECTION("near the bottom: above")
   {
      fixture f{menu_position::bottom_right, {20, 260}};
      f.click_and_wait({30, 270});
      auto m = menu_of(f.tv.view_);
      REQUIRE(m);
      CHECK(m->bounds().bottom <= 260);
      CHECK(m->bounds().top >= 0);
   }
   SECTION("near the right: moved left")
   {
      fixture f{menu_position::bottom_right, {340, 20}};
      f.click_and_wait({350, 30});
      auto m = menu_of(f.tv.view_);
      REQUIRE(m);
      CHECK(m->bounds().right == view_bounds(f.tv.view_).right);
   }
}

TEST_CASE("menus page: keys", "[menus_page]")
{
   fixture f;
   auto& v = f.tv.view_;

   SECTION("down selects, enter picks")
   {
      f.open_menu();
      CHECK(press(v, key_code::down));
      CHECK(f.a->is_selected());
      CHECK(press(v, key_code::down));
      CHECK(f.b->is_selected());
      CHECK(press(v, key_code::enter));
      f.settle();
      CHECK(f.clicked_b == 1);
      CHECK(!menu_of(v));
      CHECK(!f.btn->value());
   }
   SECTION("escape closes")
   {
      f.open_menu();
      CHECK(press(v, key_code::down));
      CHECK(press(v, key_code::escape));
      f.settle();
      CHECK(!menu_of(v));
      CHECK(f.clicked_a == 0);
   }
   SECTION("all disabled, down")
   {
      f.a->is_enabled = []{ return false; };
      f.b->is_enabled = []{ return false; };
      f.gamma_enabled = false;
      f.open_menu();
      press(v, key_code::down);
      CHECK(true);
   }
}

TEST_CASE("menus page: a shortcut works open or closed", "[menus_page]")
{
   fixture f;

   SECTION("while open")
   {
      f.open_menu();
      press(f.tv.view_, key_code::f, action_mods);
      f.settle();
      CHECK(f.clicked_a == 1);
   }
   SECTION("while closed")
   {
      press(f.tv.view_, key_code::f, action_mods);
      wait(f.tv.view_);
      CHECK(f.clicked_a == 1);
   }
}

TEST_CASE("menus page: the mouse", "[menus_page]")
{
   fixture f;
   auto& v = f.tv.view_;

   SECTION("press, drag and release on an item")
   {
      v.click(left(f.at_btn(), true));
      f.settle();
      REQUIRE(menu_of(v));
      auto at = f.on_beta();
      v.drag(left(at, true));
      v.click(left(at, false));
      f.settle();
      CHECK(f.clicked_b == 1);
      CHECK(!menu_of(v));
   }
   SECTION("a quick click on an item acts once")
   {
      // The press and the release reach the view before it polls, as on
      // a host that dispatches every pending event first.
      f.open_menu();
      REQUIRE(menu_of(v));
      f.click_and_wait(f.on_beta());
      CHECK(f.clicked_b == 1);
      CHECK(!menu_of(v));
   }
   SECTION("click outside closes")
   {
      f.open_menu();
      f.click_and_wait({380, 280});
      CHECK(!menu_of(v));
      CHECK(!f.btn->value());
   }
}

TEST_CASE("menus page: hotkeys held back", "[menus_page]")
{
   fixture f;

   SECTION("blocked by a modal")
   {
      f.tv.view_.add(share(ui_block()));
      wait(f.tv.view_);
      press(f.tv.view_, key_code::f, action_mods);
      CHECK(f.clicked_a == 0);
   }
   SECTION("not a disabled item")
   {
      f.a->is_enabled = []{ return false; };
      CHECK(!press(f.tv.view_, key_code::f, action_mods));
      CHECK(f.clicked_a == 0);
   }
}

TEST_CASE("menus page: hotkeys reach only what is shown", "[menus_page]")
{
   test_view tv{extent{400, 300}};
   open(tv);
   auto& v = tv.view_;

   SECTION("not a hidden menu")
   {
      int n = 0;
      auto h = share(hidable(hold(one_item_menu(cmd_f, n))));
      h->is_hidden = true;
      v.content(hold(h), box(bkd_color));
      v.layout();
      press(v, key_code::f, action_mods);
      CHECK(n == 0);
      h->is_hidden = false;
      press(v, key_code::f, action_mods);
      CHECK(n == 1);
   }
   SECTION("only the selected page of a deck")
   {
      int n1 = 0;
      int n2 = 0;
      auto first = one_item_menu(cmd_f, n1);
      auto second = one_item_menu(cmd_f, n2);
      auto d = share(deck(hold(first), hold(second)));
      v.content(hold(d), box(bkd_color));
      v.layout();
      d->select(1);
      press(v, key_code::f, action_mods);
      CHECK(n1 == 0);
      CHECK(n2 == 1);
   }
}

TEST_CASE("menus page: hotkeys go to the focus, then the first in order"
 , "[menus_page]")
{
   test_view tv{extent{400, 300}};
   open(tv);
   int first = 0;
   int second = 0;
   int sel_all = 0;
   auto cmd_a = shortcut_key{key_code::a, mod_action};
   auto [box_, tbox] = input_box("text");
   auto first_menu = one_item_menu(cmd_f, first);
   auto second_menu = one_item_menu(cmd_f, second);
   auto a_menu = one_item_menu(cmd_a, sel_all);
   tv.view_.content(
      htile(
         vtile(hold(first_menu), hold(a_menu)),
         vtile(box_, hold(second_menu))
      ),
      box(bkd_color)
   );
   tv.view_.layout();
   tv.draw();

   // Into the text box.
   click(tv.view_, {300, 10});
   wait(tv.view_);

   // The text box takes Select All itself.
   press(tv.view_, key_code::a, action_mods);
   CHECK(sel_all == 0);

   // Nothing in the focus takes the key: the first menu does.
   press(tv.view_, key_code::f, action_mods);
   CHECK(first == 1);
   CHECK(second == 0);
}

TEST_CASE("menus page: hotkeys ask only the elements that take them"
 , "[menus_page]")
{
   // A list of 10000 cells: a key goes to the cells it holds, not to the
   // others, which it would have to make.
   int composed = 0;
   auto cp = basic_vcell_composer(10000,
      [&](std::size_t i) -> element_ptr
      {
         ++composed;
         return share(label("Item " + std::to_string(i)));
      });
   int n = 0;
   test_view tv{extent{400, 300}};
   open(tv);
   tv.view_.content(
      vtile(hold(one_item_menu(cmd_f, n)), vsize(200, vscroller(list(cp)))),
      box(bkd_color)
   );
   tv.view_.layout();
   tv.draw();
   auto before = composed;
   press(tv.view_, key_code::g, action_mods);
   CHECK(composed == before);
   press(tv.view_, key_code::f, action_mods);
   CHECK(n == 1);
}

TEST_CASE("menus page: the menu bar snippet", "[menus_page]")
{
   auto edit = menu_item("Edit");
   auto help = menu_item("Help");

   // The page's snippet, verbatim.
   auto recent = menu_item("Open Recent");
   recent.menu(
      layer(vtile(menu_item("Nebula.elm"), menu_item("Pulsar.elm")), panel{})
   );

   auto file = menu_item("File");
   file.menu(
      layer(vtile(menu_item("New"), menu_item("Open..."), recent), panel{})
   );

   auto bar = layer(
      htile(hmin(file), hmin(edit), hmin(help), element{}),
      menu_background{}
   );

   // File, the first title, opens its menu.
   test_view tv{extent{300, 200}};
   open(tv);
   tv.view_.content(vtile(bar, box(bkd_color)), box(bkd_color));
   tv.view_.layout();
   tv.draw();
   auto const base = tv.view_.layers().size();
   click(tv.view_, {20, 10});
   wait(tv.view_); wait(tv.view_);
   CHECK(tv.view_.layers().size() == base + 1);
}

#if !defined(ARTIST_RECORDING)
namespace
{
   // The page's examples: examples/menus, verbatim.
   // Show which item was chosen, by click or by its shortcut
   void alert(view& view_, std::string text)
   {
      auto msg = message_box1(view_, std::move(text), icons::info, []{});
      open_popup(msg, view_);
   }

   // A menu item that just says it was chosen. The shortcut is optional.
   template <typename... Shortcut>
   auto chosen_item(view& view_, char const* text, Shortcut... shortcut)
   {
      auto item = menu_item(text, shortcut...);
      item.on_click = [&view_, text]() { alert(view_, text); };
      return item;
   }

   auto make_popup_menu(char const* title, menu_position pos, view& view_)
   {
      auto skf = shortcut_key{key_code::f, mod_action};
      auto skp = shortcut_key{key_code::p, mod_action};
      auto quantum_feedback = menu_item("Quantum Feedback Loop", skf);
      auto psionic_wave = menu_item("Psionic Wave Oscillator", skp);
      auto photonic_mesh = chosen_item(view_, "Photonic Mesh");
      auto antimatter_soup = chosen_item(view_, "Antimatter Soup");

      // Here's how you dynamically enable or disable menu items:
      // Just give it a function that returns the enabled state.
      static bool enable = false; // just for demo; avoid statics!
      photonic_mesh.is_enabled   = []{ return enable; };
      antimatter_soup.is_enabled = []{ return enable; };

      // Here's how you attach functions that will be called when a
      // menu item is selected:
      quantum_feedback.on_click =
         [&view_]()
         {
            enable = true;
            alert(view_, "Quantum Feedback Loop: "
               "Photonic Mesh and Antimatter Soup enabled");
         };
      psionic_wave.on_click =
         [&view_]()
         {
            enable = false;
            alert(view_, "Psionic Wave Oscillator: "
               "Photonic Mesh and Antimatter Soup disabled");
         };

      auto sk1 = shortcut_key{key_code::g, mod_action};
      auto sk2 = shortcut_key{key_code::c, mod_action+mod_shift};
      auto sk3 = shortcut_key{key_code::b, mod_action+mod_alt};

      // The rest just say they were chosen
      auto menu =
         layer(
            vtile(
               photonic_mesh,
               quantum_feedback,
               psionic_wave,
               chosen_item(view_, "Gaia Abiogenesis", sk1),
               menu_item_spacer(),
               chosen_item(view_, "Chaotic Synchronicity", sk2),
               chosen_item(view_, "Omega Quadrant"),
               antimatter_soup,
               chosen_item(view_, "Dark Beta Quarks", sk3),
               chosen_item(view_, "Cosmic Infrared Shift")
            ),
            panel{}
         );

      auto popup = button_menu(title, pos);
      popup.menu(hsize(300, menu));
      return popup;
   }

   // A menu bar: menu items in a row, each with a menu of its own. In
   // File, Open Recent has one too: a submenu, opened to its right.
   auto make_menu_bar(view& view_)
   {
      auto recent = menu_item("Open Recent");
      recent.menu(
         layer(
            vtile(
               chosen_item(view_, "Nebula.elm"),
               chosen_item(view_, "Pulsar.elm"),
               chosen_item(view_, "Quasar.elm")
            ),
            panel{}
         )
      );

      auto file = menu_item("File");
      file.menu(
         hsize(220,
            layer(
               vtile(
                  chosen_item(view_, "New",
                     shortcut_key{key_code::n, mod_action}),
                  chosen_item(view_, "Open...",
                     shortcut_key{key_code::o, mod_action}),
                  recent,
                  menu_item_spacer(),
                  chosen_item(view_, "Save",
                     shortcut_key{key_code::s, mod_action})
               ),
               panel{}
            )
         )
      );

      auto edit = menu_item("Edit");
      edit.menu(
         hsize(220,
            layer(
               vtile(
                  chosen_item(view_, "Cut",
                     shortcut_key{key_code::x, mod_action}),
                  chosen_item(view_, "Copy",
                     shortcut_key{key_code::c, mod_action}),
                  chosen_item(view_, "Paste",
                     shortcut_key{key_code::v, mod_action})
               ),
               panel{}
            )
         )
      );

      auto help = menu_item("Help");
      help.menu(layer(chosen_item(view_, "About Menus"), panel{}));

      // The titles keep their own widths; the empty element takes the
      // rest of the bar.
      return layer(
         htile(hmin(file), hmin(edit), hmin(help), element{}),
         menu_background{}
      );
   }
}

TEST_CASE("menus page: example", "[menus_page]")
{
   test_view tv{extent{340, 250}, 2};
   open(tv);
   auto& view_ = tv.view_;
   auto const down = menu_position::bottom_right;
   auto dropdown = make_popup_menu("Dropdown Menu", down, view_);
   view_.content(
      margin({20, 20, 20, 20}, align_left_top(hsize(200, dropdown))),
      box(bkd_color)
   );
   view_.layout();
   tv.draw();

   // Open it, and rest on its second item.
   click(view_, {60, 32});
   wait(view_); wait(view_);
   view_.layout();
   tv.draw();
   auto m = menu_of(view_);
   REQUIRE(m);
   auto b = m->bounds();
   view_.cursor({b.left + 60, b.top + 45}, cursor_tracking::hovering);
   wait(view_);
   tv.draw();
   tv.img.save_png(std::string{RESULTS_PATH} + "menus_example.png");
}
TEST_CASE("menus page: submenus and a menu bar", "[menus_page]")
{
   test_view tv{extent{420, 220}, 2};
   open(tv);
   auto& view_ = tv.view_;
   view_.content(vtile(make_menu_bar(view_), box(bkd_color)), box(bkd_color));
   view_.layout();
   tv.draw();

   // File opens its menu below it.
   auto const base = view_.layers().size();
   click(view_, {25, 12});
   wait(view_); wait(view_);
   auto file_menu = menu_of(view_);
   REQUIRE(file_menu);
   CHECK(view_.layers().size() == base + 1);
   auto const fb = file_menu->bounds();
   CHECK(fb.left == 0);
   CHECK(fb.top > 0);

   // Down the menu: New and Open open nothing; Open Recent opens its
   // submenu to its right.
   view_.layout();
   tv.draw();
   float y = fb.top + 2;
   for (; y < fb.bottom; y += 4)
   {
      view_.cursor({fb.left + 40, y}, cursor_tracking::hovering);
      wait(view_); wait(view_);
      if (view_.layers().size() != base + 1)
         break;
   }
   CHECK(y > fb.top + fb.height() / 3);
   CHECK(view_.layers().size() == base + 2);
   auto sub = menu_of(view_);
   REQUIRE(sub);
   CHECK(sub->bounds().left == fb.right);

   view_.layout();
   tv.draw();
   tv.img.save_png(std::string{RESULTS_PATH} + "menus_bar.png");
}
#endif
