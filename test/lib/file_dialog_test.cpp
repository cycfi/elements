/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include "test_support.hpp"
#include <elements/app.hpp>
#include <elements/file_dialog.hpp>

#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
# include <elements/headless.hpp>

using namespace cycfi::elements;

// The file dialogs, on the headless host, where the test plays the user: it
// sets the answer and reads back what the dialog was asked. A menu item
// that opens a file is the use.
TEST_CASE("A file dialog gives the user's choice, or nothing when cancelled")
{
   app a{"file dialog test"};
   std::vector<file_type> const sessions = {{"Session", {"qhost"}}};

   fs::path opened;
   a.menubar(
      app::menu("File",
         app::item("Open...", [&]
         {
            if (auto p = open_file_dialog(sessions, "/sessions"))
               opened = *p;
         })
      )
   );

   // Chosen.
   headless::file_dialog_answer("/sessions/live.qhost");
   REQUIRE(headless::choose(a, {"File", "Open..."}));
   CHECK(opened == "/sessions/live.qhost");

   auto asked = headless::file_dialog_asked();
   CHECK(!asked.save);
   CHECK(asked.start == "/sessions");
   REQUIRE(asked.types.size() == 1);
   CHECK(asked.types[0].name == "Session");
   CHECK(asked.types[0].extensions == std::vector<std::string>{"qhost"});

   // The answer is used once: the next dialog is cancelled.
   opened.clear();
   REQUIRE(headless::choose(a, {"File", "Open..."}));
   CHECK(opened.empty());
}

TEST_CASE("A save dialog suggests the name it is given")
{
   headless::file_dialog_answer("/sessions/copy.qhost");
   auto p = save_file_dialog("live.qhost", {{"Session", {"qhost"}}});
   REQUIRE(p);
   CHECK(*p == "/sessions/copy.qhost");

   auto asked = headless::file_dialog_asked();
   CHECK(asked.save);
   CHECK(asked.name == "live.qhost");

   headless::file_dialog_answer(std::nullopt);
   CHECK(!save_file_dialog());
}

#endif
