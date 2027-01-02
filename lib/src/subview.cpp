/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/subview.hpp>
#include <algorithm>

namespace cycfi::elements
{
   subview::subview(rect bounds)
    : _host(detail::make_subview(bounds))
    , _bounds(bounds)
   {
   }

   subview::~subview()
   {
      detach();
      if (_host)
         detail::destroy_subview(_host);
   }

   // Attached again, it moves to the front.
   void subview::attach(base_view& view_)
   {
      detach();
      if (!_host)
         return;
      detail::attach_subview(view_.host(), _host);
      _parent = &view_;
      view_._subviews.push_back(this);
   }

   void subview::detach()
   {
      if (!_parent)
         return;
      std::erase(_parent->_subviews, this);
      _parent = nullptr;
      detail::detach_subview(_host);
   }

   void subview::bounds(rect bounds_)
   {
      _bounds = bounds_;
      if (_host)
         detail::subview_bounds(_host, bounds_);
   }

   void subview::show(bool visible)
   {
      _visible = visible;
      if (_host)
         detail::subview_visible(_host, visible);
   }

   bool base_view::on_subview(point p) const
   {
      return std::any_of(_subviews.begin(), _subviews.end(),
         [p](subview const* sv)
         {
            return sv->is_visible() && sv->bounds().includes(p);
         });
   }

   void base_view::detach_subviews()
   {
      while (!_subviews.empty())
         _subviews.back()->detach();
   }

   base_view::subview_list::~subview_list()
   {
      for (auto sv : *this)
         sv->_parent = nullptr;
   }
}

// The hosts that have no subviews yet: a subview there has no native view,
// and attaching it does nothing.
#if !defined(ELEMENTS_HOST_UI_LIBRARY_COCOA) \
   && !defined(ELEMENTS_HOST_UI_LIBRARY_WIN32) \
   && !defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
namespace cycfi::elements::detail
{
   host_view_handle make_subview(rect /*bounds*/)
   {
      return nullptr;
   }

   void destroy_subview(host_view_handle /*sv*/)
   {
   }

   void attach_subview(host_view_handle /*parent*/, host_view_handle /*sv*/)
   {
   }

   void detach_subview(host_view_handle /*sv*/)
   {
   }

   void subview_bounds(host_view_handle /*sv*/, rect /*bounds*/)
   {
   }

   void subview_visible(host_view_handle /*sv*/, bool /*visible*/)
   {
   }
}
#endif
