/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   A plugin's bundle may have no Resources folder, as a headless one might
   not. The resources are set up when the host loads the plugin, and that
   must not throw: nothing catches it, and the host goes down. This runs
   from a bundle without one, in Contents/MacOS, as a plugin's code does.
=============================================================================*/
#include <elements/base_view.hpp>
#include <artist/font.hpp>
#include <artist/resources.hpp>
#include <exception>
#include <iostream>

int main()
{
   try
   {
      cycfi::elements::init_resources();
      cycfi::artist::init_paths();
      cycfi::artist::get_user_fonts_directory();
   }
   catch (std::exception const& e)
   {
      std::cerr << "no_resources_test: " << e.what() << '\n';
      return 1;
   }
   return 0;
}
