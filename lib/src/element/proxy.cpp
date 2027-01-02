/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/element/proxy.hpp>
#include <elements/support/context.hpp>
#include <elements/view.hpp>

namespace cycfi::elements
{
   namespace
   {
      // Prepares a proxy's subject, and restores it when the scope ends,
      // on a throw too. What a prepare holds (scale_element's canvas state)
      // must not outlive the call: the next one would restore a canvas
      // that is gone.
      class subject_scope
      {
      public:

         subject_scope(proxy_base& proxy, context& ctx)
          : _proxy{proxy}, _ctx{ctx}
         {
            proxy.prepare_subject(ctx);
         }

         subject_scope(proxy_base& proxy, context& ctx, point& p)
          : _proxy{proxy}, _ctx{ctx}
         {
            proxy.prepare_subject(ctx, p);
         }

         ~subject_scope()
         {
            _proxy.restore_subject(_ctx);
         }

         subject_scope(subject_scope const&) = delete;
         subject_scope& operator=(subject_scope const&) = delete;

      private:

         proxy_base&       _proxy;
         context&          _ctx;
      };
   }

   view_limits proxy_base::limits(basic_context const& ctx) const
   {
      return subject().limits(ctx);
   }

   view_stretch proxy_base::stretch() const
   {
      return subject().stretch();
   }

   unsigned proxy_base::span() const
   {
      return subject().span();
   }

   element* proxy_base::hit_test(context const& ctx, point p, bool leaf, bool control)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx, p};
      return subject().hit_test(sctx, p, leaf, control);
   }

   void proxy_base::draw(context const& ctx)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx};
      subject().draw(sctx);
   }

   void proxy_base::layout(context const& ctx)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx};
      subject().layout(sctx);
   }

   void proxy_base::refresh(context const& ctx, element& e, int outward)
   {
      if (&e == this)
      {
         ctx.view.refresh(ctx, outward);
      }
      else
      {
         context sctx {ctx, &subject(), ctx.bounds};
         subject_scope scope{*this, sctx};
         subject().refresh(sctx, e, outward);
      }
   }

   void proxy_base::refresh_each(
      context const& ctx, std::span<refresh_target const> targets)
   {
      element::refresh_each(ctx, targets);
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx};
      subject().refresh_each(sctx, targets);
   }

   void proxy_base::in_context_do(context const& ctx, element& e, context_function f)
   {
      if (&e == this)
      {
         f(ctx);
      }
      else
      {
         context sctx {ctx, &subject(), ctx.bounds};
         subject_scope scope{*this, sctx};
         subject().in_context_do(sctx, e, f);
      }
   }

   /**
    * \brief
    *    Prepares the subject for the proxy.
    *
    *    This member function is called to prepare the subject for the proxy.
    *    It should be overridden in derived classes to provide specific
    *    functionality.
    *
    * \param ctx
    *    A constant reference to the context associated with this element,
    *    which includes the current view and canvas settings, and the bounds
    *    defining the active drawing area.
    */
   void proxy_base::prepare_subject(context& /* ctx */)
   {
   }

   /**
    * \brief
    *    Prepares the subject for the proxy.
    *
    *    This member function is an overload of the prepare_subject function
    *    that also accepts a point where the current mouse position is.
    *
    *    This member function is called to prepare the subject for the proxy.
    *    It should be overridden in derived classes to provide specific
    *    functionality.
    *
    * \param ctx
    *    A constant reference to the context associated with this element,
    *    which includes the current view and canvas settings, and the bounds
    *    defining the active drawing area.
    *
    * \param p
    *    The current mouse position.
    */
   void proxy_base::prepare_subject(context& ctx, point& /* p */)
   {
      prepare_subject(ctx);
   }

   /**
    * \brief
    *    Restores the subject after it has been used by the proxy.
    *
    *    This member function is called to restore the subject after it has
    *    been used by the proxy, preceded by a call to `prepare_subject`. It
    *    should be overridden in derived classes to provide specific
    *    functionality.
    *
    * \param ctx
    *    A constant reference to the context associated with this element,
    *    which includes the current view and canvas settings, and the bounds
    *    defining the active drawing area.
    */
   void proxy_base::restore_subject(context& /* ctx */)
   {
   }

   bool proxy_base::click(context const& ctx, mouse_button btn)
   {
      if (!ctx.enabled || !subject().is_enabled())
         return false;

      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx, btn.pos};
      return subject().click(sctx, btn);
   }

   void proxy_base::drag(context const& ctx, mouse_button btn)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx, btn.pos};
      subject().drag(sctx, btn);
   }

   bool proxy_base::key(context const& ctx, key_info k)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx};
      return subject().key(sctx, k);
   }

   bool proxy_base::hotkey(context const& ctx, key_info k)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx};
      return subject().hotkey(sctx, k);
   }

   bool proxy_base::text(context const& ctx, text_info info)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx};
      return subject().text(sctx, info);
   }

   bool proxy_base::cursor(context const& ctx, point p, cursor_tracking status)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx, p};
      return subject().cursor(sctx, p, status);
   }

   bool proxy_base::scroll(context const& ctx, point dir, point p)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      subject_scope scope{*this, sctx, p};
      return subject().scroll(sctx, dir, p);
   }

   void proxy_base::enable(bool state)
   {
      subject().enable(state);
   }

   bool proxy_base::is_enabled() const
   {
      return subject().is_enabled();
   }

   bool proxy_base::wants_focus() const
   {
      return subject().wants_focus();
   }

   void proxy_base::begin_focus(focus_request req)
   {
      return subject().begin_focus(req);
   }

   bool proxy_base::end_focus()
   {
      return subject().end_focus();
   }

   element const* proxy_base::focus() const
   {
      return subject().focus();
   }

   element* proxy_base::focus()
   {
      return subject().focus();
   }

   bool proxy_base::wants_control() const
   {
      return subject().wants_control();
   }

   void proxy_base::track_drop(context const& ctx, drop_info const& info, cursor_tracking status)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      auto save = info.where;
      subject_scope scope{*this, sctx, info.where};
      subject().track_drop(sctx, info, status);
      info.where = save;
   }

   bool proxy_base::drop(context const& ctx, drop_info const& info)
   {
      context sctx {ctx, &subject(), ctx.bounds};
      auto save = info.where;
      subject_scope scope{*this, sctx, info.where};
      auto r = subject().drop(sctx, info);
      info.where = save;
      return r;
   }

   mime_types proxy_base::drop_types() const
   {
      return subject().drop_types();
   }

   std::string proxy_base::class_name() const
   {
      return "proxy";
   }
}
