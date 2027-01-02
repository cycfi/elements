/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/composite.hpp>
#include <elements/element/port.hpp>
#include <elements/element/traversal.hpp>
#include <elements/support/context.hpp>
#include <elements/support/trace.hpp>
#include <elements/view.hpp>
#include <algorithm>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>

namespace cycfi::elements
{
   namespace
   {
      // A wheel gesture goes on while its events come less than this apart.
      constexpr auto scroll_gesture_gap = std::chrono::milliseconds{100};

      // Call-argument object (JSON) for a mouse_button.
      std::string btn_args(mouse_button btn)
      {
         char const* w = (btn.state == mouse_button::left)  ? "left"
                       : (btn.state == mouse_button::right) ? "right" : "middle";
         std::ostringstream os;
         os << "{\"pos\":[" << btn.pos.x << ',' << btn.pos.y << "]"
            << ",\"button\":\"" << w << '"'
            << ",\"down\":" << (btn.down ? "true" : "false")
            << ",\"clicks\":" << btn.num_clicks
            << ",\"mods\":" << btn.modifiers << '}';
         return os.str();
      }

      // Name the actual leaf control reached via a tracked child `e` (the
      // release/drag paths have no hit_element result). Resolves the leaf by
      // hit-testing at the button position; only runs when tracing is on.
      void trace_handled_leaf(
         context const& ectx, element& e, mouse_button btn, char const* method,
         bool has_ret, bool ret)
      {
         if (!trace_enabled() || dynamic_cast<composite_base*>(&e))
            return;
         element* leaf = e.hit_test(ectx, btn.pos, true, false);
         context lctx{ectx, leaf ? leaf : &e, ectx.bounds};
         trace_leaf(lctx, method, btn_args(btn), has_ret, ret);
      }
   }

   element* composite_base::hit_test(context const& ctx, point p, bool leaf, bool control)
   {
      if (!empty())
      {
         hit_info info = hit_element(ctx, p, control);
         return leaf? info.leaf_element_ptr : info.element_ptr;
      }
      return nullptr;
   }

   void composite_base::draw(context const& ctx)
   {
      // Cull against the canvas clip as well as the enclosing port, so a host
      // that clips to the invalidated area pays only for what lies inside it.
      // Only drawing may do this: an event context carries a 1x1 offscreen
      // canvas (see view.cpp), whose clip would cull everything.
      auto visible = intersection(get_port_bounds(ctx), ctx.canvas.clip_extent());
      if (!intersects(ctx.bounds, visible))
         return;

      for (std::size_t ix = 0; ix != size(); ++ix)
      {
         rect bounds = bounds_of(ctx, ix);
         if (intersects(bounds, visible))
         {
            auto& e = at(ix);
            context ectx{ctx, &e, bounds};
            e.draw(ectx);
         }
      }
   }

   /**
    * \brief
    *    The `for_each_visible` function iterates over each visible item in
    *    the composite object, executing a callback `f` for each item.
    *
    *    Iteration can occur in either forward or reverse order, based on the
    *    `reverse` parameter.
    *
    *    The function takes into account only the items that are visible
    *    within the specified `context ctx`. Visibility is determined by
    *    whether the bounds of an item intersect with the bounds of the port
    *    in the context.
    *
    *    The `f` callback is a function that takes the item, its index, and
    *    its bounds. The iteration stops if the callback returns `true`.
    *
    * \param ctx
    *    A reference to a `context` object. This object provides information
    *    about the hierarchical structure of elements.
    *
    * \param f
    *    A callback function of type `for_each_callback` to be executed on
    *    each visible element in the composite.
    *
    * \param f
    *    A callback function of type `for_each_callback` to be executed on
    *    each visible element in the composite. The `for_each_callback`
    *    function has this signature:
    *       `bool(element& e, std::size_t ix, rect const& r)`
    *
    *    This function should return a boolean value, dictating whether the
    *    traversal should continue: `true` to continue the traversal, or
    *    `false` to stop it.
    *
    * \param reverse
    *    A boolean indicating whether the items should be iterated in reverse
    *    order.
    *
    * \note
    *    The `for_each_visible` method uses a linear iteration, and while it
    *    is suitable for small composites, it can be less efficient for large
    *    composites with a large number of elements. Depending on the usage
    *    scenario, and more information about layout, a more efficient custom
    *    implementation may be necessary.
    */
   void composite_base::for_each_visible(
      context const& ctx
    , for_each_callback f
    , bool reverse
   ) const
   {
      // The default `for_each_visible` implementation follows a linear
      // iteration over each item and verifies the visibility of its bounds.
      // While suitable for a small number of elements within the composite,
      // it becomes inefficient for a large composites with millions of
      // elements.

      auto  port_bounds = get_port_bounds(ctx);
      if (!intersects(ctx.bounds, port_bounds))
         return;

      if (reverse)
      {
         for (int ix = int(size())-1; ix >= 0; --ix)
         {
            rect bounds = bounds_of(ctx, ix);
            if (intersects(bounds, port_bounds))
            {
               if (f(at(ix), ix, bounds))
                  break;
            }
         }
      }
      else
      {
         for (std::size_t ix = 0; ix < size(); ++ix)
         {
            rect bounds = bounds_of(ctx, ix);
            if (intersects(bounds, port_bounds))
            {
               if (f(at(ix), ix, bounds))
                  break;
            }
         }
      }
   }

   void composite_base::refresh(context const& ctx, element& e, int outward)
   {
      if (&e == this)
      {
         ctx.view.refresh(ctx, outward);
      }
      else
      {
         for_each_visible(ctx,
            [&](element& ce, std::size_t /*ix*/, rect const& bounds)
            {
               context ectx{ctx, &ce, bounds};
               ce.refresh(ectx, e, outward);
               return &e == &ce; // Break the loop if we found the element
            }
         );
      }
   }

   void composite_base::refresh_each(
      context const& ctx, std::span<refresh_target const> targets)
   {
      element::refresh_each(ctx, targets);
      for_each_visible(ctx,
         [&](element& ce, std::size_t /*ix*/, rect const& bounds)
         {
            context ectx{ctx, &ce, bounds};
            ce.refresh_each(ectx, targets);
            return false;
         }
      );
   }

   void composite_base::in_context_do(context const& ctx, element& e, context_function f)
   {
      if (&e == this)
      {
         f(ctx);
      }
      else
      {
         for_each_visible(ctx,
            [&](element& ce, std::size_t /*ix*/, rect const& bounds)
            {
               context ectx{ctx, &ce, bounds};
               if (&e == &ce)
               {
                  f(ectx);
                  return true; // break the for loop
               }
               else
               {
                  ce.in_context_do(ectx, e, f);
               }
               return false;
            }
         );
      }
   }

   bool composite_base::click(context const& ctx, mouse_button btn)
   {
      trace_scope _ts{ctx, "click", trace_enabled() ? btn_args(btn) : std::string{}};
      if (!empty())
      {
         if (btn.down) // button down
         {
            _click_tracking = -1; // Assume we're not tracking
            hit_info info = hit_element(ctx, btn.pos, true);
            if (info.element_ptr && info.leaf_element_ptr)
            {
               _ts.child_index(info.index);
               bool leaf_wants_focus = info.leaf_element_ptr->wants_focus();
               bool process_click = true;
               if (_focus != info.index)
               {
                  auto idx = leaf_wants_focus ? info.index : -1;

                  // new_focus returns false if the current focus does not want
                  // to yield. If so, we should not not process the click.
                  process_click = new_focus(ctx, idx, restore_previous);
               }

               if (process_click)
               {
                  if (info.element_ptr->wants_control())
                  {
                     context ectx{ctx, info.element_ptr, info.bounds};
                     if (info.element_ptr->click(ectx, btn))
                     {
                        if (btn.down)
                           _click_tracking = info.index;
                        if (!leaf_wants_focus)
                           relinquish_focus(*this, ctx);
                        // At the deepest composite (hit child is not itself a
                        // composite), name the actual leaf control that handled.
                        if (trace_enabled()
                           && !dynamic_cast<composite_base*>(info.element_ptr))
                        {
                           context lctx{ectx, info.leaf_element_ptr, info.bounds};
                           trace_leaf(lctx, "click", btn_args(btn), true, true);
                        }
                        _ts.returns(true);
                        return true;
                     }
                  }
                  else
                  {
                     // Clicking elsewhere should relinquish focus
                     relinquish_focus(*this, ctx);
                  }
               }
            }
         }
         else if (_click_tracking != -1 && _click_tracking < int(size())) // button up
         {
            _ts.child_index(_click_tracking);
            rect  bounds = bounds_of(ctx, _click_tracking);
            auto& e = at(_click_tracking);
            context ectx{ctx, &e, bounds};
            if (e.click(ectx, btn))
            {
               _click_tracking = -1;
               trace_handled_leaf(ectx, e, btn, "click", true, true);
               _ts.returns(true);
               return true;
            }
         }
      }
      _click_tracking = -1;
      return false;
   }

   void composite_base::drag(context const& ctx, mouse_button btn)
   {
      trace_scope _ts{ctx, "drag", trace_enabled() ? btn_args(btn) : std::string{}};
      if (_click_tracking != -1 && _click_tracking < int(size()))
      {
         _ts.child_index(_click_tracking);
         rect  bounds = bounds_of(ctx, _click_tracking);
         auto& e = at(_click_tracking);
         context ectx{ctx, &e, bounds};
         e.drag(ectx, btn);
         trace_handled_leaf(ectx, e, btn, "drag", /*has_ret*/ false, false);
      }
   }

   bool composite_base::new_focus(context const& ctx, int index, focus_request req)
   {
      // end the previous focus
      if (_focus != -1 && _focus < int(size()))
      {
         if (at(_focus).end_focus())
            ctx.view.refresh(ctx);
         else
            return false; // return false if the current focus deoes not want to yield
      }

      // start a new focus
      _focus = index;
      if (_focus != -1)
      {
         at(_focus).begin_focus(req);
         scrollable::find(ctx).scroll_into_view(bounds_of(ctx, _focus));
         ctx.view.refresh(ctx);
      }
      return true;
   }

   bool composite_base::key(context const& ctx, key_info k)
   {
      auto&& try_key = [&](auto ix) -> bool
      {
         rect bounds = bounds_of(ctx, ix);

         // Only visible elements are given a chance to process key
         if (intersects(bounds, ctx.view_bounds()))
         {
            auto& e = at(ix);
            context ectx{ctx, &e, bounds};
            return e.key(ectx, k);
         }
         return false;
      };

      auto&& try_focus = [&](auto ix, focus_request req, bool& focus_yields) -> bool
      {
         if (at(ix).wants_focus())
         {
            if (new_focus(ctx, ix, req))
               return true;
            focus_yields = false;
         }
         return false;
      };

      if (_focus != -1)
      {
         if (try_key(_focus))
            return true;
      }

      if ((k.action == key_action::press || k.action == key_action::repeat)
         && k.key == key_code::tab && size())
      {
         bool focus_yields = true;
         auto next_focus = _focus;

         // The walk follows the children's order, reversed for a layer;
         // the request a child gets follows the key alone, so a layer's
         // child still takes its first element on tab.
         bool backward = k.modifiers & mod_shift;
         bool reverse = backward ^ reverse_index();
         auto req = backward ? from_bottom : from_top;
         if (next_focus == -1 && reverse)
            next_focus = size();

         if (!reverse)
         {
            while (++next_focus != static_cast<int>(size()))
            {
               if (try_focus(next_focus, req, focus_yields))
                  return true;
               if (!focus_yields) // Return as if key was handled if focus
                  return true;    // does not want to yield
            }
            return false;
         }
         else
         {
            while (--next_focus >= 0)
            {
               if (try_focus(next_focus, req, focus_yields))
                  return true;
               if (!focus_yields) // Return as if key was handled if focus
                  return true;    // does not want to yield
            }
            return false;
         }
      }
      return false;
   }

   bool composite_base::hotkey(context const& ctx, key_info k)
   {
      auto&& try_hotkey = [&](std::size_t ix) -> bool
      {
         auto& e = at(ix);
         context ectx{ctx, &e, bounds_of(ctx, ix)};
         return e.hotkey(ectx, k);
      };

      // Keep the elements that take hotkeys, from the top for a layer.
      if (is_hotkey_test(k))
      {
         _hotkeys.clear();
         auto const n = size();
         for (std::size_t i = 0; i != n; ++i)
         {
            auto ix = reverse_index()? n-1-i : i;
            if (try_hotkey(ix))
               _hotkeys.push_back(ix);
         }
         return !_hotkeys.empty();
      }

      if (!ctx.enabled)
         return false;
      for (auto ix : _hotkeys)
      {
         if (ix < size() && try_hotkey(ix))
            return true;
      }
      return false;
   }

   bool composite_base::text(context const& ctx, text_info info)
   {
      if (_focus != -1 && _focus < int(size()))
      {
         rect  bounds = bounds_of(ctx, _focus);
         auto& focus_ = at(_focus);
         context ectx{ctx, &focus_, bounds};
         return focus_.text(ectx, info);
      };

      return false;
   }

   bool composite_base::cursor(context const& ctx, point p, cursor_tracking status)
   {
      if (_cursor_tracking >= int(size())) // just to be sure!
         _cursor_tracking = -1;

      // Send cursor leaving to all currently hovering elements if cursor is
      // leaving the composite.
      if (status == cursor_tracking::leaving)
      {
         for (auto ix : _cursor_hovering)
         {
            if (ix < int(size()))
            {
               auto& e = at(ix);
               context ectx{ctx, &e, bounds_of(ctx, ix)};
               e.cursor(ectx, p, cursor_tracking::leaving);
            }
         }
         return false;
      }

      // Send cursor leaving to all currently hovering elements if p is
      // outside the elements's bounds or if the element is no longer hit.
      for (auto i = _cursor_hovering.begin(); i != _cursor_hovering.end();)
      {
         if (*i < int(size()))
         {
            auto& e = at(*i);
            rect  b = bounds_of(ctx, *i);
            context ectx{ctx, &e, b};
            if (!b.includes(p) || !e.hit_test(ectx, p, false, true))
            {
               e.cursor(ectx, p, cursor_tracking::leaving);
               i = _cursor_hovering.erase(i);
               continue;
            }
         }
         ++i;
      }

      // Send cursor entering to newly hit element or hovering to current
      // tracking element
      hit_info info = hit_element(ctx, p, true);
      if (info.element_ptr)
      {
         _cursor_tracking = info.index;
         status = cursor_tracking::hovering;
         if (_cursor_hovering.find(info.index) == _cursor_hovering.end())
         {
            status = cursor_tracking::entering;
            _cursor_hovering.insert(_cursor_tracking);
         }
         auto& e = at(_cursor_tracking);
         context ectx{ctx, &e, bounds_of(ctx, _cursor_tracking)};
         return e.cursor(ectx, p, status);
      }

      return false;
   }

   bool composite_base::scroll(context const& ctx, point dir, point p)
   {
      // A wheel gesture stays with the child that took its first event,
      // wherever the pointer goes, as a press's child gets the drag.
      auto const now = std::chrono::steady_clock::now();
      bool const same_gesture = now - _scroll_time < scroll_gesture_gap;
      _scroll_time = now;
      if (same_gesture && _scroll_tracking != -1
         && _scroll_tracking < int(size()))
      {
         auto& e = at(_scroll_tracking);
         context ectx{ctx, &e, bounds_of(ctx, _scroll_tracking)};
         return e.scroll(ectx, dir, p);
      }

      _scroll_tracking = -1;
      if (!empty())
      {
         hit_info info = hit_element(ctx, p, true);
         if (auto ptr = info.element_ptr; ptr && artist::intersects(info.bounds, ctx.view_bounds()))
         {
            context ectx{ctx, ptr, info.bounds};
            if (ptr->scroll(ectx, dir, p))
            {
               _scroll_tracking = info.index;
               return true;
            }
         }
      }
      return false;
   }

   bool composite_base::wants_focus() const
   {
      for (std::size_t ix = 0; ix != size(); ++ix)
         if (at(ix).wants_focus())
            return true;
      return false;
   }

   void composite_base::begin_focus(focus_request req)
   {
      if (_focus == -1 && req == restore_previous)
      {
         if (_saved_focus == -1)
            return;
         _focus = _saved_focus;
      }

      if (_focus == -1 && req != focus_request::restore_previous)
      {
         bool top_down = (req == from_top);
         if (reverse_index())
            top_down = !top_down;

         if (top_down)
         {
            for (std::size_t ix = 0; ix != size(); ++ix)
               if (at(ix).wants_focus())
               {
                  _focus = ix;
                  break;
               }
         }
         else
         {
            for (int ix = size()-1; ix >= 0; --ix)
               if (at(ix).wants_focus())
               {
                  _focus = ix;
                  break;
               }
         }
      }
      if (_focus != -1 && _focus < int(size()))
         at(_focus).begin_focus(req);
   }

   bool composite_base::end_focus()
   {
      bool yield = true;
      if (_focus != -1 && _focus < int(size()))
         yield = at(_focus).end_focus();
      if (yield)
      {
         _saved_focus = _focus;
         _focus = -1;
      }
      return yield;
   }

   /**
    * \brief
    *    `relinquish_focus` function is designed to navigate through
    *    composite object hierarchy to end the focus from both the target
    *    composite object and its hierarchical ancestors.
    *
    * \param c
    *    The composite object from which focus should be dismissed. The
    *    composite is a hierarchical structure of elements, requiring
    *    navigation through its hierarchy to ensure focus is correctly
    *    relinquished.
    *
    * \param ctx
    *    A reference to a `context` object, which maintains the hierarchical
    *    relationship between view and element. It holds the hierarchical
    *    structure of elements within the view's context.
    */
   void relinquish_focus(composite_base& c, context const& ctx)
   {
      if (c.focus_index() != -1)
      {
         c.end_focus();
         c._focus = -1; // Force end focus
         auto [p, cctx] = find_composite(ctx);
         if (p)
            relinquish_focus(*p, *cctx);
         else
            ctx.view.relinquish_focus();
      }
      c._saved_focus = -1;
   }

   element const* composite_base::focus() const
   {
      if (_focus >= int(size()))
         return nullptr;
      return (empty() || (_focus == -1))? 0 : &at(_focus);
   }
   element* composite_base::focus()
   {
      if (_focus >= int(size()))
         return nullptr;
      return (empty() || (_focus == -1))? 0 : &at(_focus);
   }

   /**
    * \brief
    *    Sets the focus to the element at the specified index within the
    *    composite.
    *
    * \param index
    *    The index of the element within the *composite_base* to focus. The
    *    function does nothing if the index is out of bounds.
    */
   void composite_base::focus(std::size_t index)
   {
      if (index < size())
         _focus = int(index);
   }

   void composite_base::track_drop(context const& ctx, drop_info const& d_info, cursor_tracking status)
   {
      if (_cursor_tracking >= int(size())) // just to be sure!
         _cursor_tracking = -1;

      // Send track_drop leaving to all currently hovering elements if cursor is
      // leaving the composite.
      if (status == cursor_tracking::leaving)
      {
         for (auto ix : _cursor_hovering)
         {
            if (ix < int(size()))
            {
               auto& e = at(ix);
               context ectx{ctx, &e, bounds_of(ctx, ix)};
               e.track_drop(ectx, d_info, cursor_tracking::leaving);
            }
         }
         return;
      }

      // Cursor location
      auto p = d_info.where;

      // Send track_drop leaving to all currently hovering elements if p is
      // outside the elements's bounds or if the element is no longer hit.
      for (auto i = _cursor_hovering.begin(); i != _cursor_hovering.end();)
      {
         if (*i < int(size()))
         {
            auto& e = at(*i);
            rect  b = bounds_of(ctx, *i);
            context ectx{ctx, &e, b};
            if (!b.includes(p) || !e.hit_test(ectx, p, false, true))
            {
               e.track_drop(ectx, d_info, cursor_tracking::leaving);
               i = _cursor_hovering.erase(i);
               continue;
            }
         }
         ++i;
      }

      // Send track_drop entering to newly hit element or hovering to current
      // tracking element
      hit_info info = hit_element(ctx, d_info.where, true);
      if (info.element_ptr)
      {
         _cursor_tracking = info.index;
         status = cursor_tracking::hovering;
         if (_cursor_hovering.find(info.index) == _cursor_hovering.end())
         {
            status = cursor_tracking::entering;
            _cursor_hovering.insert(_cursor_tracking);
         }
         auto& e = at(_cursor_tracking);
         context ectx{ctx, &e, bounds_of(ctx, _cursor_tracking)};
         return e.track_drop(ectx, d_info, status);
      }
      else
      {
         _cursor_tracking = -1;
      }
   }

   bool composite_base::drop(context const& ctx, drop_info const& d_info)
   {
      if (_cursor_tracking != -1)
      {
         rect  bounds = bounds_of(ctx, _cursor_tracking);
         auto& e = at(_cursor_tracking);
         context ectx{ctx, &e, bounds};
         if (e.drop(ectx, d_info))
            return true;
      }
      return false;
   }

   /**
    * \brief
    *    The MIME types the elements of the composite take drops of.
    */
   mime_types composite_base::drop_types() const
   {
      mime_types types;
      for (std::size_t i = 0; i != size(); ++i)
         types.merge(at(i).drop_types());
      return types;
   }

   /**
    * \brief
    *    Tests whether a point 'p' intersects an element in the
    *    composite_base.
    *
    *    `hit_element` checks if a provided point 'p' intersects with any
    *    element's bounds within the composite, under a specified context
    *    'ctx'. When intersecting and the element is either 'control' or
    *    'wants control', the hitting information is encapsulated in a
    *    `hit_info` and returned.
    *
    * \param ctx
    *    A reference to the basic_context of the element, which provides
    *    access to the current view and canvas. The context can be used in
    *    calculating size limits of the element.
    * \param p
    *    The point to test for a hit against elements in the composite_base.
    * \param control
    *    A boolean flag denoting whether to filter only control elements. If
    *    `true`, the function checks the hit only on elements that are
    *    controls (React to user interactions).
    *
    * \return hit_info
    *    The hit information returned is structured as follows:
    *    - `element_ptr`: The pointer to the element that was hit.
    *    - `leaf_element_ptr`: Pointer to the nearest clickable leaf,
    *      essentially the 'actual' hit target.
    *    - `bounds`: The boundary rectangle (`rect`) defining the space of
    *      the hit element.
    *    - `index`: The index of the hit element. Note: casting from
    *      std::size_t to int may lose precision.
    *
    *    If there's no element hit, the method returns a default hit_info
    *    instance with nullptrs, empty `rect`, and -1 index.
    */
   composite_base::hit_info composite_base::hit_element(context const& ctx, point p, bool control) const
   {
      hit_info info = hit_info{{}, {}, rect{}, -1};
      for_each_visible(ctx,
         [&](element& e, std::size_t ix, rect const& bounds)
         {
            if (!control || e.wants_control())
            {
               if (bounds.includes(p))
               {
                  context ectx{ctx, &e, bounds};
                  if (auto leaf = e.hit_test(ectx, p, true, control))
                  {
                     info = hit_info{&e, leaf, bounds, int(ix)};
                     return true;
                  }
               }
            }
            return false;
         },
         reverse_index()
      );
      return info;
   }

   rect composite_base::item_bounds(
      context const& ctx, std::size_t index
   ) const
   {
      return bounds_of(ctx, index);
   }

   composite_base::insertion
   composite_base::insertion_at(context const& ctx, point p) const
   {
      return insertion_along(ctx, p, false);
   }

   // Compares the cursor along the main axis (x for a row, y for a
   // column) with the middle of the item under it; off the items, with the
   // first item's start. The line crosses the other axis.
   composite_base::insertion
   composite_base::insertion_along(
      context const& ctx, point p, bool horizontal
   ) const
   {
      auto start = [horizontal](rect const& r)
      {
         return horizontal? r.left : r.top;
      };
      auto end = [horizontal](rect const& r)
      {
         return horizontal? r.right : r.bottom;
      };
      auto along = [horizontal](point q)
      {
         return horizontal? q.x : q.y;
      };
      auto line = [horizontal](rect const& r, float pos)
      {
         return horizontal?
            std::pair{point{pos, r.top}, point{pos, r.bottom}} :
            std::pair{point{r.left, pos}, point{r.right, pos}}
            ;
      };

      insertion result;
      rect bounds = ctx.bounds;
      float pos = start(bounds);
      if (size())
      {
         auto hit = hit_element(ctx, p, false);
         if (hit.element_ptr)
         {
            bounds = hit.bounds;
            float mid = start(bounds) + (end(bounds) - start(bounds))/2;
            bool before = along(p) < mid;
            pos = before? start(bounds) : end(bounds);
            result.index = before? hit.index : hit.index+1;
         }
         else
         {
            auto first = bounds_of(ctx, 0);
            auto last = bounds_of(ctx, size()-1);
            bool before = along(p) < start(first);
            pos = before? start(first) : end(last);
            result.index = before? 0 : size();
         }
      }

      std::tie(result.from, result.to) = line(bounds, pos);
      return result;
   }

   composite_base::insertion
   composite_base::insertion_of(context const& ctx, std::size_t index) const
   {
      return insertion_of_along(ctx, index, false);
   }

   // The line insertion_along draws for the gap: at the start of item
   // `index`, across it; past the end, at the end of the last item.
   composite_base::insertion
   composite_base::insertion_of_along(
      context const& ctx, std::size_t index, bool horizontal
   ) const
   {
      insertion result;
      auto const n = size();
      rect bounds = ctx.bounds;
      float pos = horizontal? bounds.left : bounds.top;
      if (n)
      {
         result.index = std::min(index, n);
         if (result.index < n)
         {
            bounds = bounds_of(ctx, result.index);
            pos = horizontal? bounds.left : bounds.top;
         }
         else
         {
            bounds = bounds_of(ctx, n-1);
            pos = horizontal? bounds.right : bounds.bottom;
         }
      }

      if (horizontal)
      {
         result.from = {pos, bounds.top};
         result.to = {pos, bounds.bottom};
      }
      else
      {
         result.from = {bounds.left, pos};
         result.to = {bounds.right, pos};
      }
      return result;
   }

   /**
    * \brief
    *    Checks if any element in composite_base desires control.
    *
    *    `wants_control` iterates over every element inside the
    *    composite_base. If any element wants control, the method breaks the
    *    loop and returns true.
    *
    * \return bool
    *    `true` if there's an element wanting control, `false` otherwise.
    */
   bool composite_base::wants_control() const
   {
      for (std::size_t ix = 0; ix < size(); ++ix)
         if (at(ix).wants_control())
            return true;
      return false;
   }

   /**
    * \brief
    *    Resets the internal state of the composite_base.
    *
    *    `reset` reinitializes the internal tracking indices and the set of
    *    cursor-hovered elements in the composite_base.
    */
   // The child at index has been erased: the indices past it move down
   // one, and an index that was it is cleared.
   void composite_base::erased(int index)
   {
      auto shift = [index](int& ix)
      {
         if (ix == index)
            ix = -1;
         else if (ix > index)
            --ix;
      };
      shift(_focus);
      shift(_saved_focus);
      shift(_click_tracking);
      shift(_cursor_tracking);

      std::set<int> hovering;
      for (auto ix : _cursor_hovering)
      {
         shift(ix);
         if (ix != -1)
            hovering.insert(ix);
      }
      _cursor_hovering = std::move(hovering);
   }

   void composite_base::reset()
   {
      _focus = -1;
      _click_tracking = -1;
      _cursor_tracking = -1;
      _cursor_hovering.clear();
   }

   std::string composite_base::class_name() const
   {
      return "composite";
   }
}
