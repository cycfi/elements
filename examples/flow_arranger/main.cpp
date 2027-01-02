/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements.hpp>
#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace cycfi::elements;

namespace
{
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

   // The names in newline separated text, the blank lines left out.
   std::vector<std::string> names_in(std::string const& text)
   {
      std::vector<std::string> r;
      std::size_t pos = 0;
      while (pos <= text.size())
      {
         auto end = text.find('\n', pos);
         if (end == std::string::npos)
            end = text.size();
         if (end > pos)
            r.push_back(text.substr(pos, end - pos));
         pos = end + 1;
      }
      return r;
   }

   // The names, newline separated.
   std::string text_of(std::vector<std::string> const& names_
    , std::vector<std::size_t> const& indices)
   {
      std::string text;
      for (auto i : indices)
      {
         if (!text.empty())
            text += '\n';
         text += names_[i];
      }
      return text;
   }

   // A choice in a context menu: its name, and what it does.
   using menu_choice = std::pair<std::string, std::function<void()>>;

   // A popup menu of `choices` at `p`, in the view's coordinates, moved into
   // the view if it does not fit. It closes when a choice is clicked, or on
   // a click outside it. `e`, an element in the view, gives a context to
   // measure the menu in.
   void open_context_menu(
      view& view_, element& e, point p
    , std::vector<menu_choice> const& choices)
   {
      vtile_composite list;
      for (auto const& [name, on_click] : choices)
      {
         auto item = share(menu_item(name));
         item->on_click = on_click;
         list.push_back(item);
      }
      auto menu = share(basic_popup_menu(hsize(160, layer(list, panel{}))));

      view_.in_context_do(e, [&](context const& ctx)
      {
         auto size = menu->limits(ctx).min;
         auto b = rect{p.x, p.y, p.x + size.x, p.y + size.y};
         auto vb = ctx.view_bounds();
         b = b.move(
            std::min(0.0f, vb.right - b.right)
          , std::min(0.0f, vb.bottom - b.bottom));
         menu->bounds(b);
         menu->layout(context{ctx.view, ctx.canvas, menu.get(), b});
      });

      // Opened after the click that asked for it.
      view_.post([&view_, menu]{ menu->open(view_); });
   }
}

int main(int argc, char* argv[])
{
   app _app("Flow Arranger");
   init_resources();
   window _win(_app.name());
   _win.on_close = [&_app]() { _app.stop(); };

   view view_(_win);

   // The flow's elements, one per name, in the same order.
   auto make_item = [](std::string const& name) -> element_ptr
   {
      return share(draggable(margin({10, 6, 10, 6}, label(name))));
   };

   flow_composite items;
   for (auto const& name : names)
      items.push_back(make_item(name));

   auto flow_ = share(flow(items));
   auto drop_inserter_ =
      share(
         drop_inserter(
            margin({10, 10, 15, 10}, hold(flow_)),
            {"text/uri-list", "text/plain"}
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

   // Names, as text, one a line: what on_copy makes of the selection, to
   // copy, cut and paste, and to undo erases and drops with. Each name
   // dropped gets an element, then the items reflow.
   drop_inserter_->on_paste =
      [&](drop_info const& info, std::size_t ix)
      {
         if (!contains_plain_text(info.data))
            return false;
         for (auto const& name : names_in(get_plain_text(info.data)))
         {
            names.insert(names.begin() + ix, name);
            items.insert(items.begin() + ix, make_item(name));
            ++ix;
         }
         items.reflow();
         view_.post([&]{ view_.layout(); });
         return true;
      };

   drop_inserter_->on_copy =
      [&](std::vector<std::size_t> const& indices)
      {
         return payload{{"text/plain", text_of(names, indices)}};
      };

   // A right click on the insertion point opens a menu of new names to
   // insert there, undoably.
   drop_inserter_->on_context =
      [&](std::size_t ix, point p)
      {
         auto add = [&, ix](std::string name)
         {
            return [&, ix, name]()
            {
               payload pl{{"text/plain", name}};
               drop_inserter_->insert(view_, pl, ix);
            };
         };
         open_context_menu(view_, *drop_inserter_, p, {
            {"Victor", add("Victor")},
            {"Whiskey", add("Whiskey")},
            {"X-ray", add("X-ray")}
         });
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
