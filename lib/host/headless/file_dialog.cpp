/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
// The headless file dialogs: no dialog is shown. Each returns the answer a
// test gave with headless::file_dialog_answer, once, and records what it
// was asked.
#include <elements/file_dialog.hpp>
#include <elements/headless.hpp>
#include <utility>

namespace cycfi::elements
{
   namespace
   {
      std::optional<fs::path> answer;
      headless::file_dialog_request last;
   }

   void headless::file_dialog_answer(std::optional<fs::path> path)
   {
      answer = std::move(path);
   }

   headless::file_dialog_request headless::file_dialog_asked()
   {
      return last;
   }

   std::optional<fs::path>
   open_file_dialog(std::vector<file_type> const& types
    , fs::path const& start)
   {
      last = {false, {}, types, start};
      return std::exchange(answer, std::nullopt);
   }

   std::optional<fs::path>
   save_file_dialog(std::string const& name
    , std::vector<file_type> const& types, fs::path const& start)
   {
      last = {true, name, types, start};
      return std::exchange(answer, std::nullopt);
   }
}
