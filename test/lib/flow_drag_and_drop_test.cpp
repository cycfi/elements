/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Drag and drop in a flow: a flow of draggable items in a drop inserter.
   Selection, insertion, move and erase. The cursor is placed through the
   headless host, so these cases run there.
=============================================================================*/
#include "test_support.hpp"
#include <cstdint>
#include <string>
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

   using cell_type = proxy<
      std::decay_t<decltype(fixed_size({1, 1}, box(cell_color)))>
    , draggable_element
   >;

   // `n` cells of 40x20 flowing in 130 pixels: three to a row. The
   // inserter has a 10 pixel margin (15 at the bottom) around the flow.
   struct fixture
   {
      explicit fixture(std::size_t n)
       : tv{extent{300, 300}}
      {
         headless::open(tv.view_);
         for (std::size_t i = 0; i != n; ++i)
         {
            auto c = share(draggable(
               fixed_size({cell_w, cell_h}, box(cell_color))));
            cells.push_back(c);
            items.push_back(c);
         }
         flow_ = share(flow(items));
         di = share(drop_inserter(
            margin({10, 10, 15, 10}, hold(flow_)), {"text/uri-list"}));
         tv.view_.content(
            align_left_top(hsize(150, hold(di))), box(bkd_color));
         relayout();
         s = find_subject<selection_list_element*>(di.get());
         c = find_subject<composite_base*>(s);
         REQUIRE(s);
         REQUIRE(c);
      }

      // The flow lays out its rows, then asks for the view's layout
      // again, now that its height follows them.
      void relayout()
      {
         tv.view_.layout();
         tv.draw();
         wait(tv.view_);
         tv.view_.layout();
         tv.draw();
      }

      rect flow_bounds()
      {
         rect r;
         tv.view_.in_context_do(*flow_, [&](context const& ctx)
         {
            r = ctx.bounds;
         });
         return r;
      }

      // The bounds of a cell, as drawn.
      rect cell(std::size_t i)
      {
         rect r;
         tv.view_.in_context_do(*cells[i], [&](context const& ctx)
         {
            r = ctx.bounds;
         });
         return r;
      }

      // The bounds of a row of the flow.
      rect row(std::size_t i)
      {
         rect r;
         tv.view_.in_context_do(*flow_, [&](context const& ctx)
         {
            r = flow_->bounds_of(ctx, i);
         });
         return r;
      }

      point left_of(std::size_t i)
      {
         return {cell(i).left + 2, cell(i).top + cell_h / 2};
      }

      point right_of(std::size_t i)
      {
         return {cell(i).right - 2, cell(i).top + cell_h / 2};
      }

      // Hover a file drag at `p` and draw: sets the insertion position.
      // The drag enters on the first cell, then the cursor goes to `p`.
      int hover(point p)
      {
         if (!cells.empty())
         {
            auto in = center_point(cell(0));
            headless::cursor_pos(tv.view_, in);
            tv.view_.track_drop({files, in}, cursor_tracking::entering);
            tv.draw();
         }
         headless::cursor_pos(tv.view_, p);
         tv.draw();
         return di->insertion_pos();
      }

      // Drag cell `from` to `to` and let go.
      void drag(std::size_t from, point to)
      {
         auto at = center_point(cell(from));
         tv.view_.click(left(at, true));
         wait(tv.view_, 300ms);
         headless::cursor_pos(tv.view_, to);
         tv.view_.drag(left(to, true));
         wait(tv.view_);
         tv.draw();
         tv.view_.click(left(to, false));
         wait(tv.view_);
         tv.draw();
      }

      void click(std::size_t i, int mods = 0)
      {
         auto b = left(center_point(cell(i)), true);
         b.modifiers = mods;
         tv.view_.click(b);
         b.down = false;
         tv.view_.click(b);
         wait(tv.view_);
      }

      // The cells whose own selected flag is set.
      std::vector<std::size_t> selected_cells() const
      {
         std::vector<std::size_t> r;
         for (std::size_t i = 0; i != cells.size(); ++i)
         {
            if (cells[i]->is_selected())
               r.push_back(i);
         }
         return r;
      }

      test_view                        tv;
      flow_composite                   items;
      std::vector<std::shared_ptr<cell_type>> cells;
      std::shared_ptr<flow_element>    flow_;
      std::shared_ptr<drop_inserter_element> di;
      selection_list_element*          s = nullptr;
      composite_base*                  c = nullptr;
      payload files{{"text/uri-list", std::string{"file:///tmp/a.jpg"}}};
   };

   using sel = std::vector<std::size_t>;
}

TEST_CASE("flow drop inserter: the layout", "[flow_drag_and_drop]")
{
   // Seven cells, three to a row: rows [0 1 2], [3 4 5], [6].
   fixture f{7};
   CHECK(f.flow_->size() == 3);
   CHECK(f.cell(0).top == f.cell(2).top);
   CHECK(f.cell(3).top == f.cell(0).bottom);
   CHECK(f.cell(3).left == f.cell(0).left);
   CHECK(f.cell(6).top == f.cell(3).bottom);
   CHECK(f.row(1).top == f.cell(3).top);
   CHECK(f.row(1).bottom == f.cell(3).bottom);
}

TEST_CASE("flow drop inserter: rows kept while the lines break the same"
 , "[flow_drag_and_drop]")
{
   // A layout that breaks the lines where they were keeps the rows, and
   // with them a press, the focus or a drag under way.
   fixture f{7};
   std::vector<element_ptr>& rows = *f.flow_;
   auto row0 = rows[0];
   f.relayout();
   CHECK(rows[0] == row0);
   f.items.reflow();
   f.relayout();
   CHECK(rows[0] == row0);

   // Breaking elsewhere makes new rows.
   f.tv.view_.content(
      align_left_top(hsize(110, hold(f.di))), box(bkd_color));
   f.relayout();
   CHECK(f.flow_->size() == 4);
   CHECK(rows[0] != row0);
}

TEST_CASE("flow drop inserter: the composite is the rows"
 , "[flow_drag_and_drop]")
{
   // The selection list and the inserter find the flow, a composite of
   // rows; the items, in the container, are their indices.
   fixture f{7};
   CHECK(f.c == f.flow_.get());
   CHECK(f.c->size() == 3);
   CHECK(&f.c->items() == static_cast<storage*>(&f.items));
}

namespace
{
   composite_base::insertion insertion(fixture& f, point p)
   {
      composite_base::insertion ins;
      f.tv.view_.in_context_do(*f.flow_, [&](context const& ctx)
      {
         ins = f.flow_->insertion_at(ctx, p);
      });
      return ins;
   }

   // A vertical line down the left or right edge of a cell.
   void check_line(composite_base::insertion const& ins, rect r, bool right)
   {
      auto x = right? r.right : r.left;
      CHECK(ins.from == point{x, r.top});
      CHECK(ins.to == point{x, r.bottom});
   }
}

TEST_CASE("flow drop inserter: insertion in a row", "[flow_drag_and_drop]")
{
   // Rows [0 1 2], [3 4 5], [6].
   fixture f{7};
   auto mid = [&](std::size_t i) { return center_point(f.cell(i)); };

   // The first item of a row: before it is its index, at its left.
   auto a = insertion(f, f.left_of(3));
   CHECK(a.index == 3);
   check_line(a, f.cell(3), false);

   // After it, the next index, at its right.
   auto b = insertion(f, f.right_of(3));
   CHECK(b.index == 4);
   check_line(b, f.cell(3), true);

   // The last item of a row: before it, then after it, which is the
   // next row's first index, drawn at the end of this row.
   auto c = insertion(f, f.left_of(5));
   CHECK(c.index == 5);
   check_line(c, f.cell(5), false);
   auto d = insertion(f, f.right_of(5));
   CHECK(d.index == 6);
   check_line(d, f.cell(5), true);

   // The middle itself is after, as in a list.
   CHECK(insertion(f, {mid(4).x - 1, mid(4).y}).index == 4);
   CHECK(insertion(f, mid(4)).index == 5);

   // The cursor's y within the row does not matter.
   CHECK(insertion(f, {f.left_of(4).x, f.cell(4).top + 1}).index == 4);
   CHECK(insertion(f, {f.left_of(4).x, f.cell(4).bottom - 1}).index == 4);
}

TEST_CASE("flow drop inserter: insertion between and beyond rows"
 , "[flow_drag_and_drop]")
{
   // Rows [0 1 2], [3 4 5], [6].
   fixture f{7};
   auto L = f.flow_bounds();

   // On the edge between two rows: the lower row.
   auto a = insertion(f, {f.left_of(4).x, f.row(1).top});
   CHECK(a.index == 4);
   check_line(a, f.cell(4), false);
   CHECK(insertion(f, {f.right_of(1).x, f.row(0).bottom}).index == 5);

   // Left of the items, in the inserter's margin: the row's first.
   auto b = insertion(f, {L.left - 5, f.left_of(4).y});
   CHECK(b.index == 3);
   check_line(b, f.row(1), false);

   // Above the first row: the first row, by x; below the last row:
   // the last row, by x.
   CHECK(insertion(f, {f.left_of(1).x, L.top - 5}).index == 1);
   CHECK(insertion(f, {f.right_of(1).x, L.top - 5}).index == 2);
   CHECK(insertion(f, {f.left_of(6).x, L.bottom + 5}).index == 6);

   // After the very last item: the number of items, at its right.
   auto c = insertion(f, f.right_of(6));
   CHECK(c.index == 7);
   check_line(c, f.cell(6), true);
   CHECK(insertion(f, {f.right_of(6).x, L.bottom + 5}).index == 7);
}

TEST_CASE("flow drop inserter: insertion past the end of a row"
 , "[flow_drag_and_drop]")
{
   // Five cells of 40 in 130, then two of 60: rows [0 1 2], [3 4].
   // Row 1 is not full: past its last item is after it.
   test_view tv{extent{300, 300}};
   headless::open(tv.view_);
   flow_composite items;
   for (int i = 0; i != 5; ++i)
   {
      float w = i < 3? 40 : 60;
      items.push_back(share(fixed_size({w, cell_h}, box(cell_color))));
   }
   auto f = share(flow(items));
   tv.view_.content(align_left_top(hsize(130, hold(f))), box(bkd_color));
   tv.view_.layout();
   tv.draw();
   wait(tv.view_);
   tv.view_.layout();
   tv.draw();
   REQUIRE(f->size() == 2);

   composite_base::insertion ins;
   rect row, last;
   tv.view_.in_context_do(*f, [&](context const& ctx)
   {
      row = f->bounds_of(ctx, 1);
      last = f->item_bounds(ctx, 4);
      ins = f->insertion_at(ctx, {last.right + 5, row.top + 5});
   });
   REQUIRE(last.right + 5 < row.right);
   CHECK(ins.index == 5);
   CHECK(ins.from == point{last.right, row.top});
   CHECK(ins.to == point{last.right, row.bottom});
}

TEST_CASE("flow drop inserter: insertion in an empty flow"
 , "[flow_drag_and_drop]")
{
   fixture f{0};
   auto L = f.flow_bounds();
   auto ins = insertion(f, {L.left + 2, L.top + 2});
   CHECK(ins.index == 0);
   CHECK(ins.from == point{L.left, L.top});
   CHECK(ins.to == point{L.left, L.bottom});
}

TEST_CASE("flow drop inserter: item bounds", "[flow_drag_and_drop]")
{
   fixture f{7};
   f.tv.view_.in_context_do(*f.flow_, [&](context const& ctx)
   {
      for (std::size_t i = 0; i != 7; ++i)
         CHECK(f.flow_->item_bounds(ctx, i) == f.cell(i));
      CHECK(f.flow_->item_bounds(ctx, 7) == rect{});
   });
}

TEST_CASE("flow drop inserter: the insertion position and line"
 , "[flow_drag_and_drop]")
{
   fixture f{7};
   CHECK(f.hover(f.left_of(4)) == 4);
   CHECK(f.hover(f.right_of(4)) == 5);
   CHECK(f.hover(f.right_of(2)) == 3);
   CHECK(f.hover(f.left_of(3)) == 3);
   CHECK(f.hover(f.right_of(6)) == 7);

#if !defined(ARTIST_RECORDING)
   // The line is vertical, at the cell's edge, down its row.
   auto pixels = [&]
   {
      auto px = reinterpret_cast<std::uint8_t const*>(f.tv.img.pixels());
      return std::vector<std::uint8_t>(
         px, px + 4 * std::size_t(f.tv.img.bitmap_size().x)
            * std::size_t(f.tv.img.bitmap_size().y));
   };
   f.tv.view_.track_drop({f.files, {0, 0}}, cursor_tracking::leaving);
   f.tv.draw();
   auto plain = pixels();
   f.hover(f.left_of(4));
   auto now = pixels();
   int minx = 1 << 20, maxx = -1, miny = 1 << 20, maxy = -1;
   int w = int(f.tv.img.bitmap_size().x);
   for (std::size_t i = 0; i != plain.size(); i += 4)
   {
      if (!std::equal(plain.begin()+i, plain.begin()+i+4, now.begin()+i))
      {
         int px = int(i / 4) % w, py = int(i / 4) / w;
         minx = std::min(minx, px);
         maxx = std::max(maxx, px);
         miny = std::min(miny, py);
         maxy = std::max(maxy, py);
      }
   }
   auto r = f.cell(4);
   REQUIRE(maxx >= 0);
   CHECK(minx >= int(r.left) - 2);
   CHECK(maxx <= int(r.left) + 2);
   CHECK(miny == int(r.top));
   CHECK(maxy == int(r.bottom) - 1);
#endif
}

namespace
{
   // Seven cells, and the selections the inserter reports.
   struct select_record : fixture
   {
      select_record()
       : fixture{7}
      {
         di->on_select = [this](sel const& ix, std::size_t latest)
         {
            selections.push_back(ix);
            latests.push_back(latest);
         };
      }

      bool key(key_code k, int mods = 0)
      {
         return tv.view_.key(key_info{k, key_action::press, mods});
      }

      std::vector<sel>           selections;
      std::vector<std::size_t>   latests;
   };
}

TEST_CASE("flow drop inserter: clicks select items", "[flow_drag_and_drop]")
{
   // A click selects the item, by its index in the container.
   select_record f;
   f.click(4);
   CHECK(f.selected_cells() == sel{4});
   CHECK(f.s->get_selection() == sel{4});
   CHECK(f.s->get_select_start() == 4);
   CHECK(f.s->get_select_end() == 4);
   REQUIRE(!f.selections.empty());
   CHECK(f.selections.back() == sel{4});
   CHECK(f.latests.back() == 4);

   // Shift-click extends it, across rows, back to the first row.
   f.click(1, mod_shift);
   CHECK(f.selected_cells() == sel{1, 2, 3, 4});
   CHECK(f.selections.back() == sel{1, 2, 3, 4});
   CHECK(f.latests.back() == 1);

   // And forward, to the last row. A click on a selected item keeps
   // the selection, as in a list, so clear it first.
   f.s->select_none();
   f.click(2);
   f.click(6, mod_shift);
   CHECK(f.selected_cells() == sel{2, 3, 4, 5, 6});

   // Action-click toggles one item.
   f.click(4, mod_action);
   CHECK(f.selected_cells() == sel{2, 3, 5, 6});
}

TEST_CASE("flow drop inserter: keys select items", "[flow_drag_and_drop]")
{
   // Select all: every item, the latest is the last item.
   select_record f;
   f.click(2);
   CHECK(f.key(key_code::a, mod_action));
   REQUIRE(!f.selections.empty());
   CHECK(f.selections.back() == sel{0, 1, 2, 3, 4, 5, 6});
   CHECK(f.latests.back() == 6);

   // The arrows move to the next and previous item, across rows.
   f.s->select_none();
   f.click(5);
   CHECK(f.key(key_code::down));
   CHECK(f.selected_cells() == sel{6});
   CHECK(f.latests.back() == 6);
   CHECK(f.key(key_code::up));
   CHECK(f.key(key_code::up));
   CHECK(f.selected_cells() == sel{4});

   // set_selection takes item indices too.
   f.s->set_selection({0, 6});
   CHECK(f.selected_cells() == sel{0, 6});
}

namespace
{
   // Move through the inserter's callback, as an application does: the
   // container in the same order as the data, then reflow.
   struct mover
   {
      mover(fixture& f_, std::string data_)
       : f{f_}
       , data{std::move(data_)}
      {
         f.di->on_move = [this](std::size_t p, sel const& ix)
         {
            pos = p;
            indices = ix;
            ++calls;
            move_indices(f.items, p, ix);
            std::vector<char> d{data.begin(), data.end()};
            move_indices(d, p, ix);
            data.assign(d.begin(), d.end());
            f.items.reflow();
         };
      }

      // The order of the cells in the container, as the data says.
      bool in_order() const
      {
         std::string const all = "abcdefg";
         for (std::size_t i = 0; i != data.size(); ++i)
         {
            if (f.items[i] != f.cells[all.find(data[i])])
               return false;
         }
         return true;
      }

      fixture&                   f;
      std::string                data;
      std::size_t                pos = 0;
      sel                        indices;
      int                        calls = 0;
   };
}

TEST_CASE("flow drop inserter: moving one item down a row"
 , "[flow_drag_and_drop]")
{
   fixture f{7};
   mover m{f, "abcdefg"};
   f.click(0);
   f.drag(0, f.right_of(4));
   f.relayout();
   CHECK(m.calls == 1);
   CHECK(m.pos == 5);
   CHECK(m.indices == sel{0});
   CHECK(m.data == "bcdeafg");
   CHECK(m.in_order());
   CHECK(f.s->get_selection() == sel{4});
   CHECK(f.s->get_select_start() == 4);
   CHECK(f.s->get_select_end() == 4);
   CHECK(f.di->insertion_pos() == -1);
   CHECK(!f.di->is_tracking());
}

TEST_CASE("flow drop inserter: moving several items to the last row"
 , "[flow_drag_and_drop]")
{
   fixture f{7};
   mover m{f, "abcdefg"};
   f.click(1);
   f.click(2, mod_shift);
   f.drag(2, f.left_of(6));
   f.relayout();
   CHECK(m.pos == 6);
   CHECK(m.indices == sel{1, 2});
   CHECK(m.data == "adefbcg");
   CHECK(m.in_order());
   CHECK(f.s->get_selection() == sel{4, 5});
   CHECK(f.s->get_select_start() == 4);
   CHECK(f.s->get_select_end() == 5);
}

TEST_CASE("flow drop inserter: moving several items up two rows"
 , "[flow_drag_and_drop]")
{
   fixture f{7};
   mover m{f, "abcdefg"};
   f.click(5);
   f.click(6, mod_shift);
   f.drag(6, f.left_of(1));
   f.relayout();
   CHECK(m.pos == 1);
   CHECK(m.indices == sel{5, 6});
   CHECK(m.data == "afgbcde");
   CHECK(m.in_order());
   CHECK(f.s->get_selection() == sel{1, 2});

   // The rows follow the new order.
   CHECK(f.cell(5).top == f.cell(0).top);
   CHECK(f.cell(6).top == f.cell(0).top);
   CHECK(f.cell(4).top == f.cell(3).bottom);
}

TEST_CASE("flow drop inserter: moving to the end of a row, not the last"
 , "[flow_drag_and_drop]")
{
   fixture f{7};
   mover m{f, "abcdefg"};
   f.click(6);
   f.drag(6, f.right_of(2));
   f.relayout();
   CHECK(m.pos == 3);
   CHECK(m.data == "abcgdef");
   CHECK(m.in_order());
   CHECK(f.s->get_selection() == sel{3});
}

TEST_CASE("flow drop inserter: move passes an item position"
 , "[flow_drag_and_drop]")
{
   fixture f{7};
   mover m{f, "abcdefg"};
   CHECK(f.hover(f.right_of(4)) == 5);
   f.s->set_selection({0});
   f.di->move({0});
   CHECK(m.pos == 5);
   CHECK(m.indices == sel{0});
   CHECK(m.data == "bcdeafg");
   CHECK(f.s->get_select_start() == 4);
}

TEST_CASE("flow drop inserter: erase", "[flow_drag_and_drop]")
{
   fixture f{7};
   std::vector<sel> erased;
   f.di->on_erase = [&](sel const& ix)
   {
      erased.push_back(ix);
      erase_indices(f.items, ix);
   };

   // Delete erases the selection, in item indices, across rows.
   f.click(2);
   f.click(4, mod_shift);
   REQUIRE(f.s->get_selection() == sel{2, 3, 4});
   CHECK(f.tv.view_.key(key_info{key_code::_delete, key_action::press, 0}));
   REQUIRE(erased.size() == 1);
   CHECK(erased.back() == sel{2, 3, 4});
   CHECK(f.items.size() == 4);
   CHECK(f.items[2] == f.cells[5]);
   CHECK(f.s->get_selection().empty());
   CHECK(f.s->get_select_end() == -1);

   // The focus was on an erased item: it is let go.
   CHECK(f.flow_->focus_index() == -1);

   // The rows follow: [0 1 5], [6].
   f.relayout();
   CHECK(f.flow_->size() == 2);
   CHECK(f.cell(5).top == f.cell(0).top);
   CHECK(f.cell(6).top == f.cell(0).bottom);

   // With nothing selected, delete does nothing.
   CHECK(!f.tv.view_.key(key_info{key_code::_delete, key_action::press, 0}));
   CHECK(erased.size() == 1);

   // erase itself.
   f.di->erase({0});
   CHECK(erased.back() == sel{0});
   CHECK(f.items.size() == 3);
}

#endif // headless
