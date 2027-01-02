/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#if !defined(ELEMENTS_FILE_DIALOG_DECEMBER_9_2026)
#define ELEMENTS_FILE_DIALOG_DECEMBER_9_2026

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace cycfi::elements
{
   namespace fs = std::filesystem;

   ////////////////////////////////////////////////////////////////////////////
   // The operating system's own dialogs for opening and saving a file.
   // Both are modal: they return the path chosen, or nothing if the user
   // cancels. types limits the files offered to those with the extensions
   // given, without the dot; the name describes them where the platform
   // shows one. start is the directory the dialog opens in, and name the
   // file name a save dialog suggests. Main thread.
   //
   //    auto p = open_file_dialog({{"Session", {"qhost"}}});
   //    if (p)
   //       load(*p);
   ////////////////////////////////////////////////////////////////////////////
   struct file_type
   {
      std::string                name;
      std::vector<std::string>   extensions;
   };

   std::optional<fs::path>
   open_file_dialog(
      std::vector<file_type> const& types = {}
    , fs::path const& start = {}
   );

   std::optional<fs::path>
   save_file_dialog(
      std::string const& name = {}
    , std::vector<file_type> const& types = {}
    , fs::path const& start = {}
   );
}

#endif
