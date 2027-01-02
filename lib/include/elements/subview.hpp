/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#if !defined(ELEMENTS_SUBVIEW_DECEMBER_9_2026)
#define ELEMENTS_SUBVIEW_DECEMBER_9_2026

#include <elements/base_view.hpp>

namespace cycfi::elements
{
   ////////////////////////////////////////////////////////////////////////////
   // subview: a native child view (an NSView on macOS, a child window on
   // Windows) that attaches to a view, such as a plugin's editor. It is not
   // an element: the operating system draws it and gives it its events and
   // focus, above everything the view's elements draw. Its bounds are in
   // the view's coordinates, set by the client; the view's scale does not
   // apply.
   //
   // host() is the native view, there from construction, for the client
   // to put its own native content in. A subview attached last is in
   // front. Attached, it keeps the view's pointer events off its bounds;
   // it detaches when either it or the view goes.
   ////////////////////////////////////////////////////////////////////////////
   class subview : non_copyable
   {
   public:
                           subview(rect bounds = {});
                           ~subview();

      void                 attach(base_view& view_);
      void                 detach();
      base_view*           parent() const { return _parent; }

      void                 bounds(rect bounds_);
      rect                 bounds() const { return _bounds; }
      void                 show(bool visible);
      bool                 is_visible() const { return _visible; }

      host_view_handle     host() const { return _host; }

   private:

      friend class base_view;

      host_view_handle     _host;
      base_view*           _parent = nullptr;
      rect                 _bounds;
      bool                 _visible = true;
   };

   namespace detail
   {
      // The host's part. Bounds are in the parent's coordinates, from its
      // top left.
      host_view_handle  make_subview(rect bounds);
      void              destroy_subview(host_view_handle sv);
      void              attach_subview(host_view_handle parent
                         , host_view_handle sv);
      void              detach_subview(host_view_handle sv);
      void              subview_bounds(host_view_handle sv, rect bounds);
      void              subview_visible(host_view_handle sv, bool visible);
   }
}

#endif
