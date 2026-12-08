/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/native_view.hpp>
#include <elements/support/context.hpp>
#include <elements/view.hpp>
#include <algorithm>
#include <utility>

namespace cycfi::elements
{
   native_view::native_view(extent size)
    : _size(size)
   {
   }

   native_view::native_view(native_view&& rhs)
    : on_attach(std::move(rhs.on_attach))
    , _size(rhs._size)
    , _host(std::exchange(rhs._host, nullptr))
    , _frame(rhs._frame)
   {
   }

   native_view::~native_view()
   {
      if (_host)
         detail::destroy_native_child(_host);
   }

   view_limits native_view::limits(basic_context const& /*ctx*/) const
   {
      return {{_size.x, _size.y}, {_size.x, _size.y}};
   }

   // The bounds go through the canvas, so scrolling and scaling move the
   // native view with the element.
   void native_view::draw(context const& ctx)
   {
      if (!_host)
      {
         _host = detail::make_native_child(ctx.view.host());
         if (!_host)
            return;
         if (on_attach)
            on_attach(_host);
      }

      auto& cnv = ctx.canvas;
      point const a = cnv.user_to_device(ctx.bounds.top_left());
      point const b = cnv.user_to_device(ctx.bounds.bottom_right());
      rect const frame{
         std::min(a.x, b.x), std::min(a.y, b.y)
       , std::max(a.x, b.x), std::max(a.y, b.y)
      };
      if (frame != _frame)
      {
         _frame = frame;
         detail::native_child_frame(_host, frame);
      }
   }
}

// The hosts that have no native views yet.
#if !defined(ELEMENTS_HOST_UI_LIBRARY_COCOA) \
   && !defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
namespace cycfi::elements::detail
{
   host_view_handle make_native_child(host_view_handle /*parent*/)
   {
      return nullptr;
   }

   void destroy_native_child(host_view_handle /*child*/)
   {
   }

   void native_child_frame(host_view_handle /*child*/, rect /*frame*/)
   {
   }
}
#endif
