/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   When a view runs the work it is given. What is posted to it runs soon,
   and a timer when it is due, closely enough for a task repeated every 10
   ms; what is given to its io context directly runs too, later. The
   period test is tagged [timing]: it measures the machine it runs on, so
   a loaded CI runner can skip it with "~[timing]".
=============================================================================*/
#include "test_support.hpp"
#include <elements/app.hpp>
#include <elements/window.hpp>
#include <elements/view.hpp>
#include <algorithm>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

using namespace cycfi::elements;
using namespace std::chrono_literals;

namespace
{
   using clock = std::chrono::steady_clock;
   using ms = std::chrono::duration<double, std::milli>;

   // A view on a bare window, and its event loop, run as an app runs it.
   struct test_loop
   {
#if !defined(ELEMENTS_HOST_UI_LIBRARY_GTK)
      app            a{"elements test"};
#endif
      window         win{"", window::bare, {0, 0, 100, 100}};
      view           v{win};
      bool           done = false;

      // Called from the view's thread when the test's work is done.
      void finish()
      {
         done = true;
#if !defined(ELEMENTS_HOST_UI_LIBRARY_GTK) \
   && !defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         a.stop();
#endif
      }

      // Runs the loop until finish is called or the time is up. Returns
      // whether finish was called.
      bool run(clock::duration limit)
      {
         auto const until = clock::now() + limit;
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
         // No loop: the view is polled here, as a host polls it.
         while (!done && clock::now() < until)
         {
            v.poll();
            std::this_thread::sleep_for(1ms);
         }
#elif defined(ELEMENTS_HOST_UI_LIBRARY_GTK)
         while (!done && clock::now() < until)
            g_main_context_iteration(nullptr, 1);
#else
         auto guard = v.post(limit, [this] { a.stop(); });
         a.run();
         guard->cancel();
         (void) until;
#endif
         return done;
      }
   };

   // Whether a caller outside the view can ask it to be polled.
   template <typename V>
   constexpr bool can_ask_poll =
      requires(V& v) { v.poll_asap(); };
}

TEST_CASE("view timer: asking for a poll is not public", "[view_timer]")
{
   // A view is polled when work is given to it: that is for the view to
   // ask, not its users.
   CHECK(!can_ask_poll<base_view>);
   CHECK(!can_ask_poll<view>);
}

TEST_CASE("view timer: work posted runs", "[view_timer]")
{
   test_loop l;
   l.v.post([&] { l.finish(); });
   CHECK(l.run(3s));
}

TEST_CASE("view timer: work posted from another thread runs", "[view_timer]")
{
   test_loop l;
   std::thread t{[&] { l.v.post([&] { l.finish(); }); }};
   bool const ran = l.run(3s);
   t.join();
   CHECK(ran);
}

TEST_CASE("view timer: a timer posted from another thread runs"
   , "[view_timer]")
{
   test_loop l;
   std::thread t{[&] { l.v.post(20ms, [&] { l.finish(); }); }};
   bool const ran = l.run(3s);
   t.join();
   CHECK(ran);
}

TEST_CASE("view timer: work given to the io context directly runs"
   , "[view_timer]")
{
   test_loop l;
   asio::post(l.v.io(), [&] { l.finish(); });
   CHECK(l.run(3s));
}

TEST_CASE("view timer: a timer of the io context's own runs", "[view_timer]")
{
   test_loop l;
   asio::steady_timer timer{l.v.io(), 20ms};
   timer.async_wait(
      [&](auto const& err)
      {
         if (!err)
            l.finish();
      }
   );
   CHECK(l.run(3s));
}

TEST_CASE("view timer: a timer post returns, set again, runs"
   , "[view_timer]")
{
   test_loop l;
   int runs = 0;
   auto timer = l.v.post(10ms, [&] { ++runs; });
   std::function<void(asio::error_code const&)> again =
      [&](asio::error_code const& err)
      {
         if (err)
            return;
         if (++runs == 3)
         {
            l.finish();
            return;
         }
         timer->expires_after(10ms);
         timer->async_wait(again);
      };
   l.v.post(15ms,
      [&]
      {
         timer->expires_after(10ms);
         timer->async_wait(again);
      }
   );
   CHECK(l.run(3s));
   CHECK(runs == 3);
}

// The timers below are cancelled at once: a timer cancelled once it is
// done runs all the same, and a loop starting up can take longer than a
// timer's time before it first polls.
TEST_CASE("view timer: a posted timer, cancelled, does not run"
   , "[view_timer]")
{
   test_loop l;
   bool ran = false;
   auto timer = l.v.post(20ms, [&] { ran = true; });
   timer->cancel();
   l.v.post(60ms, [&] { l.finish(); });
   CHECK(l.run(3s));
   CHECK(!ran);
}

TEST_CASE("view timer: a posted timer, set again, does not run"
   , "[view_timer]")
{
   // Setting a timer's time cancels what waits for it.
   test_loop l;
   bool ran = false;
   auto timer = l.v.post(20ms, [&] { ran = true; });
   timer->expires_after(10ms);
   l.v.post(60ms, [&] { l.finish(); });
   CHECK(l.run(3s));
   CHECK(!ran);
}

TEST_CASE("view timer: what a cancelled timer holds is let go"
   , "[view_timer]")
{
   test_loop l;
   auto held = std::make_shared<int>(0);
   std::weak_ptr<int> watch = held;
   auto timer = l.v.post(1s, [held] { ++*held; });
   held.reset();
   timer->cancel();
   l.v.post(30ms, [&] { l.finish(); });
   CHECK(l.run(3s));
   CHECK(watch.expired());
}

#if !defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
namespace
{
   double median(std::vector<double> x)
   {
      auto mid = x.begin() + x.size() / 2;
      std::nth_element(x.begin(), mid, x.end());
      return *mid;
   }

   // A task run `count` times, each run due a whole number of periods
   // from the first, the next one still ahead: a late run makes no other
   // late. Keeps when each was due, and when it ran.
   struct repeated_task
   {
      // From the loop, once it runs: an app takes a while to start.
      void start()
      {
         l.v.post(
            [this]
            {
               deadline = clock::now() + period;
               l.v.post(period, [this] { run(); });
            }
         );
      }

      void run()
      {
         auto const now = clock::now();
         ran.push_back(now);
         due.push_back(deadline);
         if (ran.size() == count)
         {
            l.finish();
            return;
         }
         deadline += period;
         while (deadline <= now)    // a period or more late: skip ahead
            deadline += period;
         l.v.post(deadline - clock::now(), [this] { run(); });
      }

      // How late each run was, in ms.
      std::vector<double> lateness() const
      {
         std::vector<double> r;
         for (std::size_t i = 0; i != ran.size(); ++i)
            r.push_back(ms(ran[i] - due[i]).count());
         return r;
      }

      test_loop&                       l;
      clock::duration                  period;
      std::size_t                      count;
      clock::time_point                deadline = {};
      std::vector<clock::time_point>   ran = {};
      std::vector<clock::time_point>   due = {};
   };
}

TEST_CASE("view timer: a task repeated every 10 ms keeps its period"
   , "[view_timer][timing]")
{
   // Checked: no run is early, the median run is less than median_bound
   // late, and the median of the last quarter of the runs is less than
   // drift_bound later than that of the first (no drift). Load makes some
   // runs late, not most: under heavy load (24 spin loops on 8 CPU
   // threads) the median of good runs reached 2.2 ms, while broken ones,
   // polled only by a host's 60 or 64 Hz safety net, start at 10 ms. The
   // 95% and the worst are reported, not checked.
   constexpr auto period = 10ms;
   constexpr double median_bound = 5.0;   // ms
   constexpr double drift_bound = 1.0;    // ms
   constexpr std::size_t count = 200;

   test_loop l;
   repeated_task task{l, period, count};
   task.ran.reserve(count);
   task.due.reserve(count);
   task.start();
   REQUIRE(l.run(count * period + 5s));

   auto late = task.lateness();
   auto const quarter = count / 4;
   double const all = median(late);
   double const first = median({late.begin(), late.begin() + quarter});
   double const last = median({late.end() - quarter, late.end()});
   auto const skipped = (task.due.back() - task.due.front()) / period
      - std::ptrdiff_t(count - 1);

   std::sort(late.begin(), late.end());
   INFO("lateness median " << all << " ms (first quarter " << first
      << ", last " << last << "), 95% " << late[count * 95 / 100]
      << " ms, worst " << late.back() << " ms, soonest " << late.front()
      << " ms; periods skipped " << skipped);
   CHECK(late.front() >= 0.0);
   CHECK(all < median_bound);
   CHECK(last - first < drift_bound);
}
#endif
