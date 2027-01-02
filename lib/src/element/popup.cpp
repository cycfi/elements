/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/menu.hpp>
#include <elements/element/port.hpp>
#include <infra/support.hpp>
#include <algorithm>
#include <utility>
#include <vector>

namespace cycfi::elements
{
   element* basic_popup_element::hit_test(context const &, point p, bool /*leaf*/, bool /*control*/)
   {
      return bounds().includes(p)? this : nullptr;
   }

   bool basic_popup_element::cursor(context const& ctx, point p, cursor_tracking status)
   {
      // The popup alone: what it draws changes as the cursor moves over a
      // control in it, or leaves.
      bool hit = proxy_base::hit_test(ctx, p, false, true);
      if (status == cursor_tracking::leaving || hit)
         ctx.view.refresh(ctx, bounds());
      bool r = proxy_base::cursor(ctx, p, status);
      on_cursor(p, status);
      return r;
   }

   bool basic_popup_element::is_open(view& view_) const
   {
      return view_.is_open(std::const_pointer_cast<element>(shared_from_this()));
   }

   void basic_popup_element::open(view& view_)
   {
      view_.add(shared_from_this(), true);
      view_.refresh();
   }

   void basic_popup_element::close(view& view_)
   {
      view_.remove(shared_from_this());
      view_.refresh();
   }

   element* basic_popup_menu_element::hit_test(context const& ctx, point p, bool leaf, bool control)
   {
      // We call element::hit_test instead of proxy_base::hit_test because we
      // want to process hits/clicks outside the subject's bounds (e.g. to
      // dismiss the menu when clicked anywhere outside the menu bounds).
      return element::hit_test(ctx, p, leaf, control);
   }

   bool basic_popup_menu_element::click(context const& ctx, mouse_button btn)
   {
      auto new_ctx = ctx.sub_context();
      auto r = floating_element::click(new_ctx, btn);
      if (btn.down && !r)
         close(ctx.view);
      return r;
   }

   // The wheel over a menu is the menu's; over the menu it came from, that
   // menu's. A menu that scrolls closes its submenu, which no longer lines
   // up with the item that opened it.
   bool basic_popup_menu_element::scroll(
      context const& ctx, point dir, point p)
   {
      if (!bounds().includes(p))
      {
         if (!_parent || !ctx.parent)
            return false;
         context pctx{*ctx.parent, _parent, ctx.bounds};
         return _parent->scroll(pctx, dir, p);
      }
      bool const r = basic_popup_element::scroll(ctx, dir, p);
      if (r && _submenu)
         _submenu->close(ctx.view);
      return r;
   }

   namespace
   {
      // Calls f(ctx, item) on each menu item in e, in order and down
      // through composites, with the context the item has in the view,
      // until f returns true. An item's submenu is not part of e.
      template <typename F>
      bool for_each_item(context const& ctx, element& e, F&& f)
      {
         if (auto* item = dynamic_cast<basic_menu_item_element*>(&e))
            return f(ctx, *item);

         if (auto* c = dynamic_cast<composite_base*>(&e))
         {
            for (std::size_t i = 0; i != c->size(); ++i)
            {
               context cctx{ctx, &c->at(i), c->bounds_of(ctx, i)};
               if (for_each_item(cctx, c->at(i), f))
                  return true;
            }
            return false;
         }

         if (auto* p = dynamic_cast<proxy_base*>(&e))
         {
            context sctx{ctx, &p->subject(), ctx.bounds};
            p->prepare_subject(sctx);
            bool const r = for_each_item(sctx, p->subject(), f);
            p->restore_subject(sctx);
            return r;
         }

         if (auto* i = dynamic_cast<indirect_base*>(&e))
            return for_each_item(ctx, i->get(), f);

         return false;
      }
   }

   namespace
   {
      using menu_item = basic_menu_item_element;

      // Selects the next enabled item of the menu, or with none selected
      // the first or the last, and scrolls it into view. At either end
      // the selection stays.
      bool move_selection(context const& ctx, element& menu, bool down)
      {
         std::vector<menu_item*> items;
         for_each_item(ctx, menu,
            [&](context const&, menu_item& e)
            {
               items.push_back(&e);
               return false;
            }
         );

         auto const n = int(items.size());
         auto const at = int(std::find_if(items.begin(), items.end(),
            [](menu_item* e) { return e->is_selected(); }) - items.begin());
         int const step = down? 1 : -1;
         int i = (at == n)? (down? 0 : n-1) : at + step;
         while (i >= 0 && i < n && !items[i]->is_enabled())
            i += step;
         if (i < 0 || i >= n)
            return true;

         auto* next = items[i];
         for (auto* e : items)
         {
            if (e != next)
               e->select(false);
         }
         next->select(true);

         for_each_item(ctx, menu,
            [next](context const& ictx, menu_item& e)
            {
               if (&e != next)
                  return false;
               scrollable::find(ictx).scroll_into_view(ictx.bounds);
               return true;
            }
         );
         ctx.view.refresh(ctx);
         return true;
      }
   }

   // Up and Down move through all of the menu's items, into and out of a
   // list that scrolls. Return, Escape, Left and Right go to the selected
   // item, wherever the mouse or the keys selected it; with none selected,
   // to the focus, as other keys do. Return and Right, which may open the
   // item's submenu, first scroll the item into view.
   bool basic_popup_menu_element::key(context const& ctx, key_info k)
   {
      bool const press =
         k.action == key_action::press || k.action == key_action::repeat;
      if (press && (k.key == key_code::up || k.key == key_code::down))
         return move_selection(ctx, *this, k.key == key_code::down);

      bool const opens =
         k.key == key_code::enter || k.key == key_code::right;
      bool const to_selected = press && (opens ||
         k.key == key_code::escape || k.key == key_code::left);
      if (to_selected)
      {
         if (opens)
         {
            for_each_item(ctx, *this,
               [](context const& ictx, menu_item& e)
               {
                  if (!e.is_selected())
                     return false;
                  scrollable::find(ictx).scroll_into_view(ictx.bounds);
                  return true;
               }
            );
         }

         bool r = false;
         bool const found = for_each_item(ctx, *this,
            [&](context const& ictx, menu_item& e)
            {
               if (!e.is_selected())
                  return false;
               r = e.key(ictx, k);
               return true;
            }
         );
         if (found)
            return r;
      }
      return basic_popup_element::key(ctx, k);
   }

   void basic_popup_menu_element::close(view& view_)
   {
      if (_submenu)
      {
         auto submenu = std::exchange(_submenu, nullptr);
         submenu->close(view_);
      }
      basic_popup_element::close(view_);
      if (_menu_button)
         _menu_button->value(0);
      if (_menu_item)
         _menu_item->select(false);
      if (_parent && _parent->_submenu == this)
         _parent->_submenu = nullptr;
   }

   std::string basic_popup_element::class_name() const
   {
      return "popup";
   }

   std::string basic_popup_menu_element::class_name() const
   {
      return "popup_menu";
   }
}
