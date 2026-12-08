/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   The headless host's app. There is no event source to pump, so run
   returns at once: whatever drives the views calls them directly.
=============================================================================*/
#include <elements/app.hpp>
#include <elements/headless.hpp>

namespace cycfi::elements
{
   app::app(std::string name)
    : _app_name(std::move(name))
   {
   }

   app::~app()
   {
   }

   // There is no event loop: run returns at once.
   void app::run()
   {
      on_start();
      _running = false;
   }

   void app::stop()
   {
      on_stop();
      _running = false;
   }

   bool headless::choose(app& a, std::vector<std::string> const& path)
   {
      if (path.size() < 2)
         return false;

      std::vector<app::item> const* items = nullptr;
      for (auto const& m : a.menus())
      {
         if (m.title == path[0])
            items = &m.items;
      }

      app::item const* found = nullptr;
      for (std::size_t i = 1; items && i != path.size(); ++i)
      {
         found = nullptr;
         for (auto const& it : *items)
         {
            if (!it.is_separator && it.title == path[i])
               found = &it;
         }
         items = found? &found->submenu : nullptr;
      }

      if (!found || !found->submenu.empty() || !found->on_select)
         return false;
      if (found->is_enabled && !found->is_enabled())
         return false;
      found->on_select();
      return true;
   }
}
