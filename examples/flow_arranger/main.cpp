/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements.hpp>
#include <string>
#include <string_view>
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

   auto flow_ = share(flow(items));
   auto drop_inserter_ =
      share(
         drop_inserter(
            margin({10, 10, 15, 10}, hold(flow_)),
            {"text/uri-list"}
         )
      );

   // The flow's justification, to try each.
   auto justification =
      selection_menu(
         [&](std::string_view select)
         {
            auto j = justify::left;
            if (select == "Right")
               j = justify::right;
            else if (select == "Center")
               j = justify::center;
            else if (select == "Full")
               j = justify::full;
            flow_->justification(j);
            view_.post([&]{ view_.layout(); });
         },
         {"Left", "Right", "Center", "Full"}
      ).first;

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
      vtile(
         margin({10, 10, 10, 0}, align_left(hsize(150, justification))),
         vscroller(align_top(hold(drop_inserter_)))
      ),
      make_bkd()
   );

   _app.run();
   return 0;
}
