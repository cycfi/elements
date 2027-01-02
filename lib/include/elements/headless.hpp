/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#if !defined(ELEMENTS_HEADLESS_SEPTEMBER_13_2026)
#define ELEMENTS_HEADLESS_SEPTEMBER_13_2026

#include <elements/app.hpp>
#include <elements/base_view.hpp>
#include <elements/file_dialog.hpp>
#include <string>
#include <optional>
#include <vector>

namespace cycfi::elements::headless
{
   ////////////////////////////////////////////////////////////////////////////
   // The headless host (ELEMENTS_HOST_UI_LIBRARY=headless) runs views with no
   // windowing system under them: a view keeps its own size, draws into
   // whatever canvas it is given, and takes events from direct calls. These
   // stand in for what a real host does between the view and the system.
   // They are defined only by the headless host.
   //
   // With the Artist recording backend, drawing lands in a journal instead of
   // pixels, so a test can assert on what a view drew and where.
   ////////////////////////////////////////////////////////////////////////////

   // Open the view, as a host does when its window first appears.
   void                 open(base_view& v, float scale = 1);

   // The areas the view asked to be repainted since the last call, in the
   // order asked, in view coordinates. A refresh of the whole view is its
   // full bounds.
   std::vector<rect>    take_invalidated(base_view& v);

   // The bounds of the view's visible subviews (see subview.hpp), from
   // back to front.
   std::vector<rect>    subviews(base_view& v);

   // The text caret the view last reported with text_caret, in view
   // coordinates, if any.
   std::optional<rect>  text_caret(base_view& v);

   // Move the cursor, as a host does before it reports a mouse event.
   void                 cursor_pos(base_view& v, point p);

   // The cursor most recently asked for with set_cursor.
   cursor_type          cursor();

   // Choose an item of the app's menu bar by its titles, menu first,
   // as a click would: an item that is not there, or not enabled, is not
   // chosen, and false is returned.
   bool                 choose(app& a, std::vector<std::string> const& path);

   // The answer the next file dialog gives, as if the user had chosen it,
   // or cancelled with nothing. It is used once; a dialog with no answer
   // set is cancelled.
   void                 file_dialog_answer(std::optional<fs::path> path);

   // What the last file dialog was asked.
   struct file_dialog_request
   {
      bool                    save = false;
      std::string             name;
      std::vector<file_type>  types;
      fs::path                start;
   };

   file_dialog_request  file_dialog_asked();
}

#endif
