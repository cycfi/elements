/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements.hpp>
#include <string>
#include <vector>

using namespace cycfi::elements;

// Main window background
auto make_bkd()
{
   return port(image{"dark-bkd.jpg"});
}

// The items, in order. A global only because this is a demo.
std::vector<std::string> names = {
   "Alpha", "Bravo", "Charlie", "Delta", "Echo", "Foxtrot", "Golf",
   "Hotel", "India", "Juliet", "Kilo", "Lima", "Mike", "November",
   "Oscar", "Papa", "Quebec", "Romeo", "Sierra", "Tango", "Uniform"
};

int main(int argc, char* argv[])
{
   app _app("Horizontal List Arranger");
   init_resources();
   window _win(_app.name());
   _win.on_close = [&_app]() { _app.stop(); };

   view view_(_win);

   auto make_cell = [&](size_t index)
   {
      return share(
         draggable(
            margin({10, 6, 10, 6}, label(names.empty()? "" : names[index]))
         )
      );
   };

   auto cp = basic_hcell_composer(names.size(), make_cell);
   auto list = hlist(cp, false);
   auto drop_inserter_ =
      share(
         drop_inserter(
            margin({10, 10, 15, 10}, link(list)),
            {"text/uri-list"}
         )
      );

   drop_inserter_->on_move =
      [&](std::size_t pos, std::vector<std::size_t> const& indices)
      {
         move_indices(names, pos, indices);
         view_.refresh();
      };

   drop_inserter_->on_erase =
      [&](std::vector<std::size_t> const& indices)
      {
         erase_indices(names, indices);
         view_.refresh();
      };

   view_.content(
      hscroller(align_left_top(hold(drop_inserter_))),
      make_bkd()
   );

   _app.run();
   return 0;
}
