/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#if !defined(ELEMENTS_NATIVE_VIEW_DECEMBER_9_2026)
#define ELEMENTS_NATIVE_VIEW_DECEMBER_9_2026

#include <elements/element/element.hpp>
#include <functional>

namespace cycfi::elements
{
   ////////////////////////////////////////////////////////////////////////////
   // native_view: a place in the layout for a view of the operating
   // system's own (an NSView on macOS), such as a plugin's editor.
   //
   // The element makes an empty native view, a child of the view it is
   // drawn in, and keeps it over the element's bounds. What goes in it is
   // the client's: on_attach is called once the native view is in place,
   // with its handle, and the client puts its own native content there.
   //
   // The native view is made at the first draw and goes with the element.
   // It covers whatever Elements draws in that area, popups included, and
   // takes its own mouse and keyboard events. size(extent) changes the
   // limits; lay out the view after it.
   ////////////////////////////////////////////////////////////////////////////
   class native_view : public element
   {
   public:

      using attach_function = std::function<void(host_view_handle h)>;

                              native_view(extent size);
                              native_view(native_view&& rhs);
                              ~native_view();

      view_limits             limits(basic_context const& ctx) const override;
      void                    draw(context const& ctx) override;

      extent                  size() const { return _size; }
      void                    size(extent size_) { _size = size_; }
      host_view_handle        host() const { return _host; }

      attach_function         on_attach;

   private:

      extent                  _size;
      host_view_handle        _host = nullptr;
      rect                    _frame;
   };

   namespace detail
   {
      // The host's part. The frame is in the parent's coordinates, from
      // its top left.
      host_view_handle  make_native_child(host_view_handle parent);
      void              destroy_native_child(host_view_handle child);
      void              native_child_frame(host_view_handle child, rect frame);
   }
}

#endif
