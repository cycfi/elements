/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Flow justification: where items sit in a row with space to spare, and
   where an insertion goes in a justified row.
=============================================================================*/
#include "test_support.hpp"
#include <vector>

using namespace cycfi::elements;
using namespace cycfi::elements::test;
using namespace std::chrono_literals;

#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)

namespace
{
   auto constexpr bkd_color = rgba(35, 35, 37, 255);
   auto constexpr cell_color = rgba(90, 90, 100, 255);
   auto constexpr cell_w = 40.0f;
   auto constexpr cell_h = 20.0f;

   // `n` cells of 40x20 flowing in 130 pixels: three to a row, with 10
   // to spare. Stretchable cells may grow; fixed ones may not.
   struct fixture
   {
      fixture(
         std::size_t n
       , justify j
       , bool stretch = false
      )
       : tv{extent{300, 300}}
      {
         headless::open(tv.view_);
         for (std::size_t i = 0; i != n; ++i)
         {
            auto cell = fixed_size({cell_w, cell_h}, box(cell_color));
            if (stretch)
               items.push_back(share(vsize(cell_h, hmin_size(cell_w,
                  box(cell_color)))));
            else
               items.push_back(share(cell));
         }
         flow_ = share(flow_element{items, j});
         tv.view_.content(
            align_left_top(hsize(130, hold(flow_))), box(bkd_color));
         relayout();
      }

      void relayout();
      rect item(std::size_t i);
      composite_base::insertion insertion(point p);

      test_view                        tv;
      flow_composite                   items;
      std::shared_ptr<flow_element>    flow_;
   };

   void fixture::relayout()
   {
      tv.view_.layout();
      tv.draw();
      std::this_thread::sleep_for(1ms);
      tv.view_.poll();
      tv.view_.layout();
      tv.draw();
   }

   // The bounds of item `i`, from the left of the flow.
   rect fixture::item(std::size_t i)
   {
      rect r;
      tv.view_.in_context_do(*flow_, [&](context const& ctx)
      {
         r = flow_->item_bounds(ctx, i).move(-ctx.bounds.left, 0);
      });
      return r;
   }

   composite_base::insertion fixture::insertion(point p)
   {
      composite_base::insertion ins;
      tv.view_.in_context_do(*flow_, [&](context const& ctx)
      {
         p = p.move(ctx.bounds.left, ctx.bounds.top);
         ins = flow_->insertion_at(ctx, p);
         ins.from = ins.from.move(-ctx.bounds.left, -ctx.bounds.top);
         ins.to = ins.to.move(-ctx.bounds.left, -ctx.bounds.top);
      });
      return ins;
   }

   // The left edges of items `first` to `last`.
   std::vector<float> lefts(fixture& f, std::size_t first, std::size_t last)
   {
      std::vector<float> r;
      for (auto i = first; i != last; ++i)
         r.push_back(f.item(i).left);
      return r;
   }

   using v = std::vector<float>;
}

TEST_CASE("flow justify: left by default", "[flow_justify]")
{
   flow_composite items;
   CHECK(flow(items).justification() == justify::left);
   CHECK(flow_element{items}.justification() == justify::left);
}

TEST_CASE("flow justify: left, right, center", "[flow_justify]")
{
   // Five cells: rows [0 1 2], [3 4]. The second row has 50 to spare.
   fixture l{5, justify::left};
   CHECK(lefts(l, 0, 3) == v{0, 40, 80});
   CHECK(lefts(l, 3, 5) == v{0, 40});

   fixture r{5, justify::right};
   CHECK(lefts(r, 0, 3) == v{10, 50, 90});
   CHECK(lefts(r, 3, 5) == v{50, 90});

   fixture c{5, justify::center};
   CHECK(lefts(c, 0, 3) == v{5, 45, 85});
   CHECK(lefts(c, 3, 5) == v{25, 65});
}

TEST_CASE("flow justify: items keep their natural width", "[flow_justify]")
{
   // Justified, a stretchable item does not take the space to spare.
   fixture f{5, justify::left, true};
   CHECK(f.item(0).width() == Approx(cell_w));
   CHECK(lefts(f, 0, 3) == v{0, 40, 80});
}

TEST_CASE("flow justify: full, and the last row", "[flow_justify]")
{
   // Full spreads the 10 to spare between the items; the last row is
   // left, as the last line of a justified paragraph.
   fixture f{5, justify::full};
   CHECK(lefts(f, 0, 3) == v{0, 45, 90});
   CHECK(f.item(2).right == Approx(130));
   CHECK(lefts(f, 3, 5) == v{0, 40});

   // A full last row stays left too; a single item in a row is left.
   fixture six{6, justify::full};
   CHECK(lefts(six, 3, 6) == v{0, 40, 80});
}

TEST_CASE("flow justify: changing it", "[flow_justify]")
{
   fixture f{5, justify::left};
   f.flow_->justification(justify::right);
   f.relayout();
   CHECK(f.flow_->justification() == justify::right);
   CHECK(lefts(f, 0, 3) == v{10, 50, 90});

   f.flow_->justification(justify::center);
   f.relayout();
   CHECK(lefts(f, 0, 3) == v{5, 45, 85});
}

TEST_CASE("flow justify: insertion in a justified row", "[flow_justify]")
{
   SECTION("full: a gap goes to the item after it, the line in its middle")
   {
      // Row 0: [0, 40], [45, 85], [90, 130].
      fixture f{5, justify::full};
      auto ins = f.insertion({42, 10});
      CHECK(ins.index == 1);
      CHECK(ins.from == point{42.5, 0});
      CHECK(ins.to == point{42.5, cell_h});

      // Before and after the middle of an item.
      CHECK(f.insertion({60, 10}).index == 1);
      CHECK(f.insertion({70, 10}).index == 2);
      CHECK(f.insertion({120, 10}).index == 3);
   }

   SECTION("right: the space before the items is before the first")
   {
      // Row 0: [10, 50], [50, 90], [90, 130]; row 1: [50, 90], [90, 130].
      fixture f{5, justify::right};
      auto ins = f.insertion({3, 10});
      CHECK(ins.index == 0);
      CHECK(ins.from == point{10, 0});

      ins = f.insertion({20, 30});
      CHECK(ins.index == 3);
      CHECK(ins.from == point{50, cell_h});

      ins = f.insertion({128, 30});
      CHECK(ins.index == 5);
      CHECK(ins.from == point{130, cell_h});
   }

   SECTION("left: the space after the items is after the last")
   {
      fixture f{5, justify::left};
      auto ins = f.insertion({120, 30});
      CHECK(ins.index == 5);
      CHECK(ins.from == point{80, cell_h});
   }

   SECTION("center: on both sides")
   {
      // Row 1: [25, 65], [65, 105].
      fixture f{5, justify::center};
      CHECK(f.insertion({5, 30}).index == 3);
      CHECK(f.insertion({125, 30}).index == 5);
      CHECK(f.insertion({60, 30}).index == 4);
   }
}

#endif
