/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   poll_fd: what an event loop not the app's (a plugin host's) watches to
   poll the views when they ask. Only the X11 and Wayland hosts have one.
=============================================================================*/
#include "test_support.hpp"

using namespace cycfi::elements;

#if defined(ELEMENTS_HOST_UI_LIBRARY_X11) \
 || defined(ELEMENTS_HOST_UI_LIBRARY_WAYLAND)

#include <poll.h>
#include <thread>

namespace cycfi::elements
{
   void poll_views();
}

using cycfi::artist::rect;

namespace
{
   bool readable(int fd)
   {
      pollfd p{fd, POLLIN, 0};
      return ::poll(&p, 1, 0) == 1 && (p.revents & POLLIN);
   }

   // Polls until nothing asks to be polled again, as a window opening may.
   void settle(int fd)
   {
      for (int i = 0; i != 100 && readable(fd); ++i)
         poll_views();
   }
}

TEST_CASE("poll_fd: readable when a view asks to be polled", "[poll_fd]")
{
   int const fd = poll_fd();
   REQUIRE(fd >= 0);
   CHECK(poll_fd() == fd);

   window win{"", window::standard, rect{20, 20, 220, 220}};
   view view_(win);
   poll_views();
   settle(fd);
   REQUIRE(!readable(fd));

   // Posted from another thread, the task wakes the fd; polling the views
   // runs it and clears the fd.
   bool ran = false;
   std::thread{[&] { view_.post([&] { ran = true; }); }}.join();
   CHECK(readable(fd));

   poll_views();
   CHECK(ran);
   CHECK(!readable(fd));
}

#else

TEST_CASE("poll_fd: none where the host has no wake fd", "[poll_fd]")
{
   CHECK(poll_fd() == -1);
}

#endif
