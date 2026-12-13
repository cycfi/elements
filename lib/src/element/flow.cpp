/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/flow.hpp>
#include <elements/support/context.hpp>
#include <elements/view.hpp>
#include <algorithm>

namespace cycfi::elements
{
   ////////////////////////////////////////////////////////////////////////////
   // Flow Element
   ////////////////////////////////////////////////////////////////////////////
   bool flow_element::stale() const
   {
      return _flowable.needs_reflow() || _flowable.size() != _flowable_size;
   }

   std::size_t flow_element::size() const
   {
      // A row may refer to elements past the container's end.
      return _flowable.size() != _flowable_size? 0 : base_type::size();
   }

   view_limits flow_element::limits(basic_context const& ctx) const
   {
      view_limits limits_ = {{0, 0}, {full_extent, full_extent}};
      if (!stale())
      {
         limits_.min.y = base_type::limits(ctx).min.y;

         for (std::size_t i = 0; i != _flowable.size();  ++i)
         {
            auto el = _flowable.at(i).limits(ctx);
            clamp_min(limits_.min.x, el.min.x);
         }
      }
      return limits_;
   }

   namespace
   {
      // The first item of each row, then the number of items; none if a
      // row is not a range of items.
      std::vector<std::size_t> firsts(std::vector<element_ptr> const& rows)
      {
         std::vector<std::size_t> r;
         std::size_t n = 0;
         for (auto const& row : rows)
         {
            auto items = dynamic_cast<storage const*>(row.get());
            if (!items)
               return {};
            r.push_back(n);
            n += items->size();
         }
         r.push_back(n);
         return r;
      }
   }

   void flow_element::layout(context const& ctx)
   {
      bool const reflow = stale();
      std::vector<element_ptr> rows;
      _flowable.break_lines(rows, ctx, ctx.bounds.width());
      _flowable_size = _flowable.size();

      // Keep the rows if the lines break where they did: they hold the
      // state of a press, the focus or a drag under way.
      auto first = firsts(rows);
      if (first.empty() || first != _first)
      {
         std::vector<element_ptr>& self = *this;
         self = std::move(rows);
         _first = std::move(first);
      }

      if (reflow)
         _flowable.reflow_done();
      base_type::layout(ctx);

      // Lay out the view again, now that the limits follow the new rows.
      if (reflow)
         ctx.view.post([&view = ctx.view]{ view.layout(); });
   }

   storage const& flow_element::items() const
   {
      return _flowable;
   }

   // The row that holds item `index`; the last row for the end.
   std::size_t flow_element::row_of(std::size_t index) const
   {
      auto end = _first.end() - 1;
      auto i = std::upper_bound(_first.begin(), end, index);
      return (i == _first.begin())? 0 : (i - _first.begin()) - 1;
   }

   rect flow_element::item_bounds(context const& ctx, std::size_t index) const
   {
      auto n = size();
      if (n == 0 || _first.size() != n+1 || index >= _first.back())
         return {};

      auto r = row_of(index);
      auto bounds = bounds_of(ctx, r);
      auto& row = at(r);
      if (auto c = dynamic_cast<composite_base const*>(&row))
      {
         context rctx{ctx, &row, bounds};
         return c->bounds_of(rctx, index - _first[r]);
      }
      return bounds;
   }

   // As a caret in text: the row level with `p` (the first row above
   // it, the last below it), then the place in that row, with `p`
   // brought into the row. Past the end of a row is before the next
   // row's first item, drawn after the row's last.
   flow_element::insertion
   flow_element::insertion_at(context const& ctx, point p) const
   {
      auto n = size();
      if (n == 0 || _first.size() != n+1)
      {
         auto const& b = ctx.bounds;
         return {0, {b.left, b.top}, {b.left, b.bottom}};
      }

      std::size_t r = 0;
      auto bounds = bounds_of(ctx, r);
      while (r+1 != n && p.y >= bounds.bottom)
         bounds = bounds_of(ctx, ++r);

      auto& row = at(r);
      auto c = dynamic_cast<composite_base const*>(&row);
      if (!c)
      {
         point top{bounds.left, bounds.top};
         return {_first[r], top, {bounds.left, bounds.bottom}};
      }

      p.y = std::clamp(p.y, bounds.top, bounds.bottom);
      context rctx{ctx, &row, bounds};
      auto ins = c->insertion_at(rctx, p);
      ins.index += _first[r];
      return ins;
   }

   void flowable_container::break_lines(
      std::vector<element_ptr>& rows
    , basic_context const& ctx
    , float width
   )
   {
      double      curr_x = 0;
      std::size_t first = 0;
      std::size_t last = 0;

      for (std::size_t ix = 0; ix != size();  ++ix)
      {
         double   elem_nat_x = width_of(ix, ctx);
         curr_x = curr_x + elem_nat_x;

         if (curr_x > width && first != last)
         {
            curr_x = elem_nat_x;
            rows.push_back(make_row(first, last));
            first = last;
         }

         last++;
      }

      if (first != last)
         rows.push_back(make_row(first, last));
   }

   float flowable_container::width_of(size_t index, basic_context const& ctx) const
   {
      return at(index).limits(ctx).min.x;
   }

   element_ptr flowable_container::make_row(size_t first, size_t last)
   {
      using htile = range_composite<htile_element>;
      return std::make_shared<htile>(*this, first, last);
   }

   std::string flow_element::class_name() const
   {
      return "flow";
   }
}
