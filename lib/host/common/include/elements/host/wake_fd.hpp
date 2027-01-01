/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   What the Linux hosts poll a view with when it asks (base_view::
   poll_asap): an eventfd, readable once woken from any thread, that the
   host's loop watches with its display. Wakes before it is cleared come
   to one.
=============================================================================*/
#if !defined(ELEMENTS_HOST_WAKE_FD_JANUARY_1_2027)
#define ELEMENTS_HOST_WAKE_FD_JANUARY_1_2027

#include <cstdint>
#include <sys/eventfd.h>
#include <unistd.h>

namespace cycfi::elements::linux_host
{
   class wake_fd
   {
   public:

                     wake_fd();
                     ~wake_fd();
                     wake_fd(wake_fd const&) = delete;
      wake_fd&       operator=(wake_fd const&) = delete;

      int            fd() const { return _fd; }
      void           wake();
      void           clear();

   private:

      int            _fd;
   };

   inline wake_fd::wake_fd()
    : _fd{eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)}
   {}

   inline wake_fd::~wake_fd()
   {
      if (_fd >= 0)
         close(_fd);
   }

   inline void wake_fd::wake()
   {
      std::uint64_t const one = 1;
      [[maybe_unused]] auto n = write(_fd, &one, sizeof one);
   }

   inline void wake_fd::clear()
   {
      std::uint64_t n;
      [[maybe_unused]] auto r = read(_fd, &n, sizeof n);
   }
}

#endif
