/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   What a view does outside a draw (an event, a layout, a refresh) it does
   on a canvas of its own, which it keeps and lends to each. A canvas lent
   must be as new: an element that moves it and leaves it moved does not
   move the next one, and one lent while the kept one is in use is another.
=============================================================================*/
#include "test_support.hpp"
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
