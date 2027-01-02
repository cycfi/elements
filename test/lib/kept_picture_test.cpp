/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   On macOS with Skia, a view keeps its picture between paints, and a
   paint draws into it only the areas the view asked to refresh, unless
   AppKit asks for more. What a paint shows must be the content as it is
   now. The test calls the view's paint itself (see draw_kept in
   base_view.mm), with a surface on the CPU standing for the drawable.
=============================================================================*/
#include "test_support.hpp"

#if defined(ELEMENTS_HOST_UI_LIBRARY_COCOA) && defined(ARTIST_SKIA)
# include <AppKit/AppKit.h>   // built as Objective-C++ on macOS
# include <SkColor.h>
# include <SkImageInfo.h>
# include <SkPixmap.h>
# include <SkSurface.h>

// What the view does at each refresh and paint.
@interface NSView (kept_picture_test)
- (float) hdpi_scale;
- (void) refreshed : (NSRect) r;
- (bool) draw_kept : (SkSurface*) target : (NSRect) dirty;
@end

using namespace cycfi::elements;
using namespace cycfi::elements::test;

namespace
{
   // A box in a color that can be changed.
   struct swatch : element
   {
      void draw(context const& ctx) override
      {
         ctx.canvas.fill_style(fill);
         ctx.canvas.fill_rect(ctx.bounds);
      }

      color fill = colors::red;
   };

   // A view of two swatches side by side, each 50 wide, and its paint.
   struct kept_view
   {
      kept_view()
      {
         tv.view_.content(htile(hold(left), hold(right)));
         tv.view_.layout();
         scale = [ns hdpi_scale];
         resize(100, 100);
      }

      void resize(float w, float h)
      {
         drawable = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(
            int(w * scale), int(h * scale)));
      }

      // The view asks to refresh area.
      void refresh(rect area)
      {
         [ns refreshed : rect_of(area)];
      }

      // AppKit asks to draw area.
      bool paint(rect area)
      {
         return [ns draw_kept : drawable.get() : rect_of(area)];
      }

      // The color shown at (x, y), in the view's units.
      SkColor at(float x, float y)
      {
         SkPixmap pixels;
         if (!drawable->peekPixels(&pixels))
            return 0;
         return pixels.getColor(int(x * scale), int(y * scale));
      }

      static NSRect rect_of(rect r)
      {
         return NSMakeRect(r.left, r.top, r.width(), r.height());
      }

      test_view               tv{extent{100, 100}};
      std::shared_ptr<swatch> left = share(swatch{});
      std::shared_ptr<swatch> right = share(swatch{});
      id                      ns = (__bridge id) tv.view_.host();
      float                   scale = 1;
      sk_sp<SkSurface>        drawable;
   };

   rect const all{0, 0, 100, 100};
   rect const right_half{50, 0, 100, 100};
}

TEST_CASE("kept picture: a paint shows the content as it is now"
   , "[kept_picture]")
{
   kept_view v;
   REQUIRE(v.paint(all));
   CHECK(v.at(25, 50) == SK_ColorRED);
   CHECK(v.at(75, 50) == SK_ColorRED);

   // Asked to refresh the right half: it changes, the left half is kept.
   v.right->fill = colors::blue;
   v.refresh(right_half);
   REQUIRE(v.paint(right_half));
   CHECK(v.at(25, 50) == SK_ColorRED);
   CHECK(v.at(75, 50) == SK_ColorBLUE);

   // Asked to refresh a part of the right half, and AppKit asks for the
   // whole view: all of it is drawn.
   v.left->fill = colors::blue;
   v.right->fill = colors::red;
   v.refresh({60, 0, 100, 100});
   REQUIRE(v.paint(all));
   CHECK(v.at(25, 50) == SK_ColorBLUE);
   CHECK(v.at(55, 50) == SK_ColorRED);
   CHECK(v.at(75, 50) == SK_ColorRED);

   // A drawable of another size: the picture is made again, all of it.
   v.left->fill = colors::red;
   v.right->fill = colors::blue;
   v.resize(100, 50);
   REQUIRE(v.paint(right_half));
   CHECK(v.at(25, 25) == SK_ColorRED);
   CHECK(v.at(75, 25) == SK_ColorBLUE);
}

TEST_CASE("kept picture: areas far apart are each drawn", "[kept_picture]")
{
   // Two areas asked for, far apart: AppKit asks for one rectangle around
   // both, and the paint draws the two, not what lies between them.
   kept_view v;
   REQUIRE(v.paint(all));

   v.left->fill = colors::blue;
   v.right->fill = colors::blue;
   v.refresh({0, 0, 10, 10});
   v.refresh({90, 90, 100, 100});
   REQUIRE(v.paint(all));
   CHECK(v.at(5, 5) == SK_ColorBLUE);
   CHECK(v.at(95, 95) == SK_ColorBLUE);
   CHECK(v.at(25, 50) == SK_ColorRED);    // kept from before
   CHECK(v.at(75, 50) == SK_ColorRED);
}
#endif
