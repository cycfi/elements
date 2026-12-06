# Release notes

High-level, user-facing changes only. For the day-to-day detail, see
`docs/dev_log.md`.

## v1.1.0 (beta 1, on `develop`)

Built on Artist 1.1.0, whose shadows under rects, rounded rects and circles
are computed from the shape instead of blurred from its pixels: 5 to 80 times
faster to draw, depending on the backend. Panels, buttons and cards with
shadows get that for free.

APIs marked *(unstable)* are new in this release and may change in any
release until they mature.

### New

* **Fit** *(unstable)*. `fit` scales its subject uniformly to fill the view,
  keeping its proportion: lay a plugin editor out once, in a fixed size, and
  it scales with the window. The view's new `aspect_ratio` *(unstable)*
  asks the window to keep that proportion while it is resized, on macOS.
* **LEDs** *(unstable)*. `led(color, size)` is a round lamp that glows in its
  color when on and is dark in a dim version of it when off; a
  `receiver<bool>`, so a model can drive it.
* **Combo boxes** *(unstable)*. `combo_box(items, placeholder)` is an input
  box with a list of items behind a down arrow. Typing completes from the
  list.
* **Armed tooltips** *(unstable)*. A tooltip's `armed` turns it on and off;
  tooltips that share it are switched together, as by a help button.
* Two icons in the icon font: `question_circle_o` and `bypass`.

### Fixes

* `button_styler`'s `icon_color` is defined: calling it no longer fails to
  link. Contributed by Joshua Gilgallon (#467).
* A text box destroyed while its caret blink is pending no longer has the
  blink write to it. Contributed by Christopher Cook (#463).
* Removing a layer under the one with the focus keeps the focus where it
  was.
* The glow around a check box or radio button stays inside its bounds.
* Builds with quill 14, for the log.
* Fixes from the Clang analyzer and cppcheck.

## v1.0.2 (2026-10-27)

Built on Artist 1.0.2, whose Direct2D backend no longer gives every shadow a
window-sized offscreen bitmap. On Windows, where Direct2D is the default, an
app with shadowed panels and cards used to grow to hundreds of MB once its
window had been resized a few times.

## v1.0.1 (2026-10-18)

Fixes found by the sanitizer jobs and the other platforms right after 1.0.0,
built on Artist 1.0.1:

* GTK: a destroyed `window` now closes its GTK window instead of leaving it
  open (each one kept its GL context, and a long run ran out of memory), and
  an `app` keeps its own reference to the shared GTK application.
* GTK: a refresh with an unbounded area no longer reaches GTK as a negative
  width on x86.
* Windows x64: content with an unbounded minimum size no longer collapses its
  window to zero width.
* `button_styler_with_icon` no longer copies an uninitialized member.
* Docs: the nav's expand and collapse button; the README lists the
  documentation's pages.

## v1.0.0 (2026-10-18)

**The first versioned release, built on Artist 1.0.0.** Each platform uses its
native backend by default: Direct2D on Windows, Quartz 2D on macOS and Cairo on
Linux; build with `-DELEMENTS_SKIA=ON` for Skia, which comes as a prebuilt
bundle. Hosts for Cocoa, Win32, GTK, X11 and Wayland, and a headless host for
tests. The [documentation](https://cycfi.github.io/elements/elements/v1.0/index.html)
covers setup, design and every element.

## Before 1.0

**June 20, 2026:**
The `develop` branch is now a unified codebase built on the upgraded [Artist](https://github.com/cycfi/artist/tree/develop) backend, supporting **Skia, Quartz2D, and Cairo**, with HarfBuzz text shaping, Retina/HiDPI support, correct shadow rendering, and significant performance improvements across Linux, Windows, and macOS. Skia is the default backend on Windows/Linux and Quartz2D on macOS; build with `-DELEMENTS_CAIRO=ON` for the lightweight Cairo backend. Skia no longer needs a slow from-source build: prebuilt binaries are fetched automatically (see the [setup guide](https://cycfi.github.io/elements/elements/v1.0/setup.html)).

**2026:**
Following up on the March 2024 plan, the `artist_2026` branch delivers the completed Cairo backend port into the [Artist 2026](https://github.com/cycfi/artist/tree/artist_2026_dev) library. This is a major milestone: Cairo is now a first-class Artist backend alongside Skia and Quartz2D, with full feature parity and good performance across Linux, Windows, and macOS.

The new backend adds HarfBuzz text shaping for correct Unicode and OpenType layout, proper HiDPI/Retina support, and correct shadow rendering via a software Gaussian blur. On macOS, the Cairo-Quartz surface and CG font paths are used for hardware-accelerated rendering. Shadow rendering now uses a per-context bitmap cache so unchanged shadows are composited directly without re-running the blur, cutting shadow cost from ~80% of frame time to near zero.

The unification of backends is now well within reach.

**March 28, 2024:**
I decided to bring the Cairo-based backend of Elements back into the fold. It will be the master branch once again. The Skia backend version is still very much in active development, but it still needs a lot of testing and work, especially with the way Skia is integrated (more on that below). The APIs of elements with Skia and Cairo-based backends are essentially in sync right now. There are some necessary API changes, but I made sure, as best as I could, to apply deprecation warnings so as not to cause too much disruption when upgrading to the latest code.

The latest code that uses Cairo is in the `cairo_2024` branch. This will become the new master. The current master will become the `skia_2024` branch. I am now trying to avoid prebuilt libraries, as I find them too unwieldy to work with and difficult to maintain. The `cairo_2024` branch, for example, now uses `pkg-config`, which obviously requires a package manager that supports it, with integration with CMake. In my development work, I use VCPKG on Windows. I find that it only requires `pkgconf`, `cairo`, and `libwebp` to get the `cairo_2024` branch building. Installing Cairo already brings in the other dependencies.

Integrating Skia, on the other hand, is a mess! Currently, prebuilt binaries are automatically installed via CMake. But this strategy has proven to be VERY difficult to maintain. Windows, for example, requires binaries for x86-64 (forget 32-bit!) and arm64 in both debug and release modes, as well as Clang and MSVC! And the situation is fragile! For example, a prebuilt binary for VS 2022 may not necessarily link properly with prebuilt binary for VS 2019. And then multiply that with the OSes supported, and it becomes a combinatorial explosion nightmare! I intend to find a solution to this madness. One solution is to rely on VCPKG, as it is the only package manager that supports Skia on all platforms.

The longer-term plan is to complete the port of the Cairo backend into the Artist library, find a reasonable packaging solution for Skia, fix the instabilities of Elements on Wayland, and unify the `skia_2024` and `cairo_2024` (soon to be master) branches. The develop branch will cease to exist, BTW. Development will happen on feature branches, with frequent merges into the `master` branch.

**December 5, 2023:**
The master branch now contains the code base using the Artist library for 2D canvas
drawing (https://github.com/cycfi/artist).

For those who have not been following recently, the Artist 2D Canvas Library is an abstraction layer with an API
inspired by the HTML5 canvas API. The library presents a lean API modeled after the HTML Canvas 2D Context
specification. The API is a not-so-thin layer above various 2D platform-specific and cross-platform 2D
"backend" graphics libraries, such as Skia and Quartz-2D.

The artist library replaces the original cairo based  canvas implementation used by elements. The classic
cairo implementation is now in the `cairo_2023` branch. At this point, as long as you are using the examples
as a starting point and usage guide, code cairo_2023 is fully compatible with the artist based code, which
is now in the `master` branch.

**19 January 2021:** Added Child Windows to develop (will merge to master in due time). [See Example](https://bit.ly/3iLMJt2).

**25 September 2020:** Added [thumbwheels](https://github.com/cycfi/elements/issues/231).

**12 September 2020:** Linux [Artist 2D Canvas Library](https://github.com/cycfi/artist) port feature complete.

**10 September 2020:** Windows [Artist 2D Canvas Library](https://github.com/cycfi/artist) port feature complete.

**7 September 2020: MacOS** [Artist 2D Canvas Library](https://github.com/cycfi/artist) port feature complete.

**22 June 2020:** Removed dependency on Boost. This requires some API changes to the `app` with additional arguments. See examples.

**26 May 2020:** Introducing the [Artist 2D Canvas Library](https://github.com/cycfi/artist). The Artist library will eventually replace Element's 2d canvas implementation.

**23 May 2020: Work in progress** `notebook` gallery factory (`notebook` branch).

**8 April 2020: Simplified installation** (Infra and Json are now header-only submodules)

**11 March 2020:** Added [Layout documentation](http://cycfi.github.io/elements/layout).

**3 March 2020: Added** [Design Aspects documentation](http://cycfi.github.io/elements/aspects).

**23 February 2020:** Setup and Installation guide updated for Windows and Linux.

**22 February 2020:** Improved font support

**01 September 2019:** Linux port completed

**12 August 2019:** Windows port completed

