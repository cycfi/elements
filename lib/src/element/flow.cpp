/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/flow.hpp>
#include <elements/support/context.hpp>
#include <elements/view.hpp>
#include <algorithm>
#include <utility>
#include <vector>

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

   namespace
   {
      // A row of a flow: its items at their natural widths, placed as
      // `how` says.
      class flow_row : public htile_element
      {
      public:

         void                 layout(context const& ctx) override;
         void                 draw(context const& ctx) override;
         rect                 bounds_of(
                                 context const& ctx, std::size_t index
                              ) const override;
         insertion            insertion_at(
                                 context const& ctx, point p
                              ) const override;
         insertion            insertion_of(
                                 context const& ctx, std::size_t index
                              ) const override;

         justify              how = justify::left;
         bool                 last = false;

      private:

         // Each item's left and right edges, from the row's left.
         std::vector<std::pair<float, float>> _span;
      };

      void flow_row::layout(context const& ctx)
      {
         _span.clear();

         auto const n = size();
         std::vector<float> width(n);
         float total = 0;
         for (std::size_t i = 0; i != n; ++i)
         {
            width[i] = at(i).limits(ctx).min.x;
            total += width[i];
         }

         float const spare = std::max(0.0f, ctx.bounds.width() - total);
         auto mode = how;
         if (mode == justify::full && last)
            mode = justify::left;

         float x = 0;
         float gap = 0;
         switch (mode)
         {
            case justify::right:  x = spare; break;
            case justify::center: x = spare / 2; break;
            case justify::full:   gap = n > 1? spare / (n-1) : 0; break;
            case justify::left:   break;
         }

         for (std::size_t i = 0; i != n; ++i)
         {
            _span.push_back({x, x + width[i]});
            x += width[i] + gap;
         }
         for (std::size_t i = 0; i != n; ++i)
            at(i).layout(context{ctx, &at(i), bounds_of(ctx, i)});
      }

      // Not htile's draw, which would lay out its own tiles.
      void flow_row::draw(context const& ctx)
      {
         composite_base::draw(ctx);
      }

      rect flow_row::bounds_of(context const& ctx, std::size_t index) const
      {
         if (index >= _span.size())
            return {};
         auto const& b = ctx.bounds;
         auto [l, r] = _span[index];
         return {b.left + l, b.top, b.left + r, b.bottom};
      }

      // Before the first item whose middle is past `p`; the line in the
      // middle of the gap there. Space before or after the items, or
      // between them, belongs to the nearest gap.
      flow_row::insertion
      flow_row::insertion_at(context const& ctx, point p) const
      {
         auto const& b = ctx.bounds;
         auto const n = _span.size();
         std::size_t index = 0;
         while (index != n)
         {
            auto [l, r] = _span[index];
            if (p.x < b.left + (l + r) / 2)
               break;
            ++index;
         }

         return insertion_of(ctx, index);
      }

      // Before the first item, after the last, or in the middle of the
      // gap between two.
      flow_row::insertion
      flow_row::insertion_of(context const& ctx, std::size_t index) const
      {
         auto const& b = ctx.bounds;
         auto const n = _span.size();
         index = std::min(index, n);
         float x = b.left;
         if (n && index == 0)
            x += _span[0].first;
         else if (index == n && n)
            x += _span[n-1].second;
         else if (n)
            x += (_span[index-1].second + _span[index].first) / 2;
         return {index, {x, b.top}, {x, b.bottom}};
      }
   }

   void flow_element::justification(justify j)
   {
      _justify = j;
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

      // The rows' justification, the last row's apart.
      for (std::size_t r = 0, n = base_type::size(); r != n; ++r)
      {
         if (auto row = dynamic_cast<flow_row*>(&at(r)))
         {
            row->how = _justify;
            row->last = r+1 == n;
         }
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

   rect flow_element::item_bounds(
      context const& ctx, std::size_t index) const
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

   // The row that holds item `index`, and the gap in it: the start of a
   // row for its first item, as a caret at the start of a line. The end
   // is after the last row's last item.
   flow_element::insertion
   flow_element::insertion_of(context const& ctx, std::size_t index) const
   {
      auto n = size();
      if (n == 0 || _first.size() != n+1)
      {
         auto const& b = ctx.bounds;
         return {0, {b.left, b.top}, {b.left, b.bottom}};
      }

      index = std::min(index, _first.back());
      auto r = row_of(index);
      auto bounds = bounds_of(ctx, r);
      auto& row = at(r);
      auto c = dynamic_cast<composite_base const*>(&row);
      if (!c)
      {
         point top{bounds.left, bounds.top};
         return {_first[r], top, {bounds.left, bounds.bottom}};
      }

      context rctx{ctx, &row, bounds};
      auto ins = c->insertion_of(rctx, index - _first[r]);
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
      return std::make_shared<range_composite<flow_row>>(*this, first, last);
   }

   std::string flow_element::class_name() const
   {
      return "flow";
   }
}
