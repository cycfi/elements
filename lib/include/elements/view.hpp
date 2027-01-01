/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#if !defined(ELEMENTS_VIEW_AUGUST_15_2016)
#define ELEMENTS_VIEW_AUGUST_15_2016

#include <infra/support.hpp>
#include <elements/base_view.hpp>
#include <artist/rect.hpp>
#include <artist/canvas.hpp>
#include <elements/element/layer.hpp>
#include <elements/element/size.hpp>
#include <elements/element/indirect.hpp>
#include <elements/support/context.hpp>
#include <elements/model.hpp>

#include <asio.hpp>
#include <memory>
#include <unordered_map>
#include <chrono>
#include <functional>
#include <stack>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace cycfi::elements
{
   class context;
   class window;
   class idle_tasks;

   class view : public base_view
   {
   public:
                              view(extent size_);
                              view(host_view_handle h);
#if defined(ELEMENTS_HOST_UI_LIBRARY_X11)
                              view(unsigned long parent);
#endif
                              view(window& win);
                              ~view();

      void                    draw(canvas& cnv) override;
      void                    click(mouse_button btn) override;
      void                    drag(mouse_button btn) override;
      void                    cursor(point p, cursor_tracking status) override;
      void                    scroll(point dir, point p) override;
      bool                    key(key_info const& k) override;
      bool                    text(text_info const& info) override;
      void                    composition(composition_info const& info) override;
      void                    begin_focus() override;
      void                    end_focus() override;
      void                    relinquish_focus();
      void                    track_drop(drop_info const& info, cursor_tracking status) override;
      bool                    drop(drop_info const& info) override;
      void                    poll() override;

      void                    layout();
      void                    layout(element& element);
      float                   scale() const;
      void                    scale(float val);

      void                    refresh() override;
      void                    refresh(rect area) override;
      void                    refresh(context const& ctx, rect area);
      void                    refresh(element& element, int outward = 0);
      void                    refresh(context const& ctx, int outward = 0);

      void                    on_open(extent size_, float scale) override;
      void                    on_size_change(extent size_) override;
      void                    on_scale_change(float scale) override;
      void                    on_close() override;

      // A pair of functions that undo and redo a change. Each returns
      // false if the change no longer applies, its element or part gone:
      // the view then drops it and goes on to the next.
      struct undo_redo_task
      {
         std::function<bool()> undo;
         std::function<bool()> redo;
      };

      void                    add_undo(undo_redo_task t);
      bool                    has_undo();
      bool                    has_redo();
      bool                    undo();
      bool                    redo();

      using content_type = layer_composite;
      using layers_type = layer_composite::container_type;
      using scaled_content = scale_element<indirect<reference<layer_composite>>>;

      scaled_content&         main_element()         { return _main_element; }
      scaled_content const&   main_element() const   { return _main_element; }

      content_type&           content();
      content_type const&     content() const;
      void                    content(std::initializer_list<element_ptr> list);

                              template <typename... E>
      void                    content(E&&... elements);

      using layers_vector = std::vector<element_ptr>;

      void                    add(element_ptr e, bool focus = true);
      void                    remove(element_ptr e);
      void                    move_to_front(element_ptr e);
      void                    move_to_back(element_ptr e);
      bool                    is_open(element_ptr e);
      layers_vector const&    layers() const;

      view_limits             limits() const;
      mouse_button            current_button() const;

      using change_limits_function = std::function<void(view_limits limits_)>;
      change_limits_function on_change_limits;

      // The proportion, width to height, the content asks the window to
      // keep while it is resized (a fit does); 0 when there is none.
      float                   aspect_ratio() const { return _aspect_ratio; }
      void                    aspect_ratio(float ratio);

      using change_aspect_ratio_function = std::function<void(float ratio)>;
      change_aspect_ratio_function on_change_aspect_ratio;

      using io_context = asio::io_context;
      io_context&             io();


      using steady_timer_ptr = std::shared_ptr<asio::steady_timer>;

                              template <typename T, typename F>
      steady_timer_ptr        post(T duration, F f);

                              template <typename F>
      void                    post(F f);

      using tracking = element::tracking;

      using track_function = std::function<void(element& e, tracking state)>;
      track_function on_tracking = [](element& /* e */, tracking /* state */) {};

      void                    manage_on_tracking(element& e, tracking state);

      using context_function = element::context_function;
      void                    in_context_do(element& e, context_function f);

      /**
       * \brief
       *    The links between this view's controls and the application's
       *    models. They live as long as the view does, and leave the
       *    models when it goes. See `model_binder`.
       */
      model_binder&           bindings() { return _bindings; }

   private:

      scaled_content          make_scaled_content() { return elements::scale(1.0, link(_content)); }

      layer_composite         _content;
      scaled_content          _main_element;

      std::shared_ptr<void>   _scratch;   // a canvas to measure with (view.cpp)

      void                    set_limits();
      void                    update_drop_types();
      void                    update_hotkeys();
      void                    refresh_pending();

      // The focus held when a mouse button went down: each composite on
      // the path and its focused child. A layer opened by that click
      // gives the focus back to it when it closes, not to whatever the
      // click moved the focus to (a menu bar's title, for instance).
      using focus_path = std::vector<std::pair<composite_base*, int>>;
      focus_path              current_focus_path();
      void                    save_click_focus();

      std::optional<focus_path> _click_focus;

      // Elements to refresh, gathered until the next poll, so that a
      // burst of them (every control of a preset, loaded at once) costs
      // one refresh rather than a search of the tree for each. See
      // refresh_pending.
      using pending_refresh = element::refresh_target;
      std::vector<pending_refresh>
                              _pending;
      std::mutex              _pending_mutex;

      rect                    _current_bounds;
      std::optional<mime_types> _drop_types;   // as told to the host
      view_limits             _current_limits = {{0, 0}, { full_extent, full_extent}};
      float                   _aspect_ratio = 0;
      mouse_button            _current_button;
      bool                    _is_focus = false;
      uint32_t                _high_surrogate = 0;    // a UTF-16 pair's first half

      using undo_stack_type = std::stack<undo_redo_task>;
      undo_stack_type         _undo_stack;
      undo_stack_type         _redo_stack;

      io_context              _io;
      asio::executor_work_guard<io_context::executor_type>        _work;

      // What post(duration, f) is to run, and when: a heap, earliest
      // first. See run_due in view.cpp.
      std::vector<std::pair<
         std::chrono::steady_clock::time_point
       , std::shared_ptr<std::function<void()>>
      >>                      _timed;
      std::mutex              _timed_mutex;

      using time_point = std::chrono::steady_clock::time_point;
      using tracking_map = std::map<element*, time_point>;

      tracking_map            _tracking;

      // Last, so it is destroyed first: the controls it refers to are
      // still there as it disconnects, and so are the models, which must
      // outlive the view.
      model_binder            _bindings{[this](element& e) { refresh(e); }};
   };

   ////////////////////////////////////////////////////////////////////////////
   // Inlines
   ////////////////////////////////////////////////////////////////////////////

   // The functions below are declared in context.hpp. They are defined here due
   // to the forward declaration of `view` in the header file, preventing direct
   // access to the actual `view` class. These functions are explicitly marked
   // for forced inlining using CYCFI_FORCE_INLINE (defined in infra/support.hpp).
   //
   // If you encounter an undefined reference to any of these functions during
   // the linking phase, it indicates the necessity to include
   // <elements/view.hpp> in the .hpp or .cpp file of the calling code.

   // declared in context.hpp
   CYCFI_FORCE_INLINE point cursor_pos(view const& v)
   {
      return v.cursor_pos();
   }

   // declared in context.hpp
   CYCFI_FORCE_INLINE rect view_bounds(view const& v)
   {
      auto size = v.size();
      return rect{0, 0, size.x, size.y};
   }

   inline rect basic_context::visible_bounds() const
   {
      return artist::intersection(view_bounds(), canvas.clip_extent());
   }

   inline bool view::has_undo()
   {
      return !_undo_stack.empty();
   }

   inline bool  view::has_redo()
   {
      return !_redo_stack.empty();
   }

   inline view::content_type& view::content()
   {
      return _content;
   }

   inline view::content_type const& view::content() const
   {
      return _content;
   }

   inline void view::content(std::initializer_list<element_ptr> list)
   {
      _content.end_focus();
      _content = list;
      std::reverse(_content.begin(), _content.end());
      layout();
   }

   namespace detail
   {
      template <typename E>
      inline element_ptr add_element(E&& e)
      {
         return share(std::forward<E>(e));
      }

      template <typename E>
      inline std::shared_ptr<E> add_element(std::shared_ptr<E> ep)
      {
         return ep;
      }
   }

   template <typename... E>
   inline void view::content(E&&... elements)
   {
      _content.end_focus();
      _content = {detail::add_element(std::forward<E>(elements))...};
      std::reverse(_content.begin(), _content.end());
      layout();
   }

   inline void view::add(element_ptr e, bool focus_top)
   {
      // We'll defer this call just to be safe, to give the trigger that
      // initiated this call (e.g. button on_click) a chance to return.
      if (e)
      {
         post(
            [e, this, focus_top]
            {
               // Already one of the layers, even if added since this was
               // posted: leave it.
               if (std::find(_content.begin(), _content.end(), e) != _content.end())
                  return;

               auto wants_focus = focus_top && e->wants_focus();
               // End the current focus if the new element wants to be the focus.
               if (wants_focus)
               {
                  end_focus();
                  save_click_focus();
               }

               // Add the new element to the top and lay it out
               _content.push_back(e);
               layout(*e);

               // Make the new element the new focus if it wants to.
               if (wants_focus)
               {
                  // Restore previous focus or make the top most layer the focus
                  auto req = focus_top?
                     element::focus_request::from_top :
                     element::focus_request::restore_previous
                     ;

                  _main_element.begin_focus(req);
                  refresh();
                  _is_focus = _main_element.focus();
               }
            }
         );
      }
   }

   inline void view::remove(element_ptr e)
   {
      // We want to dismiss the element, but we can't do it immediately
      // because we need to retain the trigger that initiated this call (e.g.
      // button on_click), otherwise there's nothing to return to. So, we
      // post a function that is called at idle time.
      if (e)
      {
         post(
            [e, this]
            {
               auto i = std::find(_content.begin(), _content.end(), e);
               if (i != _content.end())
               {
                  // Relinquish the focus if the element to be removed is
                  // the current focus
                  auto ix = i - _content.begin();
                  bool const had_focus = _content.focus_index() == ix;
                  if (had_focus)
                     relinquish_focus();

                  // Remove the element. The layers above it move down one,
                  // and the indices that point at them with them.
                  _content.erase(i);
                  _content.erased(int(ix));

                  // Lay it out
                  layout();

                  // The focus it had goes to the top-most layer that takes
                  // one, a menu under a submenu for instance, which then
                  // has it where it was.
                  if (had_focus)
                  {
                     for (auto j = int(_content.size()) - 1; j >= 0; --j)
                     {
                        if (_content.at(j).wants_focus())
                        {
                           _content.focus(j);
                           break;
                        }
                     }
                  }
                  _main_element.begin_focus(
                     element::focus_request::restore_previous);
                  refresh();
                  _is_focus = _main_element.focus();
               }
            }
         );
      }
   }

   inline bool view::is_open(element_ptr e)
   {
      auto i = std::find(_content.begin(), _content.end(), e);
      return i != _content.end();
   }

   inline void view::move_to_front(element_ptr e)
   {
      if (e && !_content.empty() && _content.back() != e)
      {
         post(
            [e, this]
            {
               auto i = std::find(_content.begin(), _content.end(), e);
               if (i != _content.end())
               {
                  end_focus();
                  std::rotate(i, i+1, _content.end());
                  _content.reset();
                  layout();
                  begin_focus();
               }
            }
         );
      }
   }

   inline void view::move_to_back(element_ptr e)
   {
      if (e && !_content.empty() && _content.front() != e)
      {
         post(
            [e, this]
            {
               auto i = std::find(_content.begin(), _content.end(), e);
               if (i != _content.end())
               {
                  end_focus();
                  std::rotate(_content.begin(), i, i+1);
                  _content.reset();
                  layout();
                  begin_focus();
               }
            }
         );
      }
   }

   inline view::layers_vector const& view::layers() const
   {
      return _content;
   }

   inline view_limits view::limits() const
   {
      return _current_limits;
   }

   inline view::io_context& view::io()
   {
      return _io;
   }

   inline mouse_button view::current_button() const
   {
      return _current_button;
   }

   // f runs once: when its timer is done, or when it is due, whichever
   // comes first (see run_due and alarm in view.cpp). It does not if the
   // timer is cancelled or set again before then.
   template <typename T, typename F>
   inline view::steady_timer_ptr view::post(T duration, F f)
   {
      auto timer = std::make_shared<asio::steady_timer>(_io);
      timer->expires_after(duration);
      auto t = std::make_shared<std::function<void()>>(std::move(f));
      timer->async_wait(
         [timer, t](auto const& err)
         {
            auto f_ = std::move(*t);
            *t = nullptr;
            if (!err && f_)
               f_();
         }
      );
      {
         std::lock_guard<std::mutex> lock{_timed_mutex};
         _timed.emplace_back(timer->expiry(), t);
         std::push_heap(_timed.begin(), _timed.end()
          , [](auto const& a, auto const& b) { return a.first > b.first; });
      }
      poll_asap();                  // to set the alarm (see view::poll)

      return timer;
   }

   template <typename F>
   inline void view::post(F f)
   {
      asio::post(_io, f);
      poll_asap();
   }
}

#endif
