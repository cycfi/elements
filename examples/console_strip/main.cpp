/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

/*=============================================================================
   The strips of a mixing console: channels, buses and the master. A strip
   reads top to bottom: its source, the insert slots, the sends, the
   output, then pan, the level and peak readouts, a fader beside its meter,
   mute and solo, and the strip's name. The rows are named once, in a
   column at the left, so the strips stay narrow. The fader is a
   console's, on a decibel scale. Nothing makes sound here; the meters
   show fixed levels.
=============================================================================*/
namespace console_strip
{
   using namespace cycfi::elements;
   using cycfi::artist::rgba;

   enum class kind { channel, bus, master };

   struct strip_spec
   {
      kind                       type;
      std::string                name;
      color                      tab;
      std::string                source;
      std::vector<std::string>   inserts;
      std::vector<std::string>   sends;
      double                     level_db;
      double                     meter_db[2];
   };

   namespace
   {
      auto constexpr bkd_color      = rgba(22, 23, 26, 255);
      auto constexpr slot_color     = rgba(14, 15, 17, 255);
      auto constexpr slot_edge      = rgba(44, 46, 51, 255);
      auto constexpr hairline       = rgba(8, 8, 10, 255);
      auto constexpr caption_color  = rgba(160, 160, 160, 190);
      auto constexpr hint_color     = rgba(127, 127, 127, 150);
      auto constexpr text_color     = rgba(220, 220, 220, 220);
      auto constexpr dark_text      = rgba(16, 16, 18, 255);
      auto constexpr mute_color     = rgba(200, 120, 30, 220);
      auto constexpr solo_color     = rgba(200, 180, 40, 220);

      auto constexpr num_inserts    = 4;
      auto constexpr num_sends      = 2;
      auto constexpr num_buses      = 4;

      auto constexpr strip_width    = 72;
      auto constexpr labels_width   = 56;
      auto constexpr side_margin    = 4;
      auto constexpr row_height     = 16;
      auto constexpr row_gap        = 2;
      auto constexpr section_gap    = 10;
      auto constexpr pan_height     = 34;
      auto constexpr fader_height   = 240;
      auto constexpr switch_height  = 18;
      auto constexpr tab_height     = 20;
      auto constexpr knob_size      = 14;
      auto constexpr thumb_scale    = 1.0f/7;
      auto constexpr thumb_height   = 256 * thumb_scale;
      auto constexpr text_size      = 10.0f;

      db_scale const scale{};

      char const* plugins[] = {
         "Gain", "Parametric EQ", "Graphic EQ", "Compressor",
         "Chorus", "Flanger", "Delay", "Reverb"
      };

      char const* sources[] = {
         "In 1", "In 2", "In 3", "In 4",
         "In 5", "In 6", "In 7", "In 8", "FM Synth"
      };

      color fill_of(kind k)
      {
         switch (k)
         {
            case kind::bus:
               return rgba(24, 34, 44, 255);
            case kind::master:
               return rgba(38, 34, 28, 255);
            default:
               return rgba(27, 28, 32, 255);
         }
      }

      font_descr text_font()
      {
         return get_theme().label_font.size(text_size);
      }

      std::string db_text(double db)
      {
         if (db <= -60)
            return "-inf";
         char buf[16];
         std::snprintf(buf, sizeof(buf), "%.1f", std::round(db * 10) / 10);
         return buf;
      }

      // Text cut to a width, ending with an ellipsis when it was cut.
      std::string fit_text(canvas& cnv, std::string text, float width)
      {
         if (cnv.measure_text(text).size.x <= width)
            return text;
         while (!text.empty())
         {
            text.pop_back();
            auto cut = text + "…";
            if (cnv.measure_text(cut).size.x <= width)
               return cut;
         }
         return text;
      }

      auto row(auto&& subject)
      {
         return vmargin({0, row_gap},
            vsize(row_height, std::forward<decltype(subject)>(subject)));
      }

      ////////////////////////////////////////////////////////////////////////
      // Slots
      ////////////////////////////////////////////////////////////////////////

      // A slot draws its own text, cut to fit: filled, the indicator marks
      // its left edge; empty, a plus sign.
      auto slot_face(std::shared_ptr<std::string> text)
      {
         return draw(
            [text](context const& ctx)
            {
               auto& cnv = ctx.canvas;
               auto  r = ctx.bounds;
               auto  filled = !text->empty();

               cnv.fill_style(slot_color);
               cnv.fill_round_rect(r, 2);
               cnv.stroke_style(slot_edge.opacity(filled? 1.0 : 0.5));
               cnv.line_width(1);
               cnv.stroke_round_rect(r.inset(0.5), 2);

               cnv.font(text_font());
               if (filled)
               {
                  cnv.fill_style(get_theme().indicator_color);
                  cnv.fill_rect(rect{r.left, r.top, r.left+2, r.bottom});
                  cnv.fill_style(text_color);
                  cnv.text_align(canvas::left | canvas::middle);
                  auto s = fit_text(cnv, *text, r.width() - 8);
                  cnv.fill_text(s, {r.left + 5, r.top + r.height()/2});
               }
               else
               {
                  cnv.fill_style(hint_color);
                  cnv.text_align(canvas::center | canvas::middle);
                  cnv.fill_text("+", center_point(r));
               }
            }
         );
      }

      // A slot is a menu button over its face: the menu lists the choices,
      // then "None", which empties the slot.
      template <typename Choices>
      auto slot(Choices const& choices, std::string init, bool can_empty)
      {
         auto text = std::make_shared<std::string>(std::move(init));
         auto btn = momentary_button<basic_button_menu>(slot_face(text));
         btn.position(menu_position::bottom_right);

         auto pick = [text](std::string item)
         {
            return [text, item]() { *text = item; };
         };

         vtile_composite list;
         for (auto const& c : choices)
         {
            auto e = share(menu_item(std::string(c)));
            e->on_click = pick(c);
            list.push_back(e);
         }
         if (can_empty)
         {
            list.push_back(share(menu_item_spacer()));
            auto none = share(menu_item("None"));
            none->on_click = pick("");
            list.push_back(none);
         }
         btn.menu(layer(list, panel{}));
         return btn;
      }

      // A row kept in the layout but not shown, so the rows below line up
      // across strips that lack it.
      template <typename Subject>
      auto absent(Subject&& subject)
      {
         auto e = hidable(std::forward<Subject>(subject));
         e.is_hidden = true;
         return e;
      }

      ////////////////////////////////////////////////////////////////////////
      // Meter, fader and switches
      ////////////////////////////////////////////////////////////////////////

      // A stereo meter on the fader's scale, so a level reads against the
      // fader's marks: green, yellow from -6 dB, red above 0 dB.
      auto meter(double const (&db)[2])
      {
         return draw(
            [l = db[0], r = db[1]](context const& ctx)
            {
               auto& cnv = ctx.canvas;
               auto  b = ctx.bounds;
               auto  w = (b.width() - 1) / 2;
               auto  y_of = [&](double d)
               {
                  return float(b.bottom - scale.position(d) * b.height());
               };

               float levels[] = {float(l), float(r)};
               float edges[] = {y_of(-6), y_of(0), b.top};
               std::pair<float, color> bands[] = {
                  {b.bottom, rgba(59, 154, 42, 255)},
                  {y_of(-6), rgba(216, 181, 58, 255)},
                  {y_of(0), rgba(217, 68, 58, 255)}
               };

               for (int i = 0; i != 2; ++i)
               {
                  auto x = b.left + i * (w + 1);
                  cnv.fill_style(slot_color);
                  cnv.fill_rect(rect{x, b.top, x+w, b.bottom});

                  auto top = y_of(levels[i]);
                  for (int k = 0; k != 3; ++k)
                  {
                     auto [from, c] = bands[k];
                     auto to = std::max(edges[k], top);
                     if (to < from)
                     {
                        cnv.fill_style(c);
                        cnv.fill_rect(rect{x, to, x+w, from});
                     }
                  }
               }
            }
         );
      }

      // The fader, the Gain plugin's cap on a decibel track, small. Its
      // meter runs beside it over the cap's travel.
      auto fader_with_meter(
         strip_spec const& spec, std::shared_ptr<basic_label> level)
      {
         auto track = slider_labels_db<6>(
            slider_marks_db<16>(basic_track<4, true>(), scale),
            0.5, scale
         );
         auto fader = share(
            slider(
               align_center(image{"slider-white.png", thumb_scale}),
               track, scale.position(spec.level_db)
            )
         );
         fader->on_change = [level](double v)
         {
            level->set_text(db_text(scale.value(v)));
         };

         auto travel = thumb_height / 2;
         return vsize(fader_height,
            htile(
               hold(fader),
               hspace(2),
               vmargin({travel, travel}, hsize(7, meter(spec.meter_db)))
            )
         );
      }

      // A strip's switch: dark while off, its color while on.
      auto strip_switch(std::string text, color on_color)
      {
         auto face = [text](color fill, color edge, color font)
         {
            return draw(
               [=](context const& ctx)
               {
                  auto& cnv = ctx.canvas;
                  cnv.fill_style(fill);
                  cnv.fill_round_rect(ctx.bounds, 2);
                  cnv.stroke_style(edge);
                  cnv.line_width(1);
                  cnv.stroke_round_rect(ctx.bounds.inset(0.5), 2);
                  cnv.font(text_font());
                  cnv.fill_style(font);
                  cnv.text_align(canvas::center | canvas::middle);
                  cnv.fill_text(text, center_point(ctx.bounds));
               }
            );
         };
         return toggle_button(
            button_face(
               face(slot_color, slot_edge, text_color),
               face(on_color, on_color, dark_text)
            )
         );
      }

      element_ptr mute_solo(kind k)
      {
         auto mute = strip_switch("M", mute_color);
         if (k == kind::master)
            return share(vsize(switch_height, mute));
         return share(
            vsize(switch_height,
               htile(mute, hspace(2), strip_switch("S", solo_color)))
         );
      }

      auto name_tab(strip_spec const& spec)
      {
         return vsize(tab_height,
            draw(
               [c = spec.tab, name = spec.name](context const& ctx)
               {
                  auto& cnv = ctx.canvas;
                  cnv.fill_style(c);
                  cnv.fill_round_rect(ctx.bounds, 2);
                  cnv.font(get_theme().heading_font.size(text_size + 1));
                  cnv.fill_style(dark_text);
                  cnv.text_align(canvas::center | canvas::middle);
                  auto s = fit_text(cnv, name, ctx.bounds.width() - 4);
                  cnv.fill_text(s, center_point(ctx.bounds));
               }
            )
         );
      }

      ////////////////////////////////////////////////////////////////////////
      // Sections
      ////////////////////////////////////////////////////////////////////////

      std::vector<std::string> buses_after(int first)
      {
         std::vector<std::string> r;
         for (int i = first; i < num_buses; ++i)
            r.push_back("Bus " + std::to_string(i+1));
         return r;
      }

      // The buses a strip may send to or output into: all of them from a
      // channel, only the later ones from a bus, so nothing loops.
      int first_bus(strip_spec const& spec)
      {
         if (spec.type == kind::channel)
            return 0;
         if (spec.type == kind::master)
            return num_buses;
         return std::stoi(spec.name.substr(4));
      }

      auto section(element_ptr rows)
      {
         return margin_top(section_gap, hold(rows));
      }

      element_ptr source_section(strip_spec const& spec)
      {
         if (spec.type == kind::bus)
         {
            return share(row(
               slot(std::vector{spec.source}, spec.source, false)));
         }
         if (spec.type == kind::master)
            return share(absent(row(slot(sources, "", false))));
         return share(row(slot(sources, spec.source, false)));
      }

      element_ptr inserts_section(strip_spec const& spec)
      {
         auto rows = std::make_shared<vtile_composite>();
         for (int i = 0; i != num_inserts; ++i)
         {
            auto init = i < int(spec.inserts.size())? spec.inserts[i] : "";
            rows->push_back(share(row(slot(plugins, init, true))));
         }
         return rows;
      }

      element_ptr sends_section(strip_spec const& spec)
      {
         auto buses = buses_after(first_bus(spec));
         auto rows = std::make_shared<vtile_composite>();
         for (int i = 0; i != num_sends; ++i)
         {
            auto init = i < int(spec.sends.size())? spec.sends[i] : "";
            auto knob = dial(basic_knob<knob_size>(), init.empty()? 0 : 0.6);
            auto r = row(
               htile(
                  slot(buses, init, true),
                  hspace(2),
                  align_middle(hsize(knob_size, knob))
               )
            );
            if (buses.empty())
               rows->push_back(share(absent(r)));
            else
               rows->push_back(share(r));
         }
         return rows;
      }

      element_ptr output_section(strip_spec const& spec)
      {
         std::vector<std::string> outs;
         if (spec.type == kind::master)
         {
            outs = {"Out 1-2", "Out 3-4"};
         }
         else
         {
            outs = {"Master"};
            for (auto const& b : buses_after(first_bus(spec)))
               outs.push_back(b);
         }
         return share(row(slot(outs, outs[0], false)));
      }

      auto readout_label(std::string text)
      {
         return share(
            label(std::move(text))
               .font(get_theme().mono_spaced_font)
               .relative_font_size(0.6)
         );
      }

      auto readout(std::shared_ptr<basic_label> text)
      {
         return layer(align_center_middle(hold(text)), rbox(slot_color, 2));
      }

      element_ptr levels_section(
         strip_spec const& spec, std::shared_ptr<basic_label> level)
      {
         auto peak = std::max(spec.meter_db[0], spec.meter_db[1]);
         return share(
            vtile(
               vsize(pan_height,
                  align_center_middle(
                     dial(radial_marks<4>(basic_knob<24>()), 0.5))),
               row(
                  htile(
                     readout(level),
                     hspace(2),
                     readout(readout_label(db_text(peak)))
                  )
               )
            )
         );
      }

      ////////////////////////////////////////////////////////////////////////
      // Strips and the label column
      ////////////////////////////////////////////////////////////////////////

      // A strip's background: its kind's fill and a hairline at its right
      // edge, between it and the next strip.
      auto strip_back(kind k)
      {
         return draw(
            [c = fill_of(k)](context const& ctx)
            {
               auto& cnv = ctx.canvas;
               auto  r = ctx.bounds;
               cnv.fill_style(c);
               cnv.fill_rect(r);
               cnv.fill_style(hairline);
               cnv.fill_rect(rect{r.right-1, r.top, r.right, r.bottom});
            }
         );
      }

      auto make_strip(strip_spec const& spec)
      {
         auto level = readout_label(db_text(spec.level_db));
         return hsize(strip_width,
            layer(
               margin({side_margin, 0, side_margin + 1, 6},
                  vtile(
                     section(source_section(spec)),
                     section(inserts_section(spec)),
                     section(sends_section(spec)),
                     section(output_section(spec)),
                     section(levels_section(spec, level)),
                     margin_top(8, fader_with_meter(spec, level)),
                     margin_top(8, hold(mute_solo(spec.type))),
                     margin_top(6, name_tab(spec))
                  )
               ),
               strip_back(spec.type)
            )
         );
      }

      // The label column: built of the strips' own rows, each name in the
      // first row of the section it names, so the names line up.
      auto make_labels()
      {
         auto name = [](char const* text)
         {
            return align_left_middle(
               margin_left(6,
                  label(text)
                     .font_size(text_size)
                     .font_color(caption_color)
               )
            );
         };
         auto rows = [&](char const* text, int n)
         {
            auto r = std::make_shared<vtile_composite>();
            r->push_back(share(row(name(text))));
            for (int i = 1; i < n; ++i)
               r->push_back(share(row(element{})));
            return section(r);
         };
         return hsize(labels_width,
            layer(
               vtile(
                  rows("Input", 1),
                  rows("Inserts", num_inserts),
                  rows("Sends", num_sends),
                  rows("Output", 1),
                  margin_top(section_gap, vsize(pan_height, name("Pan"))),
                  row(name("dB")),
                  element{}
               ),
               strip_back(kind::channel)
            )
         );
      }

      std::vector<strip_spec> const strips = {
         {kind::channel, "Vocal", rgba(216, 161, 58, 255), "In 1",
            {"Parametric EQ", "Compressor"}, {"Bus 1", "Bus 3"},
            -3.2, {-7.0, -8.1}},
         {kind::channel, "Guitar", rgba(196, 90, 60, 255), "In 2",
            {"Gain", "Chorus", "Parametric EQ"}, {"Bus 1", "Bus 2"},
            -6.0, {-11.0, -12.4}},
         {kind::channel, "Keys", rgba(127, 119, 221, 255), "FM Synth",
            {"Flanger"}, {"Bus 1", "Bus 4"},
            -8.5, {-9.5, -8.2}},
         {kind::bus, "Bus 1", rgba(55, 138, 221, 255), "Bus 1",
            {"Reverb"}, {"Bus 2"},
            -4.8, {-16.0, -15.2}},
         {kind::bus, "Bus 2", rgba(55, 138, 221, 255), "Bus 2",
            {"Delay", "Parametric EQ"}, {},
            -7.1, {-21.0, -20.0}},
         {kind::master, "Master", rgba(136, 135, 128, 255), "",
            {"Compressor"}, {},
            0.0, {-2.0, -1.3}}
      };

      auto make_console()
      {
         htile_composite strips_row;
         strips_row.push_back(share(make_labels()));
         for (auto const& spec : strips)
            strips_row.push_back(share(make_strip(spec)));
         return strips_row;
      }
   }

   int run()
   {
      app app_("Console Strip");
      init_resources();

      window win(app_.name());
      win.on_close = [&app_]() { app_.stop(); };

      view view_(win);
      view_.content(make_console(), box(bkd_color));

      app_.run();
      return 0;
   }
}

int main()
{
   return console_strip::run();
}
