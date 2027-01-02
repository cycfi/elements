/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   The reverse of insertion_at: from a gap index to the line that marks
   it, to draw a stored insertion point. For every gap of every layout,
   insertion_at at the middle of the line gives the gap and the line back.
=============================================================================*/
#include "test_support.hpp"
#include <vector>

using namespace cycfi::elements;
using namespace cycfi::elements::test;
using namespace std::chrono_literals;

namespace
{
   auto constexpr bkd_color = rgba(35, 35, 37, 255);
   auto constexpr cell_color = rgba(90, 90, 100, 255);

   auto cell()
   {
      return share(draggable(fixed_size({40, 20}, box(cell_color))));
   }

   using insertion = composite_base::insertion;

   struct fixture
   {
      explicit fixture(element_ptr content, float width = 0)
       : tv{extent{300, 300}}
      {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         headless::open(tv.view_);
#endif
         if (width > 0)
            tv.view_.content(
               align_left_top(hsize(width, hold(content))), box(bkd_color));
         else
            tv.view_.content(align_left_top(hold(content)), box(bkd_color));
         relayout();
      }

      void relayout();
      insertion of(composite_base& c, std::size_t index);
      insertion at(composite_base& c, point p);
      rect item(composite_base& c, std::size_t i);
      bool round_trips(composite_base& c);

      test_view tv;
   };

   // Twice, for a flow, which lays out the view again once its rows
   // change its limits.
   void fixture::relayout()
   {
      for (int i = 0; i != 2; ++i)
      {
         tv.view_.layout();
         tv.draw();
         std::this_thread::sleep_for(1ms);
         tv.view_.poll();
      }
   }

   insertion fixture::of(composite_base& c, std::size_t index)
   {
      insertion r;
      tv.view_.in_context_do(c, [&](context const& ctx)
      {
         r = c.insertion_of(ctx, index);
      });
      return r;
   }

   insertion fixture::at(composite_base& c, point p)
   {
      insertion r;
      tv.view_.in_context_do(c, [&](context const& ctx)
      {
         r = c.insertion_at(ctx, p);
      });
      return r;
   }

   rect fixture::item(composite_base& c, std::size_t i)
   {
      rect r;
      tv.view_.in_context_do(c, [&](context const& ctx)
      {
         r = c.item_bounds(ctx, i);
      });
      return r;
   }

   // For every gap, insertion_at at the middle of insertion_of's line
   // is the same gap, and the same line.
   bool fixture::round_trips(composite_base& c)
   {
      auto n = c.items().size();
      for (std::size_t i = 0; i <= n; ++i)
      {
         auto ins = of(c, i);
         auto mid = point{
            (ins.from.x + ins.to.x) / 2, (ins.from.y + ins.to.y) / 2};
         auto back = at(c, mid);
         if (ins.index != i || back.index != i
            || back.from != ins.from || back.to != ins.to)
         {
            return false;
         }
      }
      return true;
   }

   flow_composite cells(std::size_t n)
   {
      flow_composite items;
      for (std::size_t i = 0; i != n; ++i)
         items.push_back(share(fixed_size({40, 20}, box(cell_color))));
      return items;
   }
}

TEST_CASE("insertion_of: a column", "[insertion_of]")
{
   auto cp = basic_vcell_composer(4, [](std::size_t) { return cell(); });
   auto c = share(vlist(cp, false));
   fixture f{c};
   auto r = [&](std::size_t i) { return f.item(*c, i); };

   // At the top of the item after the gap, across it.
   auto a = f.of(*c, 2);
   CHECK(a.index == 2);
   CHECK(a.from == point{r(2).left, r(2).top});
   CHECK(a.to == point{r(2).right, r(2).top});

   // The end: at the bottom of the last; past it, the end too.
   auto e = f.of(*c, 4);
   CHECK(e.index == 4);
   CHECK(e.from == point{r(3).left, r(3).bottom});
   CHECK(e.to == point{r(3).right, r(3).bottom});
   CHECK(f.of(*c, 9).index == 4);
   CHECK(f.of(*c, 9).from == e.from);

   CHECK(f.round_trips(*c));
}

TEST_CASE("insertion_of: a row", "[insertion_of]")
{
   auto cp = basic_hcell_composer(4, [](std::size_t) { return cell(); });
   auto c = share(hlist(cp, false));
   fixture f{c};
   auto r = [&](std::size_t i) { return f.item(*c, i); };

   auto a = f.of(*c, 1);
   CHECK(a.from == point{r(1).left, r(1).top});
   CHECK(a.to == point{r(1).left, r(1).bottom});
   auto e = f.of(*c, 4);
   CHECK(e.from == point{r(3).right, r(3).top});
   CHECK(e.to == point{r(3).right, r(3).bottom});

   CHECK(f.round_trips(*c));
}

TEST_CASE("insertion_of: tiles", "[insertion_of]")
{
   {
      auto c = share(htile(hold(cell()), hold(cell()), hold(cell())));
      fixture f{c};
      auto r = [&](std::size_t i) { return f.item(*c, i); };
      CHECK(f.of(*c, 1).from == point{r(1).left, r(1).top});
      CHECK(f.of(*c, 3).to == point{r(2).right, r(2).bottom});
      CHECK(f.round_trips(*c));
   }
   {
      auto c = share(vtile(hold(cell()), hold(cell()), hold(cell())));
      fixture f{c};
      auto r = [&](std::size_t i) { return f.item(*c, i); };
      CHECK(f.of(*c, 1).from == point{r(1).left, r(1).top});
      CHECK(f.of(*c, 3).to == point{r(2).right, r(2).bottom});
      CHECK(f.round_trips(*c));
   }
}

TEST_CASE("insertion_of: empty", "[insertion_of]")
{
   // At the start of the composite's bounds, as insertion_at.
   {
      auto cp = basic_vcell_composer(0, [](std::size_t) { return cell(); });
      auto c = share(vlist(cp, false));
      fixture f{c};
      auto ins = f.of(*c, 0);
      CHECK(ins.index == 0);
      auto back = f.at(*c, ins.from);
      CHECK(back.from == ins.from);
      CHECK(back.to == ins.to);
   }
   {
      auto items = cells(0);
      auto c = share(flow(items));
      fixture f{c, 130};
      auto ins = f.of(*c, 3);
      CHECK(ins.index == 0);
      CHECK(f.at(*c, ins.from).from == ins.from);
   }
}

TEST_CASE("insertion_of: a flow", "[insertion_of]")
{
   // Rows of three in 130 pixels: 0 1 2 / 3 4 5 / 6.
   for (auto j : {justify::left, justify::right, justify::center
    , justify::full})
   {
      auto items = cells(7);
      auto c = share(flow(items, j));
      fixture f{c, 130};
      REQUIRE(c->size() == 3);
      auto r = [&](std::size_t i) { return f.item(*c, i); };

      // A row's first item: at its start, on its row, as a caret at the
      // start of a line.
      auto a = f.of(*c, 3);
      CHECK(a.index == 3);
      CHECK(a.from == point{r(3).left, r(3).top});
      CHECK(a.to == point{r(3).left, r(3).bottom});

      // The end: after the last row's last item.
      auto e = f.of(*c, 7);
      CHECK(e.index == 7);
      CHECK(e.from == point{r(6).right, r(6).top});

      // Between two items: the middle of the gap between them, which
      // in a justified row has space.
      auto m = f.of(*c, 1);
      CHECK(m.from.x == (r(0).right + r(1).left) / 2);
      CHECK(m.from.y == r(1).top);
      if (j == justify::full)
         CHECK(r(1).left - r(0).right == 5);

      CHECK(f.round_trips(*c));
   }
}

TEST_CASE("insertion_of: a row of cells, each its own width"
 , "[insertion_of]")
{
   std::vector<float> widths = {40, 90, 25, 60};
   auto make = [&](std::size_t i)
   {
      return share(fixed_size({widths[i], 20}, box(cell_color)));
   };
   auto c = share(hlist(basic_hcell_sizing_composer(widths.size(), make)
    , false));
   fixture f{c};
   auto r = [&](std::size_t i) { return f.item(*c, i); };

   // End to end, each as wide as its element.
   for (std::size_t i = 0; i != widths.size(); ++i)
   {
      CHECK(r(i).width() == widths[i]);
      CHECK(r(i).height() == 20);
      if (i > 0)
         CHECK(r(i).left == r(i-1).right);
   }
   CHECK(f.round_trips(*c));

   // Moved, the widths go with the cells.
   move_indices(widths, 0, {2, 3});
   c->move(0, {2, 3});
   f.relayout();
   CHECK(r(0).width() == 25);
   CHECK(r(1).width() == 60);
   CHECK(r(2).width() == 40);
   CHECK(r(3).width() == 90);
   CHECK(r(3).left == r(2).right);
   CHECK(f.round_trips(*c));
}
