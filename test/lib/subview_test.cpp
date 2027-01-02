/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   subview: a native child view attaches to a view at its bounds, the
   last attached in front; it hides, moves and detaches; the view's
   pointer events are kept off it; and it detaches when either it or the
   view goes. On macOS the test reads the NSViews back from AppKit and
   sends the view real mouse events; on Windows it reads the child
   windows; on the headless host it reads the view's own record.
=============================================================================*/
#include "test_support.hpp"
#include <elements/subview.hpp>
#include <cmath>

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
# include <AppKit/AppKit.h>   // built as Objective-C++ on macOS
#elif defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
# include <algorithm>
#endif

using namespace cycfi::elements;
using namespace cycfi::elements::test;

namespace
{
   // The visible subviews of v, back to front, in v's coordinates.
   std::vector<rect> shown(base_view& v)
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
      std::vector<rect> frames;
      NSView* parent = (__bridge NSView*) v.host();
      for (NSView* sv in [parent subviews])
      {
         if ([sv isHidden])
            continue;
         auto f = [sv frame];
         frames.push_back({
            float(f.origin.x), float(f.origin.y)
          , float(f.origin.x + f.size.width)
          , float(f.origin.y + f.size.height)
         });
      }
      return frames;
#elif defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
      // Windows lists a window's children front to back, in pixels.
      std::vector<rect> frames;
      HWND parent = v.host();
      float const scale = GetDpiForWindow(parent) / 96.0f;
      for (HWND sv = GetWindow(parent, GW_CHILD); sv
         ; sv = GetWindow(sv, GW_HWNDNEXT))
      {
         if (!IsWindowVisible(sv))
            continue;
         RECT r;
         GetWindowRect(sv, &r);
         MapWindowPoints(nullptr, parent, reinterpret_cast<POINT*>(&r), 2);
         frames.push_back({
            r.left / scale, r.top / scale
          , r.right / scale, r.bottom / scale
         });
      }
      std::reverse(frames.begin(), frames.end());
      return frames;
#elif defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      return headless::subviews(v);
#else
      return {};
#endif
   }

   // Whether the subviews shown are at the bounds given. Windows places
   // a child window in whole pixels, so at a scale such as 1.25 a bound
   // may be off by less than one.
   bool at(std::vector<rect> const& shown_, std::vector<rect> const& bounds)
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
      float const within = 1.0f;
#else
      float const within = 0.0f;
#endif
      auto same = [=](float a, float b)
      {
         return std::abs(a - b) <= within;
      };
      if (shown_.size() != bounds.size())
         return false;
      for (std::size_t i = 0; i != bounds.size(); ++i)
      {
         auto const& a = shown_[i];
         auto const& b = bounds[i];
         if (!same(a.left, b.left) || !same(a.top, b.top)
            || !same(a.right, b.right) || !same(a.bottom, b.bottom))
            return false;
      }
      return true;
   }

   bool has_subviews()
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA) \
   || defined(ELEMENTS_HOST_UI_LIBRARY_WIN32) \
   || defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      return true;
#else
      return false;
#endif
   }

   rect const at_a{10, 20, 110, 80};
   rect const at_b{50, 50, 150, 150};
}

TEST_CASE("A subview attaches to a view at its bounds, the last in front")
{
   if (!has_subviews())
      return;

   test_view tv;
   subview a{at_a};
   subview b{at_b};
   REQUIRE(a.host() != nullptr);
   CHECK(a.parent() == nullptr);
   CHECK(shown(tv.view_).empty());

   a.attach(tv.view_);
   CHECK(a.parent() == &tv.view_);
   CHECK(at(shown(tv.view_), {at_a}));
#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
   CHECK([(__bridge NSView*) a.host() superview]
      == (__bridge NSView*) tv.view_.host());
#elif defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
   CHECK(GetParent(a.host()) == tv.view_.host());
#endif

   b.attach(tv.view_);
   CHECK(at(shown(tv.view_), {at_a, at_b}));

   // Attached again, it comes to the front.
   a.attach(tv.view_);
   CHECK(at(shown(tv.view_), {at_b, at_a}));

   rect const moved{0, 0, 40, 30};
   a.bounds(moved);
   CHECK(a.bounds() == moved);
   CHECK(at(shown(tv.view_), {at_b, moved}));
}

TEST_CASE("A subview hides, and detaches")
{
   if (!has_subviews())
      return;

   test_view tv;
   subview a{at_a};
   a.attach(tv.view_);

   a.show(false);
   CHECK(!a.is_visible());
   CHECK(shown(tv.view_).empty());
   a.show(true);
   CHECK(at(shown(tv.view_), {at_a}));

   a.detach();
   CHECK(a.parent() == nullptr);
   CHECK(shown(tv.view_).empty());
}

TEST_CASE("The view's pointer events are kept off its visible subviews")
{
   if (!has_subviews())
      return;

   test_view tv;
   subview a{at_a};
   point const on{50, 50};
   point const off{200, 200};

   CHECK(!tv.view_.on_subview(on));
   a.attach(tv.view_);
   CHECK(tv.view_.on_subview(on));
   CHECK(!tv.view_.on_subview(off));
   a.show(false);
   CHECK(!tv.view_.on_subview(on));
   a.show(true);
   a.detach();
   CHECK(!tv.view_.on_subview(on));
}

TEST_CASE("A subview detaches when either it or its view goes")
{
   if (!has_subviews())
      return;

   subview outlives{at_a};
   {
      test_view tv;
      outlives.attach(tv.view_);
   }
   CHECK(outlives.parent() == nullptr);
#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
   CHECK([(__bridge NSView*) outlives.host() superview] == nil);
#elif defined(ELEMENTS_HOST_UI_LIBRARY_WIN32)
   CHECK(IsWindow(outlives.host()));
   CHECK(GetParent(outlives.host()) == nullptr);
#endif

   test_view tv;
   {
      subview gone{at_a};
      gone.attach(tv.view_);
   }
   CHECK(shown(tv.view_).empty());
   CHECK(!tv.view_.on_subview({50, 50}));
}

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
namespace
{
   // A view that keeps the pointer events its host gives it.
   struct pointer_log : view
   {
      using view::view;

      void cursor(point p, cursor_tracking status) override
      {
         statuses.push_back(status);
         view::cursor(p, status);
      }

      void scroll(point dir, point p) override
      {
         ++scrolls;
         view::scroll(dir, p);
      }

      std::vector<cursor_tracking>  statuses;
      int                           scrolls = 0;
   };

   NSEvent* mouse_moved(NSView* v, point p)
   {
      NSPoint const at =
         [v convertPoint : NSMakePoint(p.x, p.y) toView : nil];
      return [NSEvent mouseEventWithType : NSEventTypeMouseMoved
         location : at modifierFlags : 0 timestamp : 0
         windowNumber : [[v window] windowNumber] context : nil
         eventNumber : 0 clickCount : 0 pressure : 0];
   }

   NSEvent* scroll_wheel(NSView* v, point p)
   {
      NSPoint const at =
         [v convertPoint : NSMakePoint(p.x, p.y) toView : nil];
      CGEventRef e = CGEventCreateScrollWheelEvent(
         nullptr, kCGScrollEventUnitPixel, 1, 10);
      // An event made from a CGEvent has no window, so its location in
      // the window is its place on screen, which a CGEvent gives from the
      // top of the main screen.
      CGFloat const top = NSMaxY([[NSScreen screens][0] frame]);
      CGEventSetLocation(e, CGPointMake(at.x, top - at.y));
      NSEvent* ns = [NSEvent eventWithCGEvent : e];
      CFRelease(e);
      return ns;
   }
}

TEST_CASE("Over a subview, the pointer has left the view")
{
   window win{"subview test", window::bare, {0, 0, 300, 200}};
   pointer_log log{win};
   subview a{at_a};
   a.attach(log);
   NSView* v = (__bridge NSView*) log.host();

   [v mouseMoved : mouse_moved(v, {200, 150})];
   [v mouseMoved : mouse_moved(v, {50, 50})];      // onto the subview
   [v mouseMoved : mouse_moved(v, {60, 50})];      // still on it
   [v mouseMoved : mouse_moved(v, {200, 150})];    // back off it

   using ct = cursor_tracking;
   CHECK(log.statuses
      == std::vector<ct>{ct::hovering, ct::leaving, ct::entering});

   // A wheel the subview does not take comes up to the view, which
   // leaves it be.
   [v scrollWheel : scroll_wheel(v, {50, 50})];
   CHECK(log.scrolls == 0);
   [v scrollWheel : scroll_wheel(v, {200, 150})];
   CHECK(log.scrolls == 1);
}
#endif
