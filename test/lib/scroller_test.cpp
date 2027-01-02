/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   The scroller: a click on the horizontal track pages horizontally; the
   keys report through on_scroll and need a bar; scrolling into view keeps
   clear of the bar on its own edge; the pointer redraws only around the
   bars; content that fits does not scroll; and a wheel gesture goes to
   the scroller, or to a knob only where the scroller cannot move, and
   stays with the one that took it.
=============================================================================*/
#include "test_support.hpp"
#include <chrono>
#include <thread>

using namespace cycfi::elements;
using namespace cycfi::elements::test;

namespace
{
   // Content of a fixed size.
   struct content : element
   {
      content(point s) : size{s} {}
      view_limits limits(basic_context const&) const override { return {size, size}; }
      point size;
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

   // A 100 by 100 view holding a scroller over content of `size`.
   struct scroller_view : test_view
   {
      scroller_view(point size)
       : test_view{extent{100, 100}, 1}
       , sc{share(scroller(content{size}))}
      {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         headless::open(view_);
#endif
         sc->on_scroll = [this](point p) { ++calls; last = p; };
         view_.content(hold(sc));
         view_.layout();
         draw();
      }

      context ctx() { return {view_, cnv, sc.get(), rect{0, 0, 100, 100}}; }

      bool key(key_code k)
      {
         auto c = ctx();
         return sc->key(c, key_info{k, key_action::press, 0});
      }

      std::shared_ptr<proxy<content, scroller_base>> sc;
      int calls = 0;
      point last;
   };
}

TEST_CASE("scroller: a click on the horizontal track pages horizontally", "[scroller]")
{
   // 400 wide in 100: a horizontal bar, its thumb a quarter of the track.
   scroller_view sv{{400, 80}};
   auto c = sv.ctx();
   sv.sc->click(c, left({90, 95}, true));        // right of the thumb
   sv.sc->click(c, left({90, 95}, false));
   CHECK(sv.sc->halign() == Approx(0.25));       // one page, not to the end
   CHECK(sv.sc->valign() == 0);
   CHECK(sv.calls == 1);
}

TEST_CASE("scroller: the keys report through on_scroll", "[scroller]")
{
   scroller_view sv{{80, 400}};                  // a vertical bar
   CHECK(sv.key(key_code::end));
   CHECK(sv.sc->valign() == 1);
   CHECK(sv.calls == 1);
   CHECK(sv.last.y == 1);
   CHECK(sv.key(key_code::page_up));
   CHECK(sv.sc->valign() == Approx(0.75));
   CHECK(sv.calls == 2);
}

TEST_CASE("scroller: without a vertical bar, the keys are left alone", "[scroller]")
{
   scroller_view sv{{400, 80}};                  // a horizontal bar only
   CHECK(!sv.key(key_code::page_down));
   CHECK(!sv.key(key_code::end));
   CHECK(sv.sc->valign() == 0);
   CHECK(sv.calls == 0);
}

TEST_CASE("scroller: scrolling into view keeps clear of the bar's own edge", "[scroller]")
{
   // A vertical bar only, at the right: the bottom edge is clear, so a
   // rectangle near the bottom is in view as it is.
   scroller_view sv{{80, 400}};
   auto c = sv.ctx();
   CHECK(!sv.sc->scroll_into_view(c, rect{10, 92, 20, 98}));
   CHECK(sv.sc->valign() == 0);

   // Under the bar, at the right, it is not: but the content is no wider
   // than the port, so there is nowhere to scroll to.
   CHECK(!sv.sc->scroll_into_view(c, rect{92, 10, 98, 20}));
}

#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
// The repainted areas are reported by the headless host only.
TEST_CASE("scroller: the pointer redraws only around the bars", "[scroller]")
{
   scroller_view sv{{80, 400}};                  // a vertical bar, at x 90 to 100
   auto c = sv.ctx();
   headless::take_invalidated(sv.view_);

   // Away from the bar: nothing to redraw.
   sv.sc->cursor(c, {30, 30}, cursor_tracking::hovering);
   sv.sc->cursor(c, {40, 50}, cursor_tracking::hovering);
   sv.view_.poll();
   CHECK(headless::take_invalidated(sv.view_).empty());

   // Over the bar, and on leaving it: the bar is redrawn.
   CHECK(sv.sc->cursor(c, {95, 30}, cursor_tracking::hovering));
   sv.view_.poll();
   CHECK(!headless::take_invalidated(sv.view_).empty());
   sv.sc->cursor(c, {40, 30}, cursor_tracking::hovering);
   sv.view_.poll();
   CHECK(!headless::take_invalidated(sv.view_).empty());

   // Then away from it again: nothing.
   sv.sc->cursor(c, {30, 40}, cursor_tracking::hovering);
   sv.view_.poll();
   CHECK(headless::take_invalidated(sv.view_).empty());
}
#endif

TEST_CASE("scroller: content that fits does not scroll", "[scroller]")
{
   scroller_view sv{{80, 80}};
   auto c = sv.ctx();
   sv.sc->scroll(c, {-5, -5}, {50, 50});
   CHECK(sv.sc->halign() == 0);
   CHECK(sv.sc->valign() == 0);
   CHECK(sv.calls == 0);

   // Exactly the size of the port: the same, and no division by zero.
   scroller_view exact{{100, 100}};
   auto e = exact.ctx();
   exact.sc->scroll(e, {-5, -5}, {50, 50});
   CHECK(exact.sc->halign() == 0);
   CHECK(exact.sc->valign() == 0);
   CHECK(exact.calls == 0);
}

namespace
{
   // A 100 by 100 view holding `e`, with a 50 pixel knob somewhere in it.
   struct wheel_view : test_view
   {
      template <typename E>
      wheel_view(std::shared_ptr<basic_dial> d_, E&& e)
       : test_view{extent{100, 100}, 1}
       , d{d_}
      {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         headless::open(view_);
#endif
         view_.content(std::forward<E>(e));
         view_.layout();
         draw();
      }

      // One wheel event: the first of a gesture, after a pause longer
      // than the 100 ms that ends one, or the next one at once.
      void wheel(point dir, point p, bool begins)
      {
         if (begins)
            std::this_thread::sleep_for(std::chrono::milliseconds{150});
         view_.scroll(dir, p);
      }

      std::shared_ptr<basic_dial> d;
   };

   std::shared_ptr<basic_dial> knob()
   {
      return share(dial(basic_knob<50>(), 0.5));
   }
}

TEST_CASE("scroller: the wheel over a knob scrolls, the knob is left"
   , "[scroller]")
{
   auto d = knob();
   auto sc = share(
      vscroller(vtile(align_left(hold(d)), content{{100, 300}})));
   wheel_view wv{d, hold(sc)};

   wv.wheel({0, -10}, {25, 25}, true);
   CHECK(sc->valign() > 0);
   CHECK(d->value() == 0.5);
}

TEST_CASE("scroller: at its limit, the knob waits for a new gesture"
   , "[scroller]")
{
   // The knob is at the bottom: scrolling down brings it under the
   // pointer as the scroller reaches its limit.
   auto d = knob();
   auto sc = share(
      vscroller(vtile(content{{100, 150}}, align_left(hold(d)))));
   wheel_view wv{d, hold(sc)};

   wv.wheel({0, -60}, {25, 75}, true);
   wv.wheel({0, -60}, {25, 75}, false);
   CHECK(sc->valign() == 1);
   CHECK(d->value() == 0.5);
   wv.wheel({0, -60}, {25, 75}, false);       // same gesture, at the limit
   CHECK(d->value() == 0.5);

   wv.wheel({0, -60}, {25, 75}, true);        // a new one
   CHECK(sc->valign() == 1);
   CHECK(d->value() != 0.5);
}

TEST_CASE("scroller: a knob where nothing can scroll takes the wheel"
   , "[scroller]")
{
   auto d = knob();
   auto sc = share(
      vscroller(vtile(align_left(hold(d)), content{{100, 40}})));
   wheel_view wv{d, hold(sc)};

   wv.wheel({0, -10}, {25, 25}, true);
   CHECK(sc->valign() == 0);
   CHECK(d->value() != 0.5);
}

TEST_CASE("scroller: nested scrollers take the wheel by its direction"
   , "[scroller]")
{
   // A knob in a horizontal scroller, in a vertical one: 250 across in
   // 100, and 250 down in 100.
   auto d = knob();
   auto inner = share(hscroller(htile(hold(d), content{{200, 50}})));
   auto outer = share(vscroller(vtile(hold(inner), content{{100, 200}})));
   wheel_view wv{d, hold(outer)};

   // Mostly down: the outer scroller's, though the inner could move across.
   wv.wheel({-3, -20}, {25, 25}, true);
   CHECK(outer->valign() == Approx(20.0 / 150));
   CHECK(inner->halign() == 0);
   CHECK(d->value() == 0.5);

   // Mostly across: the inner one's.
   wv.wheel({-30, 2}, {25, 25}, true);
   CHECK(inner->halign() == Approx(30.0 / 150));
   CHECK(outer->valign() == Approx(20.0 / 150));
   CHECK(d->value() == 0.5);
}

TEST_CASE("scroller: a gesture stays with the scroller past its end"
   , "[scroller]")
{
   // The pointer starts over plain content, right of where the knob
   // comes up, and moves left; the knob comes under it as the gesture
   // goes on, past the scroller's end: the knob is left.
   auto d = knob();
   auto sc = share(
      vscroller(vtile(content{{100, 100}}, align_left(hold(d)))));
   wheel_view wv{d, hold(sc)};

   wv.wheel({0, -20}, {75, 75}, true);
   for (int i = 0; i != 8; ++i)
      wv.wheel({0, -20}, {25, 75}, false);
   CHECK(sc->valign() == 1);
   CHECK(d->value() == 0.5);
}

TEST_CASE("scroller: a gesture that starts on a knob stays with the knob"
   , "[scroller]")
{
   // The knob is in a horizontal scroller that can move across. A turn
   // down starts on the knob; the same gesture, turning across and off
   // the knob, still turns the knob and leaves the scroller.
   auto d = knob();
   auto sc = share(
      hscroller(htile(align_top(hold(d)), content{{200, 100}})));
   wheel_view wv{d, hold(sc)};

   wv.wheel({0, -10}, {25, 25}, true);
   auto const turned = d->value();
   CHECK(turned != 0.5);
   wv.wheel({-20, 0}, {75, 75}, false);
   CHECK(sc->halign() == 0);
   CHECK(d->value() != turned);
}

TEST_CASE("scroller: scrolling into view right after a gesture the knob took"
   , "[scroller]")
{
   // Up, at the top: the scroller cannot move, so the knob takes the
   // gesture. Within the 100 ms that ends it, a part at the bottom is
   // brought into view: the scroller moves, and the knob is left.
   auto d = knob();
   auto sc = share(
      vscroller(vtile(align_left(hold(d)), content{{100, 300}})));
   wheel_view wv{d, hold(sc)};

   wv.wheel({0, 10}, {25, 25}, true);
   CHECK(sc->valign() == 0);
   auto const turned = d->value();
   CHECK(turned != 0.5);

   context c{wv.view_, wv.cnv, sc.get(), rect{0, 0, 100, 100}};
   CHECK(sc->scroll_into_view(c, rect{10, 300, 20, 340}));
   CHECK(sc->valign() > 0);
   CHECK(d->value() == turned);
}

namespace
{
   // A leaf that takes the focus, and the click.
   struct focusable : element
   {
      focusable(point s) : size{s} {}
      view_limits limits(basic_context const&) const override
      {
         return {size, size};
      }
      bool wants_focus() const override { return true; }
      bool wants_control() const override { return true; }
      bool click(context const&, mouse_button) override { return true; }
      point size;
   };
}

TEST_CASE("scroller: a click inside leaves an outer scroller", "[scroller]")
{
   // As Ascend's console: a vertical scroller over a row whose first part
   // scrolls across, 300 tall in 100. Scrolled to the bottom, a click on
   // the inner part gives it the focus, and brings it into view. Taller
   // than the view, it fills it already: the outer one stays put.
   test_view tv{extent{100, 100}, 1};
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
   headless::open(tv.view_);
#endif
   auto outer = share(vscroller(htile(
      hscroller(htile(focusable{{200, 300}}, focusable{{200, 300}}))
    , focusable{{20, 300}}
   )));
   tv.view_.content(hold(outer));
   tv.view_.layout();
   outer->valign(1);
   tv.draw();

   tv.view_.click(left({30, 50}, true));
   tv.view_.click(left({30, 50}, false));
   CHECK(outer->valign() == 1);
}
