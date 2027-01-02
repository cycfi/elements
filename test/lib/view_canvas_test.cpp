/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   What a view does outside a draw (an event, a layout, a refresh) it does
   on a canvas of its own, which it keeps and lends to each. A canvas lent
   must be as new: an element that moves it and leaves it moved does not
   move the next one, and one lent while the kept one is in use is another.
   An element that throws leaves nothing behind that the next event trips
   on.
=============================================================================*/
#include "test_support.hpp"
#include <stdexcept>
#include <vector>

using namespace cycfi::elements;
using namespace cycfi::elements::test;

namespace
{
   // A control that records the canvas's transform and the view's bounds
   // it is given at each click and layout, and moves the canvas at each
   // click, leaving it moved. With `nested`, its next click lays the view
   // out, as a click that changes the content does.
   struct mover : element
   {
      bool wants_control() const override { return true; }

      void layout(context const& ctx) override
      {
         record(ctx);
      }

      bool click(context const& ctx, mouse_button /* btn */) override
      {
         record(ctx);
         ctx.canvas.translate(50, 50);
         ctx.canvas.scale(2);
         if (nested)
         {
            nested = false;
            ctx.view.layout();
         }
         return true;
      }

      void record(context const& ctx)
      {
         transforms.push_back(ctx.canvas.transform());
         view_bounds.push_back(ctx.view_bounds());
      }

      using transform = cycfi::artist::affine_transform;

      bool                          nested = false;
      std::vector<transform>        transforms;
      std::vector<rect>             view_bounds;
   };

   mouse_button left(point p, bool down)
   {
      mouse_button b{};
      b.state = mouse_button::left;
      b.down = down;
      b.num_clicks = 1;
      b.pos = p;
      return b;
   }
}

TEST_CASE("view canvas: a canvas lent is as new", "[view_canvas]")
{
   test_view tv{extent{100, 100}};
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
   headless::open(tv.view_);
#endif
   auto m = share(mover{});
   tv.view_.content(hold(m));
   tv.view_.layout();
   tv.draw();
   m->transforms.clear();
   m->view_bounds.clear();

   m->nested = true;
   for (int i = 0; i != 3; ++i)
   {
      tv.view_.click(left({50, 50}, true));
      tv.view_.click(left({50, 50}, false));
   }
   tv.view_.layout();

   // Six clicks, a layout within the first, and a layout.
   REQUIRE(m->transforms.size() == 8);
   for (auto const& t : m->transforms)
      CHECK(t == m->transforms.front());
   for (auto const& b : m->view_bounds)
      CHECK(b == m->view_bounds.front());
}

namespace
{
   // A control that throws from its click, key or draw while `throws` is
   // set, and counts the calls that return.
   struct thrower : element
   {
      bool wants_control() const override { return true; }
      bool wants_focus() const override   { return true; }

      bool click(context const& /* ctx */, mouse_button btn) override
      {
         if (throws)
            throw std::runtime_error{"click"};
         ++(btn.down? presses : releases);
         return true;
      }

      bool key(context const& /* ctx */, key_info /* k */) override
      {
         if (throws)
            throw std::runtime_error{"key"};
         ++keys;
         return true;
      }

      void draw(context const& ctx) override
      {
         if (throws)
            throw std::runtime_error{"draw"};
         ctx.canvas.fill_style(colors::red);
         ctx.canvas.fill_rect(ctx.bounds);
         ++draws;
      }

      bool     throws = false;
      int      presses = 0;
      int      releases = 0;
      int      keys = 0;
      int      draws = 0;
   };

   // A thrower filling the view, drawn once.
   std::shared_ptr<thrower> open_thrower(test_view& tv)
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      headless::open(tv.view_);
#endif
      auto t = share(thrower{});
      tv.view_.content(hold(t));
      tv.view_.layout();
      tv.draw();
      return t;
   }
}

TEST_CASE("view canvas: a click that throws leaves the view working"
   , "[view_canvas]")
{
   test_view tv{extent{100, 100}};
   auto t = open_thrower(tv);
   t->throws = true;
   CHECK_THROWS(tv.view_.click(left({50, 50}, true)));
   t->throws = false;
   tv.view_.click(left({50, 50}, false));
   tv.view_.click(left({50, 50}, true));
   tv.view_.click(left({50, 50}, false));
   // The release after the press that threw goes nowhere: nothing
   // was tracking it.
   CHECK(t->presses == 1);
   CHECK(t->releases == 1);
}

TEST_CASE("view canvas: a key that throws leaves the view working"
   , "[view_canvas]")
{
   test_view tv{extent{100, 100}};
   auto t = open_thrower(tv);
   key_info const a{key_code::a, key_action::press, 0};

   // A click gives it the focus, which the keys go to.
   tv.view_.click(left({50, 50}, true));
   tv.view_.click(left({50, 50}, false));
   t->throws = true;
   CHECK_THROWS(tv.view_.key(a));
   t->throws = false;
   CHECK(tv.view_.key(a));
   CHECK(t->keys == 1);
}

TEST_CASE("view canvas: a draw that throws leaves the view working"
   , "[view_canvas]")
{
   test_view tv{extent{100, 100}};
   auto t = open_thrower(tv);
   // On a canvas that is gone once the draw is, as a host's is.
   {
      offscreen_image offscr{tv.img};
      canvas cnv{offscr.context()};
      t->throws = true;
      CHECK_THROWS(tv.view_.draw(cnv));
      t->throws = false;
   }
   tv.view_.click(left({50, 50}, true));
   tv.view_.click(left({50, 50}, false));
   tv.draw();
   CHECK(t->presses == 1);
   CHECK(t->draws == 2);
}
