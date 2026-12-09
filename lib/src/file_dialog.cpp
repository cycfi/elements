/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements/file_dialog.hpp>

namespace cycfi::elements
{
#if !defined(ELEMENTS_HOST_UI_LIBRARY_COCOA) \
   && !defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
   // Only macOS has the dialogs so far. Elsewhere they cancel at once.
   std::optional<fs::path>
   open_file_dialog(std::vector<file_type> const&, fs::path const&)
   {
      return std::nullopt;
   }

   std::optional<fs::path>
   save_file_dialog(std::string const&, std::vector<file_type> const&
    , fs::path const&)
   {
      return std::nullopt;
   }
#endif
}
