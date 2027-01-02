/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   The headless host's view. There is no windowing system: the view keeps its
   own size and cursor, records the areas it asks to be repainted, and draws
   only when something calls draw with a canvas. The clipboard and cursor
   are process state. See elements/headless.hpp.
=============================================================================*/
#include <elements/base_view.hpp>
#include <elements/headless.hpp>
#include <elements/subview.hpp>
#include <artist/resources.hpp>
#include <infra/filesystem.hpp>
#include "headless_host.hpp"
#include "../common/transfer.hpp"
#include <string>
#include <utility>
#include <vector>

namespace cycfi::artist
{
   namespace
   {
      // Resources are found beside the working directory, where a test
      // binary's build copies them.
      fs::path resources_path()
      {
         return fs::current_path() / "resources";
      }
   }

   void init_paths()
   {
      add_search_path(resources_path());
   }

   fs::path get_user_fonts_directory()
   {
      return resources_path();
   }
}

namespace cycfi::elements
{
   namespace
   {
      payload        the_clipboard;
      cursor_type    the_cursor = cursor_type::arrow;
   }

   base_view::base_view(extent size_)
    : _view(new host_view)
   {
      _view->size = size_;
   }

   // Adopt an existing host_view (the embedding entry point).
   base_view::base_view(host_view_handle h)
    : _view(h)
   {
   }

   base_view::base_view(host_window_handle h)
    : _view(new host_view)
   {
      _view->size = {h->bounds.width(), h->bounds.height()};
      _view->window = h;
      h->view = this;
   }

   // The view is polled by whoever drives the headless host, when it
   // likes: it has no loop of its own to wake.
   void base_view::poll_asap()
   {
   }

   base_view::~base_view()
   {
      detach_subviews();
      if (_view->window && _view->window->view == this)
         _view->window->view = nullptr;
      delete _view;
      _view = nullptr;
   }

   point base_view::cursor_pos() const
   {
      return _view->cursor_position;
   }

   extent base_view::size() const
   {
      return _view->size;
   }

   void base_view::size(extent size_)
   {
      _view->size = size_;
      if (auto* w = _view->window)
      {
         w->bounds.right = w->bounds.left + size_.x;
         w->bounds.bottom = w->bounds.top + size_.y;
      }
      on_size_change(size_);
   }

   void base_view::refresh()
   {
      _view->invalidated.push_back({0, 0, _view->size.x, _view->size.y});
   }

   void base_view::refresh(rect area)
   {
      _view->invalidated.push_back(area);
   }

   void base_view::accept_drop_types(mime_types const& types)
   {
      _drop_types = types;
   }

   void base_view::text_caret(rect bounds)
   {
      _view->text_caret = bounds;
   }

   std::vector<std::string> clipboard_types()
   {
      std::vector<std::string> types;
      for (auto const& [type, data] : the_clipboard)
         types.push_back(type);
      return types;
   }

   payload get_clipboard(mime_types const& types)
   {
      payload result;
      for (auto const& type : types)
      {
         if (auto i = the_clipboard.find(type); i != the_clipboard.end())
            result[type] = transfer::as_received(type, i->second);
      }
      return result;
   }

   void set_clipboard(payload const& data)
   {
      the_clipboard = data;
   }

   void init_resources()
   {
   }

   void set_cursor(cursor_type type)
   {
      the_cursor = type;
   }

   point scroll_direction()
   {
      return {+1.0f, +1.0f};
   }

   int poll_fd()
   {
      return -1;
   }
}

namespace cycfi::elements::detail
{
   host_view_handle make_subview(rect bounds)
   {
      auto sv = new host_view;
      sv->size = {bounds.width(), bounds.height()};
      sv->bounds = bounds;
      return sv;
   }

   void destroy_subview(host_view_handle sv)
   {
      detach_subview(sv);
      delete sv;
   }

   void attach_subview(host_view_handle parent, host_view_handle sv)
   {
      sv->parent = parent;
      parent->children.push_back(sv);
   }

   void detach_subview(host_view_handle sv)
   {
      if (auto p = std::exchange(sv->parent, nullptr))
         std::erase(p->children, sv);
   }

   void subview_bounds(host_view_handle sv, rect bounds)
   {
      sv->size = {bounds.width(), bounds.height()};
      sv->bounds = bounds;
   }

   void subview_visible(host_view_handle sv, bool visible)
   {
      sv->visible = visible;
   }
}

namespace cycfi::elements::headless
{
   void open(base_view& v, float scale)
   {
      v.host()->scale = scale;
      v.on_open(v.size(), scale);
   }

   std::vector<rect> take_invalidated(base_view& v)
   {
      return std::exchange(v.host()->invalidated, {});
   }

   std::vector<rect> subviews(base_view& v)
   {
      std::vector<rect> shown;
      for (auto sv : v.host()->children)
      {
         if (sv->visible)
            shown.push_back(sv->bounds);
      }
      return shown;
   }

   std::optional<rect> text_caret(base_view& v)
   {
      return v.host()->text_caret;
   }

   void cursor_pos(base_view& v, point p)
   {
      v.host()->cursor_position = p;
   }

   cursor_type cursor()
   {
      return the_cursor;
   }
}
