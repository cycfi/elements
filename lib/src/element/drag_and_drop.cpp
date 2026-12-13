/*=============================================================================
   Copyright (c) 2016-2020 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/drag_and_drop.hpp>
#include <elements/element/traversal.hpp>
#include <elements/element/list.hpp>
#include <elements/element/port.hpp>
#include <elements/support/context.hpp>
#include <elements/support/theme.hpp>
#include <elements/view.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace cycfi::elements
{
   namespace detail
   {
      // The item at `p`, in the composite's items (selection.cpp).
      composite_base::hit_info
      hit_item(composite_base const& c, context const& ctx, point p);
   }

   drop_receiver::drop_receiver(std::initializer_list<std::string> mime_types_)
    : _mime_types{mime_types_}
   {}

   bool drop_receiver::wants_control() const
   {
      return true;
   }

   namespace
   {
      std::string address_to_string(void* p)
      {
         return std::string(reinterpret_cast<char const*>(&p), sizeof(void*));
      }
   }

   void drop_receiver::prepare_subject(context& ctx)
   {
      proxy_base::prepare_subject(ctx);
      std::string id = address_to_string(this);
      if (_mime_types.find(id) == _mime_types.end())
         _mime_types.insert(std::move(id));
   }

   // Whether the drop holds any of the MIME types this receiver takes.
   bool drop_receiver::accepts(drop_info const& info) const
   {
      return std::any_of(_mime_types.begin(), _mime_types.end(),
         [&](auto const& item)
         {
            return info.data.find(item) != info.data.end();
         });
   }

   void drop_receiver::track_drop(context const& ctx, drop_info const& info, cursor_tracking status)
   {
      if (!accepts(info))
         return;

      auto new_is_tracking = status != cursor_tracking::leaving;
      if (new_is_tracking != _is_tracking)
      {
         _is_tracking = new_is_tracking;
         ctx.view.refresh(ctx);
      }
   }

   bool drop_receiver::drop(context const& /*ctx*/, drop_info const& /*info*/)
   {
      _is_tracking = false;
      return false;
   }

   mime_types drop_receiver::drop_types() const
   {
      // Not the receiver's own id, which names drags within the view only.
      auto types = proxy_base::drop_types();
      auto id = address_to_string(const_cast<drop_receiver*>(this));
      for (auto const& type : _mime_types)
      {
         if (type != id)
            types.insert(type);
      }
      return types;
   }

   drop_box_element::drop_box_element(std::initializer_list<std::string> mime_types_)
    : base_type{mime_types_}
   {}

   void drop_box_element::draw(context const& ctx)
   {
      proxy_base::draw(ctx);
      if (is_tracking())
      {
         auto& cnv = ctx.canvas;

         auto& bounds = ctx.bounds;
         auto lw = 3 / ctx.view.scale();
         cnv.stroke_style(get_theme().indicator_color);
         cnv.line_width(lw);
         cnv.add_rect(bounds.inset(lw/2));
         cnv.stroke();
      }
   }

   element* drop_box_element::hit_test(context const& ctx, point p, bool leaf, bool /*control*/)
   {
      return proxy_base::hit_test(ctx, p, leaf, false); // accept non-control subjects
   }

   bool drop_box_element::drop(context const& ctx, drop_info const& info)
   {
      base_type::drop(ctx, info);
      if (!accepts(info))
         return false;         // none of the box's types: not for on_drop
      bool r = on_drop(info);
      ctx.view.refresh(ctx);
      return r;
   }

   drop_inserter_element::drop_inserter_element(std::initializer_list<std::string> mime_types_)
    : base_type{mime_types_}
   {}

   // A drag's insertion position follows the cursor, drawn as a line.
   // The insertion point, while the inserter has the focus, is a thinner
   // line on its gap. The gap under the cursor is shown by the cursor.
   void drop_inserter_element::draw(context const& ctx)
   {
      if (_scroll_into_view)
      {
         _scroll_into_view = false;
         show(ctx);
      }
      draw_selection(ctx);
      proxy_base::draw(ctx);
      auto c = find_subject<composite_base*>(this);
      if (!c)
         return;

      if (is_tracking())
      {
         in_context_do(ctx, *c, [&](context const& cctx)
         {
            auto ins = c->insertion_at(cctx, ctx.cursor_pos());
            _insertion_pos = int(ins.index);

            auto& cnv = cctx.canvas;
            cnv.stroke_style(get_theme().indicator_color);
            cnv.line_width(2.0);
            cnv.move_to(ins.from);
            cnv.line_to(ins.to);
            cnv.stroke();
         });
      }
      else if (_focus && _insertion_point >= 0)
      {
         in_context_do(ctx, *c, [&](context const& cctx)
         {
            auto ins = c->insertion_of(cctx, std::size_t(_insertion_point));
            auto& cnv = cctx.canvas;
            cnv.stroke_style(get_theme().indicator_color);
            cnv.line_width(1.0);
            cnv.move_to(ins.from);
            cnv.line_to(ins.to);
            cnv.stroke();
         });
      }
   }

   void drop_inserter_element::track_drop(context const& ctx, drop_info const& info, cursor_tracking status)
   {
      base_type::track_drop(ctx, info, status);
      if (status == cursor_tracking::leaving)
         _insertion_pos = -1;
      _hover_pos = -1;
      if (is_tracking())
      {
         static constexpr auto offset = 20;
         rect r = {info.where.x-offset, info.where.y-offset, info.where.x+offset, info.where.y+offset};
         scrollable::find(ctx).scroll_into_view(r);
         ctx.view.refresh(ctx);
      }
   }

   namespace
   {
      using indices_type = drop_inserter_element::indices_type;
      using run_type = std::pair<std::size_t, std::size_t>;

      // The runs of consecutive indices in sorted `indices`: each its
      // first index and its size.
      std::vector<run_type> runs_of(indices_type const& indices)
      {
         std::vector<run_type> runs;
         for (auto i : indices)
         {
            if (!runs.empty() && runs.back().first + runs.back().second == i)
               ++runs.back().second;
            else
               runs.push_back({i, 1});
         }
         return runs;
      }

      indices_type range(std::size_t first, std::size_t n)
      {
         indices_type r(n);
         std::iota(r.begin(), r.end(), first);
         return r;
      }

      indices_type sorted(indices_type indices)
      {
         std::sort(indices.begin(), indices.end());
         indices.erase(
            std::unique(indices.begin(), indices.end()), indices.end());
         return indices;
      }

      // Where move_indices puts the first of the moved items.
      std::size_t landing(std::size_t pos, indices_type const& indices)
      {
         auto before = std::lower_bound(indices.begin(), indices.end(), pos)
            - indices.begin();
         return pos - before;
      }

      // An undo step's body: `f` with the inserter and its context. False
      // if the inserter is gone, or no longer in the view.
      template <typename F>
      bool replay(
         view& v, std::shared_ptr<drop_inserter_element*> const& self, F f)
      {
         auto* e = *self;
         if (!e)
            return false;
         bool found = false;
         v.in_context_do(*e, [&](context const& ctx)
         {
            found = true;
            f(*e, ctx);
         });
         return found;
      }
   }

   // After move_indices, the moved items sit together, in order, from
   // `at`: a run is at `at` plus the number of moved items before it. The
   // runs that were before that go back first to last, then the others
   // last to first, so that each finds the rest where it left them.
   std::vector<detail::move_type> detail::inverse_moves(
      std::size_t pos, std::vector<std::size_t> const& indices)
   {
      auto const at = landing(pos, indices);
      std::vector<move_type> back, forth;
      std::size_t moved = 0;
      for (auto const& run : runs_of(indices))
      {
         auto const [first, n] = run;
         auto const now = at + moved;
         if (first < now)
            back.push_back({first, range(now, n)});
         else if (first > now)
            forth.push_back({first + n, range(now, n)});
         moved += n;
      }
      back.insert(back.end(), forth.rbegin(), forth.rend());
      return back;
   }

   // on_paste, or on_drop, its older name, when it is unset.
   bool drop_inserter_element::paste_items(
      drop_info const& info, std::size_t ix
   )
   {
      if (on_paste)
         return on_paste(info, ix);
#if defined(_MSC_VER)
# pragma warning(push)
# pragma warning(disable: 4996)
#else
# pragma GCC diagnostic push
# pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
      return on_drop(info, ix);
#if defined(_MSC_VER)
# pragma warning(pop)
#else
# pragma GCC diagnostic pop
#endif
   }

   // An insertion point at or past the drop stays with the items after
   // it.
   bool drop_inserter_element::drop(context const& ctx, drop_info const& info)
   {
      base_type::drop(ctx, info);
      if (_insertion_pos >= 0)
      {
         auto const ix = std::size_t(_insertion_pos);
         auto before = selection();
         std::size_t added = 0;
         bool const r = drop_items(ctx, info, ix, added);
         if (added && _insertion_point >= int(ix))
            place(_insertion_point + int(added));
         if (added && on_copy)
            add_drop_undo(ctx.view, info, ix, added, before, selection());
         ctx.view.refresh(ctx);
         _insertion_pos = -1;
         return r;
      }
      return false;
   }

   bool drop_inserter_element::has_insertion_point() const
   {
      return on_paste || on_place || on_context || on_activate;
   }

   // With an insertion point, the inserter takes a click anywhere in it,
   // as a text box does: off the items, it places the insertion point.
   element* drop_inserter_element::hit_test(
      context const& ctx, point p, bool leaf, bool control)
   {
      auto r = base_type::hit_test(ctx, p, leaf, control);
      if (!r && has_insertion_point() && ctx.bounds.includes(p))
         return this;
      return r;
   }

   void drop_inserter_element::begin_focus(focus_request req)
   {
      _focus = true;
      base_type::begin_focus(req);
   }

   bool drop_inserter_element::end_focus()
   {
      bool const r = base_type::end_focus();
      if (r)
      {
         _focus = false;
         _shift = false;
      }
      return r;
   }

   namespace
   {
      // The region of a run of adjacent items, as a text editor's
      // selection: the items on a line joined, spaces included; a line
      // with lines after it reaches the right of `box`, and one with lines
      // before it the left; lines meet halfway across the space between.
      void add_regions(
         std::vector<rect> const& run, rect const& box
       , std::vector<rect>& out)
      {
         std::vector<rect> lines;
         for (auto const& r : run)
         {
            if (!lines.empty())
            {
               auto& line = lines.back();
               bool const same = r.left >= line.right - 0.5f
                  && r.top < line.bottom && r.bottom > line.top;
               if (same)
               {
                  line.right = r.right;
                  line.top = std::min(line.top, r.top);
                  line.bottom = std::max(line.bottom, r.bottom);
                  continue;
               }
            }
            lines.push_back(r);
         }
         for (std::size_t i = 0; i != lines.size(); ++i)
         {
            if (i + 1 < lines.size())
               lines[i].right = std::max(lines[i].right, box.right);
            if (i > 0)
            {
               lines[i].left = std::min(lines[i].left, box.left);
               auto& above = lines[i-1];
               if (lines[i].top > above.bottom)
                  above.bottom = lines[i].top =
                     (above.bottom + lines[i].top) / 2;
            }
         }
         out.insert(out.end(), lines.begin(), lines.end());
      }
   }

   // The selection, under the items: see highlight_style.
   void drop_inserter_element::draw_selection(context const& ctx)
   {
      auto* c = find_subject<composite_base*>(this);
      if (!c)
         return;
      auto indices = selection().indices;
      if (indices.empty())
         return;
      std::sort(indices.begin(), indices.end());
      auto const n = item_count(ctx);

      in_context_do(ctx, *c, [&](context const& cctx)
      {
         highlight_shapes shapes;
         std::vector<rect> run;
         std::size_t prev = 0;
         for (auto i : indices)
         {
            if (i >= n)
               break;
            auto const r = c->item_bounds(cctx, i);
            if (!run.empty() && i != prev + 1)
            {
               add_regions(run, cctx.bounds, shapes.regions);
               run.clear();
            }
            shapes.items.push_back(r);
            run.push_back(r);
            prev = i;
         }
         if (!run.empty())
            add_regions(run, cctx.bounds, shapes.regions);

         if (on_draw_selection)
         {
            on_draw_selection(cctx, shapes);
            return;
         }

         auto& cnv = cctx.canvas;
         auto const color = get_theme().indicator_color;
         cnv.begin_path();
         switch (highlight)
         {
            case highlight_style::region:
               for (auto const& r : shapes.regions)
                  cnv.add_rect(r);
               cnv.fill_style(color.opacity(0.6));
               cnv.fill();
               break;
            case highlight_style::item_fill:
               for (auto const& r : shapes.items)
                  cnv.add_round_rect(r, 2);
               cnv.fill_style(color.opacity(0.6));
               cnv.fill();
               break;
            case highlight_style::item_outline:
               for (auto const& r : shapes.items)
                  cnv.add_round_rect(r.inset(-3, -3), 5);
               cnv.stroke_style(color);
               cnv.line_width(2.5);
               cnv.stroke();
               break;
         }
      });
   }

   // A click on a gap is the inserter's, press and release; one on an
   // item, the selection list's.
   bool drop_inserter_element::click(context const& ctx, mouse_button btn)
   {
      if (has_insertion_point())
      {
         if (btn.down)
            _gap_click = gap_click(ctx, btn) || shift_click(ctx, btn);
         if (_gap_click)
         {
            if (!btn.down)
               _gap_click = false;
            return true;
         }
      }

      if (btn.down)
         _anchor_gap = _active_gap = -1;
      bool r = base_type::click(ctx, btn);
      if (r && btn.down)
      {
         if (auto s = find_subject<selection_list_element*>(this))
         {
            std::vector<std::size_t> indices = s->get_selection();
            int latest = s->get_select_end();
            if (latest >= 0)
               on_select(indices, latest);
         }
         end_insertion();
      }
      return r;
   }

   bool drop_inserter_element::key(context const& ctx, key_info k)
   {
      // Shift held means a shift click, which selects: no crosshair, so
      // the cursor is updated as shift goes down or up.
      if (k.key == key_code::left_shift || k.key == key_code::right_shift)
      {
         bool const shift = k.action != key_action::release;
         if (shift != _shift)
         {
            _shift = shift;
            if (has_insertion_point() && !is_tracking())
               cursor(ctx, ctx.view.cursor_pos(), cursor_tracking::hovering);
         }
      }

      if (has_insertion_point() && caret_key(ctx, k))
         return true;

      bool r = base_type::key(ctx, k);
      if (!r)
         return edit_key(ctx, k);

      if (auto s = find_subject<selection_list_element*>(this))
      {
         std::vector<std::size_t> indices = s->get_selection();
         int latest = s->get_select_end();
         if (latest >= 0)
            on_select(indices, latest);
      }
      end_insertion();
      return r;
   }

   namespace
   {
      // The distance from `p` to the segment from `a` to `b`.
      float distance(point p, point a, point b)
      {
         auto const dx = b.x - a.x;
         auto const dy = b.y - a.y;
         auto const len2 = dx*dx + dy*dy;
         float t = 0;
         if (len2 > 0)
            t = std::clamp(((p.x-a.x)*dx + (p.y-a.y)*dy) / len2, 0.0f, 1.0f);
         auto const x = a.x + t*dx - p.x;
         auto const y = a.y + t*dy - p.y;
         return std::sqrt(x*x + y*y);
      }

      // How near a gap's line, in pixels, a click is on the gap.
      constexpr float gap_reach = 3;
   }

   // A plain or right click within reach of the nearest gap, or on no
   // item at all, places the insertion point there. Off the items, the
   // gap is the one nearest the point brought into the composite: beside
   // an item, before or after it. Shift and action clicks are the
   // selection list's, as is a right click when there is no on_context.
   bool drop_inserter_element::gap_click(context const& ctx, mouse_button btn)
   {
      if (btn.modifiers & (mod_shift | mod_action))
         return false;
      bool const right = btn.state == mouse_button::right;
      if (btn.state == mouse_button::middle || (right && !on_context))
         return false;

      std::size_t ix = 0;
      if (!gap_at(ctx, btn.pos, ix))
         return false;

      place(ctx, int(ix));
      if (right)
         on_context(ix, btn.pos);
      else if (btn.num_clicks == 2 && on_activate)
         on_activate(ix);
      return true;
   }

   // The gap a shift click or arrow extends the selection from, as a
   // text editor's caret: the insertion point, or the anchor of a
   // selection the shift keys or clicks made from one. -1 if none.
   int drop_inserter_element::gap_anchor() const
   {
      auto const sel = selection();
      if (sel.indices.empty())
         return _insertion_point;
      int const lo = std::min(_anchor_gap, _active_gap);
      int const hi = std::max(_anchor_gap, _active_gap);
      if (lo >= 0 && sel.indices == range(lo, hi - lo))
         return _anchor_gap;
      return -1;
   }

   // Selects the items between gaps `anchor` and `active`, keeping the
   // anchor for the next shift click or arrow. The insertion point, if
   // they are the same gap.
   void drop_inserter_element::select_gaps(
      context const& ctx, int anchor, int active)
   {
      if (active == anchor)
      {
         place(ctx, anchor);
         return;
      }
      int const lo = std::min(anchor, active);
      int const hi = std::max(anchor, active);
      int const first = active > anchor? anchor : anchor - 1;
      int const last = active > anchor? active - 1 : active;
      select(ctx, {range(lo, hi - lo), first, last, -1});
      _anchor_gap = anchor;
      _active_gap = active;
   }

   // A shift click with a gap anchor selects from it, as in a text
   // editor: to the gap clicked, or through the item clicked. Without
   // one, the click is the selection list's.
   bool drop_inserter_element::shift_click(
      context const& ctx, mouse_button btn)
   {
      if (!(btn.modifiers & mod_shift) || (btn.modifiers & mod_action)
         || btn.state != mouse_button::left)
         return false;
      int const anchor = gap_anchor();
      if (anchor < 0)
         return false;
      auto* c = find_subject<composite_base*>(this);
      if (!c)
         return false;

      std::size_t ix = 0;
      int active = -1;
      if (gap_at(ctx, btn.pos, ix))
      {
         active = int(ix);
      }
      else
      {
         in_context_do(ctx, *c, [&](context const& cctx)
         {
            auto hit = detail::hit_item(*c, cctx, btn.pos);
            if (hit.element_ptr && hit.index >= 0)
               active = hit.index >= anchor? hit.index + 1 : hit.index;
         });
      }
      if (active < 0)
         return false;
      select_gaps(ctx, anchor, active);
      return true;
   }

   // Whether `p` is on a gap, as a click there would place the insertion
   // point, and which.
   bool drop_inserter_element::gap_at(
      context const& ctx, point p_, std::size_t& ix)
   {
      auto* c = find_subject<composite_base*>(this);
      if (!c)
         return false;

      bool on_gap = false;
      in_context_do(ctx, *c, [&](context const& cctx)
      {
         auto const& b = cctx.bounds;
         point p = p_;
         auto hit = detail::hit_item(*c, cctx, p);
         if (!hit.element_ptr)
         {
            if (b.width() > 1)
               p.x = std::clamp(p.x, b.left + 0.5f, b.right - 0.5f);
            if (b.height() > 1)
               p.y = std::clamp(p.y, b.top + 0.5f, b.bottom - 0.5f);
         }
         auto ins = c->insertion_at(cctx, p);
         auto const reach = gap_reach / ctx.view.scale();
         on_gap = !hit.element_ptr || distance(p, ins.from, ins.to) <= reach;
         ix = ins.index;
      });
      return on_gap;
   }

   // The gap under the cursor, while it is in the inserter and no drag
   // is, and the cursor that shows it.
   bool drop_inserter_element::cursor(
      context const& ctx, point p, cursor_tracking status)
   {
      bool const r = base_type::cursor(ctx, p, status);
      bool const over = has_insertion_point()
         && status != cursor_tracking::leaving && !is_tracking()
         && ctx.bounds.includes(p);
      std::size_t ix = 0;
      _hover_pos = -1;
      if (over && clock_type::now() >= _hover_quiet_until
         && gap_at(ctx, p, ix))
      {
         _hover_pos = int(ix);
      }

      // Over a gap, the crosshair: a click there places the insertion
      // point. Elsewhere, or with shift held for a shift click that
      // selects, the arrow. A cell's own cursor wins.
      if (!r && over)
      {
         auto const type = _hover_pos >= 0 && !_shift
            ? cursor_type::cross_hair : cursor_type::arrow;
         set_cursor(_shown_cursor = type);
         return true;
      }
      _shown_cursor = cursor_type::arrow;
      return r;
   }

   // A crosshair showing gives way to the arrow at once, under a still
   // cursor too.
   void drop_inserter_element::quiet_hover()
   {
      _hover_quiet_until = clock_type::now() + std::chrono::seconds(1);
      _hover_pos = -1;
      if (_shown_cursor == cursor_type::cross_hair)
         set_cursor(_shown_cursor = cursor_type::arrow);
   }

   // The arrows and Enter, as a text editor's: the arrows move the
   // insertion point a gap, or collapse the selection to its start or
   // end; with shift, they extend it into a selection an item at a time.
   bool drop_inserter_element::caret_key(context const& ctx, key_info k)
   {
      if (k.action != key_action::press && k.action != key_action::repeat)
         return false;
      if (k.modifiers & (mod_control | mod_alt | mod_super | mod_action))
         return false;
      bool const shift = k.modifiers & mod_shift;

      switch (k.key)
      {
         case key_code::up:
         case key_code::left:
            move_caret(ctx, -1, shift);
            return true;
         case key_code::down:
         case key_code::right:
            move_caret(ctx, +1, shift);
            return true;
         case key_code::enter:
         case key_code::kp_enter:
            if (shift || _insertion_point < 0 || !on_activate)
               return false;
            on_activate(std::min<std::size_t>(
               _insertion_point, item_count(ctx)));
            return true;
         default:
            return false;
      }
   }

   void drop_inserter_element::move_caret(
      context const& ctx, int dir, bool extend)
   {
      int const n = int(item_count(ctx));
      auto const sel = selection();
      auto clamp = [n](int i) { return std::clamp(i, 0, n); };

      if (!extend || (sel.indices.empty() && _insertion_point < 0))
      {
         int at = 0;
         if (!sel.indices.empty() && dir < 0)
            at = int(sel.indices.front());
         else if (!sel.indices.empty())
            at = int(sel.indices.back()) + 1;
         else if (_insertion_point >= 0)
            at = clamp(_insertion_point + dir);
         else
            at = dir < 0? n : 0;
         place(ctx, at);
         show(ctx);
         return;
      }

      // The ends of the selection in gaps: the anchor, and the end that
      // moves. The shift arrows keep theirs; otherwise, from the
      // selection list's start and end items.
      int anchor = 0, active = 0;
      if (sel.indices.empty())
      {
         anchor = active = clamp(_insertion_point);
      }
      else
      {
         int lo = std::min(_anchor_gap, _active_gap);
         int hi = std::max(_anchor_gap, _active_gap);
         if (lo >= 0 && sel.indices == range(lo, hi - lo))
         {
            anchor = _anchor_gap;
            active = _active_gap;
         }
         else
         {
            int start = sel.start, end = sel.end;
            if (start < 0 || end < 0)
            {
               start = int(sel.indices.front());
               end = int(sel.indices.back());
            }
            anchor = end >= start? start : start + 1;
            active = end >= start? end + 1 : end;
         }
      }

      select_gaps(ctx, anchor, clamp(active + dir));
      show(ctx);
   }

   // Places the insertion point, clearing the selection: reported to
   // on_select as empty, with no latest item.
   void drop_inserter_element::place(context const& ctx, int ix)
   {
      if (auto s = find_subject<selection_list_element*>(this))
      {
         if (!s->get_selection().empty())
         {
            s->select_none();
            on_select({}, std::size_t(-1));
         }
      }
      place(ix);
      ctx.view.refresh(ctx);
   }

   void drop_inserter_element::place(int ix)
   {
      if (ix == _insertion_point)
         return;
      _insertion_point = ix;
      if (on_place)
         on_place(ix);
   }

   // A selection clears the insertion point.
   void drop_inserter_element::end_insertion()
   {
      if (_insertion_point >= 0 && !selection().indices.empty())
         place(-1);
   }

   // Scrolls the insertion point, or the selection's moving end, into
   // view.
   void drop_inserter_element::show(context const& ctx)
   {
      quiet_hover();
      auto* c = find_subject<composite_base*>(this);
      if (!c)
         return;
      auto const sel = selection();
      in_context_do(ctx, *c, [&](context const& cctx)
      {
         rect r;
         if (_insertion_point >= 0)
         {
            auto ins = c->insertion_of(cctx, std::size_t(_insertion_point));
            r = rect{ins.from, ins.to}.inset(-4, -4);
         }
         else if (sel.end >= 0)
         {
            r = c->item_bounds(cctx, std::size_t(sel.end));
         }
         else
         {
            return;
         }
         scrollable::find(ctx).scroll_into_view(r);
      });
      ctx.view.refresh(ctx);
   }

   // The keys no cell took: delete and backspace, as a focused cell takes
   // them, then copy, cut, paste, undo and redo.
   bool drop_inserter_element::edit_key(context const& ctx, key_info k)
   {
      if (k.action != key_action::press && k.action != key_action::repeat)
         return false;

      if (k.key == key_code::backspace || k.key == key_code::_delete)
      {
         auto indices = selection().indices;
         if (indices.empty() || !erases())
            return false;
         erase_step(ctx.view, indices);
         return true;
      }

      if (!(k.modifiers & mod_action))
         return false;

      switch (k.key)
      {
         case key_code::c:
            return copy();
         case key_code::x:
            return cut(ctx.view);
         case key_code::v:
            return paste(ctx);
         case key_code::z:
            if (k.modifiers & mod_shift)
               return ctx.view.redo();
            return ctx.view.undo();
         default:
            return false;
      }
   }

   void drop_inserter_element::move(indices_type const& indices)
   {
      if (_insertion_pos >= 0)
      {
         apply_move(_insertion_pos, indices);
         if (auto s = find_subject<selection_list_element*>(this))
         {
            // Where the moved items land, as move_indices puts them.
            for (int i : indices)
            {
               if (i < _insertion_pos)
                  --_insertion_pos;
            }
            s->update_selection(_insertion_pos, _insertion_pos+indices.size()-1);
         }
      }
   }

   // A list erases its cells, then on_erase the application's data. A
   // composite whose items are not its own elements, as a flow's, has
   // them erased by on_erase alone.
   void drop_inserter_element::erase(indices_type const& indices)
   {
      if (!erases())
         return;
      if (auto* l = find_subject<list*>(&subject()))
         l->erase(indices);

      on_erase(indices);
      if (auto s = find_subject<selection_list_element*>(this))
         s->select_none();
   }

   bool drop_inserter_element::erases() const
   {
      if (find_subject<list const*>(&subject()))
         return true;
      auto* c = find_subject<composite_base const*>(&subject());
      return c && &c->items() != static_cast<storage const*>(c);
   }

   bool drop_inserter_element::copy() const
   {
      return copy(selection().indices);
   }

   bool drop_inserter_element::copy(indices_type const& indices) const
   {
      if (!on_copy || indices.empty())
         return false;
      set_clipboard(on_copy(indices));
      return true;
   }

   bool drop_inserter_element::cut(view& v)
   {
      auto indices = selection().indices;
      if (!erases() || !copy(indices))
         return false;
      erase_step(v, indices);
      return true;
   }

   bool drop_inserter_element::paste(view& v)
   {
      bool r = false;
      v.in_context_do(*this, [&](context const& ctx) { r = paste(ctx); });
      return r;
   }

   // What the clipboard holds of the types the inserter takes replaces
   // the selection, or goes at the insertion point, or at the end, as in
   // a text editor. The selection is replaced only if its erase can be
   // undone, with on_copy; otherwise, the paste goes after it. With no
   // insertion point, the paste goes after the selection, or at the end.
   bool drop_inserter_element::paste(context const& ctx)
   {
      auto types = get_mime_types();
      types.erase(address_to_string(this));
      drop_info info{get_clipboard(types), point{}};
      if (info.data.empty())
         return false;

      auto const sel = selection();
      bool const caret = has_insertion_point();
      if (caret && !sel.indices.empty() && on_copy && erases())
         return replace(ctx, info, sel);

      std::size_t ix = item_count(ctx);
      if (!sel.indices.empty())
         ix = sel.indices.back() + 1;
      else if (caret && _insertion_point >= 0)
         ix = std::min<std::size_t>(_insertion_point, ix);
      return insert_at(ctx, info, ix);
   }

   bool drop_inserter_element::insert(
      view& v, payload const& pl, std::size_t ix)
   {
      bool r = false;
      v.in_context_do(*this, [&](context const& ctx)
      {
         ix = std::min(ix, item_count(ctx));
         r = insert_at(ctx, drop_info{pl, point{}}, ix);
      });
      return r;
   }

   // on_paste at `ix`, recorded as a step. With an insertion point, it
   // goes after what was inserted, as a text editor's caret, so that a
   // second paste adds to the first; otherwise, what was inserted becomes
   // the selection.
   bool drop_inserter_element::insert_at(
      context const& ctx, drop_info const& info, std::size_t ix)
   {
      auto before = selection();
      std::size_t added = 0;
      if (!drop_items(ctx, info, ix, added))
         return false;

      if (added)
      {
         selection_state after{
            range(ix, added), int(ix), int(ix + added) - 1};
         if (has_insertion_point())
            after = {{}, -1, -1, int(ix + added)};
         select(ctx, after);
         if (on_copy)
            add_drop_undo(ctx.view, info, ix, added, before, after);
      }
      ctx.view.refresh(ctx);
      return true;
   }

   // The selection erased, a payload saved for each run, then the paste
   // at the first selected item's place: one step. If on_paste refuses
   // it, the runs go back.
   bool drop_inserter_element::replace(
      context const& ctx, drop_info const& info, selection_state const& before)
   {
      auto const ix = sorted(before.indices);
      std::vector<payload> saved;
      for (auto const& run : runs_of(ix))
         saved.push_back(on_copy(range(run.first, run.second)));

      apply_erase(ix);
      auto const at = ix.front();
      std::size_t added = 0;
      if (!drop_items(ctx, info, at, added))
      {
         restore(ix, saved);
         select(ctx, before);
         return false;
      }

      selection_state after{{}, -1, -1, int(at + added)};
      select(ctx, after);
      add_replace_undo(
         ctx.view, ix, std::move(saved), info, at, added, before, after);
      ctx.view.refresh(ctx);
      return true;
   }

   // Each run back where it was, through on_paste, first to last: each
   // finds the ones before it in place.
   void drop_inserter_element::restore(
      indices_type const& indices, std::vector<payload> const& saved)
   {
      auto const runs = runs_of(indices);
      for (std::size_t r = 0; r != runs.size() && r != saved.size(); ++r)
         paste_items(drop_info{saved[r], point{}}, runs[r].first);
   }

   void drop_inserter_element::clear_undo()
   {
      _anchor = undo_anchor<drop_inserter_element>{this};
   }

   // on_paste at `ix`, and the number of items it added.
   bool drop_inserter_element::drop_items(
      context const& ctx, drop_info const& info
    , std::size_t ix, std::size_t& added
   )
   {
      auto const n = item_count(ctx);
      bool const r = paste_items(info, ix);
      auto const m = item_count(ctx);
      added = r && m > n? m - n : 0;
      return r;
   }

   // If the focus is on an item to erase, end it within the composite,
   // but keep the inserter's, so that its keys, undo the first, still
   // come to it. Ended again, the composite forgets the focus too.
   void drop_inserter_element::let_go_focus(indices_type const& indices)
   {
      auto* c = find_subject<composite_base*>(&subject());
      if (!c || c->focus_index() < 0)
         return;

      bool erased = false;
      if (&c->items() == static_cast<storage const*>(c))
      {
         auto const f = std::size_t(c->focus_index());
         erased = std::find(indices.begin(), indices.end(), f)
            != indices.end();
      }
      else if (auto* row = c->focus())
      {
         // A flow's focus is a row, and the item is the row's focus.
         auto const* item = row->focus();
         for (auto i : indices)
         {
            if (i < c->items().size() && &c->items().at(i) == item)
               erased = true;
         }
      }

      if (erased)
      {
         c->end_focus();
         c->end_focus();
      }
   }

   void drop_inserter_element::apply_move(
      std::size_t pos, indices_type const& indices)
   {
      if (auto* l = find_subject<list*>(&subject()))
         l->move(pos, indices);
      on_move(pos, indices);
   }

   void drop_inserter_element::apply_erase(indices_type const& indices)
   {
      if (!erases())
         return;
      let_go_focus(indices);
      erase(indices);
   }

   // The number of items. A list makes its moves, inserts and erases when
   // it next syncs, as it does for its limits: sync it first.
   std::size_t drop_inserter_element::item_count(
      basic_context const& ctx) const
   {
      subject().limits(ctx);
      auto* c = find_subject<composite_base const*>(&subject());
      return c? c->items().size() : 0;
   }

   drop_inserter_element::selection_state
   drop_inserter_element::selection() const
   {
      if (auto* s = find_subject<selection_list_element const*>(this))
      {
         return {
            s->get_selection(), s->get_select_start(), s->get_select_end()
          , _insertion_point
         };
      }
      return {{}, -1, -1, _insertion_point};
   }

   // Restore a selection, reported as a click's is, or else the
   // insertion point, as placing it is.
   void drop_inserter_element::select(
      context const& ctx, selection_state const& state)
   {
      _anchor_gap = _active_gap = -1;
      quiet_hover();
      auto* s = find_subject<selection_list_element*>(this);
      if (!s)
         return;

      auto const n = item_count(ctx);
      bool const had = !s->get_selection().empty();
      indices_type indices;
      for (auto i : state.indices)
      {
         if (i < n)
            indices.push_back(i);
      }
      s->set_selection(indices);

      auto valid = [n](int i) { return i >= 0 && std::size_t(i) < n; };
      if (indices.empty())
         s->update_selection(-1, -1);
      else if (valid(state.start) && valid(state.end))
         s->update_selection(state.start, state.end);
      else
         s->update_selection(int(indices.front()), int(indices.back()));

      if (!indices.empty())
         on_select(indices, std::size_t(s->get_select_end()));
      else if (had && has_insertion_point())
         on_select({}, std::size_t(-1));
      if (!indices.empty() || state.insertion < 0)
         place(-1);
      else
         place(std::min(state.insertion, int(n)));
      scroll_into_view();
      ctx.view.refresh(ctx);
   }

   // A drag of the selection to the insertion position, recorded unless
   // it leaves the items where they are.
   void drop_inserter_element::move_step(view& v, indices_type const& indices)
   {
      if (_insertion_pos < 0)
         return;

      auto const pos = std::size_t(_insertion_pos);
      auto const ix = sorted(indices);
      auto before = selection();
      move(indices);

      auto const at = landing(pos, ix);
      bool const moved = ix.empty()
         || at != ix.front() || ix.back() - ix.front() + 1 != ix.size();
      if (!ix.empty() && moved)
      {
         selection_state after{
            range(at, ix.size()), int(at), int(at + ix.size()) - 1};
         add_move_undo(v, pos, ix, before, after);
      }
   }

   // An erase of the selection, recorded when there is on_copy to keep
   // the items with: a payload for each run, saved before they go.
   void drop_inserter_element::erase_step(
      view& v, indices_type const& indices)
   {
      auto const ix = sorted(indices);
      std::vector<payload> saved;
      if (on_copy && erases())
      {
         for (auto const& run : runs_of(ix))
            saved.push_back(on_copy(range(run.first, run.second)));
      }

      auto before = selection();
      apply_erase(ix);
      if (!saved.empty())
         add_erase_undo(v, ix, std::move(saved), before, selection());
   }

   void drop_inserter_element::add_move_undo(
      view& v, std::size_t pos, indices_type indices
    , selection_state before, selection_state after)
   {
      auto undo = [&v, self = _anchor.ref(), pos, indices, before]()
      {
         return replay(v, self, [&](auto& e, context const& ctx)
         {
            for (auto const& m : detail::inverse_moves(pos, indices))
               e.apply_move(m.first, m.second);
            e.select(ctx, before);
         });
      };
      auto redo = [&v, self = _anchor.ref(), pos, indices, after]()
      {
         return replay(v, self, [&](auto& e, context const& ctx)
         {
            e.apply_move(pos, indices);
            e.select(ctx, after);
         });
      };
      v.add_undo({undo, redo});
   }

   // Undone, each run goes back where it was.
   void drop_inserter_element::add_erase_undo(
      view& v, indices_type indices, std::vector<payload> saved
    , selection_state before, selection_state after)
   {
      auto undo = [&v, self = _anchor.ref(), indices, saved, before]()
      {
         return replay(v, self, [&](auto& e, context const& ctx)
         {
            e.restore(indices, saved);
            e.select(ctx, before);
         });
      };
      auto redo = [&v, self = _anchor.ref(), indices, after]()
      {
         return replay(v, self, [&](auto& e, context const& ctx)
         {
            e.apply_erase(indices);
            e.select(ctx, after);
         });
      };
      v.add_undo({undo, redo});
   }

   void drop_inserter_element::add_drop_undo(
      view& v, drop_info info, std::size_t ix, std::size_t n
    , selection_state before, selection_state after)
   {
      auto undo = [&v, self = _anchor.ref(), ix, n, before]()
      {
         return replay(v, self, [&](auto& e, context const& ctx)
         {
            e.apply_erase(range(ix, n));
            e.select(ctx, before);
         });
      };
      auto redo = [&v, self = _anchor.ref(), info, ix, after]()
      {
         return replay(v, self, [&](auto& e, context const& ctx)
         {
            e.paste_items(info, ix);
            e.select(ctx, after);
         });
      };
      v.add_undo({undo, redo});
   }

   // Undone, what was pasted is erased and the runs go back; redone, the
   // runs are erased and the paste made again.
   void drop_inserter_element::add_replace_undo(
      view& v, indices_type indices, std::vector<payload> saved
    , drop_info info, std::size_t ix, std::size_t n
    , selection_state before, selection_state after)
   {
      auto undo = [&v, self = _anchor.ref(), indices, saved, ix, n, before]()
      {
         return replay(v, self, [&](auto& e, context const& ctx)
         {
            if (n)
               e.apply_erase(range(ix, n));
            e.restore(indices, saved);
            e.select(ctx, before);
         });
      };
      auto redo = [&v, self = _anchor.ref(), indices, info, ix, after]()
      {
         return replay(v, self, [&](auto& e, context const& ctx)
         {
            e.apply_erase(indices);
            e.paste_items(info, ix);
            e.select(ctx, after);
         });
      };
      v.add_undo({undo, redo});
   }

   draggable_element::draggable_element(draggable_element const& rhs)
    : tracker<proxy_base>{static_cast<tracker<proxy_base> const&>(rhs)}
    , selectable{rhs}
    , _selected{rhs._selected}
   {
   }

   draggable_element::~draggable_element()
   {
      if (_alive)
         *_alive = false;
   }

   view_limits draggable_element::limits(basic_context const& ctx) const
   {
      auto e_limits = this->subject().limits(ctx);
      return {{e_limits.min.x, e_limits.min.y}, {full_extent, e_limits.max.y}};
   }

   // Selected, its highlight; in a drop inserter, the inserter draws it.
   void draggable_element::draw(context const& ctx)
   {
      if (ctx.enabled && is_selected() && is_enabled()
         && !find_parent<drop_inserter_element*>(ctx))
      {
         auto& canvas_ = ctx.canvas;

         canvas_.begin_path();
         canvas_.add_round_rect(ctx.bounds, 2);
         canvas_.fill_style(get_theme().indicator_color.opacity(0.6));
         canvas_.fill();
      }
      proxy_base::draw(ctx);
   }

   namespace
   {
      constexpr auto item_offset = 10;
      constexpr auto max_boxes = 20;

      class drag_image_element : public proxy_base
      {
      public:

         drag_image_element(std::size_t num_boxes)
          : _num_boxes{num_boxes}
         {}

         view_limits limits(basic_context const& ctx) const override
         {
            auto r = this->subject().limits(ctx);
            r.min.x = 32;
            r.max.x += item_offset * _num_boxes;
            r.min.y += item_offset * _num_boxes;
            r.max.y += item_offset * _num_boxes;
            clamp_max(r.max.x, full_extent);
            clamp_max(r.max.y, full_extent);
            return r;
         }

         void prepare_subject(context& ctx) override
         {
            ctx.bounds.bottom -= item_offset * _num_boxes;
            ctx.bounds.right -= item_offset * _num_boxes;
         }

         void draw(context const& ctx) override
         {
            auto& canvas_ = ctx.canvas;
            auto bounds = ctx.bounds.inset(-8, -2);
            bounds.right -= item_offset * _num_boxes;
            bounds.bottom -= item_offset * _num_boxes;
            float opacity = 0.6;
            for (std::size_t i = 0; i != _num_boxes; ++i)
            {
               canvas_.begin_path();
               canvas_.add_round_rect(bounds, 4);
               canvas_.fill_style(get_theme().indicator_color.opacity(opacity));
               canvas_.fill();
               opacity *= 0.6;
               bounds = bounds.move(+10, +10);
            }
            proxy_base::draw(ctx);
         }

      private:

         std::size_t _num_boxes = 0;
      };

      template <concepts::Element Subject>
      inline proxy<remove_cvref_t<Subject>, drag_image_element>
      drag_image(Subject&& subject, std::size_t num_boxes)
      {
         return {std::forward<Subject>(subject), num_boxes};
      }
   }

   bool draggable_element::key(context const& ctx, key_info k)
   {
      if (k.action == key_action::press || k.action == key_action::repeat)
      {
         switch (k.key)
         {
            case key_code::escape:
               {
                  ctx.view.remove(_drag_image);
                  _drag_image.reset();
                  escape_tracking(ctx);
                  auto* di = find_parent<drop_inserter_element *>(ctx);
                  if (di)
                  {
                     payload pl;
                     pl[address_to_string(di)] = {};
                     ctx.view.track_drop({pl, ctx.cursor_pos()}, cursor_tracking::leaving);
                  }
               }
               break;

            case key_code::backspace:
            case key_code::_delete:
               {
                  if (auto* di = find_parent<drop_inserter_element*>(ctx))
                  {
                     if (auto* s = find_parent<selection_list_element*>(ctx))
                     {
                        // The inserter lets the focus go if it is on an
                        // erased item.
                        auto indices = s->get_selection();
                        if (indices.size())
                        {
                           di->erase_step(ctx.view, indices);
                           return true;
                        }
                     }
                  }
               }
               break;

            default:
               break;
         }
      }
      return false;
   }

   element* draggable_element::hit_test(context const& ctx, point p, bool /*leaf*/, bool /*control*/)
   {
      if (ctx.enabled && is_enabled() && ctx.bounds.includes(p))
         return this;
      return nullptr;
   }

   void draggable_element::begin_tracking(context const& ctx, tracker_info& track_info)
   {
      using namespace std::chrono_literals;

      track_info.processed = false;
      if (track_info.modifiers & (mod_shift | mod_action))
         return;

      // Process drag
      if (auto *s = find_parent<selection_list_element*>(ctx))
      {
         auto bounds = ctx.bounds;
         if (is_selected())
         {
            std::size_t num_boxes = std::min<std::size_t>(s->get_selection().size(), max_boxes);
            bounds.right += item_offset * num_boxes;
            bounds.bottom += item_offset * num_boxes;
            auto* di = find_parent<drop_inserter_element *>(ctx);
            auto where = ctx.canvas.user_to_device(track_info.current);

            ctx.view.post(250ms,
               [bounds, num_boxes, &view = ctx.view, this, alive = _alive, di, where]()
               {
                  if (*alive && is_tracking())
                  {
                     _drag_image = share(
                        floating(bounds,
                           drag_image(link(this->subject()), num_boxes)
                        )
                     );

                     view.add(_drag_image);
                     view.refresh();

                     if (di)
                     {
                        payload pl;
                        pl[address_to_string(di)] = {};
                        view.track_drop({pl, where}, cursor_tracking::entering);
                     }
                  }
               }
            );
            track_info.processed = true;
         }
      }
   }

   void draggable_element::keep_tracking(context const& ctx, tracker_info& track_info)
   {
      track_info.processed = false;
      if (track_info.modifiers & (mod_shift | mod_action))
         return;

      if (_drag_image)
      {
         _drag_image->bounds(
            _drag_image->bounds().move_to(track_info.current.x, track_info.current.y)
         );

         if (auto* di = find_parent<drop_inserter_element *>(ctx))
         {
            auto where = ctx.canvas.user_to_device(track_info.current);
            payload pl;
            pl[address_to_string(di)] = {};
            ctx.view.track_drop({pl, where}, cursor_tracking::hovering);
            track_info.processed = true;
         }
         ctx.view.refresh(); // $$$ Don't be lazy $$$
      }
   }

   void draggable_element::end_tracking(context const& ctx, tracker_info& track_info)
   {
      track_info.processed = false;
      if (track_info.modifiers & (mod_shift | mod_action))
         return;

      bool maybe_dragged =
         std::abs(track_info.distance().x) > 10 ||
         std::abs(track_info.distance().y) > 10
         ;

      if (_drag_image)
      {
         ctx.view.remove(_drag_image);
         _drag_image.reset();
         ctx.view.refresh();

         auto* di = find_parent<drop_inserter_element*>(ctx);

         // Did we actually do a drag? Move first: the drag leaving the
         // inserter ends its insertion position.
         if (maybe_dragged && di)
         {
            if (auto *s = find_parent<selection_list_element*>(ctx))
            {
               auto indices = s->get_selection();
               if (indices.size())
               {
                  di->move_step(ctx.view, indices);
                  track_info.processed = true;
               }
            }
         }

         if (di)
         {
            payload pl;
            pl[address_to_string(di)] = {};
            auto where = ctx.canvas.user_to_device(track_info.current);
            ctx.view.track_drop({pl, where}, cursor_tracking::leaving);
         }
      }
   }

   std::string drop_receiver::class_name() const
   {
      return "drop_receiver";
   }

   std::string drop_box_element::class_name() const
   {
      return "drop_box";
   }

   std::string drop_inserter_element::class_name() const
   {
      return "drop_inserter";
   }

   std::string draggable_element::class_name() const
   {
      return "draggable";
   }
}

