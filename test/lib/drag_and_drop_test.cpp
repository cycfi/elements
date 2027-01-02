/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Drag and drop: the drop box and receiver; the inserter's insertion
   position and line, drop, move, erase, select, and its keys. The cursor
   is placed through the headless host, so the inserter cases run there.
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
   auto constexpr cell_w = 60.0f;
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

   // The bounding box of the pixels that differ between two images.
   struct changed
   {
      bool any = false;
      int left = 0, top = 0, right = 0, bottom = 0;   // inclusive
   };

   changed diff(
      std::vector<std::uint8_t> const& a
    , cycfi::artist::image const& img)
   {
      changed r;
      int w = int(img.bitmap_size().x);
      int h = int(img.bitmap_size().y);
      auto p = reinterpret_cast<std::uint8_t const*>(img.pixels());
      for (int y = 0; y != h; ++y)
      {
         for (int x = 0; x != w; ++x)
         {
            auto i = 4 * (y * w + x);
            if (!std::equal(p + i, p + i + 4, a.begin() + i))
            {
               if (!r.any)
                  r = {true, x, y, x, y};
               r.left = std::min(r.left, x);
               r.right = std::max(r.right, x);
               r.top = std::min(r.top, y);
               r.bottom = std::max(r.bottom, y);
            }
         }
      }
      return r;
   }

   // A vertical list of `n` cells, 60x20 each, in a drop inserter with a
   // 10 pixel margin (15 at the bottom) inside the inserter, so the
   // cursor can be over the inserter but off the cells.
   struct fixture
   {
      explicit fixture(std::size_t n)
       : tv{extent{200, 200}}
       , count{n}
      {
         headless::open(tv.view_);
         auto cp = basic_vcell_composer(n,
            [](std::size_t)
            {
               return share(draggable(
                  fixed_size({cell_w, cell_h}, box(cell_color))));
            });
         list_ = share(vlist(cp, false));
         di = share(drop_inserter(
            margin({10, 10, 15, 10}, hold(list_)), {"text/uri-list"}));
         tv.view_.content(align_left_top(hold(di)), box(bkd_color));
         tv.view_.layout();
         tv.draw();
         s = find_subject<selection_list_element*>(di.get());
         c = find_subject<composite_base*>(s);
         REQUIRE(s);
         REQUIRE(c);
         tv.view_.in_context_do(*c, [&](context const& ctx)
         {
            list_bounds = ctx.bounds;
         });
      }

      rect row(std::size_t i)
      {
         rect r;
         tv.view_.in_context_do(*c, [&](context const& ctx)
         {
            r = c->bounds_of(ctx, i);
         });
         return r;
      }

      // Hover a file drag at `p` and draw: sets the insertion position.
      // The view starts tracking only over a cell, so the drag enters
      // on the first one and then moves to `p`, where the view sends
      // nothing more, as when the cursor is between events.
      int hover(point p)
      {
         if (count)
         {
            auto in = center_point(row(0));
            headless::cursor_pos(tv.view_, in);
            tv.view_.track_drop({files, in}, cursor_tracking::entering);
            tv.draw();
         }
         headless::cursor_pos(tv.view_, p);
         tv.draw();
         return di->insertion_pos();
      }

      // The same, over a list that has gone empty after the drag began.
      int hover_emptied(point p)
      {
         hover(p);
         list_->erase(indices_of(count));
         count = 0;
         tv.view_.layout();
         tv.draw();
         return di->insertion_pos();
      }

      static std::vector<std::size_t> indices_of(std::size_t n)
      {
         std::vector<std::size_t> ix;
         for (std::size_t i = 0; i != n; ++i)
            ix.push_back(i);
         return ix;
      }

      // The pixels that hovering at `p` added over the plain drawing.
      changed line_at(point p)
      {
         tv.view_.track_drop({files, p}, cursor_tracking::leaving);
         tv.draw();
         return line_after(p);
      }

      changed line_after(point p)
      {
         auto px = reinterpret_cast<std::uint8_t const*>(tv.img.pixels());
         std::vector<std::uint8_t> plain(
            px, px + 4 * std::size_t(tv.img.bitmap_size().x)
            * std::size_t(tv.img.bitmap_size().y));
         hover(p);
         return diff(plain, tv.img);
      }

      // Drag the selected cell `from` to `to` and let go.
      void drag(std::size_t from, point to)
      {
         auto at = center_point(row(from));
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

      void select(int start, int end)
      {
         std::vector<std::size_t> ix;
         for (int i = start; i <= end; ++i)
            ix.push_back(i);
         s->set_selection(ix);
         s->update_selection(start, end);
      }

      point above(std::size_t i) { return {30, row(i).top + 2}; }
      point below(std::size_t i) { return {30, row(i).bottom - 2}; }

      test_view                        tv;
      std::size_t                      count;
      std::shared_ptr<vlist>           list_;
      std::shared_ptr<drop_inserter_element> di;
      selection_list_element*          s = nullptr;
      composite_base*                  c = nullptr;
      rect                             list_bounds;
      payload files{{"text/uri-list", std::string{"file:///tmp/a.jpg"}}};
   };

   // Move through the inserter's own callback, as an application does.
   struct movement
   {
      std::size_t pos = 0;
      std::vector<std::size_t> indices;
      int calls = 0;
   };

   void record_moves(fixture& f, std::vector<char>& items, movement& m)
   {
      f.di->on_move =
         [&](std::size_t pos, std::vector<std::size_t> const& ix)
      {
         m.pos = pos;
         m.indices = ix;
         ++m.calls;
         move_indices(items, pos, ix);
      };
   }

   using sel = std::vector<std::size_t>;
   using items_t = std::vector<char>;
}

TEST_CASE("drop inserter: insertion position over cells", "[drag_and_drop]")
{
   fixture f{4};
   REQUIRE(f.row(1).height() == cell_h);

   // Above the middle of a cell: before it; below: after it.
   CHECK(f.hover(f.above(0)) == 0);
   CHECK(f.hover(f.below(0)) == 1);
   CHECK(f.hover(f.above(2)) == 2);
   CHECK(f.hover(f.below(2)) == 3);
   CHECK(f.hover(f.above(3)) == 3);
   CHECK(f.hover(f.below(3)) == 4);

   // The middle itself falls after (the test is a strict less-than).
   auto mid = center_point(f.row(1));
   CHECK(f.hover({30, mid.y - 1}) == 1);
   CHECK(f.hover({30, mid.y}) == 2);
}

TEST_CASE("drop inserter: insertion position between and beyond cells"
 , "[drag_and_drop]")
{
   fixture f{4};

   // On the shared edge of two cells: the cell found there decides.
   CHECK(f.hover({30, f.row(2).top}) == 2);
   CHECK(f.hover({30, f.row(1).bottom - 0.5f}) == 2);

   // In the margin before the first and after the last cell.
   CHECK(f.hover({30, f.row(0).top - 5}) == 0);
   CHECK(f.hover({30, f.row(3).bottom + 5}) == 4);

   // Left of the list, in the inserter's margin, level with a cell: on
   // no cell, so only "before the first" or "after the last" is
   // possible, and level with a middle cell it is after the last.
   CHECK(f.hover({5, f.above(1).y}) == 4);
   CHECK(f.hover({5, f.below(1).y}) == 4);
   CHECK(f.hover({5, f.row(0).top - 3}) == 0);
}

TEST_CASE("drop inserter: empty list", "[drag_and_drop]")
{
   // Over an empty list the view starts no drag tracking: the list has
   // no cell to be over.
   fixture f{0};
   f.tv.view_.track_drop({f.files, {30, 12}}, cursor_tracking::entering);
   f.tv.draw();
   CHECK(!f.di->is_tracking());
   CHECK(f.di->insertion_pos() == -1);

   // A drag under way when the list goes empty: the position is 0.
   fixture g{3};
   CHECK(g.hover_emptied({30, 12}) == 0);
}

TEST_CASE("drop inserter: no tracking off the cells", "[drag_and_drop]")
{
   // The view tracks a drag only over a cell, not in the inserter's
   // margin around the list.
   fixture f{4};
   f.tv.view_.track_drop({f.files, {30, 5}}, cursor_tracking::entering);
   f.tv.draw();
   CHECK(!f.di->is_tracking());
   CHECK(f.di->insertion_pos() == -1);
}

#if !defined(ARTIST_RECORDING)
TEST_CASE("drop inserter: the insertion line", "[drag_and_drop]")
{
   fixture f{4};
   auto L = f.list_bounds;

   // Over a cell: across the cell's width, at its top or its bottom.
   auto at_top = f.line_at(f.above(1));
   REQUIRE(at_top.any);
   CHECK(at_top.top >= f.row(1).top - 2);
   CHECK(at_top.bottom <= f.row(1).top + 2);
   CHECK(at_top.left == int(f.row(1).left));
   CHECK(at_top.right == int(f.row(1).right) - 1);

   auto at_bottom = f.line_at(f.below(1));
   REQUIRE(at_bottom.any);
   CHECK(at_bottom.top >= f.row(1).bottom - 2);
   CHECK(at_bottom.bottom <= f.row(1).bottom + 2);

   // Before the first: the top of the first; after the last: the bottom
   // of the last, across the list's bounds.
   auto first = f.line_at({30, f.row(0).top - 5});
   REQUIRE(first.any);
   CHECK(first.top >= f.row(0).top - 2);
   CHECK(first.bottom <= f.row(0).top + 2);
   CHECK(first.left == int(L.left));
   CHECK(first.right == int(L.right) - 1);

   auto last = f.line_at({30, f.row(3).bottom + 5});
   REQUIRE(last.any);
   CHECK(last.top >= f.row(3).bottom - 2);
   CHECK(last.bottom <= f.row(3).bottom + 2);
}

TEST_CASE("drop inserter: the insertion line, empty list", "[drag_and_drop]")
{
   // The plain drawing of the same list, emptied with no drag.
   fixture g{3};
   g.list_->erase(fixture::indices_of(3));
   g.tv.view_.layout();
   g.tv.draw();
   auto px = reinterpret_cast<std::uint8_t const*>(g.tv.img.pixels());
   std::vector<std::uint8_t> plain(
      px, px + 4 * std::size_t(g.tv.img.bitmap_size().x)
         * std::size_t(g.tv.img.bitmap_size().y));

   fixture f{3};
   f.hover_emptied({30, 12});
   auto line = diff(plain, f.tv.img);
   f.tv.view_.in_context_do(*f.c, [&](context const& ctx)
   {
      f.list_bounds = ctx.bounds;
   });
   auto L = f.list_bounds;
   REQUIRE(line.any);
   CHECK(line.top >= L.top - 2);
   CHECK(line.bottom <= L.top + 2);
   CHECK(line.left == int(L.left));
   CHECK(line.right == int(L.right) - 1);
}
#endif

TEST_CASE("drop inserter: tracking and drop", "[drag_and_drop]")
{
   fixture f{4};
   std::vector<std::size_t> ixs;
   int calls = 0;
   f.di->on_paste = [&](drop_info const& info, std::size_t ix)
   {
      ++calls;
      ixs.push_back(ix);
      return contains_filepaths(info.data);
   };

   // No position until a drag hovers.
   CHECK(f.di->insertion_pos() == -1);
   CHECK(!f.di->is_tracking());
   CHECK(!f.tv.view_.drop({f.files, f.below(1)}));
   CHECK(calls == 0);

   // Hovering sets it; leaving puts it back to none.
   CHECK(f.hover(f.below(1)) == 2);
   CHECK(f.di->is_tracking());
   f.tv.view_.track_drop({f.files, f.below(1)}, cursor_tracking::leaving);
   CHECK(f.di->insertion_pos() == -1);
   CHECK(!f.di->is_tracking());
   CHECK(!f.tv.view_.drop({f.files, f.below(1)}));
   CHECK(calls == 0);

   // Dropping passes the position to on_paste, then clears it.
   f.hover(f.above(3));
   CHECK(f.tv.view_.drop({f.files, f.above(3)}));
   CHECK(ixs == std::vector<std::size_t>{3});
   CHECK(f.di->insertion_pos() == -1);
   CHECK(!f.di->is_tracking());

   // The drop's result is on_paste's.
   f.di->on_paste = [&](drop_info const&, std::size_t) { return false; };
   f.hover(f.above(0));
   CHECK(!f.tv.view_.drop({f.files, f.above(0)}));
   CHECK(f.di->insertion_pos() == -1);

   // A payload of another type is not tracked and gets no position.
   payload text{{"text/plain", std::string{"hello"}}};
   f.tv.view_.track_drop({text, f.above(0)}, cursor_tracking::entering);
   f.tv.draw();
   CHECK(!f.di->is_tracking());
   CHECK(f.di->insertion_pos() == -1);
}

TEST_CASE("drop inserter: types", "[drag_and_drop]")
{
   fixture f{2};
   CHECK(f.di->drop_types() == mime_types{"text/uri-list"});
   CHECK(f.di->accepts({f.files, {0, 0}}));
   payload text{{"text/plain", std::string{"hello"}}};
   CHECK(!f.di->accepts({text, {0, 0}}));
}

TEST_CASE("drop inserter: moving one item, down", "[drag_and_drop]")
{
   fixture f{5};
   items_t items = {'a', 'b', 'c', 'd', 'e'};
   movement m;
   record_moves(f, items, m);
   f.select(0, 0);
   f.drag(0, f.below(3));
   CHECK(m.calls == 1);
   CHECK(m.pos == 4);
   CHECK(m.indices == sel{0});
   CHECK(items == items_t{'b', 'c', 'd', 'a', 'e'});
   // The position drops by one for the item before it.
   CHECK(f.s->get_selection() == sel{3});
   CHECK(f.s->get_select_start() == 3);
   CHECK(f.s->get_select_end() == 3);
   CHECK(f.di->insertion_pos() == -1);
}

TEST_CASE("drop inserter: moving one item, up", "[drag_and_drop]")
{
   fixture f{5};
   items_t items = {'a', 'b', 'c', 'd', 'e'};
   movement m;
   record_moves(f, items, m);
   f.select(3, 3);
   f.drag(3, f.above(1));
   CHECK(m.calls == 1);
   CHECK(m.pos == 1);
   CHECK(m.indices == sel{3});
   CHECK(items == items_t{'a', 'd', 'b', 'c', 'e'});
   CHECK(f.s->get_selection() == sel{1});
   CHECK(f.s->get_select_start() == 1);
   CHECK(f.s->get_select_end() == 1);
}

TEST_CASE("drop inserter: moving one item, to the end and to the start"
 , "[drag_and_drop]")
{
   fixture f{5};
   items_t items = {'a', 'b', 'c', 'd', 'e'};
   movement m;
   record_moves(f, items, m);
   f.select(1, 1);
   f.drag(1, f.below(4));
   CHECK(m.pos == 5);
   CHECK(items == items_t{'a', 'c', 'd', 'e', 'b'});
   CHECK(f.s->get_selection() == sel{4});
   f.select(4, 4);
   f.drag(4, f.above(0));
   CHECK(m.pos == 0);
   CHECK(items == items_t{'b', 'a', 'c', 'd', 'e'});
   CHECK(f.s->get_selection() == sel{0});
}

TEST_CASE("drop inserter: moving one item, released off the cells: no move"
 , "[drag_and_drop]")
{
   // The view tracks a drag only over a cell, so there is no
   // insertion position past the last cell.
   fixture f{5};
   items_t items = {'a', 'b', 'c', 'd', 'e'};
   movement m;
   record_moves(f, items, m);
   f.select(1, 1);
   f.drag(1, {30, f.row(4).bottom + 5});
   CHECK(m.calls == 0);
   CHECK(items == items_t{'a', 'b', 'c', 'd', 'e'});
   CHECK(f.di->insertion_pos() == -1);
}

TEST_CASE("drop inserter: moving several items, down", "[drag_and_drop]")
{
   fixture f{5};
   items_t items = {'a', 'b', 'c', 'd', 'e'};
   movement m;
   record_moves(f, items, m);
   f.select(0, 1);
   f.drag(1, f.below(3));
   CHECK(m.pos == 4);
   CHECK(m.indices == sel{0, 1});
   CHECK(items == items_t{'c', 'd', 'a', 'b', 'e'});
   // Both items lie before the position: it drops by two.
   CHECK(f.s->get_selection() == sel{2, 3});
   CHECK(f.s->get_select_start() == 2);
   CHECK(f.s->get_select_end() == 3);
}

TEST_CASE("drop inserter: moving several items, up", "[drag_and_drop]")
{
   fixture f{5};
   items_t items = {'a', 'b', 'c', 'd', 'e'};
   movement m;
   record_moves(f, items, m);
   f.select(3, 4);
   f.drag(4, f.above(1));
   CHECK(m.pos == 1);
   CHECK(m.indices == sel{3, 4});
   CHECK(items == items_t{'a', 'd', 'e', 'b', 'c'});
   CHECK(f.s->get_selection() == sel{1, 2});
   CHECK(f.s->get_select_start() == 1);
   CHECK(f.s->get_select_end() == 2);
}

TEST_CASE("drop inserter: moving several items, around the position"
 , "[drag_and_drop]")
{
   // One selected item before the position, one after: only the
   // one before it adjusts the position.
   fixture f{6};
   items_t items = {'a', 'b', 'c', 'd', 'e', 'f'};
   movement m;
   record_moves(f, items, m);
   f.select(1, 4);
   f.s->set_selection({1, 4});
   f.drag(4, f.above(3));
   CHECK(m.pos == 3);
   CHECK(m.indices == sel{1, 4});
   CHECK(items == items_t{'a', 'c', 'b', 'e', 'd', 'f'});
   CHECK(f.s->get_selection() == sel{2, 3});
}

TEST_CASE("drop inserter: escape ends a drag with no move"
   , "[drag_and_drop]")
{
   fixture f{4};
   std::vector<char> items = {'a', 'b', 'c', 'd'};
   movement m;
   record_moves(f, items, m);
   f.select(0, 0);
   auto at = center_point(f.row(0));
   f.tv.view_.click(left(at, true));
   wait(f.tv.view_, 300ms);
   auto to = f.below(2);
   headless::cursor_pos(f.tv.view_, to);
   f.tv.view_.drag(left(to, true));
   wait(f.tv.view_);
   f.tv.draw();
   CHECK(f.di->insertion_pos() == 3);
   f.tv.view_.key(key_info{key_code::escape, key_action::press, 0});
   wait(f.tv.view_);
   f.tv.view_.click(left(to, false));
   wait(f.tv.view_);
   CHECK(m.calls == 0);
   CHECK(items == std::vector<char>{'a', 'b', 'c', 'd'});
   CHECK(f.di->insertion_pos() == -1);
}

namespace
{
   // Five cells, and what the inserter reports as they are selected and
   // erased.
   struct edit_record : fixture
   {
      edit_record()
       : fixture{5}
      {
         di->on_select = [this](sel const& ix, std::size_t latest)
         {
            selections.push_back(ix);
            latests.push_back(latest);
         };
         di->on_erase = [this](sel const& ix)
         {
            erased.push_back(ix);
            erase_indices(items, ix);
         };
      }

      void click_cell(std::size_t i, int mods = 0)
      {
         auto b = left(center_point(row(i)), true);
         b.modifiers = mods;
         tv.view_.click(b);
         b.down = false;
         tv.view_.click(b);
         wait(tv.view_);
      }

      bool key(key_code k, int mods = 0)
      {
         return tv.view_.key(key_info{k, key_action::press, mods});
      }

      items_t                    items = {'a', 'b', 'c', 'd', 'e'};
      std::vector<sel>           selections;
      std::vector<std::size_t>   latests;
      std::vector<sel>           erased;
   };
}

TEST_CASE("drop inserter: a click selects, a shift-click extends"
 , "[drag_and_drop]")
{
   edit_record f;
   f.click_cell(1);
   REQUIRE(!f.selections.empty());
   CHECK(f.selections.back() == sel{1});
   CHECK(f.latests.back() == 1);

   f.click_cell(3, mod_shift);
   CHECK(f.selections.back() == sel{1, 2, 3});
   CHECK(f.latests.back() == 3);
}

TEST_CASE("drop inserter: select all and the down arrow are reported"
 , "[drag_and_drop]")
{
   edit_record f;
   f.click_cell(1);
   f.selections.clear();
   CHECK(f.key(key_code::a, mod_action));
   REQUIRE(!f.selections.empty());
   CHECK(f.selections.back() == sel{0, 1, 2, 3, 4});
   CHECK(f.latests.back() == 4);

   // Down arrow moves a single selection on.
   f.s->select_none();
   f.click_cell(1);
   CHECK(f.selections.back() == sel{1});
   CHECK(f.key(key_code::down));
   CHECK(f.selections.back() == sel{2});
   CHECK(f.latests.back() == 2);
}

TEST_CASE("drop inserter: backspace erases the selection"
 , "[drag_and_drop]")
{
   // Like delete, and it clears the selection.
   edit_record f;
   f.click_cell(2);
   CHECK(f.key(key_code::backspace));
   REQUIRE(f.erased.size() == 1);
   CHECK(f.erased.back() == sel{2});
   CHECK(f.items == items_t{'a', 'b', 'd', 'e'});
   CHECK(f.s->get_selection().empty());

   // With nothing selected, delete does nothing.
   CHECK(!f.key(key_code::_delete));
   CHECK(f.erased.size() == 1);
}

#endif // headless

TEST_CASE("drop box: types and drop", "[drag_and_drop]")
{
   test_view tv{extent{200, 200}};
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
   headless::open(tv.view_);
#endif
   int dropped = 0;
   auto db = share(
      drop_box(box(colors::black), {"text/uri-list", "text/x"}));
   db->on_drop = [&](drop_info const&) { ++dropped; return true; };
   tv.view_.content(hold(db));
   tv.view_.layout();
   tv.draw();

   CHECK(db->drop_types() == mime_types{"text/uri-list", "text/x"});
   payload one{{"text/x", std::string{"1"}}};
   payload other{{"text/y", std::string{"1"}}};
   CHECK(db->accepts({one, {1, 1}}));
   CHECK(!db->accepts({other, {1, 1}}));

   // The default on_drop refuses.
   auto plain = share(drop_box(box(colors::black), {"text/x"}));
   tv.view_.content(hold(plain));
   tv.view_.layout();
   tv.draw();
   tv.view_.track_drop({one, {100, 100}}, cursor_tracking::entering);
   CHECK(plain->is_tracking());
   CHECK(!tv.view_.drop({one, {100, 100}}));
   CHECK(!plain->is_tracking());
}
