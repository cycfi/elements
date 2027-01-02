/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#include <elements/view.hpp>
#include <elements/window.hpp>
#include <elements/support/context.hpp>
#include <elements/support/log.hpp>
#include <elements/support/trace.hpp>
#include <elements/element/traversal.hpp>
#include <elements/element/text.hpp>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#if defined(__APPLE__)
# include <dispatch/dispatch.h>
#elif defined(_WIN32)
# ifndef NOMINMAX
#  define NOMINMAX
# endif
# ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
# endif
# include <windows.h>
# ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#  define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
# endif
#endif

namespace cycfi::elements
{
   using artist::image;
   using artist::offscreen_image;

   namespace
   {
      // The next composite down a focus path from e: e itself, or the
      // subject of the proxies and links that wrap it.
      composite_base* next_composite(element* e)
      {
         while (e)
         {
            if (auto* i = dynamic_cast<indirect_base*>(e))
               e = &i->get();
            else if (auto* c = dynamic_cast<composite_base*>(e))
               return c;
            else if (auto* p = dynamic_cast<proxy_base*>(e))
               e = &p->subject();
            else
               return nullptr;
         }
         return nullptr;
      }

      using clock = std::chrono::steady_clock;

      // Wakes a view (its poll_asap) when its next timed task is due, for
      // view::poll to run it (see run_due): one for the process, set by
      // each view as it polls. It waits as finely as each system allows:
      // with a strict dispatch timer on the Mac, where others are let slip
      // a millisecond or two, and a high resolution waitable timer on
      // Windows, where a plain wait ends on the 15.6 ms timer tick.
      class alarm
      {
      public:

         static alarm&        get();

         // Wake v by when; time_point::max() for never.
         void                 set(
                                 view const* v, clock::time_point when
                               , std::function<void()> const& wake);
         void                 remove(view const* v);

      private:

                              alarm();
                              ~alarm();

         struct entry
         {
            view const*             v;
            clock::time_point       when;
            std::function<void()>   wake;
         };

         void                 fire();
         void                 arm(clock::time_point when);

         std::mutex           _mutex;
         std::vector<entry>   _entries;
         clock::time_point    _armed = clock::time_point::max();

#if defined(__APPLE__)
         dispatch_source_t    _timer;
#elif defined(_WIN32)
         static void CALLBACK on_timer(
            PTP_CALLBACK_INSTANCE, void* self, PTP_WAIT, TP_WAIT_RESULT);

         HANDLE               _timer = nullptr;
         PTP_WAIT             _wait = nullptr;
#else
         void                 run();

         std::condition_variable _changed;
         bool                 _stop = false;
         std::thread          _thread;
#endif
      };

      alarm& alarm::get()
      {
         static alarm the_alarm;
         return the_alarm;
      }

      void alarm::set(
         view const* v, clock::time_point when
       , std::function<void()> const& wake)
      {
         std::lock_guard<std::mutex> lock{_mutex};
         auto i = std::find_if(_entries.begin(), _entries.end()
          , [v](auto const& e) { return e.v == v; });
         if (when == clock::time_point::max())
         {
            if (i != _entries.end())
               _entries.erase(i);
            return;
         }
         if (i == _entries.end())
            _entries.push_back({v, when, wake});
         else
            i->when = when;
         if (when < _armed)
            arm(when);
      }

      void alarm::remove(view const* v)
      {
         set(v, clock::time_point::max(), {});
      }

      // With the lock held: wakes the views due, and is set for the next.
      // A view is woken with the lock held, so it is not gone while it is.
      void alarm::fire()
      {
         auto const now = clock::now();
         auto next = clock::time_point::max();
         for (auto i = _entries.begin(); i != _entries.end(); /**/)
         {
            if (i->when <= now)
            {
               i->wake();
               i = _entries.erase(i);
            }
            else
            {
               next = std::min(next, i->when);
               ++i;
            }
         }
         _armed = clock::time_point::max();
         if (next != clock::time_point::max())
            arm(next);
      }

#if defined(__APPLE__)
      alarm::alarm()
      {
         _timer = dispatch_source_create(
            DISPATCH_SOURCE_TYPE_TIMER, 0, DISPATCH_TIMER_STRICT
          , dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0));
         dispatch_set_context(_timer, this);
         dispatch_source_set_event_handler_f(_timer,
            [](void* self)
            {
               auto& a = *static_cast<alarm*>(self);
               std::lock_guard<std::mutex> lock{a._mutex};
               a.fire();
            }
         );
         dispatch_resume(_timer);
      }

      alarm::~alarm()
      {
         dispatch_source_cancel(_timer);
      }

      void alarm::arm(clock::time_point when)
      {
         using namespace std::chrono;
         _armed = when;
         auto const wait = std::max(when - clock::now(), clock::duration{});
         dispatch_source_set_timer(_timer
          , dispatch_time(DISPATCH_TIME_NOW
             , duration_cast<nanoseconds>(wait).count())
          , DISPATCH_TIME_FOREVER, 0);
      }

#elif defined(_WIN32)
      alarm::alarm()
      {
         _timer = CreateWaitableTimerExW(nullptr, nullptr
          , CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
         if (!_timer)   // before Windows 10 1803: on the timer tick
            _timer = CreateWaitableTimerExW(
               nullptr, nullptr, 0, TIMER_ALL_ACCESS);
         _wait = CreateThreadpoolWait(&alarm::on_timer, this, nullptr);
      }

      // Waits for a wake in flight, so none comes after.
      alarm::~alarm()
      {
         SetThreadpoolWait(_wait, nullptr, nullptr);
         WaitForThreadpoolWaitCallbacks(_wait, TRUE);
         CloseThreadpoolWait(_wait);
         CloseHandle(_timer);
      }

      void CALLBACK alarm::on_timer(
         PTP_CALLBACK_INSTANCE, void* self, PTP_WAIT, TP_WAIT_RESULT)
      {
         auto& a = *static_cast<alarm*>(self);
         std::lock_guard<std::mutex> lock{a._mutex};
         a.fire();
      }

      // Set relative to now, in 100 ns units, negative; at least one, as
      // zero is taken for no wait at all.
      void alarm::arm(clock::time_point when)
      {
         using ticks =
            std::chrono::duration<long long, std::ratio<1, 10'000'000>>;
         _armed = when;
         auto const wait =
            std::chrono::duration_cast<ticks>(when - clock::now()).count();
         LARGE_INTEGER due;
         due.QuadPart = -std::max(wait, 1LL);
         SetWaitableTimerEx(_timer, &due, 0, nullptr, nullptr, nullptr, 0);
         SetThreadpoolWait(_wait, _timer, nullptr);
      }

#else
      alarm::alarm()
       : _thread{[this] { run(); }}
      {}

      alarm::~alarm()
      {
         {
            std::lock_guard<std::mutex> lock{_mutex};
            _stop = true;
         }
         _changed.notify_one();
         _thread.join();
      }

      void alarm::run()
      {
         std::unique_lock<std::mutex> lock{_mutex};
         while (!_stop)
         {
            if (_armed == clock::time_point::max())
               _changed.wait(lock);
            else if (_changed.wait_until(lock, _armed)
               == std::cv_status::timeout)
               fire();
         }
      }

      void alarm::arm(clock::time_point when)
      {
         _armed = when;
         _changed.notify_one();
      }
#endif
   }

   namespace
   {
      // A canvas to measure with, for what is done outside a draw: one
      // small offscreen image kept with the view (its _scratch), as making
      // one costs far more than the work it is made for.
      struct scratch
      {
         image                   img{1, 1};
         offscreen_image         offscr{img};
         artist::affine_transform initial;
         bool                    busy = false;
      };

      // Call f with a canvas on the kept offscreen image. A call from
      // within f, or one that finds the last canvas left its transform
      // changed, gets an image of its own instead.
      template <typename F>
      void scratch_canvas(std::shared_ptr<void>& kept_, F&& f)
      {
         bool const fresh = !kept_;
         if (fresh)
            kept_ = std::make_shared<scratch>();

         auto& kept = *static_cast<scratch*>(kept_.get());
         if (!kept.busy)
         {
            canvas cnv{kept.offscr.context()};
            if (fresh)
               kept.initial = cnv.transform();
            if (cnv.transform() == kept.initial)
            {
               kept.busy = true;
               struct release
               {
                  ~release() { busy = false; }
                  bool& busy;
               };
               release on_exit{kept.busy};
               f(cnv);
               return;
            }
         }

         image img{1, 1};
         offscreen_image offscr{img};
         canvas cnv{offscr.context()};
         f(cnv);
      }
   }

   view::view(extent size_)
    : base_view(size_)
    , _main_element(make_scaled_content())
    , _work(asio::make_work_guard(_io))
   {}

   view::view(host_view_handle h)
    : base_view(h)
    , _main_element(make_scaled_content())
    , _work(asio::make_work_guard(_io))
   {}

#if defined(ELEMENTS_HOST_UI_LIBRARY_X11)
   view::view(unsigned long parent)
    : base_view(parent)
    , _main_element(make_scaled_content())
    , _work(asio::make_work_guard(_io))
   {}
#endif

   view::view(window& win)
    : base_view(win.host())
    , _main_element(make_scaled_content())
    , _work(asio::make_work_guard(_io))
   {
      on_change_limits = [&win](view_limits limits_)
      {
         win.limits(limits_);
      };
      on_change_aspect_ratio = [&win](float ratio)
      {
         win.aspect_ratio(ratio);
      };
      win.limits(_current_limits);
   }

   view::~view()
   {
      alarm::get().remove(this);
      _io.stop();
   }

   void view::set_limits()
   {
      if (_content.empty())
         return;

      scratch_canvas(_scratch,
         [this](canvas& cnv)
         {
            // Update the limits and constrain the window size to the limits
            basic_context bctx{*this, cnv};
            auto limits_ = _main_element.limits(bctx);
            if (limits_.min != _current_limits.min
               || limits_.max != _current_limits.max)
            {
               _current_limits = limits_;
               if (on_change_limits)
                  on_change_limits(limits_);
            }
         }
      );
   }

   void view::draw(canvas& cnv)
   {
      if (_content.empty())
         return;

      auto size_ = size();
      rect subj_bounds = {0, 0, size_.x, size_.y};
      context ctx{*this, cnv, &_main_element, subj_bounds};

      // Lay out the subject only if the window bounds change. Its limits
      // are worked out when it is given or laid out (see layout), not at
      // every draw: what changes an element's size calls layout.
      if (subj_bounds != _current_bounds)
      {
         _current_bounds = subj_bounds;
         _main_element.layout(ctx);
         update_drop_types();
         update_hotkeys();
      }

      // draw the subject
      _main_element.draw(ctx);
   }

   namespace
   {
      template <typename F, typename This>
      void with_context_do(
         F f, This& self, rect _current_bounds, std::shared_ptr<void>& kept)
      {
         scratch_canvas(kept,
            [&](canvas& cnv)
            {
               context ctx{self, cnv, &self.main_element(), _current_bounds};
               f(ctx, self.main_element());
            }
         );
      }
   }

   // Tell the host the MIME types the content takes drops of, when they
   // change. Asked when the content is set and laid out, not on every
   // draw: it is a walk of the whole element tree.
   void view::update_drop_types()
   {
      auto types = _main_element.drop_types();
      if (!_drop_types || types != *_drop_types)
      {
         _drop_types = types;
         accept_drop_types(types);
      }
   }

   // Ask the content which of its elements take hotkeys, when the content
   // is set or laid out: each container keeps its own.
   void view::update_hotkeys()
   {
      with_context_do(
         [](auto const& ctx, auto& _main_element)
         {
            _main_element.hotkey(ctx, hotkey_test);
         },
         *this, _current_bounds, _scratch
      );
   }

   void view::layout()
   {
      set_limits();
      update_drop_types();
      update_hotkeys();
      if (_current_bounds.is_empty())
         return;

      with_context_do(
         [](auto const& ctx, auto& _main_element) { _main_element.layout(ctx); },
         *this, _current_bounds, _scratch
      );

      refresh();
   }

   void view::layout(element& element)
   {
      set_limits();
      update_drop_types();
      update_hotkeys();
      if (_current_bounds.is_empty())
         return;

      with_context_do(
         [](auto const& ctx, auto& _main_element) { _main_element.layout(ctx); },
         *this, _current_bounds, _scratch
      );

      refresh(element);
   }

   float view::scale() const
   {
      return _main_element.scale();
   }

   void view::scale(float val)
   {
      _main_element.scale(val);
      set_limits();
      refresh();
   }

   void view::aspect_ratio(float ratio)
   {
      if (ratio == _aspect_ratio)
         return;
      _aspect_ratio = ratio;
      if (on_change_aspect_ratio)
         on_change_aspect_ratio(ratio);
   }

   void view::on_size_change(extent size_)
   {
      LOG_INFO(logger(log_cat::view),
         "on_size_change {}x{}", size_.x, size_.y);
   }

   void view::on_scale_change(float scale_)
   {
      LOG_INFO(logger(log_cat::view),
         "on_scale_change {}", scale_);
   }

   void view::on_open(extent size_, float scale)
   {
      LOG_INFO(logger(log_cat::view),
         "on_open {}x{} scale={}", size_.x, size_.y, scale);
   }

   void view::on_close()
   {
      LOG_INFO(logger(log_cat::view), "on_close");
   }

   void view::refresh()
   {
      // Allow refresh to be called from another thread
      post(
         [this]()
         {
            base_view::refresh();
         }
      );
   }

   void view::refresh(rect area)
   {
      // Allow refresh to be called from another thread
      post(
         [this, area]()
         {
            base_view::refresh(area);
         }
      );
   }

   void view::refresh(context const& ctx, rect area)
   {
      auto tl = ctx.canvas.user_to_device(area.top_left());
      auto br = ctx.canvas.user_to_device(area.bottom_right());
      refresh({tl.x, tl.y, br.x, br.y});
   }

   void view::refresh(element& element, int outward)
   {
      if (_current_bounds.is_empty())
         return;

      // Gathered, and refreshed together at the next poll. Refresh may
      // be called from another thread, hence the lock.
      bool first = false;
      {
         std::lock_guard<std::mutex> lock(_pending_mutex);
         first = _pending.empty();
         pending_refresh const entry{&element, outward};
         if (std::find(_pending.begin(), _pending.end(), entry)
            == _pending.end())
            _pending.push_back(entry);
      }
      if (first)
         post([this]() { refresh_pending(); });
   }

   // Refreshing an element searches the tree for it, so each search
   // costs as much as the tree is big. All the pending elements are found
   // in one walk instead, so a burst of them (the meters of a console,
   // every control of a preset) costs one search, and each is refreshed
   // where it is.
   void view::refresh_pending()
   {
      std::vector<pending_refresh> pending;
      {
         std::lock_guard<std::mutex> lock(_pending_mutex);
         pending.swap(_pending);
      }
      if (pending.empty())
         return;

      with_context_do(
         [&pending](auto const& ctx, auto& _main_element)
         {
            _main_element.refresh_each(ctx, pending);
         },
         *this, _current_bounds, _scratch
      );
   }

   void view::refresh(context const& ctx, int outward)
   {
      context const* ctx_ptr = &ctx;
      while (outward > 0 && ctx_ptr)
      {
         --outward;
         ctx_ptr = ctx_ptr->parent;
      }
      if (ctx_ptr)
      {
         auto tl = ctx.canvas.user_to_device(ctx_ptr->bounds.top_left());
         auto br = ctx.canvas.user_to_device(ctx_ptr->bounds.bottom_right());
         refresh({tl.x, tl.y, br.x, br.y});
      }
   }

   void view::click(mouse_button btn)
   {
      _current_button = btn;
      if (_content.empty())
         return;

      trace_new_gesture("click");
      if (btn.down)
         _click_focus = current_focus_path();

      bool handled = false;
      with_context_do(
         [btn, this, &handled](auto const& ctx, auto& _main_element)
         {
            handled = _main_element.click(ctx, btn);
            if (handled)
               _is_focus = _main_element.focus();
            else if (btn.down)
               elements::relinquish_focus(_content, ctx);
            refresh(_main_element);
         },
         *this, _current_bounds, _scratch
      );

      // A layer this click opens is added after it returns (see add), so
      // the focus it held is kept until then.
      if (!btn.down)
         post([this]{ _click_focus.reset(); });
      LOG_DEBUG(logger(log_cat::input),
         "click {},{} btn={} down={} clicks={} handled={}",
         btn.pos.x, btn.pos.y, int(btn.state), btn.down, btn.num_clicks, handled);
   }

   view::focus_path view::current_focus_path()
   {
      focus_path path;
      composite_base* c = &_content;
      while (c && c->_focus != -1 && c->_focus < int(c->size()))
      {
         path.emplace_back(c, c->_focus);
         c = next_composite(&c->at(c->_focus));
      }
      return path;
   }

   // Called by add once the focus has ended: the composites on the path
   // held when the button went down remember it, so the focus goes back
   // there when the new layer closes. Every link is checked against the
   // tree as it is now; if one has gone, the focus is left as it ended.
   void view::save_click_focus()
   {
      if (!_click_focus)
         return;
      auto path = std::move(*_click_focus);
      _click_focus.reset();

      composite_base* c = &_content;
      for (auto [pc, ix] : path)
      {
         if (pc != c || ix >= int(c->size()))
            return;
         c = next_composite(&c->at(ix));
      }

      if (path.empty())
      {
         // Nothing had the focus: forget what the click gave it to.
         for (c = &_content; c && c->_saved_focus != -1;)
         {
            auto ix = std::exchange(c->_saved_focus, -1);
            c = ix < int(c->size())? next_composite(&c->at(ix)) : nullptr;
         }
         return;
      }

      for (auto [pc, ix] : path)
         pc->_saved_focus = ix;
   }

   void view::drag(mouse_button btn)
   {
      _current_button = btn;
      if (_content.empty())
         return;

      trace_new_gesture("drag");
      with_context_do(
         [btn](auto const& ctx, auto& _main_element)
         {
            _main_element.drag(ctx, btn);
         },
         *this, _current_bounds, _scratch
      );
   }

   void view::cursor(point p, cursor_tracking status)
   {
      if (_content.empty())
         return;

      with_context_do(
         [p, status](auto const& ctx, auto& _main_element)
         {
            if (!_main_element.cursor(ctx, p, status))
               set_cursor(cursor_type::arrow);
         },
         *this, _current_bounds, _scratch
      );
   }

   void view::scroll(point dir, point p)
   {
      if (_content.empty())
         return;

      with_context_do(
         [dir, p](auto const& ctx, auto& _main_element)
         {
            _main_element.scroll(ctx, dir, p);
         },
         *this, _current_bounds, _scratch
      );
      LOG_DEBUG(logger(log_cat::input),
         "scroll dir={},{} pos={},{}", dir.x, dir.y, p.x, p.y);
   }

   bool view::key(key_info const& k)
   {
      if (_content.empty())
         return false;

      bool handled = false;
      with_context_do(
         [k, &handled](auto const& ctx, auto& _main_element)
         {
            handled = _main_element.key(ctx, k);

            // A press the focus did not take may be a hotkey.
            if (!handled
               && (k.action == key_action::press || k.action == key_action::repeat))
               handled = _main_element.hotkey(ctx, k);
         },
         *this, _current_bounds, _scratch
      );
      LOG_DEBUG(logger(log_cat::input),
         "key code={} action={} handled={}",
         int(k.key), int(k.action), handled);
      return handled;
   }

   bool view::text(text_info const& info_)
   {
      if (_content.empty())
         return false;

      // A host that hands over UTF-16, as Windows does with WM_CHAR, sends a
      // character outside the basic plane as two surrogates. Join them into
      // one character; drop a half that has no partner.
      auto info = info_;
      auto cp = info.codepoint;
      if (cp >= 0xD800 && cp <= 0xDBFF)
      {
         _high_surrogate = cp;
         return true;
      }
      if (cp >= 0xDC00 && cp <= 0xDFFF)
      {
         auto high = _high_surrogate;
         _high_surrogate = 0;
         if (high == 0)
            return true;
         info.codepoint = 0x10000 + ((high - 0xD800) << 10) + (cp - 0xDC00);
      }
      else
      {
         _high_surrogate = 0;
      }

      bool handled = false;
      with_context_do(
         [info, &handled](auto const& ctx, auto& _main_element)
         {
            handled = _main_element.text(ctx, info);
         },
         *this, _current_bounds, _scratch
      );
      return handled;
   }

   // An input method's composition goes to the text box that has the
   // focus, if the focus is in one.
   void view::composition(composition_info const& info)
   {
      element* e = nullptr;
      composite_base* c = &_content;
      while (c && c->_focus != -1 && c->_focus < int(c->size()))
      {
         e = &c->at(c->_focus);
         c = next_composite(e);
      }
      if (auto* box = e? find_element<basic_text_box*>(e) : nullptr)
      {
         box->composition(info);
         refresh();
      }
   }

   void view::add_undo(undo_redo_task f)
   {
      _undo_stack.push(f);
      if (has_redo())
      {
         // clear the redo stack
         undo_stack_type empty{};
         _redo_stack.swap(empty);
      }
   }

   // A task that no longer applies is dropped, and the next one tried.
   bool view::undo()
   {
      while (has_undo())
      {
         auto t = _undo_stack.top();
         _undo_stack.pop();
         if (t.undo())
         {
            _redo_stack.push(t);
            return true;
         }
      }
      return false;
   }

   bool view::redo()
   {
      while (has_redo())
      {
         auto t = _redo_stack.top();
         _redo_stack.pop();
         if (t.redo())
         {
            _undo_stack.push(t);
            return true;
         }
      }
      return false;
   }

   void view::begin_focus()
   {
      if (_content.empty() || !_is_focus)
         return;

      _main_element.begin_focus(element::focus_request::restore_previous);
      refresh();
   }

   void view::end_focus()
   {
      if (_content.empty())
         return;

      _main_element.end_focus();
      refresh();
   }

   void view::relinquish_focus()
   {
      if (_content.focus_index() != -1)
      {
         with_context_do(
            [this](auto const& ctx, auto& /*_main_element*/)
            {
               ctx.element->in_context_do(ctx, _content,
                  [this](auto const& ctx)
                  {
                     elements::relinquish_focus(_content, ctx);
                  }
               );
            },
            *this, _current_bounds, _scratch
         );
      }
      _is_focus = false;
   }

   void view::track_drop(drop_info const& info, cursor_tracking status)
   {
      if (_content.empty())
         return;

      with_context_do(
         [info, status](auto const& ctx, auto& _main_element)
         {
            _main_element.track_drop(ctx, info, status);
         },
         *this, _current_bounds, _scratch
      );
   }

   bool view::drop(drop_info const& info)
   {
      if (_content.empty())
         return false;

      bool handled = false;
      with_context_do(
         [info, &handled](auto const& ctx, auto& _main_element)
         {
            handled = _main_element.drop(ctx, info);
         },
         *this, _current_bounds, _scratch
      );
      return handled;
   }

   namespace
   {
      using timed_entry = std::pair<
         std::chrono::steady_clock::time_point
       , std::shared_ptr<std::function<void()>>
      >;

      // Runs what post(duration, f) posted that is due: the alarm wakes
      // the view for it. Its timer may not have said so yet: asio finds a
      // timer done only as finely as the system's own waits, on Windows
      // the 15.6 ms timer tick. The timer's handler, run in the poll
      // before, drops a task whose timer was cancelled or set again.
      bool run_due(std::vector<timed_entry>& timed, std::mutex& mutex)
      {
         auto later = [](auto const& a, auto const& b)
         {
            return a.first > b.first;
         };

         std::vector<std::shared_ptr<std::function<void()>>> due;
         {
            std::lock_guard<std::mutex> lock{mutex};
            auto const now = std::chrono::steady_clock::now();
            while (!timed.empty() && timed.front().first <= now)
            {
               std::pop_heap(timed.begin(), timed.end(), later);
               due.push_back(std::move(timed.back().second));
               timed.pop_back();
            }
         }

         for (auto& task : due)
         {
            auto f = std::move(*task);
            *task = nullptr;
            if (f)
               f();
         }
         return !due.empty();
      }
   }

   void view::poll()
   {
      _io.poll();
      if (run_due(_timed, _timed_mutex))
         _io.poll();                // what the tasks run posted

      // Woken when the next is due.
      auto next = std::chrono::steady_clock::time_point::max();
      {
         std::lock_guard<std::mutex> lock{_timed_mutex};
         if (!_timed.empty())
            next = _timed.front().first;
      }
      alarm::get().set(this, next, [this] { poll_asap(); });
      if (!_tracking.empty())
      {
         for (auto it = _tracking.cbegin(); it != _tracking.cend(); /**/)
         {
            using namespace std::chrono_literals;
            auto now = std::chrono::steady_clock::now();
            if ((now - it->second) > 1s)
            {
               on_tracking(*it->first, tracking::end_tracking);
               _tracking.erase(it++);
            }
            else
            {
               ++it;
            }
         }
      }
   }

   void view::manage_on_tracking(element& e, tracking state)
   {
      // Simulate a begin_tracking if needed
      if (_tracking.find(&e) == _tracking.end() && state == tracking::while_tracking)
         on_tracking(e, tracking::begin_tracking);

      _tracking[&e] = std::chrono::steady_clock::now();
      on_tracking(e, state);

      if (state == tracking::end_tracking)
         _tracking.erase(&e);
   }

   void view::in_context_do(element& e, context_function f)
   {
      if (_content.empty())
         return;

      with_context_do(
         [&e, &f](auto const& ctx, auto& _main_element)
         {
            _main_element.in_context_do(ctx, e, f);
         },
         *this, _current_bounds, _scratch
      );
   }
}
