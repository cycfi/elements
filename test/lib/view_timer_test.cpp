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
#include <cmath>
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
TEST_CASE("view timer: a task repeated every 10 ms keeps its period"
   , "[view_timer][timing]")
{
   // Each run posts the next, due a period after the one before it was
   // due, so lateness does not add up. The first half second is not
   // counted: an app starting up keeps its thread busy now and then. The
   // bounds are hypotheses: most runs (95%) within 1.5 ms of their time
   // (Windows' high resolution timer is itself up to 0.8 ms late), none
   // later than 5 ms (a hiccup of the machine, a third of Windows' 15.6
   // ms timer tick).
   constexpr auto period = 10ms;
   constexpr std::size_t warm_up = 50;
   constexpr std::size_t count = 200;

   test_loop l;
   std::vector<clock::time_point> ran, due;
   ran.reserve(count);
   due.reserve(count);

   clock::time_point deadline;
   std::size_t warmed_up = 0;
   std::function<void()> task =
      [&]
      {
         if (warmed_up == warm_up)
         {
            ran.push_back(clock::now());
            due.push_back(deadline);
         }
         else
         {
            ++warmed_up;
         }
         if (ran.size() == count)
         {
            l.finish();
            return;
         }
         deadline += period;
         l.v.post(deadline - clock::now(), task);
      };

   // Started from the loop, once it runs: an app takes a while to start.
   l.v.post(
      [&]
      {
         deadline = clock::now() + period;
         l.v.post(period, task);
      }
   );
   REQUIRE(l.run((warm_up + count) * period + 3s));

   std::vector<double> late, periods;
   for (std::size_t i = 0; i != count; ++i)
   {
      late.push_back(ms(ran[i] - due[i]).count());
      if (i)
         periods.push_back(ms(ran[i] - ran[i-1]).count());
   }
   auto const over_1ms = std::count_if(
      late.begin(), late.end(), [](double x) { return x > 1.0; });

   double sum = 0, sum2 = 0;
   for (auto p : periods)
   {
      sum += p;
      sum2 += p * p;
   }
   double const mean = sum / periods.size();
   double const spread = std::sqrt(sum2 / periods.size() - mean * mean);

   std::sort(late.begin(), late.end());
   double const median = late[late.size() / 2];
   double const late95 = late[late.size() * 95 / 100];
   double const worst = late.back();

   INFO("period mean " << mean << " ms, spread (sd) " << spread
      << " ms; lateness median " << median << " ms, 95% " << late95
      << " ms, worst " << worst << " ms, later than 1 ms: " << over_1ms
      << " of " << count);
   CHECK(std::abs(mean - 10.0) < 0.1);
   CHECK(late95 < 1.5);
   CHECK(worst < 5.0);
}
#endif
