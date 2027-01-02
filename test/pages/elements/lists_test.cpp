/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Asserts the claims of docs/modules/ROOT/pages/elements/lists.adoc and
   draws its figures. The figures land in the build's results directory;
   copy them to docs/modules/ROOT/images/elements/ to update the page.
=============================================================================*/
#include "test_support.hpp"
#include <string>
#include <vector>
#include <algorithm>
#include <memory>

using namespace cycfi::elements;
using namespace cycfi::elements::test;

namespace
{
   auto constexpr bkd_color = rgba(35, 35, 37, 255);

   void open(test_view& tv)
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      headless::open(tv.view_);
#endif
   }

   // A list of `size` cells, each made by `make`, drawn in a view.
   struct list_view : test_view
   {
      template <typename Make>
      list_view(std::size_t size, Make make)
       : test_view{extent{200, 200}}
       , l{share(list(basic_vcell_composer(size, make)))}
      {
         open(*this);
         view_.content(hold(l), box(bkd_color));
         view_.layout();
         draw();
      }

      std::shared_ptr<list> l;
   };

   using strings = std::vector<std::string>;

   // A list with a label for each of `items`.
   struct labels_view : list_view
   {
      explicit labels_view(strings& items)
       : list_view{items.size(),
            [&items](std::size_t i) { return share(label(items[i])); }}
      {}

      void check_labels(strings const& items)
      {
         REQUIRE(l->size() == items.size());
         for (std::size_t i = 0; i != items.size(); ++i)
         {
            auto lbl = dynamic_cast<text_reader_u8*>(&l->at(i));
            REQUIRE(lbl);
            CHECK(lbl->get_text() == items[i]);
         }
      }
   };
}

TEST_CASE("lists page: an empty list, with derived limits", "[lists_page]")
{
   // The composer is asked for no cell.
   int asked = 0;
   list_view v{0,
      [&](std::size_t) -> element_ptr
      {
         ++asked;
         return share(label("?"));
      }};
   CHECK(asked == 0);
}

TEST_CASE("lists page: two inserts before a draw", "[lists_page]")
{
   strings items = {"a", "b"};
   labels_view v{items};
   items.insert(items.begin(), "x");
   v.l->insert(0, 1);
   items.insert(items.begin(), "y");
   v.l->insert(0, 1);
   v.draw();
   REQUIRE(v.l->size() == 4);
   v.check_labels(items);
}

TEST_CASE("lists page: an erase, then an insert, before a draw"
 , "[lists_page]")
{
   strings items = {"a", "b", "c"};
   labels_view v{items};
   erase_indices(items, {2});
   v.l->erase({2});
   items.push_back("d");
   items.push_back("e");
   v.l->insert(2, 2);
   v.draw();
   REQUIRE(v.l->size() == 4);
   v.check_labels(items);
}

TEST_CASE("lists page: for_each_visible in reverse", "[lists_page]")
{
   list_view v{5,
      [](std::size_t i)
      {
         return share(label("Item " + std::to_string(i)));
      }};
   std::vector<std::size_t> seen;
   context ctx{v.view_, v.cnv, v.l.get(), rect{0, 0, 200, 200}};
   v.l->for_each_visible(ctx,
      [&](element&, std::size_t ix, rect const&)
      {
         seen.push_back(ix);
         return false;
      },
      true);
   CHECK(seen == std::vector<std::size_t>{4, 3, 2, 1, 0});
}

TEST_CASE("lists page: the focus follows its cell", "[lists_page]")
{
   strings items = {"a", "b", "c", "d"};
   list_view v{items.size(),
      [&](std::size_t i) { return share(input_box(items[i]).first); }};
   auto& l = *v.l;
   l.focus(2);                                  // on "c"
   REQUIRE(l.focus_index() == 2);

   // Erased before it: it moves up.
   erase_indices(items, {0});
   l.erase({0});
   v.draw();
   CHECK(l.focus_index() == 1);

   // Inserted before it: it moves down.
   items.insert(items.begin(), "x");
   l.insert(0, 1);
   v.draw();
   CHECK(l.focus_index() == 2);

   // Moved: it goes with its cell.
   move_indices(items, 0, {2});
   l.move(0, {2});
   v.draw();
   CHECK(l.focus_index() == 0);

   // Erased after it: it stays.
   erase_indices(items, {3});
   l.erase({3});
   v.draw();
   CHECK(l.focus_index() == 0);

   // Its cell erased: the list lets go of it.
   erase_indices(items, {0});
   l.erase({0});
   v.draw();
   v.draw();
   CHECK(l.focus_index() == -1);
}

TEST_CASE("lists page: cells are made as they come into view"
 , "[lists_page]")
{
   std::vector<int> made(1000, 0);
   auto cp = basic_cell_composer(1000,
      [&](std::size_t i)
      {
         ++made[i];
         return share(margin({20, 2, 20, 2}, align_left(label("Item"))));
      });
   auto l = share(list(cp));
   test_view tv{extent{200, 200}};
   open(tv);
   tv.view_.content(vscroller(hold(l)), box(bkd_color));
   tv.view_.layout();
   tv.draw();

   // Item 0 is made to measure the row, then those in view.
   auto n = std::count_if(
      made.begin(), made.end(), [](int m) { return m > 0; });
   CHECK(n < 20);
   CHECK(made[999] == 0);
}

TEST_CASE("lists page: cells are let go of as they leave the view"
 , "[lists_page]")
{
   for (bool manage : {true, false})
   {
      std::vector<std::weak_ptr<element>> cells(100);
      auto cp = basic_cell_composer(100,
         [&](std::size_t i)
         {
            auto e = share(label("Item"));
            cells[i] = e;
            return e;
         });
      auto l = share(list(cp, manage));
      auto sc = share(vscroller(hold(l)));
      test_view tv{extent{200, 100}};
      open(tv);
      tv.view_.content(hold(sc), box(bkd_color));
      tv.view_.layout();
      tv.draw();
      REQUIRE(!cells[1].expired());
      sc->valign(1);                            // to the end
      tv.view_.layout();
      tv.draw();
      CHECK(cells[1].expired() == manage);
   }
}

TEST_CASE("lists page: limits", "[lists_page]")
{
   test_view tv{extent{200, 200}};
   basic_context bctx{tv.view_, tv.cnv};

   SECTION("static")
   {
      auto cp = basic_cell_composer(100, 30, 10,
         [](std::size_t) { return share(label("Item")); });
      auto lim = list(cp).limits(bctx);
      CHECK(lim.min.x == 100);
      CHECK(lim.max.x == full_extent);
      CHECK(lim.min.y == 300);
      CHECK(lim.max.y == 300);
   }
   SECTION("hlist")
   {
      auto cp = basic_hcell_composer(10,
         [](std::size_t) { return share(fixed_size({40, 20}, element{})); });
      auto lim = hlist(cp).limits(bctx);
      CHECK(lim.min.x == 400);
      CHECK(lim.min.y == 20);
   }
}

TEST_CASE("lists page: vector helpers", "[lists_page]")
{
   std::vector<char> v = {'a', 'b', 'c', 'd', 'e'};
   move_indices(v, 1, {3, 4});
   CHECK(v == std::vector<char>{'a', 'd', 'e', 'b', 'c'});
   erase_indices(v, {0, 2});
   CHECK(v == std::vector<char>{'d', 'b', 'c'});
}

#if !defined(ARTIST_RECORDING)
TEST_CASE("lists page: example", "[lists_page]")
{
   test_view tv{extent{320, 200}, 2};
   open(tv);
   auto& view_ = tv.view_;
   view_.content(
      // The page's example: examples/list, verbatim from here.
      [&]
      {
         auto&& draw_cell =
            [](std::size_t index)
            {
               auto text = "This is item number " + std::to_string(index+1);
               return share(margin({20, 2, 20, 2}, align_left(label(text))));
            };

         auto my_composer =
            basic_cell_composer(
               1000000,                // size (number of rows)
               draw_cell               // Composer function
            );

         auto content = share(list{my_composer});
         return vscroller(hold(content));
      }(),
      box(bkd_color)
   );
   view_.layout();
   tv.draw();
   tv.img.save_png(std::string{RESULTS_PATH} + "lists_example.png");
}
#endif
