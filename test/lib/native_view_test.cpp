/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   native_view: the native view is made at the first draw, in the view
   the element is drawn in, over the element's bounds; it follows the
   view's scale; and it goes with the element. On macOS the test reads the
   NSView back from AppKit; on the headless host, the view's own record.
=============================================================================*/
#include "test_support.hpp"

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
# include <AppKit/AppKit.h>   // built as Objective-C++ on macOS
#endif

using namespace cycfi::elements;
using namespace cycfi::elements::test;

namespace
{
   // The native views made in v, with their frames in v's coordinates.
   std::vector<rect> native_frames(view& v)
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
      std::vector<rect> frames;
      NSView* parent = (__bridge NSView*) v.host();
      for (NSView* child in [parent subviews])
      {
         auto f = [child frame];
         frames.push_back({
            float(f.origin.x), float(f.origin.y)
          , float(f.origin.x + f.size.width)
          , float(f.origin.y + f.size.height)
         });
      }
      return frames;
#elif defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      return headless::native_children(v);
#else
      return {};
#endif
   }

   bool same(rect a, rect b)
   {
      return a.left == Approx(b.left) && a.top == Approx(b.top)
         && a.right == Approx(b.right) && a.bottom == Approx(b.bottom);
   }

   struct native_test_view : test_view
   {
      native_test_view()
       : test_view{{400, 300}}
       , nv{share(native_view{{80, 60}})}
      {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         headless::open(view_);
#endif
         nv->on_attach = [this](host_view_handle h)
         {
            ++attached;
            attached_to = h;
         };
         view_.content(align_left_top(margin({30, 20, 0, 0}, hold(nv))));
         view_.layout();
      }

      std::shared_ptr<native_view>  nv;
      int                           attached = 0;
      host_view_handle              attached_to = nullptr;
   };
}

TEST_CASE("A native view is made at the first draw, over the element")
{
   native_test_view tv;
   CHECK(tv.nv->host() == nullptr);
   CHECK(native_frames(tv.view_).empty());

   tv.draw();
   REQUIRE(tv.nv->host() != nullptr);
   CHECK(tv.attached == 1);
   CHECK(tv.attached_to == tv.nv->host());

   auto frames = native_frames(tv.view_);
   REQUIRE(frames.size() == 1);
   CHECK(same(frames[0], {30, 20, 110, 80}));

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA)
   NSView* child = (__bridge NSView*) tv.nv->host();
   CHECK([child superview] == (__bridge NSView*) tv.view_.host());
#endif

   // Drawn again, it is the same native view.
   tv.draw();
   CHECK(tv.attached == 1);
   CHECK(native_frames(tv.view_).size() == 1);
}

TEST_CASE("A native view follows the view's scale")
{
   native_test_view tv;
   tv.view_.scale(2);
   tv.draw();
   auto frames = native_frames(tv.view_);
   REQUIRE(frames.size() == 1);
   CHECK(same(frames[0], {60, 40, 220, 160}));
}

TEST_CASE("A native view goes with its element")
{
   native_test_view tv;
   tv.draw();
   REQUIRE(native_frames(tv.view_).size() == 1);

   tv.view_.content(element{});
   tv.nv.reset();
   CHECK(native_frames(tv.view_).empty());
}
