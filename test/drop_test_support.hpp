/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Shared support for the tests that click and drag: a mouse button, a
   wait, and the base of the fixtures that put items in a drop inserter.
   The fixture places the cursor through the headless host, so it is
   there only.
=============================================================================*/
#if !defined(ELEMENTS_DROP_TEST_SUPPORT_JANUARY_2_2027)
#define ELEMENTS_DROP_TEST_SUPPORT_JANUARY_2_2027

#include "test_support.hpp"
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace cycfi::elements::test
{
   inline constexpr auto bkd_color = rgba(35, 35, 37, 255);
   inline constexpr auto cell_color = rgba(90, 90, 100, 255);

   // The left button, pressed or released at `p`.
   inline mouse_button left(point p, bool down)
   {
      mouse_button b{};
      b.state = mouse_button::left;
      b.down = down;
      b.num_clicks = 1;
      b.pos = p;
      return b;
   }

   // Lets `t` pass, then runs the view's posted work.
   inline void wait(
      view& v, std::chrono::milliseconds t = std::chrono::milliseconds{1})
   {
      std::this_thread::sleep_for(t);
      v.poll();
   }

#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
   // Items in a drop inserter with a margin of 10 (15 at the bottom), so
   // the cursor can be over the inserter but off the items. A fixture
   // derived from it makes the items, and opens them.
   struct inserter_fixture
   {
      using indices = std::vector<std::size_t>;
      using inserter_ptr = std::shared_ptr<drop_inserter_element>;
      using button = mouse_button::what;

      explicit          inserter_fixture(extent size, float scale = 1);
      virtual           ~inserter_fixture() = default;

      void              open(
                           element_ptr items, std::string type
                         , float width = 0);
      virtual void      draw()               { tv.draw(); }
      void              relayout();

      virtual rect      item(std::size_t i);
      point             left_of(std::size_t i);
      point             right_of(std::size_t i);
      point             above(std::size_t i);
      point             below(std::size_t i);

      void              click(std::size_t i, int mods = 0);
      void              click_at(
                           point p, int mods = 0
                         , button state = mouse_button::left
                         , int clicks = 1);
      void              drag(std::size_t from, point to);
      void              carry(payload const& pl, point p);
      int               hover(point p);
      bool              key(key_code k, int mods = 0);
      bool              undo();
      bool              redo();

      indices           selection() const    { return s->get_selection(); }
      std::size_t       size() const         { return c->items().size(); }

      test_view         tv;
      inserter_ptr      di;
      selection_list_element* s = nullptr;
      composite_base*   c = nullptr;
      payload           files{{"text/uri-list", "file:///tmp/a.jpg"}};
   };

   ////////////////////////////////////////////////////////////////////////////
   // Inline implementation
   ////////////////////////////////////////////////////////////////////////////
   inline inserter_fixture::inserter_fixture(extent size, float scale)
    : tv{size, scale}
   {
      headless::open(tv.view_);
   }

   // `type` is what the inserter takes; `width`, if any, is its own. The
   // derived fixture draws it once it is ready.
   inline void inserter_fixture::open(
      element_ptr items, std::string type, float width)
   {
      di = share(drop_inserter(
         margin({10, 10, 15, 10}, hold(items)), {type}));
      if (width > 0)
         tv.view_.content(
            align_left_top(hsize(width, hold(di))), box(bkd_color));
      else
         tv.view_.content(align_left_top(hold(di)), box(bkd_color));
      s = find_subject<selection_list_element*>(di.get());
      c = find_subject<composite_base*>(s);
      REQUIRE(s);
      REQUIRE(c);
   }

   // A flow lays out its rows, then asks for the view's layout again, now
   // that its height follows them.
   inline void inserter_fixture::relayout()
   {
      tv.view_.layout();
      tv.draw();
      wait(tv.view_);
      tv.view_.layout();
      tv.draw();
   }

   // The bounds of item `i`.
   inline rect inserter_fixture::item(std::size_t i)
   {
      rect r;
      tv.view_.in_context_do(*c, [&](context const& ctx)
      {
         r = c->item_bounds(ctx, i);
      });
      return r;
   }

   inline point inserter_fixture::left_of(std::size_t i)
   {
      auto const r = item(i);
      return {r.left + 2, r.top + r.height() / 2};
   }

   inline point inserter_fixture::right_of(std::size_t i)
   {
      auto const r = item(i);
      return {r.right - 2, r.top + r.height() / 2};
   }

   inline point inserter_fixture::above(std::size_t i)
   {
      return {30, item(i).top + 2};
   }

   inline point inserter_fixture::below(std::size_t i)
   {
      return {30, item(i).bottom - 2};
   }

   inline void inserter_fixture::click(std::size_t i, int mods)
   {
      auto b = left(center_point(item(i)), true);
      b.modifiers = mods;
      tv.view_.click(b);
      b.down = false;
      tv.view_.click(b);
      wait(tv.view_);
   }

   inline void inserter_fixture::click_at(
      point p, int mods, button state, int clicks)
   {
      auto b = left(p, true);
      b.modifiers = mods;
      b.state = state;
      b.num_clicks = clicks;
      tv.view_.click(b);
      b.down = false;
      tv.view_.click(b);
      wait(tv.view_);
      draw();
   }

   // Drag the selected item `from` to `to` and let go.
   inline void inserter_fixture::drag(std::size_t from, point to)
   {
      auto at = center_point(item(from));
      tv.view_.click(left(at, true));
      wait(tv.view_, std::chrono::milliseconds{300});
      headless::cursor_pos(tv.view_, to);
      tv.view_.drag(left(to, true));
      wait(tv.view_);
      tv.draw();
      tv.view_.click(left(to, false));
      wait(tv.view_);
      draw();
   }

   // A drag of `pl` from outside, to `p`. The view starts tracking only
   // over an item, so the drag enters on the first one and then moves to
   // `p`, where the view sends nothing more, as when the cursor is between
   // events.
   inline void inserter_fixture::carry(payload const& pl, point p)
   {
      if (size())
      {
         auto in = center_point(item(0));
         headless::cursor_pos(tv.view_, in);
         tv.view_.track_drop({pl, in}, cursor_tracking::entering);
         tv.draw();
      }
      headless::cursor_pos(tv.view_, p);
      tv.draw();
   }

   // Hover a file drag at `p`: gives the insertion position.
   inline int inserter_fixture::hover(point p)
   {
      carry(files, p);
      return di->insertion_pos();
   }

   inline bool inserter_fixture::key(key_code k, int mods)
   {
      bool r = tv.view_.key(key_info{k, key_action::press, mods});
      draw();
      return r;
   }

   inline bool inserter_fixture::undo()
   {
      bool r = tv.view_.undo();
      draw();
      return r;
   }

   inline bool inserter_fixture::redo()
   {
      bool r = tv.view_.redo();
      draw();
      return r;
   }
#endif
}

#endif
