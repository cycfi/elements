/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   The drop inserter's keys, and its edits: copy, cut, paste, and the undo
   and redo of moves, erases and drops, in a list and in a flow; and its
   insertion point, with its clicks, keys and callbacks. The
   application's data is a string of one-letter names, saved and dropped
   as newline separated "text/plain". The cursor is placed and keys are
   sent through the headless host, so these cases run there.
=============================================================================*/
#include "test_support.hpp"
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace cycfi::elements;
using namespace cycfi::elements::test;
using namespace std::chrono_literals;

namespace
{
   using sel = std::vector<std::size_t>;
}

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

   // A press and release at `p`.
   void click_at(
      view& v, point p, int mods = 0
    , mouse_button::what state = mouse_button::left, int clicks = 1)
   {
      auto b = left(p, true);
      b.modifiers = mods;
      b.state = state;
      b.num_clicks = clicks;
      v.click(b);
      b.down = false;
      v.click(b);
   }

   void wait(view& v, std::chrono::milliseconds t = 1ms)
   {
      std::this_thread::sleep_for(t);
      v.poll();
   }

   key_info press(key_code k, int mods = 0)
   {
      return key_info{k, key_action::press, mods};
   }

   // What the application keeps: the names, and the calls it got.
   struct app_data
   {
      std::string names;
      std::vector<sel> erased;
      std::vector<std::size_t> dropped;
      std::vector<std::pair<std::size_t, sel>> moved;
      std::vector<sel> saved;
      std::vector<sel> selected;
      std::vector<int> placed;
      std::vector<std::pair<std::size_t, point>> context;
      std::vector<std::size_t> activated;
   };

   // The insertion point's callbacks, recording each call.
   void record(drop_inserter_element& di, app_data& data)
   {
      di.on_place = [&data](int ix) { data.placed.push_back(ix); };
      di.on_context = [&data](std::size_t ix, point p)
      {
         data.context.push_back({ix, p});
      };
      di.on_activate = [&data](std::size_t ix)
      {
         data.activated.push_back(ix);
      };
   }

   // A list of `n` cells, 40x20 each, in a drop inserter with a margin
   // of 10 (15 at the bottom), taking "text/plain".
   struct list_fixture
   {
      // Horizontal: a row of the cells, an hlist.
      explicit list_fixture(std::string names, bool horizontal = false)
       : tv{extent{200, 400}}
       , across{horizontal}
      {
         data.names = std::move(names);
         headless::open(tv.view_);
         auto make = [](std::size_t)
         {
            return share(draggable(
               fixed_size({cell_w, cell_h}, box(cell_color))));
         };
         if (horizontal)
            list_ = share(hlist(
               basic_hcell_composer(data.names.size(), make), false));
         else
            list_ = share(vlist(
               basic_vcell_composer(data.names.size(), make), false));
         di = share(drop_inserter(
            margin({10, 10, 15, 10}, hold(list_)), {"text/plain"}));
         tv.view_.content(align_left_top(hold(di)), box(bkd_color));
         tv.view_.layout();
         tv.draw();
         s = find_subject<selection_list_element*>(di.get());
         c = find_subject<composite_base*>(s);
         REQUIRE(s);
         REQUIRE(c);
         connect();
      }

      // The callbacks, as an application sets them.
      void connect()
      {
         di->on_move = [this](std::size_t pos, sel const& ix)
         {
            data.moved.push_back({pos, ix});
            move_indices(chars, pos, ix);
            data.names.assign(chars.begin(), chars.end());
         };
         di->on_erase = [this](sel const& ix)
         {
            data.erased.push_back(ix);
            erase_indices(chars, ix);
            data.names.assign(chars.begin(), chars.end());
         };
         di->on_paste = [this](drop_info const& info, std::size_t ix)
         {
            if (!contains_plain_text(info.data))
               return false;
            data.dropped.push_back(ix);
            auto text = get_plain_text(info.data);
            std::string add;
            for (char ch : text)
            {
               if (ch != '\n')
                  add.push_back(ch);
            }
            data.names.insert(ix, add);
            chars.assign(data.names.begin(), data.names.end());
            list_->insert(ix, add.size());
            return true;
         };
         di->on_select = [this](sel const& ix, std::size_t)
         {
            data.selected.push_back(ix);
         };
         chars.assign(data.names.begin(), data.names.end());
      }

      // No callbacks of the insertion point: the inserter as it was
      // before it had one.
      void no_insertion_point() { di->on_paste = {}; }

      // A point on gap `i`'s line, a pixel into the cell after it, or
      // the last cell for the end.
      point gap(std::size_t i)
      {
         if (across)
         {
            if (i < size())
               return {row(i).left + 1, row(i).top + cell_h / 2};
            return {row(size()-1).right - 1, row(0).top + cell_h / 2};
         }
         if (i < size())
            return {30, row(i).top + 1};
         return {30, row(size()-1).bottom - 1};
      }

      void click_at(
         point p, int mods = 0
       , mouse_button::what state = mouse_button::left, int clicks = 1)
      {
         ::click_at(tv.view_, p, mods, state, clicks);
         wait(tv.view_);
         draw();
      }

      int caret() const { return di->insertion_point(); }

      rect inserter()
      {
         rect r;
         tv.view_.in_context_do(*di, [&](context const& ctx)
         {
            r = ctx.bounds;
         });
         return r;
      }

      // Save as newline separated names.
      void saves()
      {
         di->on_copy = [this](sel const& ix)
         {
            data.saved.push_back(ix);
            std::string text;
            for (auto i : ix)
            {
               if (!text.empty())
                  text += '\n';
               text += data.names[i];
            }
            return payload{{"text/plain", text}};
         };
      }

      void draw()
      {
         tv.view_.layout();
         tv.draw();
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

      void click(std::size_t i, int mods = 0)
      {
         auto b = left(center_point(row(i)), true);
         b.modifiers = mods;
         tv.view_.click(b);
         b.down = false;
         tv.view_.click(b);
         wait(tv.view_);
      }

      // Select cells `first` to `last`, by clicks.
      void select(std::size_t first, std::size_t last)
      {
         click(first);
         if (last != first)
            click(last, mod_shift);
      }

      bool key(key_code k, int mods = 0)
      {
         bool r = tv.view_.key(press(k, mods));
         draw();
         return r;
      }

      point below(std::size_t i) { return {30, row(i).bottom - 2}; }
      point above(std::size_t i) { return {30, row(i).top + 2}; }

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
         draw();
      }

      // Hover a drag of `pl` at `p`, and drop it there.
      bool drop_at(payload const& pl, point p)
      {
         auto in = center_point(row(0));
         headless::cursor_pos(tv.view_, in);
         tv.view_.track_drop({pl, in}, cursor_tracking::entering);
         tv.draw();
         headless::cursor_pos(tv.view_, p);
         tv.draw();
         bool r = tv.view_.drop({pl, p});
         draw();
         return r;
      }

      bool undo()
      {
         bool r = tv.view_.undo();
         draw();
         return r;
      }

      bool redo()
      {
         bool r = tv.view_.redo();
         draw();
         return r;
      }

      sel selection() const { return s->get_selection(); }
      std::size_t size() const { return c->items().size(); }

      // The selection and its ends.
      bool selected(sel const& ix, int start, int end) const
      {
         return selection() == ix
            && s->get_select_start() == start
            && s->get_select_end() == end;
      }

      // The list has a cell for each name.
      bool in_step() const { return size() == data.names.size(); }

      test_view                        tv;
      bool                             across = false;
      app_data                         data;
      std::vector<char>                chars;
      std::shared_ptr<vlist>           list_;
      std::shared_ptr<drop_inserter_element> di;
      selection_list_element*          s = nullptr;
      composite_base*                  c = nullptr;
   };
}

#endif // headless

////////////////////////////////////////////////////////////////////////////////
// The inverse of a move, for every move of up to seven items
////////////////////////////////////////////////////////////////////////////////
TEST_CASE("drop inserter: the moves that undo a move", "[drop_inserter_undo]")
{
   int cases = 0;
   bool all = true;
   for (std::size_t n = 0; n != 8; ++n)
   {
      std::vector<std::size_t> start(n);
      for (std::size_t i = 0; i != n; ++i)
         start[i] = i;

      for (unsigned bits = 1; bits < (1u << n); ++bits)
      {
         sel ix;
         for (std::size_t i = 0; i != n; ++i)
         {
            if (bits & (1u << i))
               ix.push_back(i);
         }
         for (std::size_t pos = 0; pos <= n; ++pos)
         {
            auto v = start;
            move_indices(v, pos, ix);
            auto moves = detail::inverse_moves(pos, ix);

            // One move at most for each run, and none for a run already
            // in place.
            std::size_t runs = 1;
            for (std::size_t i = 1; i != ix.size(); ++i)
               runs += ix[i] != ix[i-1] + 1;
            if (moves.size() > runs)
               all = false;

            for (auto const& m : moves)
               move_indices(v, m.first, m.second);
            if (v != start)
               all = false;
            ++cases;
         }
      }
   }
   CHECK(all);
   CHECK(cases == 1757);
}

#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)

////////////////////////////////////////////////////////////////////////////////
// The keys: which element takes which
////////////////////////////////////////////////////////////////////////////////
TEST_CASE("drop inserter keys: the cells, the selection list, and the rest"
 , "[drop_inserter_keys]")
{
   list_fixture f{"abcde"};
   f.no_insertion_point();

   // A click on a cell selects it and gives it the focus.
   f.click(1);
   CHECK(f.selection() == sel{1});
   CHECK(f.c->focus_index() == 1);

   // Keys that nothing takes are not consumed.
   CHECK(!f.key(key_code::q));
   CHECK(!f.key(key_code::q, mod_action));
   CHECK(!f.key(key_code::left));

   // The selection list takes the arrows and select-all, and the
   // inserter reports the selection.
   f.data.selected.clear();
   CHECK(f.key(key_code::down));
   CHECK(f.selection() == sel{2});
   CHECK(f.data.selected.back() == sel{2});
   CHECK(f.key(key_code::a, mod_action));
   CHECK(f.selection() == sel{0, 1, 2, 3, 4});
   CHECK(f.data.selected.back() == sel{0, 1, 2, 3, 4});

   // The focused cell takes delete, which erases the selection. (A
   // click on a selected cell keeps the selection, for a drag.)
   f.s->select_none();
   f.click(3);
   CHECK(f.key(key_code::_delete));
   CHECK(f.data.erased == std::vector<sel>{sel{3}});
   CHECK(f.data.names == "abce");
   CHECK(f.size() == 4);
   CHECK(f.selection().empty());

   // Escape, with no drag, is not consumed.
   f.click(0);
   CHECK(!f.key(key_code::escape));
}

TEST_CASE("drop inserter keys: delete with the focus on another cell"
 , "[drop_inserter_keys]")
{
   list_fixture f{"abcde"};
   f.no_insertion_point();

   // The focus stays on its cell, which moves up past the erased one.
   f.click(3);
   f.click(1, mod_action);
   REQUIRE(f.selection() == sel{1, 3});
   f.s->set_selection({1});
   REQUIRE(f.c->focus_index() == 1);
   f.click(4, mod_action);
   REQUIRE(f.c->focus_index() == 4);
   f.s->set_selection({1});
   CHECK(f.key(key_code::backspace));
   CHECK(f.data.names == "acde");
   CHECK(f.c->focus_index() == 3);

   // It still takes the keys.
   f.data.selected.clear();
   CHECK(f.key(key_code::up));
   CHECK(!f.data.selected.empty());
}

TEST_CASE("drop inserter keys: delete of the focused cell keeps the keys"
 , "[drop_inserter_keys]")
{
   // The cell with the focus goes, but the inserter keeps the focus: the
   // keys after it, undo the first, still come to it.
   list_fixture f{"abcde"};
   f.no_insertion_point();
   f.click(1);
   REQUIRE(f.c->focus_index() == 1);
   CHECK(f.key(key_code::_delete));
   CHECK(f.data.names == "acde");
   CHECK(f.c->focus_index() == -1);

   f.data.selected.clear();
   CHECK(f.key(key_code::down));
   CHECK(f.selection() == sel{0});
   CHECK(f.data.selected.back() == sel{0});

   // With no cell to take it, the inserter takes delete.
   CHECK(f.key(key_code::backspace));
   CHECK(f.data.names == "cde");
   CHECK(f.selection().empty());
   CHECK(!f.key(key_code::_delete));
}

////////////////////////////////////////////////////////////////////////////////
// Copy, cut and paste
////////////////////////////////////////////////////////////////////////////////
TEST_CASE("drop inserter: copy", "[drop_inserter_edit]")
{
   list_fixture f{"abcde"};
   f.saves();
   set_clipboard({});

   // Nothing selected: nothing copied.
   CHECK(!f.di->copy());
   CHECK(f.data.saved.empty());

   // The clipboard holds what on_copy makes of the selection.
   f.select(1, 3);
   CHECK(f.key(key_code::c, mod_action));
   CHECK(f.data.saved == std::vector<sel>{sel{1, 2, 3}});
   CHECK(get_plain_text(get_clipboard({"text/plain"})) == "b\nc\nd");

   // Through the call, as a menu does; the list is as it was.
   f.click(4, mod_action);
   CHECK(f.di->copy());
   CHECK(get_plain_text(get_clipboard({"text/plain"})) == "b\nc\nd\ne");
   CHECK(f.data.names == "abcde");
   CHECK(!f.tv.view_.has_undo());
}

TEST_CASE("drop inserter: cut", "[drop_inserter_edit]")
{
   list_fixture f{"abcdef"};
   f.saves();
   set_clipboard({});

   f.select(1, 2);
   f.click(4, mod_action);
   REQUIRE(f.selection() == sel{1, 2, 4});
   CHECK(f.key(key_code::x, mod_action));
   CHECK(get_plain_text(get_clipboard({"text/plain"})) == "b\nc\ne");
   CHECK(f.data.erased == std::vector<sel>{sel{1, 2, 4}});
   CHECK(f.data.names == "adf");
   CHECK(f.in_step());
   CHECK(f.selection().empty());

   // Nothing selected: nothing cut.
   CHECK(!f.di->cut(f.tv.view_));
   CHECK(f.data.erased.size() == 1);
}

TEST_CASE("drop inserter: paste", "[drop_inserter_edit]")
{
   list_fixture f{"abcde"};
   f.saves();
   set_clipboard({{"text/plain", std::string{"x\ny"}}});

   // Neither a selection nor an insertion point: at the end, and the
   // insertion point after what was pasted.
   CHECK(f.di->paste(f.tv.view_));
   f.draw();
   CHECK(f.data.dropped == sel{5});
   CHECK(f.data.names == "abcdexy");
   CHECK(f.in_step());
   CHECK(f.selection().empty());
   CHECK(f.caret() == 7);

   // At the insertion point, which goes after what was pasted: a second
   // paste adds to the first, as in a text editor.
   f.click_at(f.gap(1));
   REQUIRE(f.caret() == 1);
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.data.names == "axybcdexy");
   CHECK(f.caret() == 3);
   CHECK(f.di->paste(f.tv.view_));
   f.draw();
   CHECK(f.data.names == "axyxybcdexy");
   CHECK(f.caret() == 5);
   CHECK(f.in_step());

   // The selection replaced: erased, then the paste at the first
   // selected item's place.
   f.select(5, 6);
   REQUIRE(f.caret() == -1);
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.data.erased.back() == sel{5, 6});
   CHECK(f.data.dropped == sel{5, 1, 3, 5});
   CHECK(f.data.names == "axyxyxydexy");
   CHECK(f.in_step());
   CHECK(f.selection().empty());
   CHECK(f.caret() == 7);

   // The clipboard holds none of the inserter's types: nothing.
   set_clipboard({{"text/html", std::string{"<b>z</b>"}}});
   CHECK(!f.key(key_code::v, mod_action));
   CHECK(f.data.dropped.size() == 4);
   CHECK(f.data.names == "axyxyxydexy");
   CHECK(f.caret() == 7);
}

TEST_CASE("drop inserter: paste over a scattered selection"
 , "[drop_inserter_edit]")
{
   list_fixture f{"abcdefg"};
   f.saves();
   set_clipboard({{"text/plain", std::string{"x\ny"}}});
   f.click(1);
   f.click(3, mod_action);
   f.click(4, mod_action);
   REQUIRE(f.selection() == sel{1, 3, 4});

   // A payload saved for each run, the runs erased, then the paste at
   // the first's place.
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.data.saved == std::vector<sel>{sel{1}, sel{3, 4}});
   CHECK(f.data.names == "axycfg");
   CHECK(f.in_step());
   CHECK(f.caret() == 3);

   // One step: undone, the paste goes and the runs come back, selected.
   CHECK(f.undo());
   CHECK(f.data.names == "abcdefg");
   CHECK(f.in_step());
   CHECK(f.selected({1, 3, 4}, 4, 4));
   CHECK(f.caret() == -1);
   CHECK(!f.tv.view_.has_undo());

   CHECK(f.redo());
   CHECK(f.data.names == "axycfg");
   CHECK(f.in_step());
   CHECK(f.selection().empty());
   CHECK(f.caret() == 3);
   CHECK(!f.tv.view_.has_redo());
}

TEST_CASE("drop inserter: paste with a selection and no on_copy"
 , "[drop_inserter_edit]")
{
   // A replace could not be undone: the paste goes after the selection.
   list_fixture f{"abcde"};
   set_clipboard({{"text/plain", std::string{"x"}}});
   f.select(1, 2);
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.data.erased.empty());
   CHECK(f.data.dropped == sel{3});
   CHECK(f.data.names == "abcxde");
   CHECK(f.selection().empty());
   CHECK(f.caret() == 4);
   CHECK(!f.tv.view_.has_undo());
}

TEST_CASE("drop inserter: paste refused over a selection"
 , "[drop_inserter_edit]")
{
   // on_paste refuses: the erased runs go back, and the selection.
   list_fixture f{"abcde"};
   f.saves();
   auto inserts = f.di->on_paste;
   bool refuse = true;
   f.di->on_paste = [&](drop_info const& info, std::size_t ix)
   {
      if (refuse && get_plain_text(info.data) == "x")
         return false;
      return inserts(info, ix);
   };
   set_clipboard({{"text/plain", std::string{"x"}}});
   f.select(1, 2);
   CHECK(!f.key(key_code::v, mod_action));
   f.draw();
   CHECK(f.data.names == "abcde");
   CHECK(f.in_step());
   CHECK(f.selected({1, 2}, 1, 2));
   CHECK(!f.tv.view_.has_undo());
}

TEST_CASE("drop inserter: on_paste, and on_drop when it is unset"
 , "[drop_inserter_edit]")
{
   list_fixture f{"abcde"};
   f.saves();

   // on_drop is deprecated: this test alone still sets it.
#if defined(_MSC_VER)
# pragma warning(push)
# pragma warning(disable: 4996)
#else
# pragma GCC diagnostic push
# pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

   auto inserts = f.di->on_paste;
   int pasted = 0, dropped = 0;
   f.di->on_paste = [&](drop_info const& info, std::size_t ix)
   {
      ++pasted;
      return inserts(info, ix);
   };
   f.di->on_drop = [&](drop_info const& info, std::size_t ix)
   {
      ++dropped;
      return inserts(info, ix);
   };

   // Set, on_paste is called and on_drop is not. It gives the inserter
   // an insertion point: the paste replaces the selection.
   set_clipboard({{"text/plain", std::string{"x"}}});
   f.select(0, 0);
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.data.names == "xbcde");

   f.select(2, 3);
   CHECK(f.key(key_code::_delete));
   CHECK(f.data.names == "xbe");
   CHECK(f.key(key_code::z, mod_action));
   CHECK(f.data.names == "xbcde");
   CHECK(pasted == 2);
   CHECK(dropped == 0);

   // Unset, on_drop takes its place, for a paste and an undo alike. With
   // no insertion point, a paste goes after the selection, and is the
   // selection.
   f.di->on_paste = {};
   f.select(0, 0);
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.data.names == "xxbcde");
   CHECK(f.selected({1}, 1, 1));
   CHECK(f.caret() == -1);
   f.select(3, 3);
   CHECK(f.key(key_code::_delete));
   CHECK(f.key(key_code::z, mod_action));
   CHECK(f.data.names == "xxbcde");
   CHECK(dropped == 2);
   CHECK(pasted == 2);
#if defined(_MSC_VER)
# pragma warning(pop)
#else
# pragma GCC diagnostic pop
#endif
}

////////////////////////////////////////////////////////////////////////////////
// Undo and redo
////////////////////////////////////////////////////////////////////////////////
TEST_CASE("drop inserter undo: a move", "[drop_inserter_undo]")
{
   list_fixture f{"abcde"};
   f.select(0, 0);
   f.drag(0, f.below(3));
   REQUIRE(f.data.names == "bcdae");
   REQUIRE(f.selected({3}, 3, 3));
   REQUIRE(f.tv.view_.has_undo());

   // Undone: one move back, through the list and on_move.
   CHECK(f.key(key_code::z, mod_action));
   CHECK(f.data.names == "abcde");
   CHECK(f.data.moved.size() == 2);
   CHECK(f.in_step());
   CHECK(f.selected({0}, 0, 0));
   CHECK(!f.tv.view_.has_undo());
   CHECK(f.tv.view_.has_redo());

   // Redone: the same move again.
   CHECK(f.key(key_code::z, mod_action | mod_shift));
   CHECK(f.data.moved.back() == std::pair<std::size_t, sel>{4, sel{0}});
   CHECK(f.data.names == "bcdae");
   CHECK(f.selected({3}, 3, 3));
   CHECK(f.tv.view_.has_undo());
   CHECK(!f.tv.view_.has_redo());
}

TEST_CASE("drop inserter undo: a move of scattered items"
 , "[drop_inserter_undo]")
{
   SECTION("around the position")
   {
      // b and e to before d: one run before the position, one after.
      list_fixture f{"abcdefg"};
      f.click(1);
      f.click(4, mod_action);
      REQUIRE(f.selection() == sel{1, 4});
      f.drag(4, f.above(3));
      REQUIRE(f.data.names == "acbedfg");
      CHECK(f.undo());
      CHECK(f.data.names == "abcdefg");
      CHECK(f.data.moved.size() == 3);
      CHECK(f.selected({1, 4}, 4, 4));
      CHECK(f.redo());
      CHECK(f.data.names == "acbedfg");
      CHECK(f.selected({2, 3}, 2, 3));
   }
   SECTION("up, three runs")
   {
      list_fixture f{"abcdefgh"};
      f.click(2);
      f.click(4, mod_action);
      f.click(5, mod_action);
      f.click(7, mod_action);
      REQUIRE(f.selection() == sel{2, 4, 5, 7});
      f.drag(7, f.above(0));
      REQUIRE(f.data.names == "cefhabdg");
      CHECK(f.undo());
      CHECK(f.data.names == "abcdefgh");
      CHECK(f.selection() == sel{2, 4, 5, 7});
      CHECK(f.in_step());
      CHECK(f.redo());
      CHECK(f.data.names == "cefhabdg");
      CHECK(f.selection() == sel{0, 1, 2, 3});
   }
   SECTION("down, three runs")
   {
      list_fixture f{"abcdefgh"};
      f.click(0);
      f.click(2, mod_action);
      f.click(3, mod_action);
      f.click(5, mod_action);
      REQUIRE(f.selection() == sel{0, 2, 3, 5});
      f.drag(5, f.below(7));
      REQUIRE(f.data.names == "begh" "acdf");
      CHECK(f.undo());
      CHECK(f.data.names == "abcdefgh");
      CHECK(f.selection() == sel{0, 2, 3, 5});
      CHECK(f.redo());
      CHECK(f.data.names == "beghacdf");
   }
}

TEST_CASE("drop inserter undo: an erase", "[drop_inserter_undo]")
{
   list_fixture f{"abcde"};
   f.saves();
   f.select(1, 2);
   CHECK(f.key(key_code::_delete));
   REQUIRE(f.data.names == "ade");

   // Undone: what on_copy kept goes back through on_paste, and is the
   // selection again.
   CHECK(f.key(key_code::z, mod_action));
   CHECK(f.data.dropped == sel{1});
   CHECK(f.data.names == "abcde");
   CHECK(f.in_step());
   CHECK(f.selected({1, 2}, 1, 2));

   CHECK(f.key(key_code::z, mod_action | mod_shift));
   CHECK(f.data.erased.back() == sel{1, 2});
   CHECK(f.data.names == "ade");
   CHECK(f.selection().empty());
}

TEST_CASE("drop inserter undo: a scattered erase", "[drop_inserter_undo]")
{
   list_fixture f{"abcdefg"};
   f.saves();
   f.click(0);
   f.click(2, mod_action);
   f.click(3, mod_action);
   f.click(6, mod_action);
   REQUIRE(f.selection() == sel{0, 2, 3, 6});
   CHECK(f.key(key_code::backspace));
   REQUIRE(f.data.names == "bef");

   // A payload for each run, saved before the erase, dropped back first
   // to last.
   CHECK(f.data.saved == std::vector<sel>{sel{0}, sel{2, 3}, sel{6}});
   CHECK(f.undo());
   CHECK(f.data.dropped == sel{0, 2, 6});
   CHECK(f.data.names == "abcdefg");
   CHECK(f.in_step());
   CHECK(f.selected({0, 2, 3, 6}, 6, 6));

   CHECK(f.redo());
   CHECK(f.data.names == "bef");
   CHECK(f.in_step());
   CHECK(f.undo());
   CHECK(f.data.names == "abcdefg");
}

TEST_CASE("drop inserter undo: a drop", "[drop_inserter_undo]")
{
   list_fixture f{"abcd"};
   f.saves();
   f.click(0);
   payload pl{{"text/plain", std::string{"x\ny\nz"}}};
   CHECK(f.drop_at(pl, f.below(1)));
   REQUIRE(f.data.names == "abxyzcd");
   REQUIRE(f.in_step());
   REQUIRE(f.selection() == sel{0});

   // Undone: the items it added are erased, through on_erase.
   CHECK(f.undo());
   CHECK(f.data.erased.back() == sel{2, 3, 4});
   CHECK(f.data.names == "abcd");
   CHECK(f.in_step());
   CHECK(f.selected({0}, 0, 0));

   // Redone: the same payload, at the same place.
   CHECK(f.redo());
   CHECK(f.data.dropped == sel{2, 2});
   CHECK(f.data.names == "abxyzcd");
   CHECK(f.selected({0}, 0, 0));

   // A drop that adds nothing is no step.
   f.tv.view_.undo();
   f.draw();
   f.di->on_paste = [](drop_info const&, std::size_t) { return true; };
   CHECK(f.drop_at(pl, f.below(1)));
   CHECK(f.tv.view_.has_redo());
}

TEST_CASE("drop inserter undo: a paste", "[drop_inserter_undo]")
{
   SECTION("over the selection")
   {
      list_fixture f{"abcd"};
      f.saves();
      set_clipboard({{"text/plain", std::string{"x\ny"}}});
      f.select(0, 1);
      CHECK(f.key(key_code::v, mod_action));
      REQUIRE(f.data.names == "xycd");
      REQUIRE(f.caret() == 2);

      // One step, the erase and the paste.
      CHECK(f.undo());
      CHECK(f.data.names == "abcd");
      CHECK(f.in_step());
      CHECK(f.selected({0, 1}, 0, 1));
      CHECK(f.caret() == -1);
      CHECK(!f.tv.view_.has_undo());

      CHECK(f.redo());
      CHECK(f.data.names == "xycd");
      CHECK(f.in_step());
      CHECK(f.selection().empty());
      CHECK(f.caret() == 2);
   }
   SECTION("at the insertion point")
   {
      list_fixture f{"abcd"};
      f.saves();
      set_clipboard({{"text/plain", std::string{"x\ny"}}});
      f.click_at(f.gap(2));
      CHECK(f.key(key_code::v, mod_action));
      REQUIRE(f.data.names == "abxycd");
      REQUIRE(f.caret() == 4);

      // Undone, the insertion point is back where it was.
      CHECK(f.undo());
      CHECK(f.data.names == "abcd");
      CHECK(f.in_step());
      CHECK(f.selection().empty());
      CHECK(f.caret() == 2);

      CHECK(f.redo());
      CHECK(f.data.names == "abxycd");
      CHECK(f.caret() == 4);
   }
   SECTION("at the end")
   {
      list_fixture f{"abcd"};
      f.saves();
      set_clipboard({{"text/plain", std::string{"x"}}});
      CHECK(f.di->paste(f.tv.view_));
      f.draw();
      REQUIRE(f.data.names == "abcdx");
      REQUIRE(f.caret() == 5);

      CHECK(f.undo());
      CHECK(f.data.names == "abcd");
      CHECK(f.in_step());
      CHECK(f.caret() == -1);

      CHECK(f.redo());
      CHECK(f.data.names == "abcdx");
      CHECK(f.caret() == 5);
   }
}

TEST_CASE("drop inserter undo: a cut, then a paste", "[drop_inserter_undo]")
{
   list_fixture f{"abcdef"};
   f.saves();
   f.select(1, 2);
   CHECK(f.key(key_code::x, mod_action));
   REQUIRE(f.data.names == "adef");
   f.click_at(f.gap(2));
   CHECK(f.key(key_code::v, mod_action));
   REQUIRE(f.data.names == "adbcef");

   // Two steps: the paste, then the cut.
   CHECK(f.undo());
   CHECK(f.data.names == "adef");
   CHECK(f.caret() == 2);
   CHECK(f.undo());
   CHECK(f.data.names == "abcdef");
   CHECK(f.selected({1, 2}, 1, 2));
   CHECK(f.caret() == -1);
   CHECK(!f.tv.view_.has_undo());

   CHECK(f.redo());
   CHECK(f.data.names == "adef");
   CHECK(f.selection().empty());
   CHECK(f.redo());
   CHECK(f.data.names == "adbcef");
   CHECK(f.caret() == 4);
   CHECK(!f.tv.view_.has_redo());
}

TEST_CASE("drop inserter undo: replay records nothing", "[drop_inserter_undo]")
{
   // Each replay goes through the callbacks, not the gestures: a step
   // recorded then would clear the redo stack.
   list_fixture f{"abcde"};
   f.saves();
   f.select(0, 0);
   f.drag(0, f.below(2));
   f.select(4, 4);
   CHECK(f.key(key_code::_delete));
   set_clipboard({{"text/plain", std::string{"x"}}});
   CHECK(f.key(key_code::v, mod_action));
   REQUIRE(f.data.names == "bcadx");

   CHECK(f.undo());
   CHECK(f.undo());
   CHECK(f.undo());
   CHECK(f.data.names == "abcde");
   CHECK(!f.tv.view_.has_undo());
   CHECK(f.redo());
   CHECK(f.redo());
   CHECK(f.redo());
   CHECK(f.data.names == "bcadx");
   CHECK(!f.tv.view_.has_redo());
   CHECK(f.undo());
   CHECK(f.data.names == "bcad");
}

TEST_CASE("drop inserter undo: the inserter gone", "[drop_inserter_undo]")
{
   SECTION("destroyed")
   {
      list_fixture f{"abcde"};
      f.saves();
      f.select(1, 1);
      CHECK(f.key(key_code::_delete));
      f.tv.view_.content(box(bkd_color));
      f.s = nullptr;
      f.c = nullptr;
      f.di.reset();
      CHECK(f.tv.view_.has_undo());
      CHECK(!f.tv.view_.undo());
      CHECK(!f.tv.view_.has_undo());
      CHECK(f.data.names == "acde");
   }
   SECTION("out of the view")
   {
      list_fixture f{"abcde"};
      f.saves();
      f.select(1, 1);
      CHECK(f.key(key_code::_delete));
      f.tv.view_.content(box(bkd_color));
      CHECK(!f.tv.view_.undo());
      CHECK(f.data.names == "acde");
   }
}

TEST_CASE("drop inserter undo: clear_undo", "[drop_inserter_undo]")
{
   list_fixture f{"abcde"};
   f.saves();
   f.select(1, 1);
   CHECK(f.key(key_code::_delete));
   f.select(0, 0);
   CHECK(f.key(key_code::_delete));
   REQUIRE(f.data.names == "cde");

   // The data changes behind the inserter: its steps no longer apply.
   f.di->clear_undo();
   CHECK(!f.undo());
   CHECK(f.data.names == "cde");

   // Steps after it do.
   f.select(0, 0);
   CHECK(f.key(key_code::_delete));
   CHECK(f.undo());
   CHECK(f.data.names == "cde");
}

TEST_CASE("drop inserter undo: no on_copy", "[drop_inserter_undo]")
{
   list_fixture f{"abcde"};
   set_clipboard({{"text/plain", std::string{"x"}}});

   // Copy and cut do nothing.
   f.select(1, 1);
   CHECK(!f.key(key_code::c, mod_action));
   CHECK(!f.key(key_code::x, mod_action));
   CHECK(get_plain_text(get_clipboard({"text/plain"})) == "x");
   CHECK(f.data.names == "abcde");

   // An erase, a drop and a paste are made, but not recorded.
   CHECK(f.key(key_code::_delete));
   CHECK(f.data.names == "acde");
   CHECK(f.drop_at({{"text/plain", std::string{"y"}}}, f.below(0)));
   CHECK(f.data.names == "aycde");
   f.select(4, 4);
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.data.names == "aycdex");
   CHECK(f.selection().empty());
   CHECK(f.caret() == 6);
   CHECK(!f.tv.view_.has_undo());

   // A move is.
   f.select(0, 0);
   f.drag(0, f.below(2));
   REQUIRE(f.data.names == "ycadex");
   CHECK(f.undo());
   CHECK(f.data.names == "aycdex");
   CHECK(f.selected({0}, 0, 0));
}

////////////////////////////////////////////////////////////////////////////////
// The insertion point
////////////////////////////////////////////////////////////////////////////////
TEST_CASE("insertion point: a click on a gap, an item, or neither"
 , "[insertion_point]")
{
   list_fixture f{"abcde"};
   record(*f.di, f.data);

   // On an item, away from its edges: selected, as before.
   f.click(1);
   CHECK(f.selection() == sel{1});
   CHECK(f.caret() == -1);
   CHECK(f.data.placed.empty());

   // On a gap's line: the insertion point, and the selection cleared.
   f.data.selected.clear();
   f.click_at(f.gap(2));
   CHECK(f.caret() == 2);
   CHECK(f.selection().empty());
   CHECK(f.data.placed == std::vector<int>{2});
   CHECK(f.data.selected == std::vector<sel>{sel{}});

   // Within 3 pixels of it, on either side, still the gap; 4 pixels in,
   // the item.
   f.click_at({30, f.row(2).top + 3});
   CHECK(f.caret() == 2);
   f.click_at({30, f.row(1).bottom - 3});
   CHECK(f.caret() == 2);
   CHECK(f.data.placed == std::vector<int>{2});
   f.click_at({30, f.row(2).top + 4});
   CHECK(f.selection() == sel{2});
   CHECK(f.caret() == -1);
   CHECK(f.data.placed == std::vector<int>{2, -1});

   // After the last item, on its bottom edge.
   f.click_at(f.gap(5));
   CHECK(f.caret() == 5);

   // Off the items: in the inserter's margin below them, the end; beside
   // an item, before or after it.
   f.click(0);
   f.click_at({30, f.row(4).bottom + 8});
   CHECK(f.caret() == 5);
   f.click_at({3, f.row(1).top + 6});
   CHECK(f.caret() == 1);
   f.click_at({3, f.row(1).bottom - 6});
   CHECK(f.caret() == 2);
   f.click_at({3, f.row(0).top - 5});
   CHECK(f.caret() == 0);

   // Shift and action clicks are the selection list's, gap or not.
   f.click_at(f.gap(3), mod_action);
   CHECK(f.selection() == sel{3});
   CHECK(f.caret() == -1);
   f.click_at(f.gap(1), mod_shift);
   CHECK(f.selection() == sel{1, 2, 3});
   CHECK(f.caret() == -1);
   CHECK(f.data.names == "abcde");
}

TEST_CASE("insertion point: an empty group", "[insertion_point]")
{
   // Anywhere in it is the insertion point, and a paste goes there.
   list_fixture f{""};
   record(*f.di, f.data);
   f.click_at(center_point(f.inserter()));
   CHECK(f.caret() == 0);
   CHECK(f.data.placed == std::vector<int>{0});

   f.saves();
   set_clipboard({{"text/plain", std::string{"x\ny"}}});
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.data.names == "xy");
   CHECK(f.in_step());
   CHECK(f.caret() == 2);
   CHECK(f.undo());
   CHECK(f.data.names == "");
   CHECK(f.caret() == 0);
}

TEST_CASE("insertion point: a selection or an insertion point, never both"
 , "[insertion_point]")
{
   list_fixture f{"abcde"};
   record(*f.di, f.data);

   // An action click, a select-all and the arrows of the selection list
   // each clear the insertion point.
   f.click_at(f.gap(2));
   f.click(4, mod_action);
   CHECK(f.selection() == sel{4});
   CHECK(f.caret() == -1);

   f.click_at(f.gap(2));
   CHECK(f.selection().empty());
   CHECK(f.key(key_code::a, mod_action));
   CHECK(f.selection() == sel{0, 1, 2, 3, 4});
   CHECK(f.caret() == -1);

   f.click_at(f.gap(2));
   CHECK(f.key(key_code::down, mod_action));
   CHECK(!f.selection().empty());
   CHECK(f.caret() == -1);
   CHECK(f.data.placed == std::vector<int>{2, -1, 2, -1, 2, -1});

   // Placing it clears the selection, reported to on_select as empty.
   f.data.selected.clear();
   f.click_at(f.gap(1));
   CHECK(f.selection().empty());
   CHECK(f.data.selected == std::vector<sel>{sel{}});

   // With no selection to clear, there is nothing to report.
   f.click_at(f.gap(3));
   CHECK(f.data.selected.size() == 1);
   CHECK(f.data.placed.back() == 3);
}

TEST_CASE("insertion point: on_context and on_activate", "[insertion_point]")
{
   list_fixture f{"abcde"};
   record(*f.di, f.data);
   f.click(1);

   // A right click on a gap places it there first, then calls back with
   // the gap and the point.
   auto p = f.gap(3);
   f.click_at(p, 0, mouse_button::right);
   CHECK(f.caret() == 3);
   CHECK(f.selection().empty());
   REQUIRE(f.data.context.size() == 1);
   CHECK(f.data.context[0].first == 3);
   CHECK(f.data.context[0].second == p);
   CHECK(f.data.placed == std::vector<int>{3});

   // Off the items too; on an item, the selection list's.
   f.click_at({30, f.row(4).bottom + 8}, 0, mouse_button::right);
   CHECK(f.data.context.back().first == 5);
   f.click_at(center_point(f.row(2)), 0, mouse_button::right);
   CHECK(f.data.context.size() == 2);
   CHECK(f.selection() == sel{2});

   // A double click on a gap, and Enter with the insertion point placed.
   f.click_at(f.gap(1));
   CHECK(f.data.activated.empty());
   f.click_at(f.gap(1), 0, mouse_button::left, 2);
   CHECK(f.data.activated == sel{1});
   CHECK(f.key(key_code::enter));
   CHECK(f.data.activated == sel{1, 1});

   // Not a double click on an item, nor Enter with a selection.
   f.click_at(center_point(f.row(2)), 0, mouse_button::left, 2);
   CHECK(!f.key(key_code::enter));
   CHECK(f.data.activated.size() == 2);
   CHECK(f.data.names == "abcde");
}

TEST_CASE("insertion point: each callback alone enables it"
 , "[insertion_point]")
{
   auto placed = [](list_fixture& f)
   {
      f.click_at(f.gap(2));
      return f.caret() == 2 && f.selection().empty();
   };
   {
      list_fixture f{"abcde"};
      f.no_insertion_point();
      f.di->on_place = [](int) {};
      CHECK(placed(f));
   }
   {
      list_fixture f{"abcde"};
      f.no_insertion_point();
      f.di->on_context = [](std::size_t, point) {};
      CHECK(placed(f));
   }
   {
      list_fixture f{"abcde"};
      f.no_insertion_point();
      f.di->on_activate = [](std::size_t) {};
      CHECK(placed(f));
   }
   {
      list_fixture f{"abcde"};
      CHECK(placed(f));
   }
}

TEST_CASE("insertion point: with no callbacks, none", "[insertion_point]")
{
   list_fixture f{"abcde"};
   f.no_insertion_point();
   CHECK(!f.di->has_insertion_point());

   // A click on a gap selects the item there; off the items, nothing.
   f.click_at(f.gap(2));
   CHECK(f.selection() == sel{2});
   f.click_at({30, f.row(4).bottom + 8});
   CHECK(f.selection() == sel{2});
   f.click_at(f.gap(3), 0, mouse_button::right);
   CHECK(f.selection() == sel{3});
   f.click_at(f.gap(1), 0, mouse_button::left, 2);
   CHECK(f.selection() == sel{1});
   CHECK(f.caret() == -1);

   // The arrows are the selection list's; left, right and Enter are
   // nobody's.
   CHECK(f.key(key_code::down));
   CHECK(f.selection() == sel{2});
   CHECK(!f.key(key_code::right));
   CHECK(!f.key(key_code::left));
   CHECK(!f.key(key_code::enter));
   CHECK(f.caret() == -1);

   // Set one by one, the others still change nothing: a right click
   // with no on_context selects, and so does a double click with no
   // on_activate, which then calls nothing.
   std::vector<int> placed;
   f.di->on_place = [&](int ix) { placed.push_back(ix); };
   f.click_at(f.gap(3), 0, mouse_button::right);
   CHECK(f.selection() == sel{3});
   CHECK(f.caret() == -1);
   f.click_at(f.gap(1), 0, mouse_button::left, 2);
   CHECK(f.caret() == 1);
   CHECK(!f.key(key_code::enter));
   CHECK(placed == std::vector<int>{1});
}

TEST_CASE("insertion point: the arrows", "[insertion_point]")
{
   list_fixture f{"abcde"};
   record(*f.di, f.data);

   // With neither, up places it at the end, down at the start. (A click
   // on an item, and an action click on it again, give the inserter the
   // focus with neither.)
   auto neither = [&]
   {
      f.click(2);
      f.click(2, mod_action);
      REQUIRE(f.selection().empty());
      REQUIRE(f.caret() == -1);
   };
   neither();
   CHECK(f.key(key_code::up));
   CHECK(f.caret() == 5);
   neither();
   CHECK(f.key(key_code::down));
   CHECK(f.caret() == 0);

   // A gap at a time, up and down or left and right, within the ends.
   CHECK(f.key(key_code::up));
   CHECK(f.caret() == 0);
   CHECK(f.key(key_code::down));
   CHECK(f.key(key_code::right));
   CHECK(f.caret() == 2);
   CHECK(f.key(key_code::left));
   CHECK(f.caret() == 1);
   for (int i = 0; i != 6; ++i)
      f.key(key_code::down);
   CHECK(f.caret() == 5);
   CHECK(f.data.placed == std::vector<int>{5, -1, 0, 1, 2, 1, 2, 3, 4, 5});
   CHECK(f.selection().empty());

   // A selection collapses to the gap before its first item, or after
   // its last.
   f.select(1, 2);
   CHECK(f.key(key_code::up));
   CHECK(f.caret() == 1);
   CHECK(f.selection().empty());
   f.select(1, 2);
   CHECK(f.key(key_code::right));
   CHECK(f.caret() == 3);

   // Delete with only the insertion point does nothing.
   CHECK(!f.key(key_code::_delete));
   CHECK(!f.key(key_code::backspace));
   CHECK(f.data.names == "abcde");
   CHECK(f.data.erased.empty());
   CHECK(f.caret() == 3);
}

TEST_CASE("insertion point: shift and the arrows", "[insertion_point]")
{
   list_fixture f{"abcde"};
   record(*f.di, f.data);
   f.click_at(f.gap(2));

   // Extended down an item at a time, from the insertion point.
   CHECK(f.key(key_code::down, mod_shift));
   CHECK(f.selected({2}, 2, 2));
   CHECK(f.caret() == -1);
   CHECK(f.data.selected.back() == sel{2});
   CHECK(f.key(key_code::down, mod_shift));
   CHECK(f.selected({2, 3}, 2, 3));

   // Back, past the insertion point, and up.
   CHECK(f.key(key_code::up, mod_shift));
   CHECK(f.selected({2}, 2, 2));
   CHECK(f.key(key_code::up, mod_shift));
   CHECK(f.selection().empty());
   CHECK(f.caret() == 2);
   CHECK(f.key(key_code::left, mod_shift));
   CHECK(f.selected({1}, 1, 1));
   CHECK(f.key(key_code::up, mod_shift));
   CHECK(f.selected({0, 1}, 1, 0));
   CHECK(f.key(key_code::up, mod_shift));
   CHECK(f.selected({0, 1}, 1, 0));

   // A single item extended up, then down: back to the insertion point,
   // not past it.
   CHECK(f.key(key_code::down, mod_shift));
   CHECK(f.key(key_code::down, mod_shift));
   CHECK(f.caret() == 2);

   // From a clicked selection: its start is the anchor.
   f.select(1, 2);
   CHECK(f.key(key_code::down, mod_shift));
   CHECK(f.selected({1, 2, 3}, 1, 3));
   CHECK(f.key(key_code::down));
   CHECK(f.caret() == 4);
   CHECK(f.data.names == "abcde");
}

TEST_CASE("insertion point: insert", "[insertion_point]")
{
   list_fixture f{"abcde"};
   f.saves();
   record(*f.di, f.data);
   payload pl{{"text/plain", std::string{"x\ny"}}};

   // As a paste at the index: the insertion point after it, one step.
   f.select(0, 0);
   CHECK(f.di->insert(f.tv.view_, pl, 2));
   f.draw();
   CHECK(f.data.dropped == sel{2});
   CHECK(f.data.names == "abxycde");
   CHECK(f.in_step());
   CHECK(f.selection().empty());
   CHECK(f.data.selected.back() == sel{});
   CHECK(f.caret() == 4);

   CHECK(f.undo());
   CHECK(f.data.names == "abcde");
   CHECK(f.in_step());
   CHECK(f.selected({0}, 0, 0));
   CHECK(f.caret() == -1);
   CHECK(f.redo());
   CHECK(f.data.names == "abxycde");
   CHECK(f.caret() == 4);

   // Past the end: at the end. Refused: no step.
   CHECK(f.di->insert(f.tv.view_, pl, 100));
   f.draw();
   CHECK(f.data.names == "abxycdexy");
   CHECK(f.caret() == 9);
   CHECK(!f.di->insert(
      f.tv.view_, {{"text/html", std::string{"<b>z</b>"}}}, 0));
   CHECK(f.undo());
   CHECK(f.data.names == "abxycde");
   CHECK(f.caret() == 4);
}

TEST_CASE("insertion point: kept in view", "[insertion_point]")
{
   // Forty items, 800 high, in a scroller in a view 400 high.
   list_fixture f{"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMN"};
   f.saves();
   auto sc = share(vscroller(align_left_top(hold(f.di))));
   f.tv.view_.content(hold(sc), box(bkd_color));
   f.draw();
   REQUIRE(sc->valign() == 0);

   // An insert at the end scrolls to the insertion point after it, at
   // the next draw, as the text box scrolls to its caret.
   payload pl{{"text/plain", std::string{"x"}}};
   CHECK(f.di->insert(f.tv.view_, pl, 40));
   f.draw();
   f.draw();
   CHECK(f.caret() == 41);
   CHECK(sc->valign() > 0.9);

   // Undo brings back what was selected before a cut, and scrolls to
   // it.
   // The fixture's clicks do not follow the scroll: select directly.
   f.s->set_selection({40});
   f.s->update_selection(40, 40);
   CHECK(f.di->cut(f.tv.view_));
   sc->valign(0);
   f.draw();
   CHECK(f.undo());
   f.draw();
   f.draw();
   CHECK(f.selected({40}, 40, 40));
   CHECK(sc->valign() > 0.9);
}

TEST_CASE("insertion point: undo restores it", "[insertion_point]")
{
   list_fixture f{"abcde"};
   f.saves();
   record(*f.di, f.data);

   // An erase of a selection the arrows made from the insertion point.
   f.click_at(f.gap(1));
   f.key(key_code::down, mod_shift);
   f.key(key_code::down, mod_shift);
   REQUIRE(f.selection() == sel{1, 2});
   CHECK(f.key(key_code::_delete));
   REQUIRE(f.data.names == "ade");
   CHECK(f.undo());
   CHECK(f.data.names == "abcde");
   CHECK(f.selection() == sel{1, 2});
   CHECK(f.caret() == -1);

   // A drop with the insertion point at or after it: it moves with the
   // items after it, and undo puts it back.
   f.click_at(f.gap(3));
   payload pl{{"text/plain", std::string{"x"}}};
   CHECK(f.drop_at(pl, f.below(0)));
   CHECK(f.data.names == "axbcde");
   CHECK(f.caret() == 4);
   CHECK(f.undo());
   CHECK(f.data.names == "abcde");
   CHECK(f.caret() == 3);
   CHECK(f.redo());
   CHECK(f.caret() == 4);

   // A drop after it leaves it.
   CHECK(f.drop_at(pl, f.below(5)));
   CHECK(f.data.names == "axbcdex");
   CHECK(f.caret() == 4);
}

TEST_CASE("insertion point: the gap under the cursor", "[insertion_point]")
{
   list_fixture f{"abcde"};
   auto hover = [&](point p, cursor_tracking s = cursor_tracking::hovering)
   {
      f.tv.view_.cursor(p, s);
      f.draw();
      return f.di->hover_pos();
   };

   // Where a click would place the insertion point: a gap, or empty
   // space; on an item's body, none.
   CHECK(hover(f.gap(2)) == 2);
   CHECK(hover({30, f.row(1).bottom - 3}) == 2);
   CHECK(hover(center_point(f.row(2))) == -1);
   CHECK(hover({30, f.row(4).bottom + 8}) == 5);
   CHECK(hover({3, f.row(1).top + 6}) == 1);

   // It places nothing.
   CHECK(f.caret() == -1);
   CHECK(f.data.names == "abcde");

   // Gone when the cursor leaves the inserter, or the view.
   CHECK(hover(f.gap(3)) == 3);
   CHECK(hover({190, 300}) == -1);
   CHECK(hover(f.gap(3)) == 3);
   CHECK(hover(f.gap(3), cursor_tracking::leaving) == -1);

   // None while a drag is over the inserter.
   CHECK(hover(f.gap(3)) == 3);
   payload pl{{"text/plain", std::string{"x"}}};
   auto in = center_point(f.row(0));
   headless::cursor_pos(f.tv.view_, in);
   f.tv.view_.track_drop({pl, in}, cursor_tracking::entering);
   CHECK(f.di->hover_pos() == -1);
   CHECK(hover(f.gap(3)) == -1);
   f.tv.view_.track_drop({pl, in}, cursor_tracking::leaving);
   CHECK(hover(f.gap(4)) == 4);
}

TEST_CASE("insertion point: the cursor over the inserter"
 , "[insertion_point]")
{
   // Over a gap: the crosshair.
   list_fixture f{"abcde"};
   set_cursor(cursor_type::arrow);
   f.tv.view_.cursor(f.gap(2), cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == 2);
   CHECK(headless::cursor() == cursor_type::cross_hair);

   // On an item: the arrow.
   f.tv.view_.cursor(center_point(f.row(2)), cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == -1);
   CHECK(headless::cursor() == cursor_type::arrow);

   // Back on a gap, past the last item: the crosshair again.
   f.tv.view_.cursor({30, f.row(4).bottom + 8}, cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == 5);
   CHECK(headless::cursor() == cursor_type::cross_hair);

   // With no insertion point, the cursor is left alone.
   f.no_insertion_point();
   for (auto p : {center_point(f.row(1)), f.gap(2)})
   {
      set_cursor(cursor_type::arrow);
      f.tv.view_.cursor(p, cursor_tracking::hovering);
      CHECK(headless::cursor() == cursor_type::arrow);
   }
}

TEST_CASE("insertion point: shift click selects from it"
 , "[insertion_point]")
{
   list_fixture f{"abcdefg"};
   auto selected = [&] { return f.s->get_selection(); };

   // From the insertion point at gap 2 through the item clicked, down.
   f.click_at(f.gap(2));
   REQUIRE(f.caret() == 2);
   f.click(4, mod_shift);
   CHECK(selected() == sel{2, 3, 4});
   CHECK(f.caret() == -1);

   // The anchor stays at gap 2: up, through the item clicked.
   f.click(0, mod_shift);
   CHECK(selected() == sel{0, 1});

   // To a gap clicked, and back to the anchor: the insertion point.
   f.click_at(f.gap(5), mod_shift);
   CHECK(selected() == sel{2, 3, 4});
   f.click_at(f.gap(2), mod_shift);
   CHECK(selected().empty());
   CHECK(f.caret() == 2);

   // The shift arrows go on from the same anchor.
   f.click(3, mod_shift);
   CHECK(selected() == sel{2, 3});
   CHECK(f.key(key_code::down, mod_shift));
   CHECK(selected() == sel{2, 3, 4});

   // A selection from a plain click is the selection list's, as before.
   f.click(1);
   f.click(3, mod_shift);
   CHECK(selected() == sel{1, 2, 3});
   f.click(0, mod_shift);
   CHECK(selected() == sel{0, 1});
}

TEST_CASE("insertion point: no crosshair with shift held"
 , "[insertion_point]")
{
   list_fixture f{"abcde"};
   f.click_at(f.gap(1));
   f.tv.view_.cursor(f.gap(3), cursor_tracking::hovering);
   CHECK(headless::cursor() == cursor_type::cross_hair);

   // Shift down, the mouse still: the arrow, for a shift click.
   headless::cursor_pos(f.tv.view_, f.gap(3));
   f.tv.view_.key({key_code::left_shift, key_action::press, mod_shift});
   CHECK(headless::cursor() == cursor_type::arrow);
   f.tv.view_.cursor(f.gap(2), cursor_tracking::hovering);
   CHECK(headless::cursor() == cursor_type::arrow);

   // Shift up: the crosshair again.
   f.tv.view_.key({key_code::left_shift, key_action::release, 0});
   CHECK(headless::cursor() == cursor_type::cross_hair);
}

TEST_CASE("insertion point: shift click and shift, in a row"
 , "[insertion_point]")
{
   list_fixture f{"abcd", true};
   REQUIRE(f.row(1).left > f.row(0).left);
   auto selected = [&] { return f.s->get_selection(); };

   // The crosshair over a gap; the arrow with shift held.
   f.click_at(f.gap(1));
   REQUIRE(f.caret() == 1);
   f.tv.view_.cursor(f.gap(3), cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == 3);
   CHECK(headless::cursor() == cursor_type::cross_hair);
   headless::cursor_pos(f.tv.view_, f.gap(3));
   f.tv.view_.key({key_code::left_shift, key_action::press, mod_shift});
   CHECK(headless::cursor() == cursor_type::arrow);
   f.tv.view_.key({key_code::left_shift, key_action::release, 0});
   CHECK(headless::cursor() == cursor_type::cross_hair);

   // Shift clicks from the insertion point at gap 1, either way.
   f.click(2, mod_shift);
   CHECK(selected() == sel{1, 2});
   f.click(0, mod_shift);
   CHECK(selected() == sel{0});
   f.click_at(f.gap(4), mod_shift);
   CHECK(selected() == sel{1, 2, 3});
}

namespace
{
   using shapes_type = drop_inserter_element::highlight_shapes;

   // The regions, top to bottom, leave no space between them.
   bool no_gaps(std::vector<rect> const& v)
   {
      for (std::size_t i = 1; i < v.size(); ++i)
      {
         if (v[i].top != v[i-1].bottom)
            return false;
      }
      return true;
   }
}

TEST_CASE("selection highlight: regions in a list and a row"
 , "[selection_highlight]")
{
   list_fixture f{"abcdefg"};
   CHECK(f.di->highlight
      == drop_inserter_element::highlight_style::region);
   shapes_type got;
   f.di->on_draw_selection = [&](context const&, shapes_type const& s)
   {
      got = s;
   };

   // Items 1 to 3 and 5: two runs.
   f.s->set_selection({1, 2, 3, 5});
   f.draw();
   REQUIRE(got.items.size() == 4);
   CHECK(got.items[0] == f.row(1));
   CHECK(got.items[3] == f.row(5));
   REQUIRE(got.regions.size() == 4);
   CHECK(got.regions[0].top == f.row(1).top);
   CHECK(got.regions[2].bottom == f.row(3).bottom);
   CHECK(no_gaps({got.regions.begin(), got.regions.begin() + 3}));
   CHECK(got.regions[3] == f.row(5));

   // A row: one region over the items and the spaces between them.
   list_fixture h{"abcd", true};
   h.di->on_draw_selection = [&](context const&, shapes_type const& s)
   {
      got = s;
   };
   h.s->set_selection({1, 2});
   h.draw();
   REQUIRE(got.regions.size() == 1);
   CHECK(got.regions[0].left == h.row(1).left);
   CHECK(got.regions[0].right == h.row(2).right);

   // Nothing selected, nothing drawn.
   got = {};
   h.s->set_selection({});
   h.draw();
   CHECK(got.items.empty());
}

TEST_CASE("insertion point: no hover for a second after an edit"
 , "[insertion_point]")
{
   list_fixture f{"abcde"};
   f.saves();
   auto hover = [&](point p)
   {
      f.tv.view_.cursor(p, cursor_tracking::hovering);
      f.draw();
      return f.di->hover_pos();
   };

   CHECK(hover(f.gap(3)) == 3);
   CHECK(headless::cursor() == cursor_type::cross_hair);

   // The items move under the cursor: the hover goes, and stays away.
   // The crosshair gives way to the arrow, the cursor still or moving.
   payload pl{{"text/plain", std::string{"x"}}};
   CHECK(f.di->insert(f.tv.view_, pl, 0));
   f.draw();
   CHECK(f.di->hover_pos() == -1);
   CHECK(headless::cursor() == cursor_type::arrow);
   CHECK(hover(f.gap(3)) == -1);
   CHECK(headless::cursor() == cursor_type::arrow);

   // A second later, the cursor's next move shows it again.
   std::this_thread::sleep_for(std::chrono::milliseconds(1100));
   CHECK(hover(f.gap(3)) == 3);
   CHECK(headless::cursor() == cursor_type::cross_hair);
}

TEST_CASE("insertion point: the gap under the cursor, in an empty group"
 , "[insertion_point]")
{
   list_fixture f{""};
   f.tv.view_.cursor(center_point(f.inserter()), cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == 0);
}

TEST_CASE("insertion point: with no callbacks, nothing hovers"
 , "[insertion_point]")
{
   list_fixture f{"abcde"};
   f.no_insertion_point();
   for (auto p : {f.gap(2), f.gap(5), point{30, f.row(4).bottom + 8}})
   {
      f.tv.view_.cursor(p, cursor_tracking::hovering);
      CHECK(f.di->hover_pos() == -1);
   }
}

////////////////////////////////////////////////////////////////////////////////
// In a flow
////////////////////////////////////////////////////////////////////////////////
namespace
{
   element_ptr make_flow_cell()
   {
      return share(draggable(fixed_size({cell_w, cell_h}, box(cell_color))));
   }

   // `n` cells of 40x20 flowing in 130 pixels: three to a row. The
   // application keeps a name for each item, and the items, in order.
   struct flow_fixture
   {
      explicit flow_fixture(std::string names_)
       : tv{extent{300, 300}}
       , names{std::move(names_)}
      {
         headless::open(tv.view_);
         for (std::size_t i = 0; i != names.size(); ++i)
            items.push_back(make_flow_cell());
         first = std::vector<element_ptr>(items.begin(), items.end());
         flow_ = share(flow(items));
         di = share(drop_inserter(
            margin({10, 10, 15, 10}, hold(flow_)), {"text/plain"}));
         tv.view_.content(
            align_left_top(hsize(150, hold(di))), box(bkd_color));
         relayout();
         s = find_subject<selection_list_element*>(di.get());
         REQUIRE(s);
         connect();
      }

      void connect()
      {
         di->on_move = [this](std::size_t pos, sel const& ix)
         {
            std::vector<char> v(names.begin(), names.end());
            move_indices(v, pos, ix);
            names.assign(v.begin(), v.end());
            move_indices(items, pos, ix);
            items.reflow();
         };
         di->on_erase = [this](sel const& ix)
         {
            std::vector<char> v(names.begin(), names.end());
            erase_indices(v, ix);
            names.assign(v.begin(), v.end());
            erase_indices(items, ix);
            items.reflow();
         };
         di->on_paste = [this](drop_info const& info, std::size_t ix)
         {
            if (!contains_plain_text(info.data))
               return false;
            for (char ch : get_plain_text(info.data))
            {
               if (ch == '\n')
                  continue;
               names.insert(names.begin() + ix, ch);
               items.insert(items.begin() + ix, make_flow_cell());
               ++ix;
            }
            items.reflow();
            return true;
         };
         di->on_copy = [this](sel const& ix)
         {
            std::string text;
            for (auto i : ix)
            {
               if (!text.empty())
                  text += '\n';
               text += names[i];
            }
            return payload{{"text/plain", text}};
         };
      }

      void relayout()
      {
         tv.view_.layout();
         tv.draw();
         wait(tv.view_);
         tv.view_.layout();
         tv.draw();
      }

      rect cell(std::size_t i)
      {
         rect r;
         tv.view_.in_context_do(items.at(i), [&](context const& ctx)
         {
            r = ctx.bounds;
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

      void click(std::size_t i, int mods = 0)
      {
         auto b = left(center_point(cell(i)), true);
         b.modifiers = mods;
         tv.view_.click(b);
         b.down = false;
         tv.view_.click(b);
         wait(tv.view_);
      }

      void click_at(
         point p, int mods = 0
       , mouse_button::what state = mouse_button::left, int clicks = 1)
      {
         ::click_at(tv.view_, p, mods, state, clicks);
         wait(tv.view_);
         relayout();
      }

      int caret() const { return di->insertion_point(); }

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
         relayout();
      }

      bool key(key_code k, int mods = 0)
      {
         bool r = tv.view_.key(press(k, mods));
         relayout();
         return r;
      }

      bool undo()
      {
         bool r = tv.view_.undo();
         relayout();
         return r;
      }

      bool redo()
      {
         bool r = tv.view_.redo();
         relayout();
         return r;
      }

      sel selection() const { return s->get_selection(); }

      // The items are the first ones, in the order of `order`.
      bool items_are(std::string const& order) const
      {
         if (items.size() != order.size())
            return false;
         for (std::size_t i = 0; i != order.size(); ++i)
         {
            if (items[i] != first[order[i] - 'a'])
               return false;
         }
         return true;
      }

      test_view                        tv;
      std::string                      names;
      flow_composite                   items;
      std::vector<element_ptr>         first;
      std::shared_ptr<flow_element>    flow_;
      std::shared_ptr<drop_inserter_element> di;
      selection_list_element*          s = nullptr;
   };
}

TEST_CASE("flow drop inserter undo: a move of scattered items"
 , "[drop_inserter_undo]")
{
   // b and f, across two rows, to before e.
   flow_fixture f{"abcdefg"};
   f.click(1);
   f.click(5, mod_action);
   REQUIRE(f.selection() == sel{1, 5});
   f.drag(5, f.left_of(4));
   REQUIRE(f.names == "acdbfeg");
   REQUIRE(f.items_are("acdbfeg"));

   // The same elements go back where they were.
   CHECK(f.undo());
   CHECK(f.names == "abcdefg");
   CHECK(f.items_are("abcdefg"));
   CHECK(f.selection() == sel{1, 5});
   CHECK(f.flow_->size() == 3);
   CHECK(f.cell(3).left == f.cell(0).left);

   CHECK(f.redo());
   CHECK(f.names == "acdbfeg");
   CHECK(f.items_are("acdbfeg"));
   CHECK(f.selection() == sel{3, 4});
}

TEST_CASE("flow drop inserter undo: an erase", "[drop_inserter_undo]")
{
   flow_fixture f{"abcdefg"};
   f.click(2);
   f.click(3, mod_shift);
   f.click(6, mod_action);
   REQUIRE(f.selection() == sel{2, 3, 6});
   CHECK(f.key(key_code::_delete));
   REQUIRE(f.names == "abef");
   CHECK(f.flow_->focus_index() == -1);

   // The keys still come to the inserter.
   CHECK(f.key(key_code::z, mod_action));
   CHECK(f.names == "abcdefg");
   CHECK(f.items.size() == 7);
   CHECK(f.selection() == sel{2, 3, 6});
   CHECK(f.flow_->size() == 3);

   CHECK(f.key(key_code::z, mod_action | mod_shift));
   CHECK(f.names == "abef");
   CHECK(f.items_are("abef"));
   CHECK(f.selection().empty());
}

TEST_CASE("flow drop inserter: cut, paste, undo and redo"
 , "[drop_inserter_undo]")
{
   flow_fixture f{"abcdef"};
   set_clipboard({});
   f.click(0);
   f.click(1, mod_shift);
   CHECK(f.key(key_code::x, mod_action));
   REQUIRE(f.names == "cdef");
   CHECK(get_plain_text(get_clipboard({"text/plain"})) == "a\nb");

   // Pasted at the insertion point after e, at the end of the first row.
   f.click_at(f.right_of(2));
   REQUIRE(f.caret() == 3);
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.names == "cdeabf");
   CHECK(f.items.size() == 6);
   CHECK(f.caret() == 5);

   CHECK(f.undo());
   CHECK(f.names == "cdef");
   CHECK(f.items_are("cdef"));
   CHECK(f.caret() == 3);
   CHECK(f.undo());
   CHECK(f.names == "abcdef");
   CHECK(f.selection() == sel{0, 1});
   CHECK(f.redo());
   CHECK(f.redo());
   CHECK(f.names == "cdeabf");
   CHECK(f.caret() == 5);

   // Over a selection across the rows, in one step.
   f.click(3);
   f.click(4, mod_shift);
   REQUIRE(f.selection() == sel{3, 4});
   set_clipboard({{"text/plain", std::string{"x"}}});
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.names == "cdexf");
   CHECK(f.items.size() == 5);
   CHECK(f.caret() == 4);
   CHECK(f.undo());
   CHECK(f.names == "cdeabf");
   CHECK(f.items.size() == 6);
   CHECK(f.selection() == sel{3, 4});
   CHECK(f.redo());
   CHECK(f.names == "cdexf");
}

TEST_CASE("flow drop inserter undo: a drop", "[drop_inserter_undo]")
{
   flow_fixture f{"abcd"};
   payload pl{{"text/plain", std::string{"x\ny"}}};
   auto in = center_point(f.cell(0));
   headless::cursor_pos(f.tv.view_, in);
   f.tv.view_.track_drop({pl, in}, cursor_tracking::entering);
   f.tv.draw();
   headless::cursor_pos(f.tv.view_, f.right_of(1));
   f.tv.draw();
   REQUIRE(f.di->insertion_pos() == 2);
   CHECK(f.tv.view_.drop({pl, f.right_of(1)}));
   f.relayout();
   REQUIRE(f.names == "abxycd");

   CHECK(f.undo());
   CHECK(f.names == "abcd");
   CHECK(f.items_are("abcd"));
   CHECK(f.redo());
   CHECK(f.names == "abxycd");
   CHECK(f.items.size() == 6);
}

TEST_CASE("flow insertion point: clicks, arrows and paste"
 , "[insertion_point]")
{
   // Rows of three: a b c / d e f / g.
   flow_fixture f{"abcdefg"};
   std::vector<int> placed;
   f.di->on_place = [&](int ix) { placed.push_back(ix); };

   // On the edge between two items: the gap; the middle of an item: it.
   f.click_at(f.left_of(1));
   CHECK(f.caret() == 1);
   f.click_at(f.right_of(1));
   CHECK(f.caret() == 2);
   f.click(1);
   CHECK(f.selection() == sel{1});
   CHECK(f.caret() == -1);

   // Past the end of a row: the gap before the next row's first item.
   auto end_of_row = point{f.cell(2).right + 5, f.cell(2).top + 5};
   f.click_at(end_of_row);
   CHECK(f.caret() == 3);

   // Below the last row, beside its item: the end.
   f.click_at({f.cell(6).right + 30, f.cell(6).bottom + 5});
   CHECK(f.caret() == 7);

   // Left and right move it through the rows, one flat index at a time.
   f.click_at(f.left_of(2));
   CHECK(f.key(key_code::right));
   CHECK(f.caret() == 3);
   CHECK(f.key(key_code::right));
   CHECK(f.caret() == 4);
   CHECK(f.key(key_code::left, mod_shift));
   CHECK(f.selection() == sel{3});
   CHECK(f.key(key_code::left, mod_shift));
   CHECK(f.selection() == sel{2, 3});
   CHECK(f.key(key_code::right));
   CHECK(f.caret() == 4);
   CHECK(placed == std::vector<int>{1, 2, -1, 3, 7, 2, 3, 4, -1, 4});

   // The gap under the cursor, as a click finds it, once the second
   // with no hover after the keys has passed.
   std::this_thread::sleep_for(std::chrono::milliseconds(1100));
   // The cursor over a gap is the crosshair; over an item, the arrow.
   f.tv.view_.cursor(f.right_of(1), cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == 2);
   CHECK(headless::cursor() == cursor_type::cross_hair);
   f.tv.view_.cursor({f.cell(2).right + 5, f.cell(2).top + 5}
    , cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == 3);
   CHECK(headless::cursor() == cursor_type::cross_hair);
   f.tv.view_.cursor(center_point(f.cell(4)), cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == -1);
   CHECK(headless::cursor() == cursor_type::arrow);

   // A paste at it, across the rows, and undone.
   set_clipboard({{"text/plain", std::string{"x\ny"}}});
   CHECK(f.key(key_code::v, mod_action));
   CHECK(f.names == "abcdxyefg");
   CHECK(f.items.size() == 9);
   CHECK(f.caret() == 6);
   CHECK(f.undo());
   CHECK(f.names == "abcdefg");
   CHECK(f.items_are("abcdefg"));
   CHECK(f.caret() == 4);
}

TEST_CASE("flow insertion point: with no callbacks, none"
 , "[insertion_point]")
{
   flow_fixture f{"abcdefg"};
   f.di->on_paste = {};
   f.click_at(f.left_of(1));
   CHECK(f.selection() == sel{1});
   f.click_at({f.cell(2).right + 5, f.cell(2).top + 5});
   CHECK(f.selection() == sel{1});
   CHECK(!f.key(key_code::right));
   CHECK(f.caret() == -1);

   // The cursor is left alone.
   set_cursor(cursor_type::arrow);
   f.tv.view_.cursor(f.right_of(1), cursor_tracking::hovering);
   CHECK(headless::cursor() == cursor_type::arrow);
}

TEST_CASE("flow insertion point: shift click and shift"
 , "[insertion_point]")
{
   // Rows of three: a b c / d e f / g.
   flow_fixture f{"abcdefg"};

   // The crosshair over a gap; the arrow with shift held.
   f.click_at(f.left_of(1));
   REQUIRE(f.caret() == 1);
   std::this_thread::sleep_for(std::chrono::milliseconds(1100));
   f.tv.view_.cursor(f.right_of(4), cursor_tracking::hovering);
   CHECK(f.di->hover_pos() == 5);
   CHECK(headless::cursor() == cursor_type::cross_hair);
   headless::cursor_pos(f.tv.view_, f.right_of(4));
   f.tv.view_.key({key_code::left_shift, key_action::press, mod_shift});
   CHECK(headless::cursor() == cursor_type::arrow);
   f.tv.view_.key({key_code::left_shift, key_action::release, 0});
   CHECK(headless::cursor() == cursor_type::cross_hair);

   // Shift clicks from the insertion point at gap 1, across the rows
   // and back.
   f.click(4, mod_shift);
   CHECK(f.selection() == sel{1, 2, 3, 4});
   f.click(0, mod_shift);
   CHECK(f.selection() == sel{0});
   f.click_at(f.right_of(5), mod_shift);
   CHECK(f.selection() == sel{1, 2, 3, 4, 5});
}

TEST_CASE("flow selection highlight: a region across rows"
 , "[selection_highlight]")
{
   // Rows of three: a b c / d e f / g.
   flow_fixture f{"abcdefg"};
   drop_inserter_element::highlight_shapes got;
   rect box;
   f.di->on_draw_selection =
      [&](context const& ctx
       , drop_inserter_element::highlight_shapes const& s)
      {
         got = s;
         box = ctx.bounds;
      };

   // b to e: the first row's part to the right edge, the second's from
   // the left edge, with no space between them.
   f.s->set_selection({1, 2, 3, 4});
   f.relayout();
   REQUIRE(got.regions.size() == 2);
   auto const& r0 = got.regions[0];
   auto const& r1 = got.regions[1];
   CHECK(r0.left == f.cell(1).left);
   CHECK(r0.right == box.right);
   CHECK(r1.left == box.left);
   CHECK(r1.right == f.cell(4).right);
   CHECK(r0.top == f.cell(1).top);
   CHECK(r1.bottom == f.cell(4).bottom);
   CHECK(r0.bottom == r1.top);
}

#endif // headless
