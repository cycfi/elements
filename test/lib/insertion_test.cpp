/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Insertion points: where a composite says an item dropped at a point is
   inserted, and the line that marks it. Items stacked in a column (the
   default, vlist, vtile) compare y; in a row (hlist, htile) compare x.
=============================================================================*/
#include "test_support.hpp"
#include <cstdint>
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

   // The composite's insertion at `p`, with the context of its place in
   // a laid out view.
   template <typename Composite>
   composite_base::insertion
   insertion_of(Composite& c, test_view& tv, point p)
   {
      composite_base::insertion r;
      tv.view_.in_context_do(c, [&](context const& ctx)
      {
         r = c.insertion_at(ctx, p);
      });
      return r;
   }

   template <typename Composite>
   rect bounds_of(Composite& c, test_view& tv, std::size_t i)
   {
      rect r;
      tv.view_.in_context_do(c, [&](context const& ctx)
      {
         r = c.bounds_of(ctx, i);
      });
      return r;
   }

   template <typename Composite>
   rect whole(Composite& c, test_view& tv)
   {
      rect r;
      tv.view_.in_context_do(c, [&](context const& ctx)
      {
         r = ctx.bounds;
      });
      return r;
   }

   auto open_view(std::shared_ptr<element> content)
   {
      auto tv = std::make_unique<test_view>(extent{300, 300});
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      headless::open(tv->view_);
#endif
      tv->view_.content(align_left_top(hold(content)), box(bkd_color));
      tv->view_.layout();
      tv->draw();
      return tv;
   }
}

TEST_CASE("insertion: a column", "[insertion]")
{
   auto cp = basic_vcell_composer(4, [](std::size_t) { return cell(); });
   auto c = share(vlist(cp, false));
   auto tv = open_view(c);
   auto r = [&](std::size_t i) { return bounds_of(*c, *tv, i); };
   auto all = whole(*c, *tv);
   float const x = r(0).left + 5;

   // Above the middle of a cell: before it, the line at its top edge,
   // across its width.
   auto a = insertion_of(*c, *tv, {x, r(1).top + 2});
   CHECK(a.index == 1);
   CHECK(a.from == point{r(1).left, r(1).top});
   CHECK(a.to == point{r(1).right, r(1).top});

   // Below the middle: after it, at its bottom edge.
   auto b = insertion_of(*c, *tv, {x, r(1).bottom - 2});
   CHECK(b.index == 2);
   CHECK(b.from == point{r(1).left, r(1).bottom});
   CHECK(b.to == point{r(1).right, r(1).bottom});

   // The middle itself is after.
   auto mid = r(2).top + r(2).height() / 2;
   CHECK(insertion_of(*c, *tv, {x, mid - 1}).index == 2);
   CHECK(insertion_of(*c, *tv, {x, mid}).index == 3);

   // Off the cells, but inside the list's bounds: left of them. Above the
   // first: before it; otherwise after the last.
   auto first = insertion_of(*c, *tv, {all.left - 1, r(0).top - 3});
   CHECK(first.index == 0);
   CHECK(first.from == point{all.left, r(0).top});
   CHECK(first.to == point{all.right, r(0).top});

   auto last = insertion_of(*c, *tv, {all.left - 1, r(3).bottom + 3});
   CHECK(last.index == 4);
   CHECK(last.from == point{all.left, r(3).bottom});
   CHECK(last.to == point{all.right, r(3).bottom});
}

TEST_CASE("insertion: a row", "[insertion]")
{
   auto cp = basic_hcell_composer(4, [](std::size_t) { return cell(); });
   auto c = share(hlist(cp, false));
   auto tv = open_view(c);
   auto r = [&](std::size_t i) { return bounds_of(*c, *tv, i); };
   auto all = whole(*c, *tv);
   float const y = r(0).top + 5;

   // Left of the middle of a cell: before it, the line at its left
   // edge, down its height.
   auto a = insertion_of(*c, *tv, {r(1).left + 2, y});
   CHECK(a.index == 1);
   CHECK(a.from == point{r(1).left, r(1).top});
   CHECK(a.to == point{r(1).left, r(1).bottom});

   // Right of the middle: after it, at its right edge.
   auto b = insertion_of(*c, *tv, {r(1).right - 2, y});
   CHECK(b.index == 2);
   CHECK(b.from == point{r(1).right, r(1).top});
   CHECK(b.to == point{r(1).right, r(1).bottom});

   // The middle itself is after.
   auto mid = r(2).left + r(2).width() / 2;
   CHECK(insertion_of(*c, *tv, {mid - 1, y}).index == 2);
   CHECK(insertion_of(*c, *tv, {mid, y}).index == 3);

   // The cursor's y does not matter among the cells.
   CHECK(insertion_of(*c, *tv, {r(1).left + 2, r(1).bottom - 1}).index == 1);

   // Off the cells, above the row: left of the first: before it;
   // otherwise after the last.
   auto first = insertion_of(*c, *tv, {r(0).left - 3, all.top - 1});
   CHECK(first.index == 0);
   CHECK(first.from == point{r(0).left, all.top});
   CHECK(first.to == point{r(0).left, all.bottom});

   auto last = insertion_of(*c, *tv, {r(3).right + 3, all.top - 1});
   CHECK(last.index == 4);
   CHECK(last.from == point{r(3).right, all.top});
   CHECK(last.to == point{r(3).right, all.bottom});
}

TEST_CASE("insertion: an empty list", "[insertion]")
{
   {
      auto cp = basic_vcell_composer(0, [](std::size_t) { return cell(); });
      auto c = share(vlist(cp, false));
      auto tv = open_view(c);
      auto all = whole(*c, *tv);
      auto i = insertion_of(*c, *tv, {all.left + 2, all.top + 2});
      CHECK(i.index == 0);
      CHECK(i.from == point{all.left, all.top});
      CHECK(i.to == point{all.right, all.top});
   }
   {
      auto cp = basic_hcell_composer(0, [](std::size_t) { return cell(); });
      auto c = share(hlist(cp, false));
      auto tv = open_view(c);
      auto all = whole(*c, *tv);
      auto i = insertion_of(*c, *tv, {all.left + 2, all.top + 2});
      CHECK(i.index == 0);
      CHECK(i.from == point{all.left, all.top});
      CHECK(i.to == point{all.left, all.bottom});
   }
}

TEST_CASE("insertion: tiles", "[insertion]")
{
   {
      auto c = share(htile(hold(cell()), hold(cell()), hold(cell())));
      auto tv = open_view(c);
      auto r = [&](std::size_t i) { return bounds_of(*c, *tv, i); };
      float const y = r(0).top + 5;
      auto a = insertion_of(*c, *tv, {r(1).left + 2, y});
      CHECK(a.index == 1);
      CHECK(a.from == point{r(1).left, r(1).top});
      CHECK(a.to == point{r(1).left, r(1).bottom});
      auto b = insertion_of(*c, *tv, {r(2).right - 2, y});
      CHECK(b.index == 3);
      CHECK(b.from == point{r(2).right, r(2).top});
   }
   {
      auto c = share(vtile(hold(cell()), hold(cell()), hold(cell())));
      auto tv = open_view(c);
      auto r = [&](std::size_t i) { return bounds_of(*c, *tv, i); };
      float const x = r(0).left + 5;
      auto a = insertion_of(*c, *tv, {x, r(1).top + 2});
      CHECK(a.index == 1);
      CHECK(a.from == point{r(1).left, r(1).top});
      CHECK(a.to == point{r(1).right, r(1).top});
   }
}

#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
#if !defined(ARTIST_RECORDING)
namespace
{
   mouse_button left(point p, bool down)
   {
      mouse_button b{};
      b.state = mouse_button::left;
      b.down = down;
      b.num_clicks = 1;
      b.pos = p;
      return b;
   }

   void wait(view& v, std::chrono::milliseconds t = 1ms)
   {
      std::this_thread::sleep_for(t);
      v.poll();
   }
}

namespace
{
   // The smallest box around the pixels that differ.
   struct pixel_box
   {
      int      left = 1 << 20;
      int      right = -1;
      int      top = 1 << 20;
      int      bottom = -1;
   };

   using pixels = std::vector<std::uint8_t>;

   pixel_box changed(pixels const& a, pixels const& b, int width)
   {
      pixel_box r;
      for (std::size_t i = 0; i != a.size(); i += 4)
      {
         if (!std::equal(a.begin()+i, a.begin()+i+4, b.begin()+i))
         {
            int x = int(i / 4) % width;
            int y = int(i / 4) / width;
            r.left = std::min(r.left, x);
            r.right = std::max(r.right, x);
            r.top = std::min(r.top, y);
            r.bottom = std::max(r.bottom, y);
         }
      }
      return r;
   }

   // A row of five cells in a drop inserter.
   struct row_fixture
   {
      row_fixture()
      {
         auto cp = basic_hcell_composer(5
          , [](std::size_t) { return cell(); });
         list = share(hlist(cp, false));
         di = share(drop_inserter(
            margin({10, 10, 15, 10}, hold(list)), {"text/uri-list"}));
         di->on_move = [this](std::size_t pos, auto const& ix)
         {
            move_indices(items, pos, ix);
         };
         headless::open(tv.view_);
         tv.view_.content(align_left_top(hold(di)), box(bkd_color));
         tv.view_.layout();
         tv.draw();
         y = r(0).top + 5;
      }

      rect r(std::size_t i) { return bounds_of(*list, tv, i); }

      // The drag enters on a cell, then the cursor goes to `p`.
      int hover(point p)
      {
         auto in = center_point(r(0));
         headless::cursor_pos(tv.view_, in);
         tv.view_.track_drop({files, in}, cursor_tracking::entering);
         tv.draw();
         headless::cursor_pos(tv.view_, p);
         tv.draw();
         return di->insertion_pos();
      }

      pixels drawn()
      {
         auto px = reinterpret_cast<std::uint8_t const*>(tv.img.pixels());
         auto size = tv.img.bitmap_size();
         return pixels(
            px, px + 4 * std::size_t(size.x) * std::size_t(size.y));
      }

      test_view                     tv{extent{300, 100}};
      std::vector<char>             items = {'a', 'b', 'c', 'd', 'e'};
      std::shared_ptr<hlist>        list;
      std::shared_ptr<drop_inserter_element> di;
      float                         y = 0;
      payload files{{"text/uri-list", std::string{"file:///tmp/a.jpg"}}};
   };
}

TEST_CASE("insertion: a drag over a row, in a drop inserter", "[insertion]")
{
   row_fixture f;
   CHECK(f.hover({f.r(2).left + 2, f.y}) == 2);
   CHECK(f.hover({f.r(2).right - 2, f.y}) == 3);
   CHECK(f.hover({f.r(4).right - 2, f.y}) == 5);
}

TEST_CASE("insertion: the line a drop inserter draws in a row"
 , "[insertion]")
{
   // Gone once the drag leaves.
   row_fixture f;
   auto const before = f.drawn();
   f.hover({f.r(4).right - 2, f.y});
   f.tv.view_.track_drop({f.files, {0, 0}}, cursor_tracking::leaving);
   f.tv.draw();
   auto const plain = f.drawn();
   CHECK(plain == before);

   // Vertical, at the cell's edge, down its height.
   f.hover({f.r(2).left + 2, f.y});
   auto const line =
      changed(plain, f.drawn(), int(f.tv.img.bitmap_size().x));
   REQUIRE(line.right >= 0);
   CHECK(line.left >= int(f.r(2).left) - 2);
   CHECK(line.right <= int(f.r(2).left) + 2);
   CHECK(line.top == int(f.r(2).top));
   CHECK(line.bottom == int(f.r(2).bottom) - 1);
}

TEST_CASE("insertion: a cell of a row dragged in a drop inserter"
 , "[insertion]")
{
   row_fixture f;
   auto& v = f.tv.view_;
   auto s = find_subject<selection_list_element*>(f.di.get());
   REQUIRE(s);

   // Dragging b (cell 1) to the right of d (cell 3): a c d b e.
   s->set_selection({1});
   s->update_selection(1, 1);
   v.click(left(center_point(f.r(1)), true));
   wait(v, 300ms);
   auto to = point{f.r(3).right - 2, f.y};
   headless::cursor_pos(v, to);
   v.drag(left(to, true));
   wait(v);
   f.tv.draw();
   v.click(left(to, false));
   wait(v);
   CHECK(f.items == std::vector<char>{'a', 'c', 'd', 'b', 'e'});
   CHECK(s->get_selection() == std::vector<std::size_t>{3});
}
#endif
#endif
