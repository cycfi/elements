/*=============================================================================
   Copyright (c) 2022 Johann Philippe

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements.hpp>
#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

using namespace cycfi::elements;
using cycfi::artist::rgba;

namespace
{
   // Main window background
   auto make_bkd()
   {
      return port(image{"dark-bkd.jpg"});
   }

   // Probably shouldn't be global, but hey, it's a demo. You know what to
   // do :-)
   std::vector<std::filesystem::path> paths = {
      "/a/home/user/documents/quantum_energy_matrix_42.txt",
      "/b/var/www/html/interdimensional_portal_manifest.html",
      "/c/usr/bin/elixir_of_eternal_life.exe",
      "/d/mnt/data/enigmatic_astral_code_vortex.jpg",
      "/e/opt/software/ancient_relics_archeology.ini",
      "/f/tmp/temp/mystic_scroll_of_knowledge.tmp",
      "/g/home/user/documents/hyperdimensional_cosmic_key_99.txt",
      "/h/var/log/transcendental_being_encounter.log",
      "/i/usr/lib/quantum_realm_gateway.so",
      "/j/mnt/data/sacred_harmonic_resonance_music.mp3",
      "/k/opt/software/ethereal_data_oracle.json",
      "/l/tmp/temp/ancient_prophecy_tablet.zip",
      "/m/home/user/documents/esoteric_mind_matrix.txt",
      "/n/var/www/html/arcane_ritual_summoning_page.html",
      "/o/usr/bin/ouroboros_eternal_loop_script.sh",
      "/p/mnt/data/celestial_beauty_revelation_video.mp4",
      "/q/opt/software/sacred_geometry_universe.cfg",
      "/r/tmp/temp/profound_astral_chart.csv",
      "/s/home/user/documents/elixir_of_infinite_wisdom.txt",
      "/t/var/log/mystical_realm_access_error.log",
      "/u/usr/bin/magical_portal_activation.exe",
      "/v/mnt/data/cosmic_energy_matrix_manifest.jpg",
      "/w/opt/software/ancient_tome_of_knowledge.log",
      "/x/tmp/temp/akashic_records_of_creation.txt",
      "/y/home/user/documents/quantum_cosmic_frequencies.txt",
      "/z/var/www/html/ethereal_realm_connection.css",
      "/usr/bin/astral_projection_script.rb",
      "/mnt/data/ancient_chants_of_enlightenment_music.mp3",
      "/opt/software/celestial_beings_communication.png",
      "/tmp/temp/symbolic_matrix_of_destiny.txt",
      "/home/user/documents/mystical_arcane_encryption.txt",
      "/var/log/divine_knowledge_revelation.log",
      "/usr/bin/cosmic_energy_transmutation.exe",
      "/mnt/data/sacred_vortex_of_enlightenment.jpg",
      "/opt/software/quantum_leap_to_alternate_universes.ini",
      "/tmp/temp/astral_planetary_transmission.tmp",
      "/home/user/documents/mystical_aura_harmonization.txt",
      "/var/www/html/holistic_energy_alignment.html",
      "/usr/bin/sacred_geometric_energy_script.sh",
      "/mnt/data/ancient_sonic_resonance_journey_music.mp3",
      "/opt/software/interstellar_portal_blueprint.json",
      "/tmp/temp/holographic_mind_matrix.zip",
      "/home/user/documents/quantum_entanglement_manifest.txt",
      "/var/log/mystical_realm_entity_encounter.log",
      "/usr/bin/akashic_record_omniscience.exe",
      "/mnt/data/ethereal_harmonic_beauty.jpg",
      "/opt/software/holographic_realm_communication.cfg",
      "/tmp/temp/celestial_energy_nexus.csv",
      "/home/user/documents/universal_consciousness_download.txt",
      "/var/www/html/sacred_symbolic_vibration.css",
      "/usr/bin/mystical_encryption_script.rb",
      "/mnt/data/ancient_vibrational_mantras_music.mp3",
      "/opt/software/transdimensional_knowledge_portal.png",
      "/tmp/temp/mind_expansion_ritual.txt"
   };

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

   // A row of the list, for the path at `index`.
   element_ptr make_row(std::size_t index)
   {
      // If we start with an empty paths vector, we still need to give it a
      // prototypical element in order to establish the size limits.
      auto path = paths.empty()?
         std::string{"Empty"} : paths[index].string();
      return share(draggable(align_left(label(path))));
   }

   // Paths dropped or pasted, moved and erased: the same is done to
   // `paths` and to the list that shows them.
   void connect_edits(
      drop_inserter_element& inserter, list& rows, view& view_)
   {
      inserter.on_paste = [&](drop_info const& info, std::size_t ix)
      {
         if (!contains_filepaths(info.data))
            return false;

         auto added = get_filepaths(info.data);
         paths.insert(paths.begin() + ix, added.begin(), added.end());
         rows.insert(ix, added.size());
         view_.refresh();
         return true;
      };

      inserter.on_move =
         [&](std::size_t pos, std::vector<std::size_t> const& indices)
         {
            move_indices(paths, pos, indices);
            view_.refresh();
         };

      inserter.on_erase = [&](std::vector<std::size_t> const& indices)
      {
         erase_indices(paths, indices);
         view_.refresh();
      };
   }

   // The paths, as on_paste takes them: one file:// URI a line. With it,
   // the list copies, cuts and pastes, here and with other applications,
   // and its erases and drops can be undone.
   payload copy_paths(std::vector<std::size_t> const& indices)
   {
      std::string uris;
      for (auto i : indices)
      {
         if (!uris.empty())
            uris += '\n';
         uris += "file://" + paths[i].string();
      }
      return {{"text/uri-list", uris}};
   }

   // A menu of new paths to insert at `ix`, undoably.
   void open_insert_menu(
      view& view_, drop_inserter_element& inserter, std::size_t ix, point p)
   {
      auto add = [&, ix](std::string path)
      {
         return [&, ix, path]()
         {
            payload pl{{"text/uri-list", "file://" + path}};
            inserter.insert(view_, pl, ix);
         };
      };

      open_context_menu(view_, inserter, p, {
         {"New file", add("/home/user/documents/new_file.txt")},
         {"Readme", add("/home/user/documents/readme.md")},
         {"Notes", add("/home/user/documents/notes.txt")}
      });
   }
}

int main(int argc, char* argv[])
{
   app _app("List Arranger");

   // Set up the fonts and search paths once, at startup, so the
   // first window does not pay for it.
   init_resources();
   window _win(_app.name());
   _win.on_close = [&_app]() { _app.stop(); };

   view view_(_win);

   auto cp = basic_vcell_composer(paths.size(), &make_row);
   auto rows = vlist(cp, false);
   auto inserter =
      share(
         drop_inserter(
            margin({10, 10, 15, 10}, link(rows)),
            {"text/uri-list"}
         )
      );

   connect_edits(*inserter, rows, view_);
   inserter->on_copy = copy_paths;

   // A right click on the insertion point opens the menu there.
   inserter->on_context = [&](std::size_t ix, point p)
   {
      open_insert_menu(view_, *inserter, ix, p);
   };

   view_.content(
      vscroller(align_left_top(hold(inserter))),
      make_bkd()
   );

   _app.run();
   return 0;
}
