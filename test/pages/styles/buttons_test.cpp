/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Asserts the claims of docs/modules/ROOT/pages/styles/buttons.adoc and
   draws its figures. The figures land in the build's results directory;
   copy them to docs/modules/ROOT/images/styles/ to update the page.
=============================================================================*/
#include "test_support.hpp"
#include <array>
#include <string>

namespace colors = cycfi::artist::colors;

using namespace cycfi::elements;
using namespace cycfi::elements::test;

TEST_CASE("buttons style page: chain order", "[buttons_style_page]")
{
   using bs = default_button_styler;

   SECTION("icon placement, either order")
   {
      auto a = button_styler{"x"}.icon(icons::floppy).icon_left();
      auto b = button_styler{"x"}.icon_left().icon(icons::floppy);
      CHECK(a.get_icon_placement() == bs::icon_left);
      CHECK(b.get_icon_placement() == bs::icon_left);
   }
   SECTION("corner radius, either order")
   {
      auto a = button_styler{"x"}.corner_radius(4).rounded_corner_top_left(8);
      auto b = button_styler{"x"}.rounded_corner_top_left(8).corner_radius(4);
      CHECK(a.get_corner_radius_top_left() == 8);
      CHECK(a.get_corner_radius_bottom_right() == 4);
      // A later call wins for the corners it names: all four.
      CHECK(b.get_corner_radius_top_left() == 4);
      CHECK(b.get_corner_radius_bottom_right() == 4);
   }
}

TEST_CASE("buttons style page: snippets", "[buttons_style_page]")
{
   auto ok = button("OK");
   auto mute = toggle_button("Mute", 1.0, colors::red.opacity(0.4));
   auto next = momentary_button(
      button_styler{"Next"}
         .icon(icons::right_circled)
         .align_right()
         .body_color(colors::green.opacity(0.4))
   );
   CHECK(next->get_icon_placement() == default_button_styler::icon_right);
   CHECK(next->get_label_alignment() == default_button_styler::align_right);

   // The styler holds the label.
   next->set_text("Done");
   CHECK(next->get_text() == "Done");

   auto play = toggle_button(
      button_face(
         icon{icons::play},
         icon{icons::pause}
      )
   );
   CHECK(!play.value());

   // Each state on its own body color: the colors are checked in
   // test/lib/icon_button_test.cpp.
   auto transport = toggle_icon_button(
      icons::play, icons::pause, 1.2, colors::green, colors::red);
   transport.value(true);
   CHECK(transport.value());
   (void) ok;
   (void) mute;
}

// Every setter in the page's table, held to what the styler then reports.
TEST_CASE("buttons style page: every setter but the corners'"
 , "[buttons_style_page]")
{
   using bs = default_button_styler;
   auto const st = button_styler{"x"};
   auto const c = colors::gold;

   SECTION("size and colors")
   {
      CHECK(st.size(1.5f).get_size() == 1.5f);
      CHECK(st.body_color(c).get_body_color() == c);
      CHECK(st.active_body_color(c).get_active_body_color() == c);
      CHECK(st.text_color(c).get_text_color() == c);
      CHECK(st.icon_color(c).get_icon_color() == c);
   }
   SECTION("icon")
   {
      auto const with_icon = st.icon(icons::floppy);
      CHECK(with_icon.get_icon() == icons::floppy);
      // On the right of the label, unless an earlier call placed it.
      CHECK(with_icon.get_icon_placement() == bs::icon_right);
      CHECK(with_icon.icon_left().get_icon_placement() == bs::icon_left);
      CHECK(with_icon.icon_right().get_icon_placement() == bs::icon_right);
   }
   SECTION("alignment and margin")
   {
      CHECK(st.align_left().get_label_alignment() == bs::align_left);
      CHECK(st.align_center().get_label_alignment() == bs::align_center);
      CHECK(st.align_right().get_label_alignment() == bs::align_right);
      rect const m{1, 2, 3, 4};
      CHECK(st.margin(m).get_margin() == m);
   }
}

namespace
{
   using radii = std::array<float, 4>;

   // The radii of the corners: top left, top right, bottom right and
   // bottom left.
   template <typename Styler>
   radii corners(Styler const& styler)
   {
      return {
         styler.get_corner_radius_top_left()
       , styler.get_corner_radius_top_right()
       , styler.get_corner_radius_bottom_right()
       , styler.get_corner_radius_bottom_left()
      };
   }
}

TEST_CASE("buttons style page: every corner setter", "[buttons_style_page]")
{
   auto const st = button_styler{"x"};

   SECTION("corner radius")
   {
      CHECK(corners(st.corner_radius(6)) == radii{6, 6, 6, 6});
      CHECK(corners(st.corner_radius(1, 2, 3, 4)) == radii{1, 2, 3, 4});
   }
   SECTION("rounded halves")
   {
      // The other corners are square, no earlier call having set them.
      CHECK(corners(st.rounded_top(6)) == radii{6, 6, 0, 0});
      CHECK(corners(st.rounded_bottom(6)) == radii{0, 0, 6, 6});
      CHECK(corners(st.rounded_left(6)) == radii{6, 0, 0, 6});
      CHECK(corners(st.rounded_right(6)) == radii{0, 6, 6, 0});

      // With no radius given, the theme's.
      float const r = get_theme().button_corner_radius;
      CHECK(corners(st.rounded_top()) == radii{r, r, 0, 0});
      CHECK(corners(st.rounded_bottom()) == radii{0, 0, r, r});
      CHECK(corners(st.rounded_left()) == radii{r, 0, 0, r});
      CHECK(corners(st.rounded_right()) == radii{0, r, r, 0});
   }
   SECTION("rounded corners")
   {
      CHECK(corners(st.rounded_corner_top_left(6)) == radii{6, 0, 0, 0});
      CHECK(corners(st.rounded_corner_top_right(6)) == radii{0, 6, 0, 0});
      CHECK(corners(st.rounded_corner_bottom_right(6)) == radii{0, 0, 6, 0});
      CHECK(corners(st.rounded_corner_bottom_left(6)) == radii{0, 0, 0, 6});
   }
}

#if !defined(ARTIST_RECORDING)
namespace
{
   auto constexpr bkd_color = rgba(35, 35, 37, 255);
   constexpr auto bred     = colors::red.opacity(0.4);
   constexpr auto bgreen   = colors::green.level(0.7).opacity(0.4);
   constexpr auto bblue    = colors::blue.opacity(0.4);

   void open(test_view& tv)
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      headless::open(tv.view_);
#endif
   }

   template <typename E>
   void save(extent size, E&& content, char const* name)
   {
      test_view tv{size, 2};
      open(tv);
      tv.view_.content(
         margin({20, 20, 20, 20}, std::forward<E>(content)),
         box(bkd_color)
      );
      tv.view_.layout();
      tv.draw();
      tv.img.save_png(std::string{RESULTS_PATH} + name);
   }
}

TEST_CASE("buttons style page: the stock buttons figure"
 , "[buttons_style_page]")
{
   auto on = toggle_button("Toggle Button, on", 1.0, bred);
   on.value(true);
   auto default_on = toggle_button("Default Color, on");
   default_on.value(true);
   auto latched = latching_button("Latching Button, on", 1.0, bgreen);
   latched.value(true);
   auto disabled = button("Disabled Button");
   disabled.enable(false);
   save({360, 380},
      align_left_top(hsize(320,
         vtile_spaced(12.0,
            button("Momentary Button"),
            toggle_button("Toggle Button, off", 1.0, bred),
            on,
            default_on,
            latched,
            button(icons::cog, "Icon Left", 1.0, bblue),
            button("Icon Right", icons::right_circled, 1.0, bblue),
            disabled
         )
      )),
      "buttons_stock.png");
}

TEST_CASE("buttons style page: the styler figure", "[buttons_style_page]")
{
   auto left = button_styler{"Left"}
      .align_left().icon(icons::left_circled).icon_left().body_color(bred);
   auto center = button_styler{"Center"}.body_color(bblue);
   auto right = button_styler{"Right"}
      .align_right().icon(icons::right_circled).body_color(bgreen);

   auto rounded_left = button_styler{"Rounded Left"}
      .align_left().icon(icons::left_circled).icon_left().body_color(bred)
      .rounded_left(10);
   auto square_center = button_styler{"Square Center"}
      .body_color(bblue).corner_radius(0);
   auto rounded_right = button_styler{"Rounded Right"}
      .align_right().icon(icons::right_circled).body_color(bgreen)
      .corner_radius(0, 10, 10, 0);

   auto large = button_styler{"Large"}.size(1.4);
   auto gold_text = button_styler{"Gold Text"}.text_color(colors::gold);
   auto rounded_top = button_styler{"Rounded Top"}.rounded_top(12);

   save({480, 170},
      align_left_top(hsize(440,
         vtile_spaced(12.0,
            hgrid(
               momentary_button(left),
               momentary_button(center),
               momentary_button(right)
            ),
            hgrid(
               momentary_button(rounded_left),
               momentary_button(square_center),
               momentary_button(rounded_right)
            ),
            hgrid(
               momentary_button(large),
               momentary_button(gold_text),
               momentary_button(rounded_top)
            )
         )
      )),
      "buttons_styler.png");
}

namespace
{
   // A sprite of the buttons example, drawn at a quarter of its size.
   sprite button_sprite(std::string const& name)
   {
      float const button_scale = 1.0/4;
      return sprite{
         std::string{EXAMPLES_PATH} + "buttons/resources/" + name
       , 158*button_scale, button_scale};
   }

   auto icon_row()
   {
      auto power = toggle_icon_button(
         icons::power, 1.2, get_theme().indicator_color);
      power.value(true);
      auto disabled = icon_button(icons::block, 1.2);
      disabled.enable(false);
      return htile(
         align_center(power),
         align_center(icon_button(icons::magnifying_glass, 1.2)),
         align_center(icon_button(icons::left_circled, 1.2)),
         align_center(toggle_icon_button(icons::left, icons::right, 1.2)),
         align_center(disabled)
      );
   }

   auto sprite_row()
   {
      auto phase = button_sprite("phase_180x790.png");
      auto power_on = toggle_button(button_sprite("power_180x632.png"));
      power_on.value(true);
      auto disabled = toggle_button(phase);
      disabled.enable(false);
      return htile(
         align_center(power_on),
         align_center(toggle_button(phase)),
         align_center(momentary_button(button_sprite("mail_180x790.png"))),
         align_center(toggle_button(button_sprite("transpo_180x632.png"))),
         align_center(disabled)
      );
   }
}

TEST_CASE("buttons style page: the icons and sprites figure"
 , "[buttons_style_page]")
{
   save({480, 150},
      align_left_top(hsize(440,
         vtile_spaced(20.0, icon_row(), sprite_row())
      )),
      "buttons_icons_sprites.png");
}
#endif
