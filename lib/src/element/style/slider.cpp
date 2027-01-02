/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/style/slider.hpp>
#include <elements/support/theme.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cycfi::elements
{
   void draw_slider_marks(
      canvas& cnv, rect bounds, float size, std::size_t num_divs
    , std::size_t major_divs, color c)
   {
      auto w = bounds.width();
      auto h = bounds.height();
      bool vertical = w < h;
      float pos = vertical? bounds.top : bounds.left;
      float incr = (vertical? h : w) / num_divs;
      auto state = cnv.new_state();
      auto const& theme = get_theme();

      cnv.stroke_style(theme.ticks_color);
      for (std::size_t i = 0; i != num_divs+1; ++i)
      {
         float inset = 0;
         if (i % (num_divs / major_divs))
         {
            // Minor ticks
            inset = size / 6;
            cnv.line_width(theme.minor_ticks_width);
            cnv.stroke_style(c.level(theme.minor_ticks_level));
         }
         else
         {
            // Major ticks
            cnv.line_width(theme.major_ticks_width);
            cnv.stroke_style(c.level(theme.major_ticks_level));
         }

         if (vertical)
         {
            cnv.move_to({bounds.left + inset, pos});
            cnv.line_to({bounds.right - inset, pos});
         }
         else
         {
            cnv.move_to({pos, bounds.top + inset});
            cnv.line_to({pos, bounds.bottom - inset});
         }
         cnv.stroke();
         pos += incr;
      }
   }

   void draw_slider_marks_lin(
      canvas& cnv, rect bounds, float size, std::size_t major_divs
    , std::size_t minor_divs, color c)
   {
      auto w = bounds.width();
      auto h = bounds.height();
      auto state = cnv.new_state();
      auto const& theme = get_theme();

      float inset = size / 6;
      bool vertical = w < h;
      float xmin = vertical? bounds.top : bounds.left;
      float xmax = vertical? bounds.bottom : bounds.right;
      float major_step = (xmax-xmin)/major_divs;
      float minor_step = major_step/minor_divs;

      for (std::size_t i = 0; i != major_divs+1; ++i)
      {
         float pos = xmin + i*major_step;

         cnv.line_width(theme.major_ticks_width);
         cnv.stroke_style(c.level(theme.major_ticks_level));
         if (vertical)
         {
            cnv.move_to({bounds.left, pos});
            cnv.line_to({bounds.right, pos});
         }
         else
         {
            cnv.move_to({pos, bounds.top});
            cnv.line_to({pos, bounds.bottom});
         }
         cnv.stroke();

         if (i == major_divs) {break;}
         cnv.line_width(theme.minor_ticks_width);
         cnv.stroke_style(c.level(theme.minor_ticks_level));
         for (std::size_t j = 1; j != minor_divs; ++j)
         {
            float minor_pos = pos + j*minor_step;

            if (vertical)
            {
               cnv.move_to({bounds.left + inset, minor_pos});
               cnv.line_to({bounds.right - inset, minor_pos});
            }
            else
            {
               cnv.move_to({minor_pos, bounds.top + inset});
               cnv.line_to({minor_pos, bounds.bottom - inset});
            }
            cnv.stroke();
         }
      }
   }

   void draw_slider_marks_log(
      canvas& cnv, rect bounds, float size, std::size_t major_divs
    , std::size_t minor_divs, color c)
   {
      auto w = bounds.width();
      auto h = bounds.height();
      auto state = cnv.new_state();
      auto const& theme = get_theme();

      float inset = size / 6;
      bool vertical = w < h;
      float xmin = vertical? bounds.top : bounds.left;
      float xmax = vertical? bounds.bottom : bounds.right;
      float major_step = (xmax-xmin)/major_divs;

      // A major interval spans a decade and its minor ticks fall at the
      // logarithm of each digit inside it. The digit 1 opens the decade,
      // where the major tick already is, so the minors run from 2.
      std::vector<float> minor_offsets;
      minor_offsets.reserve(minor_divs > 2? minor_divs - 2 : 0);
      for (std::size_t i = 2; i < minor_divs; ++i)
         minor_offsets.push_back(std::log10(i)*major_step);

      for (std::size_t i = 0; i != major_divs+1; ++i)
      {
         float pos = xmin + i*major_step;

         cnv.line_width(theme.major_ticks_width);
         cnv.stroke_style(c.level(theme.major_ticks_level));
         if (vertical)
         {
            cnv.move_to({bounds.left, pos});
            cnv.line_to({bounds.right, pos});
         }
         else
         {
            cnv.move_to({pos, bounds.top});
            cnv.line_to({pos, bounds.bottom});
         }
         cnv.stroke();

         if (i == major_divs) {break;}
         cnv.line_width(theme.minor_ticks_width);
         cnv.stroke_style(c.level(theme.minor_ticks_level));
         for (auto offset : minor_offsets)
         {
            float minor_pos = pos + offset;
            if (vertical)
            {
               cnv.move_to({bounds.left + inset, minor_pos});
               cnv.line_to({bounds.right - inset, minor_pos});
            }
            else
            {
               cnv.move_to({minor_pos, bounds.top + inset});
               cnv.line_to({minor_pos, bounds.bottom - inset});
            }
            cnv.stroke();
         }
      }
   }

   void draw_slider_marks_db(
      canvas& cnv, rect bounds, float size, db_scale const& scale, color c)
   {
      auto state = cnv.new_state();
      auto const& theme = get_theme();
      bool vertical = bounds.width() < bounds.height();

      // 0 dB, the fader's reference, stands out: it alone spans the whole
      // band, the other majors stop size/12 short of each end and the
      // minors size/6, and it is twice a major's width and brighter.
      enum tick_kind { minor, major, reference };
      auto tick =
         [&](double position, tick_kind kind)
         {
            float width = theme.minor_ticks_width;
            float level = theme.minor_ticks_level;
            float in = size / 6;
            if (kind == major)
            {
               width = theme.major_ticks_width;
               level = theme.major_ticks_level;
               in = size / 12;
            }
            else if (kind == reference)
            {
               width = 2 * theme.major_ticks_width;
               level = std::min(1.0f, theme.major_ticks_level * 1.6f);
               in = 0;
            }
            cnv.line_width(width);
            cnv.stroke_style(c.level(level));
            if (vertical)
            {
               auto y = bounds.bottom - float(position) * bounds.height();
               cnv.move_to({bounds.left + in, y});
               cnv.line_to({bounds.right - in, y});
            }
            else
            {
               auto x = bounds.left + float(position) * bounds.width();
               cnv.move_to({x, bounds.top + in});
               cnv.line_to({x, bounds.bottom - in});
            }
            cnv.stroke();
         };

      double prev = 0;
      bool have_prev = false;
      for (auto m = db_marks; *m > -1000; ++m)
      {
         if (*m < scale.min() || *m > scale.max())
            continue;
         tick(scale.position(*m), *m == 0 ? reference : major);
         if (have_prev)
            tick(scale.position((prev + *m) / 2), minor);
         prev = *m;
         have_prev = true;
      }
      if (db_scale_reaches_silence(scale))
         tick(0, major);
   }

   void draw_slider_labels_db(
      canvas& cnv, rect bounds, float size, float font_size
    , db_scale const& scale)
   {
      bool reverse = size < 0;
      bool vertical = bounds.width() < bounds.height();
      auto state = cnv.new_state();
      auto const& theme = get_theme();

      cnv.font(
         theme.label_font.size(theme.label_font._size * font_size)
      );
      cnv.text_align(cnv.middle | cnv.center);
      cnv.fill_style(theme.label_font_color);

      auto label =
         [&](double db, double position)
         {
            point where = vertical?
               point{reverse? bounds.left : bounds.right
                , bounds.bottom - float(position) * bounds.height()} :
               point{bounds.left + float(position) * bounds.width()
                , reverse? bounds.top : bounds.bottom}
               ;
            char text[16];
            db_mark_label(db, text, sizeof(text));
            cnv.fill_text(text, where);
         };

      for (auto m = db_marks; *m > -1000; ++m)
         if (*m >= scale.min() && *m <= scale.max())
            label(*m, scale.position(*m));
      if (db_scale_reaches_silence(scale))
         label(-1000, 0);
   }

   void draw_slider_labels(
      canvas& cnv
    , rect bounds
    , float size
    , float font_size
    , std::string const labels[]
    , std::size_t num_labels
   )
   {
      bool reverse = size < 0;
      bool vertical = bounds.width() < bounds.height();
      auto w = bounds.width();
      auto h = bounds.height();
      float pos = vertical? bounds.top : bounds.left;
      float incr = (vertical? h : w) / (num_labels - 1);
      auto state = cnv.new_state();
      auto const& theme = get_theme();

      cnv.font(
         theme.label_font.size(theme.label_font._size * font_size)
      );

      cnv.text_align(cnv.middle | cnv.center);
      cnv.fill_style(theme.label_font_color);

      for (std::size_t i = 0; i != num_labels; ++i)
      {
         point where = vertical?
            point{reverse? bounds.left : bounds.right, pos} :
            point{pos, reverse? bounds.top : bounds.bottom}
            ;

         cnv.fill_text(labels[vertical? (num_labels-i)-1 : i].c_str(), where);
         pos += incr;
      }
   }
}
