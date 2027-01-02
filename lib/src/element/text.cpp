/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/text.hpp>
#include <elements/element/port.hpp>
#include <elements/support/theme.hpp>
#include <elements/support/context.hpp>
#include <elements/element/traversal.hpp>
#include <elements/view.hpp>
#include <infra/utf8_utils.hpp>
#include <utility>

namespace cycfi::elements
{
   using namespace std::chrono_literals;
   using text_run = artist::text_run;

   ////////////////////////////////////////////////////////////////////////////
   // Static Text Box
   ////////////////////////////////////////////////////////////////////////////
   static_text_box::static_text_box(
      std::string_view text
    , font_descr font_
    , color color_
   )
    : _font{font_}
    , _layout{make_text_layout(font_, to_utf32(text))}
    , _color{color_}
   {}

   void static_text_box::sync_text() const
   {
      if (_text_dirty)
      {
         _text_cache = _layout.text();
         _text_dirty = false;
      }
   }

   view_limits static_text_box::limits(basic_context const& /* ctx */) const
   {
      auto  m = _font.metrics();
      auto  min_line_height = m.ascent + m.descent + m.leading;
      float line_height =
         (_current_size.y == -1) ?
         min_line_height :
         std::max(_current_size.y, min_line_height)
         ;

      return {
         {200, line_height},
         {full_extent, full_extent}
      };
   }

   void static_text_box::layout(context const& ctx)
   {
      auto  new_x = ctx.bounds.width();
      _layout.flow(new_x);

      auto  m = _font.metrics();
      // The engine reports one line for an empty document (a caret line); the
      // old single text_run reported zero. Preserve the zero-height empty
      // box here so empty static boxes don't claim a line of vertical space.
      auto  lines = (_layout.size() == 0)? 0 : _layout.num_lines();
      auto  new_y = lines * (m.ascent + m.descent + m.leading);

      // Refresh the union of the old and new bounds if the size has changed
      if (_current_size.x != new_x || _current_size.y != new_y)
      {
         if (_current_size.x != -1 && _current_size.y != -1)
            ctx.view.refresh(ctx, union_(ctx.bounds, rect(ctx.bounds.top_left(), extent{_current_size})));
         else
            ctx.view.refresh(ctx);
      }

      // A new height is new limits: lay out the view again, so what holds
      // the box (a scroller) sees it.
      if (_current_size.y != -1 && _current_size.y != new_y)
         ctx.view.post([&view = ctx.view]{ view.layout(); });

      _current_size.x = new_x;
      _current_size.y = new_y;
   }

   void static_text_box::draw(context const& ctx)
   {
      auto& cnv = ctx.canvas;
      auto  state = cnv.new_state();
      auto  m = _font.metrics();
      auto  p = point{ctx.bounds.left, ctx.bounds.top + m.ascent};

      cnv.add_rect(ctx.bounds);
      cnv.clip();
      _layout.draw(cnv, p, _color);
   }

   void static_text_box::set_text(std::u32string_view text)
   {
      _layout.set_text(text);
      _text_dirty = true;
      if (_current_size.x != -1)
         _layout.flow(_current_size.x);
   }

   void static_text_box::set_text(std::string_view text_)
   {
      set_text(to_utf32(text_));
   }

   std::string static_text_box::get_utf8() const
   {
      return to_utf8(get_text());
   }

   void static_text_box::value(std::u32string_view val)
   {
      set_text(val);
   }

   std::size_t static_text_box::insert(std::size_t pos, std::string_view text)
   {
      auto utf32 = to_utf32(text);
      auto size = utf32.size();
      _layout.insert(pos, utf32);     // incremental: only touched paragraphs reflow
      _text_dirty = true;
      return size;
   }

   std::size_t static_text_box::replace(std::size_t pos, std::size_t len, std::string_view text)
   {
      auto utf32 = to_utf32(text);
      auto size = utf32.size();
      _layout.replace(pos, len, utf32);
      _text_dirty = true;
      return size;
   }

   void static_text_box::erase(std::size_t pos, std::size_t len)
   {
      _layout.erase(pos, len);
      _text_dirty = true;
   }

   ////////////////////////////////////////////////////////////////////////////
   // Editable Text Box
   ////////////////////////////////////////////////////////////////////////////
   basic_text_box::basic_text_box(std::string_view text, font_descr font_)
    : static_text_box{text, font_}
    , _select_start{-1}
    , _select_end{-1}
    , _current_x{0}
    , _is_focus{false}
    , _show_caret{true}
    , _caret_started{false}
    , _read_only{false}
    , _enabled{true}
    , _scroll_into_view{false}
    , _anchor{this}
   {}

   basic_text_box::~basic_text_box()
   {
      if (_alive)
         *_alive = false;
   }

   // A saved state of a box, restored through the box's undo anchor: not
   // at all once the box is gone or its content replaced.
   struct basic_text_box::state_saver
   {
      state_saver(basic_text_box* this_)
       : _ref(this_->_anchor.ref())
       , save_text(this_->get_text())
       , save_select_start(this_->_select_start)
       , save_select_end(this_->_select_end)
      {}

      basic_text_box* box() const { return *_ref; }

      // false if the state no longer applies
      bool restore()
      {
         auto* self = box();
         if (!self)
            return false;
         self->set_text(save_text);
         self->select_start(save_select_start);
         self->select_end(save_select_end);
         self->text_restored();
         return true;
      }

      undo_anchor<basic_text_box>::ref_type _ref;
      std::u32string    save_text;
      int               save_select_start;
      int               save_select_end;
   };

   void basic_text_box::draw(context const& ctx)
   {
      if (_scroll_into_view)
      {
         scroll_into_view(ctx, false);
         _scroll_into_view = false;
      }

      draw_selection(ctx);
      if (_enabled && ctx.enabled)
      {
         static_text_box::draw(ctx);
      }
      else
      {
         auto c = get_color();
         set_color(c.opacity(get_theme().disabled_opacity));
         static_text_box::draw(ctx);
         set_color(c);
      }
      draw_caret(ctx);
   }

   bool basic_text_box::click(context const& ctx, mouse_button btn)
   {
      if (btn.state != mouse_button::left)
         return false;

      _show_caret = true;
      _typing_state = {}; // the typing run, if any, ends here

      if (!btn.down) // released? return early
         return true;

      auto _text = get_text();
      if (_text.empty())
      {
         _select_start = _select_end = 0;
         scroll_into_view(ctx, false);
         return true;
      }

      char32_t const* begin = _text.data();
      int _size = _text.size();

      if (char32_t const* pos = caret_position(ctx, btn.pos))
      {
         if (btn.num_clicks != 1)
         {
            int end = pos - begin;
            int start = pos - begin;

            auto fixup = [&]()
            {
               if (start > 0)
                  ++start;
               _select_start = start;
               _select_end = end;
            };

            if (btn.num_clicks == 2)
            {
               // word_break(i) marks a UAX-29 word boundary AFTER character i.
               // Select [start, end) for the word containing the click: extend
               // end past the boundary (exclusive), and pull start back to the
               // boundary at or before the click.  Uses the layout word breaks
               // directly (not the line-break-augmented helper) so the first
               // word is handled correctly.
               auto word_brk = [this](int i)
                  { return get_layout().word_break(i) == text_run::allow_break; };
               while (end < _size && !word_brk(end))
                  ++end;
               if (end < _size)
                  ++end;
               while (start > 0 && !word_brk(start - 1))
                  --start;
               _select_start = start;
               _select_end = end;
            }
            else if (btn.num_clicks == 3)
            {
               while (end < _size && !line_break(end))
                  end++;
               while (start >= 0 && !line_break(start))
                  start--;
               fixup();
            }
         }
         else
         {
            auto hit = int(pos - begin);
            if ((btn.modifiers == mod_shift) && (_select_start != -1))
            {
               if (hit < _select_start)
                  _select_start = hit;
               else
                  _select_end = hit;
            }
            else
            {
               _select_end = _select_start = hit;
            }
         }
         _current_x = btn.pos.x-ctx.bounds.left;
         ctx.view.refresh(ctx);
      }
      return true;
   }

   void basic_text_box::drag(context const& ctx, mouse_button btn)
   {
      char32_t const* first = get_text().data();
      if (char32_t const* pos = caret_position(ctx, btn.pos))
      {
         _select_end = int(pos-first);
         ctx.view.refresh(ctx);
         scroll_into_view(ctx, true);
      }
   }

   bool basic_text_box::cursor(context const& ctx, point p, cursor_tracking /* status */)
   {
      if (ctx.bounds.includes(p))
      {
         set_cursor(cursor_type::ibeam);
         return true;
      }
      return false;
   }

   namespace
   {
      void add_undo(
         context const& ctx
       , std::function<bool()>& typing_state
       , std::function<bool()> undo_f
       , std::function<bool()> redo_f
      )
      {
         typing_state = {}; // the typing run, if any, ends here
         ctx.view.add_undo({undo_f, redo_f});
      }
   }

   bool basic_text_box::text(context const& ctx, text_info info_)
   {
      if (!editable())
         return false;

      _show_caret = true;
      _composition = {};

      if (_select_start == -1)
         return false;

      // A surrogate or a value past U+10FFFF is not a character.
      auto cp = info_.codepoint;
      if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
         return false;

      if (_select_start > _select_end)
         std::swap(_select_end, _select_start);

      std::string text = codepoint_to_utf8(cp);

      // A run of typing is one undo step. It goes on the undo stack when
      // it starts, so it keeps its place among the edits of other boxes;
      // the state to redo is taken when it is undone.
      if (!_typing_state)
      {
         auto before = std::make_shared<state_saver>(this);
         auto after = std::make_shared<state_saver_ptr>();
         ctx.view.add_undo({
            [before, after]()
            {
               auto* self = before->box();
               if (!self)
                  return false;
               *after = std::make_shared<state_saver>(self);
               return before->restore();
            },
            [after]()
            {
               return *after && (*after)->restore();
            }
         });
         _typing_state = [before](){ return before->restore(); };
      }

      bool do_replace = false;
      if (_select_start == _select_end)
      {
         insert(_select_start, text);
      }
      else
      {
         replace(_select_start, _select_end-_select_start, text);
         do_replace = true;
      }

      layout(ctx);

      if (do_replace)
      {
         _select_end = _select_start;
         scroll_into_view(ctx, true);
         _select_end = _select_start += 1;
      }
      else
      {
         _select_end = _select_start += 1;
         scroll_into_view(ctx, true);
      }
      return true;
   }

   void basic_text_box::set_text(std::u32string_view text_)
   {
      static_text_box::set_text(text_);
      _select_start = std::min<int>(_select_start, text_.size());
      _select_end = std::min<int>(_select_end, text_.size());
   }

   bool basic_text_box::key(context const& ctx, key_info k)
   {
      if (_select_start == -1
         || k.action == key_action::release
         || k.action == key_action::unknown
         )
         return false;

      _show_caret = true;
      bool move_caret = false;
      bool save_x = false;
      bool handled = false;

      int start = std::min(_select_end, _select_start);
      int end = std::max(_select_end, _select_start);
      std::function<bool()> undo_f = capture_state();
      auto _text = get_text();

      auto up_down = [this, &ctx, k, &move_caret, &_text]()
      {
         bool up = k.key == key_code::up;
         caret_metrics info;
         info = caret_info(ctx, _text.data() + _select_end);
         if (info.str)
         {
            auto y = up ? -info.line_height : +info.line_height;
            auto pos = point{ctx.bounds.left + _current_x, info.pos.y + y};
            char32_t const* cp = caret_position(ctx, pos);
            if (cp)
               _select_end = int(cp - _text.data());
            else
               _select_end = up ? 0 : int(_text.size());
            move_caret = true;
         }
      };

      auto next_char = [this, &_text]()
      {
         if (_select_end < static_cast<int>(_text.size()))
            ++_select_end;
      };

      auto prev_char = [this]()
      {
         if (_select_end > 0)
            --_select_end;
      };

      auto next_word = [this, &_text]()
      {
         if (_select_end < static_cast<int>(_text.size()))
         {
            int pos = _select_end;
            int size = _text.size();
            while (pos != size && word_break(pos))
               ++pos;
            while (pos != size && !word_break(pos))
               ++pos;
            // word_break marks the boundary AFTER the word's last character;
            // step past it so the caret lands after the word (matching the
            // symmetric adjustment in prev_word).
            if (pos != size)
               ++pos;
            _select_end = pos;
         }
      };

      auto prev_word = [this]()
      {
         if (_select_end > 0)
         {
            int pos = _select_end-1;
            while (pos != 0 && word_break(pos))
               --pos;
            while (pos != 0 && !word_break(pos))
               --pos;
            if (pos != 0)
               ++pos;
            _select_end = pos;
         }
      };

#if defined(__APPLE__)
      constexpr auto word_key = mod_option;
#else
      constexpr auto word_key = mod_control;
#endif

      if (k.action == key_action::press || k.action == key_action::repeat)
      {
         switch (k.key)
         {
            case key_code::enter:
               if (editable())
               {
                  replace(start, end-start, "\n");
                  _select_start = _select_end = start + 1;
                  save_x = true;
                  add_undo(ctx, _typing_state, undo_f, capture_state());
                  handled = true;
               }
               break;

            case key_code::backspace:
            case key_code::_delete:
               if (editable())
               {
                  delete_(k.key == key_code::_delete);
                  save_x = true;
                  add_undo(ctx, _typing_state, undo_f, capture_state());
                  handled = true;
               }
               break;

            case key_code::left:
               if (_select_end != -1)
               {
                  if (k.modifiers & word_key)
                     prev_word();
                  else
                     prev_char();
                  if (!(k.modifiers & mod_shift))
                     _select_start = _select_end = std::min(_select_start, _select_end);
               }
               move_caret = true;
               save_x = true;
               handled = true;
               break;

            case key_code::right:
               if (_select_end != -1)
               {
                  if (k.modifiers & word_key)
                     next_word();
                  else
                     next_char();
                  if (!(k.modifiers & mod_shift))
                     _select_start = _select_end = std::max(_select_start, _select_end);
               }
               move_caret = true;
               save_x = true;
               handled = true;
               break;

            case key_code::up:
            case key_code::down:
               if (_select_start != -1)
                  up_down();
               handled = true;
               break;

            case key_code::home:
               {
                  _typing_state = {};
                  this->home(k.modifiers & mod_shift);
                  ctx.view.refresh(ctx);
                  return true;
               }

            case key_code::end:
               {
                  _typing_state = {};
                  this->end(k.modifiers & mod_shift);
                  ctx.view.refresh(ctx);
                  return true;
               }

            case key_code::a:
               if (k.modifiers & mod_action)
               {
                  _select_start = 0;
                  _select_end = int(_text.size());
                  handled = true;
               }
               break;

            case key_code::x:
               if (editable() && (k.modifiers & mod_action))
               {
                  cut(ctx.view, start, end);
                  save_x = true;
                  add_undo(ctx, _typing_state, undo_f, capture_state());
                  handled = true;
               }
               break;

            case key_code::c:
               if (k.modifiers & mod_action)
               {
                  copy(ctx.view, start, end);
                  handled = true;
               }
               break;

            case key_code::v:
               if (editable() && (k.modifiers & mod_action))
               {
                  paste(ctx.view, start, end);
                  save_x = true;
                  add_undo(ctx, _typing_state, undo_f, capture_state());
                  handled = true;
               }
               break;

            case key_code::z:
               if (editable() && (k.modifiers & mod_action))
               {
                  _typing_state = {}; // the typing run, if any, ends here

                  if (k.modifiers & mod_shift)
                     ctx.view.redo();
                  else
                     ctx.view.undo();
                  handled = true;
               }
               break;

            default:
               break;
         }
      }

      if (move_caret)
      {
         _typing_state = {}; // the typing run, if any, ends here
         clamp(_select_start, 0, int(_text.size()));
         clamp(_select_end, 0, int(_text.size()));
         if (!(k.modifiers & mod_shift))
            _select_start = _select_end;
      }
      else if (handled)
      {
         layout(ctx);
         auto bounds = ctx.bounds;
         auto size = current_size();
         bounds.width(size.x);
         bounds.height(size.y);
         ctx.view.refresh(ctx, bounds);
      }

      if (handled)
         scroll_into_view(ctx, save_x);
      return handled;
   }

   bool basic_text_box::wants_control() const
   {
      return true;
   }

   void basic_text_box::draw_caret(context const& ctx)
   {
      if (!editable() || _select_start == -1)
         return;

      if (_is_focus && !_composition.text.empty())
      {
         draw_composition(ctx);
         return;
      }

      auto& canvas = ctx.canvas;
      auto const& theme = get_theme();
      rect caret_bounds;
      bool has_caret = false;
      auto _text = get_text();

      // Handle the case where text is empty
      if (_is_focus && _text.empty())
      {
         auto  m = get_font().metrics();
         auto  line_height = m.ascent + m.descent + m.leading;
         auto  width = theme.text_box_caret_width;
         auto  left = ctx.bounds.left;
         auto  top = ctx.bounds.top;

         if (_show_caret)
         {
            canvas.line_width(width);
            canvas.stroke_style(theme.text_box_caret_color);
            canvas.move_to({left + (width/2), top});
            canvas.line_to({left + (width/2), top + line_height});
            canvas.stroke();
         }

         has_caret = true;
         caret_bounds = rect{left, top, left+width, top + line_height};
      }
      // Draw the caret
      else if (_is_focus && (_select_start != -1) && (_select_start == _select_end))
      {
         auto  start_info = caret_info(ctx, _text.data() + _select_start);
         auto width = theme.text_box_caret_width;
         rect& caret = start_info.caret;

         if (_show_caret)
         {
            canvas.line_width(width);
            canvas.stroke_style(theme.text_box_caret_color);
            canvas.move_to({caret.left + (width/2), caret.top});
            canvas.line_to({caret.left + (width/2), caret.bottom});
            canvas.stroke();
         }

         has_caret = true;
         caret_bounds = rect{caret.left, caret.top, caret.left+width, caret.bottom};
      }

      if (!_is_focus || !has_caret)
         return;

      // The caret in view coordinates, for the host's input method
      auto tl = ctx.canvas.user_to_device(caret_bounds.top_left());
      auto br = ctx.canvas.user_to_device(caret_bounds.bottom_right());
      ctx.view.text_caret({tl.x, tl.y, br.x, br.y});

      if (!_caret_started)
      {
         // Expand the caret bounds by 2 pixels on all sides for good measure.
         caret_bounds = {tl.x-2, tl.y-2, br.x+2, br.y+2};

         _caret_started = true;
         ctx.view.post(500ms,
            [this, alive = _alive, &_view = ctx.view, caret_bounds]()
            {
               if (!*alive)
                  return;
               _show_caret = !_show_caret;
               _view.refresh(caret_bounds);
               _caret_started = false;
            }
         );
      }
   }

   void basic_text_box::composition(composition_info const& info)
   {
      _composition = info;
      _composition.cursor = std::min(info.cursor, info.text.size());
   }

   // The composition is drawn over the text at the caret, on the panel
   // color, underlined, with a caret at its cursor. That caret is the one
   // the host is told of, so the input method's candidates sit under it.
   void basic_text_box::draw_composition(context const& ctx)
   {
      auto& cnv = ctx.canvas;
      auto const& theme = get_theme();
      auto _text = get_text();
      auto const m = get_font().metrics();

      point pos{ctx.bounds.left, ctx.bounds.top + m.leading + m.ascent};
      if (!_text.empty())
      {
         auto at = std::max(0, std::min(_select_start, _select_end));
         pos = caret_info(ctx, _text.data() + at).pos;
      }

      auto state = cnv.new_state();
      cnv.font(get_font());
      cnv.text_align(canvas::left | canvas::baseline);

      auto const& comp = _composition.text;
      auto const utf8 = to_utf8(comp);
      auto const width = cnv.measure_text(utf8).size.x;
      auto const top = pos.y - (m.leading + m.ascent);
      auto const bottom = pos.y + m.descent;

      cnv.fill_style(theme.panel_color.opacity(1));
      cnv.fill_rect({pos.x, top, pos.x + width, bottom});

      cnv.fill_style(get_color());
      cnv.fill_text(utf8, pos);

      cnv.line_width(1);
      cnv.stroke_style(get_color());
      cnv.move_to({pos.x, pos.y + 2});
      cnv.line_to({pos.x + width, pos.y + 2});
      cnv.stroke();

      auto const before = to_utf8(comp.substr(0, _composition.cursor));
      auto const x = pos.x + cnv.measure_text(before).size.x;
      auto const caret_width = theme.text_box_caret_width;
      cnv.line_width(caret_width);
      cnv.stroke_style(theme.text_box_caret_color);
      cnv.move_to({x + caret_width/2, top});
      cnv.line_to({x + caret_width/2, bottom});
      cnv.stroke();

      auto const tl = cnv.user_to_device({x, top});
      auto const br = cnv.user_to_device({x + caret_width, bottom});
      ctx.view.text_caret({tl.x, tl.y, br.x, br.y});
   }

   void basic_text_box::draw_selection(context const& ctx)
   {
      if (_select_start == -1)
         return;

      auto& canvas = ctx.canvas;
      auto const& theme = get_theme();
      auto _text = get_text();

      if (!_text.empty())
      {
         auto  start_info = caret_info(ctx, _text.data() + _select_start);
         rect& r1 = start_info.caret;
         r1.right = ctx.bounds.right;

         auto  end_info = caret_info(ctx, _text.data() + _select_end);
         rect& r2 = end_info.caret;
         r2.right = r2.left;
         r2.left = ctx.bounds.left;

         auto color = theme.text_box_hilite_color;
         if (!_is_focus)
            color = color.opacity(0.15);
         canvas.fill_style(color);
         if (r1.top == r2.top)
         {
            canvas.fill_rect({r1.left, r1.top, r2.right, r1.bottom});
         }
         else
         {
            canvas.begin_path();
            canvas.move_to(r1.top_left());
            canvas.line_to(r1.top_right());
            canvas.line_to({r1.right, r2.top});
            canvas.line_to(r2.top_right());
            canvas.line_to(r2.bottom_right());
            canvas.line_to(r2.bottom_left());
            canvas.line_to({r2.left, r1.bottom});
            canvas.line_to(r1.bottom_left());
            canvas.close_path();
            canvas.fill();
         }
      }
   }

   char32_t const* basic_text_box::caret_position(context const& ctx, point p)
   {
      // The engine uses top-relative document coordinates: the top of the first
      // line is at the box top (text is drawn with its baseline at top+ascent).
      // Hit-test in that same space -- do NOT subtract ascent here, or every
      // click is pushed up by one ascent into the line/paragraph above (most
      // visible on the blank line between paragraphs).
      auto  x = ctx.bounds.left;
      auto  y = ctx.bounds.top;

      auto  index = get_layout().caret_index(p.x-x, p.y-y); // relative to top-left
      if (index != get_layout().npos)
         return get_text().data() + index;
      return nullptr;
   }

   basic_text_box::caret_metrics basic_text_box::caret_info(context const& ctx, char32_t const* s)
   {
      auto  m = get_font().metrics();
      auto  x = ctx.bounds.left;
      auto  y = ctx.bounds.top + m.ascent;
      auto  pos = get_layout().caret_point(s - get_text().data());

      pos.x += x;
      pos.y += y;
      caret_metrics info;
      info.str = s;
      info.pos = pos;
      info.caret = {pos.x, pos.y - (m.leading + m.ascent), pos.x + 1, pos.y + m.descent};
      info.line_height = m.leading + m.ascent + m.descent;
      return info;
   }

   void basic_text_box::delete_(bool forward)
   {
      auto  start = std::min(_select_end, _select_start);

      if (start != -1)
      {
         auto end = std::max(_select_end, _select_start);
         if (start == end)
         {
            if (forward)
               erase(start, 1);
            else if (start > 0)
               erase(--start, 1);
         }
         else
         {
            erase(start, end-start);
         }
         _select_end = _select_start = start;
      }
   }

   void basic_text_box::cut(view& /* v */, int start, int end)
   {
      if (start != -1 && start != end)
      {
         auto  end_ = std::max(start, end);
         auto  start_ = std::min(start, end);
         set_clipboard({{"text/plain", to_utf8(get_text().substr(start, end_-start_))}});
         delete_(false);
      }
   }

   void basic_text_box::copy(view& /* v */, int start, int end)
   {
      if (start != -1 && start != end)
      {
         auto  end_ = std::max(start, end);
         auto  start_ = std::min(start, end);
         set_clipboard({{"text/plain", to_utf8(get_text().substr(start, end_-start_))}});
      }
   }

   void basic_text_box::paste(view& /* v */, int start, int end)
   {
      if (start != -1)
      {
         auto  end_ = std::max(start, end);
         auto  start_ = std::min(start, end);
         std::string ins = get_plain_text(get_clipboard({"text/plain"}));
         start += replace(start, end_-start_, ins);
         _select_end = _select_start = start;
      }
   }

   basic_text_box::state_saver_f
   basic_text_box::capture_state()
   {
      auto saver_ptr = std::make_shared<state_saver>(this);
      return [saver_ptr]() { return saver_ptr->restore(); };
   }

   void basic_text_box::scroll_into_view(context const& ctx, bool save_x)
   {
      if (get_text().empty())
      {
         auto caret = rect{
            ctx.bounds.left-1,
            ctx.bounds.top,
            ctx.bounds.left+1,
            ctx.bounds.bottom
         };
         scrollable::find(ctx).scroll_into_view(caret);
         ctx.view.refresh(ctx);
         if (save_x)
            _current_x = 0;
         return;
      }

      if (_select_end == -1)
         return;

      basic_text_box::caret_metrics info;
      if (_select_end >= int(get_text().size()))
         info = caret_info(ctx, U"");
      else
         info = caret_info(ctx, get_text().data() + _select_end);

      if (info.str)
      {
         auto caret = rect{
            info.caret.left-1,
            info.caret.top,
            info.caret.left+1,
            info.caret.bottom
         };
         if (!scrollable::find(ctx).scroll_into_view(caret))
            ctx.view.refresh(ctx);

         if (save_x)
            _current_x = info.pos.x - ctx.bounds.left;
      }
   }

   bool basic_text_box::wants_focus() const
   {
      return true;
   }

   void basic_text_box::begin_focus(focus_request /*req*/)
   {
      _is_focus = true;
      _show_caret = true;
      if (_select_start == -1)
         _select_start = _select_end = 0;
      scroll_into_view();
   }

   bool basic_text_box::end_focus()
   {
      _is_focus = false;
      _composition = {};
      _typing_state = {}; // the typing run, if any, ends here
      return true;
   }

   void basic_text_box::select_start(int pos)
   {
      if (pos == -1 || (pos >= 0 && pos <= static_cast<int>(get_text().size())))
         _select_start = pos;
   }

   void basic_text_box::select_end(int pos)
   {
      if (pos == -1 || (pos >= 0 && pos <= static_cast<int>(get_text().size())))
         _select_end = pos;
   }

   void basic_text_box::select_all()
   {
      _select_start = 0;
      _select_end = static_cast<int>(get_text().size());
   }

   void basic_text_box::select_none()
   {
      _select_start = _select_end = -1;
   }

   void basic_text_box::home(bool shift)
   {
      auto sel_start = select_start();
      auto sel_end = select_end();
      if (shift && (sel_start != -1) && (sel_end != -1))
         select_end(std::max(sel_start, sel_end));
      else
         select_end(0);
      select_start(0);
      scroll_into_view();
   }

   void basic_text_box::end(bool shift)
   {
      auto end = static_cast<int>(get_text().size());
      auto sel_start = select_start();
      auto sel_end = select_end();
      if (shift && (sel_start != -1) && (sel_end != -1))
         select_start(std::min(sel_start, sel_end));
      else
         select_start(end);
      select_end(end);
      scroll_into_view();
   }

   bool basic_text_box::word_break(int index) const
   {
      return get_layout().word_break(index) == text_run::allow_break || line_break(index);
   }

   bool basic_text_box::line_break(int index) const
   {
      return index == 0 || get_layout().line_break(index) == text_run::must_break;
   }

   ////////////////////////////////////////////////////////////////////////////
   // Input Text Box
   ////////////////////////////////////////////////////////////////////////////
   view_limits basic_input_box::limits(basic_context const& /* ctx */) const
   {
      auto  m = get_font().metrics();
      auto  line_height = m.ascent + m.descent + m.leading;
      return {{full_extent, line_height}, {full_extent, line_height}};
   }

   void basic_input_box::draw(context const& ctx)
   {
      make_maximally_visible(ctx); // Make the input box maximally visible

      if (get_text().empty())
      {
         if (!_placeholder.empty())
         {
            draw_selection(ctx);

            auto& canvas = ctx.canvas;
            auto& theme = get_theme();
            auto  m = get_font().metrics();

            canvas.text_align(canvas::left);
            canvas.font(get_font());
            canvas.fill_style(theme.inactive_font_color);
            canvas.fill_text(
               _placeholder.c_str()
             , {ctx.bounds.left, ctx.bounds.top + m.ascent}
            );
         }
         draw_caret(ctx);
      }
      else
      {
         basic_text_box::draw(ctx);
      }
   }

   bool basic_input_box::text(context const& ctx, text_info info)
   {
      // Typing stops at the limit, unless it replaces a selection.
      if (editable() && select_start() == select_end()
         && get_text().size() >= get_theme().input_box_text_limit)
         return true;

      bool r = basic_text_box::text(ctx, info);
      if (r && on_text)
         on_text(to_utf8(get_text()));
      return r;
   }

   bool basic_input_box::key(context const& ctx, key_info k)
   {
      if (k.action == key_action::press || k.action == key_action::repeat)
      {
         switch (k.key)
         {
            case key_code::enter:
            case key_code::kp_enter:
            {
               bool yield = true;
               if (on_enter)
                  yield = on_enter(to_utf8(get_text()));
               if (yield)
               {
                  relinquish_focus(ctx);
                  ctx.view.refresh(ctx);
               }
               return true;
            }

            case key_code::escape:
               if (on_escape)
                  on_escape();
               relinquish_focus(ctx);
               ctx.view.refresh(ctx);
               return true;

            case key_code::up:
            case key_code::down:
            case key_code::tab:
               return false;

            case key_code::left:
               if (k.modifiers & mod_action)
               {
                  this->home(k.modifiers & mod_shift);
                  ctx.view.refresh(ctx);
                  return true;
               }
               break;
            case key_code::right:
               if (k.modifiers & mod_action)
               {
                  this->end(k.modifiers & mod_shift);
                  ctx.view.refresh(ctx);
                  return true;
               }
               break;

            default:
               break;
         }
      }
      return basic_text_box::key(ctx, k);
   }

   void basic_input_box::paste(view& /* v */, int start, int end)
   {
      if (start != -1)
      {
         auto  end_ = std::max(start, end);
         auto  start_ = std::min(start, end);

         std::u32string clip = to_utf32(get_plain_text(get_clipboard({"text/plain"})));
         if (clip.empty())
            return;

         // Take the clipboard up to its first line break, and no more than
         // leaves the text within input_box_text_limit.
         auto nl = clip.find_first_of(U"\r\n");
         if (nl != std::u32string::npos)
            clip.resize(nl);

         auto const limit = get_theme().input_box_text_limit;
         auto const kept = get_text().size() - (end_-start_);
         auto const room = (kept < limit)? limit - kept : 0;
         if (clip.size() > room)
            clip.resize(room);

         start_ += replace(start_, end_-start_, to_utf8(clip));
         select_start(start_);
         select_end(start_);

         if (on_text)
            on_text(to_utf8(get_text()));
      }
   }

   void basic_input_box::text_restored()
   {
      if (on_text)
         on_text(to_utf8(get_text()));
   }

   void basic_input_box::delete_(bool forward)
   {
      basic_text_box::delete_(forward);
      if (on_text)
         on_text(to_utf8(get_text()));
   }

   bool basic_input_box::click(context const& ctx, mouse_button btn)
   {
      if (btn.state != mouse_button::left)
         return false;
      return basic_text_box::click(ctx, btn);
   }

   bool basic_input_box::scroll(context const& ctx, point dir, point p)
   {
      bool r = basic_text_box::scroll(ctx, dir, p);
      if (get_text().empty())
         return r;

      limit_scroll_right(ctx);
      return r;
   }

   bool basic_input_box::cursor(context const& ctx, point p, cursor_tracking status)
   {
      _is_hovering = status != cursor_tracking::leaving;
      return basic_text_box::cursor(ctx, p, status);
   }

   bool basic_input_box::end_focus()
   {
      if (!is_enabled())
         return basic_text_box::end_focus();

      bool yield = true;
      if (on_end_focus)
         yield = on_end_focus(to_utf8(get_text()));
      if (yield)
         return basic_text_box::end_focus();
      return false;
   }

   /**
    * \brief
    *    Adjusts the visibility of the basic_input_box's text within its
    *    context to maximize its visibility.
    *
    *    This member function adjusts the position of the basic_input_box's
    *    text within its containing port to maximize its visibility. This
    *    procedire might involve scrolling or repositioning within the port.
    *
    *    The positioning strategy is determined by the `_clip_action` member.
    *    If `_clip_action` is set to `clip_left`, the function will attempt
    *    to position the text such that the rightmost text is visible. If
    *    `_clip_action` is set to `clip_right` (the default), the function
    *    will attempt to position the text such that the leftmost text is
    *    visible.
    *
    * \param ctx
    *    This provides information about the environment in which the
    *    basic_input_box is being used, such as the current view, canvas, and
    *    other settings, as well as the element's bounds.
    */
   void basic_input_box::make_maximally_visible(context const& ctx)
   {
      if (get_text().empty())
         return;

      if (_clip_action == clip_none || _is_hovering ||
         select_start() != select_end() || is_focus())
      {
         limit_scroll_right(ctx);
         return;
      }

      if (auto* pctx = find_parent_context<port_base*>(ctx))
      {
         auto text_width = get_layout().caret_point(get_text().size()).x;
         auto text_right = ctx.bounds.left + text_width + 1.0f;
         auto port_width = pctx->bounds.width();
         auto extent = ctx.bounds.width();
         auto ext_left = ctx.bounds.left;
         auto ext_right = ctx.bounds.right;

         // Initial window position based on text block visibility
         float desired_left, desired_right;

         if (_clip_action == clip_left)
         {
            auto text_left = text_right - port_width;
            desired_left = std::max(ext_left, text_left);
            desired_right = desired_left + port_width;
         }
         else // _clip_action == clip_right
         {
            desired_right = std::min(ext_left + port_width, text_right);
            desired_left = desired_right - port_width;
         }

         // Adjust window if exceeding bounds
         if (desired_right > ext_right)
            desired_left = ext_right - port_width;
         if (desired_left < ext_left)
            desired_left = ext_left;

         // Calculate the alignment value
         auto align = (desired_left - ext_left) / (extent - port_width);

         auto port = dynamic_cast<port_base*>(pctx->element);
         if (port && port->halign() != align)
         {
            port->halign(align);
            ctx.view.refresh(*pctx);
         }
      }
   }

   /**
    * \brief
    *    Limits the scrolling of the basic_input_box's text to the right edge
    *    of the text width.
    *
    *    This function clamps the horizontal alignment of the port to ensure
    *    that it does not scroll beyond the right edge of the text.
    *
    * \param ctx
    *    Provides context about the environment where the basic_input_box is
    *    used. This includes the current view, canvas, other settings, and
    *    the element's bounds.
    */
   void basic_input_box::limit_scroll_right(context const& ctx)
   {
      if (get_text().empty())
         return;

      if (auto* pctx = find_parent_context<port_base*>(ctx))
      {
         auto text_width = get_layout().caret_point(get_text().size()).x;
         auto text_right = ctx.bounds.left + text_width + 1.0f;
         auto port_width = pctx->bounds.width();
         auto extent = ctx.bounds.width();
         auto ext_left = ctx.bounds.left;

         auto text_left = text_right - port_width;
         auto adjusted_left = std::max(text_left, ext_left);
         auto align = (adjusted_left - ext_left) / (extent - port_width);

         auto port = dynamic_cast<port_base*>(pctx->element);
         if (port && port->halign() > align)
         {
            port->halign(align);
            ctx.view.refresh(*pctx);
         }
      }
   }

   std::string static_text_box::class_name() const
   {
      return "static_text_box";
   }

   std::string basic_text_box::class_name() const
   {
      return "text_box";
   }

   std::string basic_input_box::class_name() const
   {
      return "input_box";
   }
}
