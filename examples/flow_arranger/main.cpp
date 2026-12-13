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
   app _app("Flow Arranger");
   init_resources();
   window _win(_app.name());
   _win.on_close = [&_app]() { _app.stop(); };

   view view_(_win);

   // The flow's elements, one per name, in the same order.
   flow_composite items;
   for (auto const& name : names)
      items.push_back(share(draggable(margin({10, 6, 10, 6}, label(name)))));

   auto drop_inserter_ =
      share(
         drop_inserter(
            margin({10, 10, 15, 10}, flow(items)),
            {"text/uri-list"}
         )
      );

   // The indices are the items'. Keep the elements in the order of the
   // names, then reflow. Lay out after the event that called us returns.
   drop_inserter_->on_move =
      [&](std::size_t pos, std::vector<std::size_t> const& indices)
      {
         move_indices(names, pos, indices);
         move_indices(items, pos, indices);
         items.reflow();
         view_.post([&]{ view_.layout(); });
      };

   drop_inserter_->on_erase =
      [&](std::vector<std::size_t> const& indices)
      {
         erase_indices(names, indices);
         erase_indices(items, indices);
         view_.post([&]{ view_.layout(); });
      };

   view_.content(
      vscroller(align_top(hold(drop_inserter_))),
      make_bkd()
   );

   _app.run();
   return 0;
}
