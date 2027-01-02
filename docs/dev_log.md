# Elements development log

Newest first. Each entry records what landed on a branch, with the detail that
would otherwise have lived in commit bodies (commit messages are kept to a
single subject line). Hashes are the post-rewrite short hashes on the branch
named in the heading.

## 2027-01-02 -- guidelines pass, and two build fixes (develop)

**TL;DR:** The code pushed in c99f7c79 is brought to the coding
guidelines, and develop builds again where CI failed on it: in a plugin
on Linux, and in the headless tests with MSVC.

- `6aaadc72`, `f1430a99`, `eaaebacc`, `528bf1a8`: form only. Long lines
  wrapped and bodies put on their own line; the examples' and tests'
  global names moved into namespaces; the long example mains and seven
  long tests split. Headless Mac suite 676/676 cases.
- `c620ad6f` With `ELEMENTS_HOST_IN_CONSUMER`, a consumer compiles the
  host layer itself, but `host/common/include` was PRIVATE to the
  library, so the X11 host's `<elements/host/wake_fd.hpp>` was not found
  (CI "Embedded (Linux X11 ...)" in run 53268345164). The folder is now
  INTERFACE too, only with that option. Linux X11 Cairo `test/embed`
  builds and passes. Elements B34.
- `308402eb` The Windows headers define `near` as a macro, so the lambda
  `near` in `drop_inserter_edit_test.cpp` read as `auto = ...` under
  MSVC. Renamed `nearly`. Not compiled with MSVC locally; CI checks it.
  Elements B35.
- `3922f2a8`, `08c0de8a`: form only. Ten more long tests split, and the
  drop inserter tests share one fixture, `test/drop_test_support.hpp`.
- `af3d14d4` Two Win32 window tests in `window_test.cpp` were guarded by
  `_WIN32`, so a headless Windows build compiled them too, where
  `win.host()` is not an `HWND` (CI "Tests (headless, Windows MSVC)",
  run 53282603916; B35 had hidden it). They are guarded by
  `ELEMENTS_HOST_UI_LIBRARY_WIN32` now. Headless with this tree: Windows
  MSVC and Linux GCC 690/690 cases. Elements B37.

## 2027-01-02 -- native GTK menu bars, and six fixes (develop)

**TL;DR:** The GTK host gets a native menu bar, and a subject that throws
no longer crashes the view's next event. Tested together on one tree: Mac
Quartz 625/625 and Skia 627/627, Windows Direct2D and Skia 626/626, Linux
x11 626/626, wayland 624/624, gtk on x11 and on wayland 620/620.

- `f628a4ef` `proxy_base`'s forwarders called `prepare_subject`, the
  subject, then `restore_subject`, so a throw skipped the restore, and a
  `scale_element` kept a canvas state for a canvas that was gone; the next
  event restored it and emptied the new canvas's state stack (SIGSEGV). A
  file-local scope now restores on a throw too, in all 15 forwarders. Test
  "view canvas: an event that throws leaves the view working" (a click, a
  key, a draw) crashed before the fix. Elements B29.
- `87875381` `int poll_fd()` in `<elements/base_view.hpp>`: the fd a plugin
  host waits on, as on the X11 and Wayland hosts the views' wake fd, so a
  view's `poll_asap` reaches a host's own loop; -1 on the other hosts.
  `poll_views` clears it.
- `3b847654` The decibel fader figure, regenerated, with the thumbs at
  -15 dB so the longer 0 dB tick shows.
- `21b1939b` The Windows host makes a view's Direct2D render target with
  its window, not at the first WM_PAINT, which it had blocked for 105 to
  770 ms. The first paint: 124 to 33 ms median; making the view: 21 to
  131 ms, so the cost moved, not gone. The first paint makes one if there
  is none (device loss, zero size).
- `4d29c469` GTK on Wayland has no window positions, so the window
  position test warns and checks nothing there. Elements B25.
- `4147cb9a` view.adoc: a refresh by reference is batched for the next
  poll, one walk for all. Elements B24.
- `f581c579` The GTK host shows the app's menus in a GtkMenuBar in each
  titled window, with shortcuts, the standard Edit items sent to the
  view, and items enabled and checked as the app says each time a menu
  opens; GNOME has no application menu, so its items go to File.

## 2027-01-02 -- period test judged by its median lateness (develop)

**TL;DR:** The view timer's period test no longer fails on a loaded
machine: it checks that no run is early, the median lateness and drift,
and only reports the late tail.

- `6271666a` "view timer: a task repeated every 10 ms keeps its period"
  failed under load on its 95% (1.5 ms) and worst (5 ms) bounds, which
  measure the machine, not the timer (B21). Each run is now due a whole
  number of periods from the first, skipping ahead past a slot already
  gone, so a late run makes no other late; the warm-up and the 600 ms
  startup stall are gone. Checked: no run early; median lateness under
  5 ms; the last quarter's median less than 1 ms later than the first's.
  Good runs' medians: Mac 0.06 to 0.13 ms, Linux 0.03 to 0.68 ms, Windows
  up to 1.48 ms under 12 spin loops and 2.16 ms under 24. Broken runs
  (`poll_asap` stubbed, so only the 60 or 64 Hz safety net polls, and the
  pre-B20 low-resolution Windows alarm) gave 10.1 to 12.2 ms and failed
  5/5 on every backend; runs 2 ms early and a 10 us drift a run failed
  5/5. Good runs passed 10/10 idle and under 12 spin loops per backend on
  all three platforms. Suites: Mac Quartz 623/623 and Skia 625/625,
  Windows Direct2D and Skia 624/624, Linux x11 624/624, wayland 622/622,
  gtk on x11 618/618, gtk on wayland 617/618 (B25). Elements B21.

## 2027-01-02 -- menu bar keys and window placement fixes (develop)

**TL;DR:** A menu bar title with no menu open leaves Escape and Enter to
the window, and on Windows a window is no longer sized onto, and scaled
for, another monitor.

- `e9fb49f9` `basic_menu_item_element::back_out` and `pick` took Escape and
  Enter for a bar title in no popup, so an app's Escape or Enter hotkey
  could not fire. An item in no popup now leaves both to the others; while
  a bar's menu is open, the menu has the keys. Test "submenu: with no menu
  open, a bar leaves Escape and Enter alone" failed before the fix at
  `CHECK(!v.key(k))`, for each key. Mac Quartz and Skia, Windows Direct2D
  and Skia, Linux x11, wayland and gtk3 pass, but for the failures known
  apart from it (B16, B21, B25 and Linux timing). Elements B19.
- `36c1f510` `keep_on_screen` in the Windows host moved an oversized window
  to the monitor its frame covered most, and WM_DPICHANGED then scaled it
  past every screen (1.4x from 125% to 175%). It now keeps the window on
  the monitor it is on (`MonitorFromWindow`). The titled window test now
  makes an app itself, as only an app makes the process per-monitor DPI
  aware, so it fails alone, not only after other tests. With a 4K monitor
  at 175% as the secondary: before, run alone, `7289 <= 5760` and
  `1102 <= 1004` failed; after, Direct2D 623/624 (the one, docs missing
  from the copy, passes with it) and Skia 624/624. Elements B16.

## 2027-01-02 -- ascend squashed into develop (develop)

**TL;DR:** The ascend branch (54 commits, 2026-12-09 to 2027-01-02) lands
on develop as six commits, one per area. The entries below give each
change under the squash commit that holds it.

- `1b581492` Native menu bars on macOS and Windows, subviews, open and
  save dialogs, the Edit menu's commands, Undo and Redo enabled only with a
  step, Quit returning from run, window and Skia context lifetimes, and the
  console strip and menubar examples.
- `0795b2ec` Drag-and-drop insertion and reordering in lists, tiles and
  flow (#468), and the drop inserter's editing and selection.
  With recording, its tests read the insertion point from the recording
  journal, since that backend draws no pixels (T23).
- `e3c29f41` Windows windows: destroyed with the window, sized to whole
  pixels, kept in the monitor's work area, refresh areas clipped.
- `858b1a62` Redraws and layout on demand, the kept pictures and
  contexts, polling on demand and the timer (B20), and the Artist pin
  (Artist 461757f4: the drawing speedups, B10 and B12).
  view_test expects each refreshed row as its own area, as B7 made it.
- `1639c3cc` The fixes of 2027-01-02: B6, B9, B11, B12, B13, B14, B17,
  B18, B22, B23.
- `78d36af0` The 0 dB tick of a slider's marks.

## 2027-01-02 -- drawing speedups, polling on demand, twelve fixes (develop)

**TL;DR:** Hosts no longer poll views every millisecond: a view asks to be
polled, and one alarm runs timed tasks on time, also on Windows (B20). With
Artist's speedups, Ascend's drawing and events went from 73% to 19% of the
DAW's main thread on the Windows laptop, and from 21% to 10% on the Mac.

- `858b1a62` Moves the Artist pin to `461757f4`: the drawing speedups and
  five fixes of 2027-01-01, and the canvas_layer fix (Artist B10) and the
  test GPU context release (Artist B12) of 2027-01-02.
- `1639c3cc` With Skia on Windows, a view whose OpenGL context failed threw
  out of the window callback, and Windows ended the program (a DAW, in a
  plugin). The failure is reported and the view stays empty. Fixes Elements
  B11. No test: it needs a machine without OpenGL (checked over ssh).
- `858b1a62` The back buffer is undefined after a swap, so what was not
  dirty blinked. The dirty areas are drawn into a kept surface, and each
  paint copies it all to the window. Fixes Elements B10. No test (seen on
  screen).
- `858b1a62` On macOS with Skia, the view keeps its picture and redraws only
  the areas refreshed, also when AppKit asks for a larger one. Tests "kept
  picture: a paint shows the content as it is now" and "kept picture: areas
  far apart are each drawn" (`test/lib/kept_picture_test.cpp`,
  Objective-C++). They fail when AppKit's larger rectangle is ignored.
- `858b1a62` Every host polled each view on a fixed timer: 1 ms on the Mac
  and Linux, the 15.6 ms timer tick on Windows, where timed tasks ran up to
  that late (B20). A view now asks its host to poll it as soon as it can,
  `base_view::poll_asap()` (private; view is its friend), when work is
  posted to it. Each host defines it, with at most one wake on its way: the
  Mac through the main queue, Windows with a posted message, the Linux hosts
  with an eventfd their loops watch (`<elements/host/wake_fd.hpp>`, in a
  private include dir, `host/common/include`), headless as nothing. Each
  host keeps a slow net under it for what is given to a view's io context
  directly: 60 Hz (the Mac's NSTimer, a 16 ms GLib timeout on GTK, a 16 ms
  poll timeout on X11 and Wayland; Windows' 1 ms SetTimer, which it fires at
  64 Hz). The Wayland loop also wakes for a held key's next repeat. The view
  keeps what `post(duration, f)` posts in a heap (`_timed`, a private data
  member, with its mutex), and one alarm for the process, in view.cpp, wakes
  a view when its next task is due: a strict dispatch timer on the Mac, a
  high resolution waitable timer on Windows, a condition variable wait on
  Linux. `view::poll` runs what is due and sets the alarm for the next. What
  is given to a view's io context directly is still polled by that net.
  Fixes Elements B20. Tests in `test/lib/view_timer_test.cpp`: posted work
  runs from the view and other threads, timers posted, set again and
  cancelled, asking for a poll is not public, and on every host but headless
  a task re-posted every 10 ms keeps its time (95% within 1.5 ms, none later
  than 5 ms).
- `858b1a62` `get_port_bounds` asks every ancestor whether it is a port, a
  cast that fails slowly. The answer is kept by type. Test "ports page:
  get_port_bounds as the tree changes" swaps a holder's content for a port
  and back. It fails when an element that holds another is answered by its
  type.
- `858b1a62` Layout and events get their context from one kept canvas, not a
  new one each time. Test "view canvas: a canvas lent is as new": handlers
  that move and scale the canvas, and a layout inside a click, each find it
  as new. It could not be made to fail: the canvas state saved around each
  lend already resets it. It guards that. The kept canvas and the code that
  lends it are local to view.cpp; the view keeps it as
  `std::shared_ptr<void> _scratch`, and `with_context_do` stays a free
  function there.
- `858b1a62` The Direct2D context, and with it Artist's kept gradients,
  lives in the view's info and lasts across paints. Covered by the Direct2D
  suites.
- `1639c3cc` Listing a missing Resources folder threw, and the host went
  down. Fixes Elements B6. Test `no_resources_test`, run from a bundle
  without Resources.
- `1639c3cc` A wheel scroll also turned the knob or fader that came under
  the pointer: `scroller_base::scroll` moved the content and passed the
  event on. A gesture now stays with what took its first event until the
  events stop for 100 ms, as a press's child gets the drag. Each composite
  remembers the child that took the wheel, and a scroller whether it took
  the gesture or passed it to its content. A scroller takes the first event
  if it can move along the event's main axis, and keeps the gesture past its
  end; else the event goes to the content. Private data members only: no new
  functions or types, and no host changes. Six tests in scroller_test, with
  real timing; five fail before the fix ("a knob where nothing can scroll
  takes the wheel" passes either way). The two-slider wheel test in
  sliders_test now pauses between its two gestures.
  `scroller_base::scroll_into_view` sets the scroller's position itself
  rather than calling `scroll()`, so the lock sees only the wheel: through
  `scroll()`, within 100 ms of a gesture the content took, it did not scroll
  and moved the control under the pointer instead (B23). Test "scrolling
  into view right after a gesture the knob took": fails before, passes
  after.
- `1639c3cc` A wheel outside a menu goes up the chain, and a menu that
  scrolls closes its submenu. Fixes Elements B13. Test in submenu_test; it
  pauses 150 ms before its wheel event, a new gesture.
- `1639c3cc` `scroll_into_view` no longer scrolls along an axis where the
  part already reaches both edges. A click in a scrolled menu moved the
  list, and a click in a nested scroller scrolled the outer one to the top.
  Fixes Elements B14 and B9. Tests "submenu: a click in a scrolled list of a
  menu leaves the list" and "scroller: a click inside leaves an outer
  scroller".
- `1639c3cc` Fixes Elements B17. Test in submenu_test.
- `1639c3cc` Fixes Elements B18. Test in submenu_test.
- `78d36af0` Test "marks page: the 0 dB tick is longer and heavier".
- `1639c3cc` The Wayland host kept its pointer, keyboard, text input and
  drag and drop focus on a view after the view was destroyed, and a later
  leave event called into it (B22). The view's destructor now clears them.
  Test "wayland: a view gone with the focus is not told it lost it" in
  `test/lib/linux_host_test.cpp`: it crashed 5 of 5 runs before.

Tested: Mac Skia, Quartz and Cairo, all passing; headless all but the
known `view_test.cpp:154`. Windows laptop Direct2D and Skia, 623/623.
Linux, Ubuntu VM: Wayland 620/621, X11 622/623, GTK3 on X11 616/617; the
one failure on each is the 10 ms timer test's bounds on a VM, to be
measured on the Linux laptop. Open: the Direct2D timer test failed 2 of 10
runs on the laptop (one 151 ms stall) and 1 of 5 minimized.

## 2026-12-31 -- redraws and layout on demand (develop)

**TL;DR:** a refresh of many small areas, such as a console's meters,
redraws only those areas, and geometry is worked out when the view lays
out, not at every draw. Ascend's console in REAPER on the Windows laptop
went from all of the main thread to 4.3 ms a frame.

- `858b1a62` `element::refresh_each(ctx, targets)` refreshes each of a list
  of elements met in one walk of the tree. `view::refresh_pending` uses it
  for every pending refresh, so past four of them it no longer refreshes
  the whole view (B7).
- `858b1a62` On Windows each rect of the update region is clipped to and
  drawn on its own, up to 32, so meters spread across a window do not
  redraw the controls in their bounding box.
- `858b1a62` The Direct2D target is made with
  `D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS`: a paint draws over the last frame,
  which `PRESENT_OPTIONS_NONE` may discard.
- `858b1a62` Ports and scrollers keep their content's limits from
  `layout()` and only shift the content as they scroll; a layer keeps its
  children's limits; the view works out its limits in `content()` and
  `layout()`, not in `draw()` (B8). Before, each of the 18 areas of a frame
  laid out the whole console again. The rule this adds: what changes an
  element's size calls `view.layout()`. The list and the text box do so
  themselves, posting it when their size changes, as the flow already did.
  Checked with the List, ActiveList and TextEdit examples on the Mac, and
  Ascend's console on Windows.

## 2026-12-30 -- macOS CI on a local Mac, Artist with libunibreak 8.0.1 (develop)

**TL;DR:** develop's macOS CI moves from GitHub, which is short of macOS
runners, to a nightly script on a Mac, as Intel and ARM builds. Artist moves
to the commit whose libunibreak passes the Intel sanitizers.

- `64d5ea66` `lib/artist` moves to Artist 11c42748. Its old libunibreak called
  its UTF-32 reader through a mismatched function type, a UBSan error on
  Intel (KB artist bug B2).
- `.github/scripts/local_macos.py` builds the tip of develop and records
  each result as a commit status, which the build grid reads. Sanitize runs
  on Mondays. On GitHub, the macOS build jobs remain for pull requests and
  manual runs, and the macOS Sanitize jobs are gone.
- Tested: the six macOS Sanitize jobs as Intel builds, on that Artist, all
  pass.

## 2026-12-13 -- drop inserter editing (develop)

**TL;DR:** the drop inserter, behind the list, row and flow arrangers,
gets undo and redo, cut, copy and paste, and a text editor's insertion
point between items. A horizontal list can size each cell to its own
content. The new names are provisional.

- `1b581492` On macOS, the Edit menu's Undo, Redo, Cut, Copy, Paste, Delete
  and Select All reach the view as their keys, so whatever has the focus
  handles them as it handles the keys, and the items are enabled.
- `0795b2ec` `composite_base::insertion_of(ctx, index)` is the reverse of
  `insertion_at`: the line of the gap before item `index`, or after the
  last, for lists, rows, tiles and flows. A flow puts a row's first gap at
  the start of that row, as a caret at the start of a line.
- `0795b2ec` `basic_hcell_sizing_composer` (`hsized_cell_composer`) gives
  each cell of a horizontal list its own width, measured by composing its
  element, for every cell on each layout: for short lists. The fixed
  composers measure the first cell only. Long lists with varying sizes are
  #469.
- `0795b2ec` The drop inserter:
  - `on_copy(indices)` makes the payload for copy and cut, and for undoing
    erases and drops; `on_paste(info, ix)` inserts one. `on_drop` is
    deprecated, and used when `on_paste` is unset. Moves, erases, drops and
    pastes are undoable through `view::add_undo`.
  - Paste replaces a selection, else inserts at the insertion point, else
    appends. The insertion point, a gap index, is enabled when
    `on_paste` or `on_context` is set. A click
    within 3 px of a gap, or on empty space, places it; the arrows move it,
    and shift with the arrows or a click extends a selection from it.
  - Over a gap the cursor is a crosshair, except with shift held; for a
    second after an edit there is no hover. Edits scroll the insertion
    point or selection into view, as the text box does.
  - The arrangers use all of it; a right click on a gap opens a menu of
    names to insert. ListArranger's sample paths are absolute, since the
    pasteboard drops relative file URLs. HListArranger sizes its cells to
    their names.
- `0795b2ec` The inserter draws the selection, under the items, and a
  selected draggable inside one draws none. The default is one fill over
  each run of adjacent items as a text editor's selection, with no gaps
  between items or rows.
- `0795b2ec` The API trimmed to what apps use: `on_place`, `on_activate`,
  `clear_undo`, `paste(view&)`, `on_draw_selection` and the other
  highlight looks are gone, and the insertion point, hover, copy and cut
  accessors are private. The tests observe them through pixels, the
  cursor, the keys and the clipboard. `hilite` picks the selection's look:
  `region` (the default), drawn as one path so rows meet with no seam;
  `box`, a frame and a light fill around each item, for drawn items such
  as icons; `none`, for items that draw their own from their draggable's
  `is_selected()`.

## 2026-12-07 -- 1.1 beta 1 (develop; tagged v1.1.0-beta.1)

**TL;DR:** develop becomes the 1.1 beta, on Artist v1.1.0-beta.1 and its
faster shadows. The docs publish at `/v1.1/`, labelled `v1.1-beta.1`, and
the APIs new in 1.1 are flagged unstable. Master stays on 1.0.2 until
1.1.0.

- `lib/artist` moves to Artist v1.1.0-beta.1. With it, the suite passes on
  the Cocoa host with Quartz 2D and on the headless host with the recording
  backend, which the CI's test job uses.
- `docs/antora.yml` goes to `version: v1.1` with `prerelease: -beta.1`; the
  README's doc links and the docs' links into Artist's move to `/v1.1/`,
  and the README's status line says 1.1 is in beta.
- As in Q, `common.adoc` defines a 🚧 UNSTABLE caution, `{unstable}`, placed
  at the top of the Fit and LEDs pages and of the sections on the combo
  box, the tooltip's `armed` and the view's `aspect_ratio`. NEWS.md marks
  the same APIs *(unstable)*. The maturing period is at least one minor
  release.
- NEWS.md's entry was written from `git diff v1.0.2 develop` over the
  public headers and CMake.
- `8b066a2e` The check box and radio button glow is inset by half its width,
  so it stays inside the element's bounds. With PR #464's partial redraw,
  the old inset left a faint 1 px line above a check box after a click.
  #464 was reverted (`f8ad97de`) until its author's hover glitch is
  understood; it is not in 1.1.

## 2026-11-06 -- bypass icon (develop)

**TL;DR:** `icons::bypass` (`0xe905`), an arrow over a node, joins the
icon font, for a signal path's bypass, which the power icon does not mean.

- `750b3c15` The glyph is a custom one in `resources/fontello/config.json`,
  regenerated through fontello.com; every other glyph's outline and the
  font's metrics are unchanged (compared glyph by glyph). The font is
  replaced in `resources/fonts`, `resources/fontello` and the docs'
  supplemental UI. The icons page lists it under Transport and Audio, and
  the counts are 267 icons and 269 glyphs. First used by Q Bender's
  formants bypass.

## 2026-10-27 -- 1.0.2 hotfix (develop; released as tag v1.0.2)

**TL;DR:** Elements 1.0.2 (`fa180799`) is 1.0.1 on Artist 1.0.2, whose
Direct2D shadows no longer take a window-sized offscreen each (Artist PR
#32, Christopher Cook). Here, `lib/artist` moves to Artist develop, which
carries the same fix.

## 2026-10-22 -- fit (develop)

**TL;DR:** `fit` scales the content to fill the view at its proportion,
optionally within a scale range, and asks the window to keep the
proportion (#460).

- `54c0d935` `fit(subject)` lays the subject out at its minimum size, its view
  box, and sets the view's scale so the box fits the view; the space over
  is the subject's from its left-top, up to its maximum, so an aligned
  subject centers. It is a top-level proxy: it drives the view's scale,
  so menus, tooltips and child windows scale with it, where a transform
  of its own would leave them unscaled and misplaced. `fit(lo, hi,
  subject)` (`bounded_fit_element`) keeps the scale in range; its limits
  are the box times the range, divided by the view's scale since they are
  taken inside it. `view::aspect_ratio` and `on_change_aspect_ratio`
  carry the proportion to `window::aspect_ratio`, which macOS keeps
  (`setContentAspectRatio`); the other hosts do nothing yet, and the
  space over is left. `view::scale` does not lay out, so the fit posts the
  scale and a layout.

## 2026-10-22 -- tooltip switch, question mark icon, combo box (develop)

**TL;DR:** Tooltips can be turned off together, the icon font has an
outlined question mark, an editable combo box with completion lands
(#462, from discussion #327), removing a layer no longer strands the
focus, and there is a glowing LED. Made for Ascend Pre's help button and its
Base Note field.

- `6c4e870e` `icons::question_circle_o` (0xe904): Font Awesome's
  `question-circle-o`, added through Fontello. Only the new glyph differs;
  every outline and the font's metrics are as before. The docs' copy of
  the font follows. `icons::help` is the lifebuoy, not a question mark.
- `eaf8d9ef` `tooltip_element::armed`, a `std::shared_ptr<bool>`, true by
  default: false keeps the tip from opening, one waiting out its delay
  included. Tooltips given the same pointer switch together; a copy
  shares it.
- `04036cb4` `combo_box(items, placeholder)`: an input box and a dropdown
  arrow in one frame. Typing completes from the list, the completion
  selected; a pick sets the text and calls the box's `on_enter`. The list
  opens under the whole frame at its width: the arrow lays out its menu
  with its parent tile's bounds. `examples/menus` shows one, with the
  dynamic menu's sayings as its items.
- `128217df` Removing a layer under the focused one left the view's focus
  index past the layers, and the next key dereferenced null: a window
  opened from a menu, the menu closing under it (Ascend Pre's
  Configuration, on a Shift). `composite_base::erased` moves the focus,
  saved focus and tracking indices past the removed child down one.
- `7b1a0902` `led(on_color, size)`: a round lamp, a `receiver<bool>`; on, lit
  and glowing in its color, off, the color at a quarter (or an off color
  given). A small highlight dot up and to the left. Its limits are a
  square twice the lamp, the glow's room, so a refresh of the LED redraws
  its glow. New LEDs page; `examples/status_bars` lights one while the
  bars run and one when the progress bar is full. Made from Ascend Pre's
  expander lamp.

## 2026-10-18 -- 1.0.1 hotfixes (develop; released as tag v1.0.1)

**TL;DR:** The 1.0.1 fixes landed here first and were cherry-picked onto a
scratch branch from `v1.0.0`, tagged `v1.0.1`; master follows the tag.

- `32414d10`, `7947f265` GTK: `window::~window()` destroys its GtkWindow
  (each test window stayed open with its GL context; the Skia GTK suite was
  killed at 5.2 GB, now peaks at 521 MB), and each `app` holds its own
  reference to the shared GtkApplication.
- `4a4deda2` GTK: `refresh(rect)` clips to the view; a 1e30 edge became
  INT_MIN on x86, 13,779 criticals per GTK Cairo run, now 0.
- `dbc68b87` Win32: window limits clamp before converting to LONG.
- `23bab9d3` `button_styler_with_icon`: unused, uninitialized member gone.
- `b8c8897a` Tooltip and child window tests poll instead of a fixed wait.
- `f6ffb536`, `0d95bdc8`, `e00a7ed9` README documentation list, docs nav
  toggle, README and NEWS.md in Q's layout.
- `lib/artist` moves to Artist develop, which carries Artist 1.0.1's fixes.

## 2026-10-17 -- medium bug fixes (develop)

**TL;DR:** An input box fits a narrow limit (#280), and a tooltip's tip no
longer takes the focus or opens misplaced the first time (#426).

- `649f56de` A scroller kept a 32 px minimum on each scrolling axis, room
  for a scrollbar, even with no scrollbars. An input box is such a
  scroller, so with its padding it could not be narrower than 42, and a
  narrower limit let it draw past its space. With no scrollbars a
  scrolling axis now has no minimum. `input_box` is the only user of
  `no_scrollbars`.
- `43528a22` A tooltip opened its tip as a popup, which takes the focus
  when its content can (a text box), so typing in the element under the
  cursor went to the tip. The tip now opens without the focus. And a tip
  was placed from its limits before it had been laid out, when wrapped
  text is one line tall; the first time, a tip above its element reached
  down over it. The tip is now laid out once before it is placed.

Both are covered by new tests that fail without the fixes. The full suite
passes on macOS (Quartz 2D); the changes touch no host code.

## 2026-10-17 -- easy bug fixes (develop)

**TL;DR:** Three small fixes from the issue triage (#389, #391, #440) and an
unused variable.

- `2b1b9f34` The Windows host read the touchpad scroll direction from the
  registry once, so a change made while the app ran was missed (#391). It
  is read again at most every 10 seconds, as on Linux.
- `fdac8610` The GTK host found its executable through
  `readlink("/proc/self/exe")`, which MinGW lacks (#440). On Windows it
  now uses `GetModuleFileNameW`, and the two lookups share one helper. The
  Linux build passes its tests on the GTK host; MinGW itself was not built.
- `4ac13b60` Removed an unused `thm` from `basic_tri_thumb_styler::draw`.
- `2453eb10` Artist `cb048b3`: Skia filters a large image downscale through
  mipmaps instead of aliasing (#389). See Artist's dev log.

The Windows Direct2D run fails three menu focus tests
(`submenu_test.cpp:590, 621, 635`); unmodified develop fails the same three.

## 2026-10-17 -- Windows DPI change between monitors (develop)

**TL;DR:** A window moved to a monitor of a different scale now redraws at
the new DPI and keeps its logical size (issue #190).

- `d5d615a6` Two causes. Under per-monitor (v1) awareness only top-level
  windows get `WM_DPICHANGED`, so the view (a child window) never heard of
  the change and Direct2D kept drawing at the old DPI into the top-left of
  the window. The Direct2D paint path now follows the window's DPI, as it
  already followed the client size, which also covers plugin hosts that
  choose their own awareness. The top-level window ignored the suggested
  rect; it now scales its client by the DPI ratio and adds its frame back,
  since the v1 frame does not scale and the suggested rect would hand the
  surplus to the client. Verified on a 125% laptop panel and a 175%
  external monitor with the Direct2D build: 885x480 logical on both, exact
  size on return, sliders responsive. Skia and Cairo were not run.

## 2026-10-01 -- curve shapes, image fill, button faces (develop)

**TL;DR:** The last drawing in the QPlug Dexter editor moved into
Elements: curve lines that bend and carry guides, an image that fills its
space, button faces made of any elements, and a frame of a given color.
Dexter now draws nothing itself.

- `d209ada9` `frame(color, width, radius)`: a plain rounded outline of the
  given color, line width and corner radius. The default `frame` is the
  theme's, as before.
- `af8bb8a1` `button_body`: a button's body alone, drawn by the button's
  state, with no size of its own, to layer content of any kind on (a
  picture on a button). `button_face(off, on)`: one element drawn while
  the button is off, the other while it is on (a flat box with a grey
  edge and one with a blue edge, each with its label). The text styler
  could not serve: its maximum height is its text's, and every size
  wrapper clamps to the subject's limits. Tests in
  `test/button_body_test.cpp`.
- `ac8c5012` `curve_lines`: `shape(segment, t)` bends a segment (the DX7's
  exponential keyboard scaling), sampled `steps` times; guides across at
  `horizontal_guides` heights (the floor, at 0, by default, so existing
  users draw as before) and down through `vertical_guides` points, in the
  floor's color; a transparent fill draws none; `min_size` replaces the
  fixed 120 by 60. `basic_curve_editor::fit_width` spreads the points
  across the plot, for a preview of a curve whose span varies.
- `6c1270d7` `image::fill`: the whole image scaled into the space given, each
  direction on its own (CSS `object-fit: fill`; `fit` is `contain`).
  Named `fill` because `stretch` would hide every element's layout
  `stretch()`.
- `386f5be1` `image_grid_cell` has no minimum size, as a fitted image has
  none; it was 32 by 32, which held a wave picture on a button too tall.

Suite 47 of 47.

## 2026-10-01 -- image_grid_menu (develop)

**TL;DR:** One image divided into equal cells is a choice: a menu of all
its cells, or one cell shown alone, with stylers drawn over each cell.
It replaced the 430 lines of drawing behind the QPlug Dexter example's
algorithm menu and chart.

- `bb10cb87` `basic_image_grid`, a `proxy_base` over any image and a number of
  columns and rows; cells are numbered left to right, then top to
  bottom. Its current cell is a value of its own, `value(i)` and
  `on_change`, so a model binder binds it like any control. The proxy's
  subject is a cell styler, drawn over each cell shown; it finds the grid
  with `find_parent` and asks `drawing()` and `state(i)` (normal, hot,
  current), as `curve_editor`'s handle styler does.
  `basic_image_grid_menu` (`image_grid_menu`) lays every cell out at a
  given scale; the cell under the cursor is hot, and a press and a
  release on the same cell pick it and close an enclosing popup.
  `basic_image_grid_cell` (`image_grid_cell`) shows the current cell
  alone, fitted, its proportions kept. Stylers: `image_grid_highlight`,
  the default, tints the hot cell, frames the current one and, given a
  `label` function, labels each cell; `image_regions` takes rects per
  cell in the cell's unit square and a state function, and frames a lit
  region or shades a dimmed one, for a picture with parts (Dexter's
  chart: the operator being edited, the switched-off ones). Eight cases
  in `test/image_grid_test.cpp` on an offscreen image; suite 41 of 41.
  Joel's design; images are PNG for now, SVG when Elements can load it.

## 2026-10-01 -- curve_editor (develop)

**TL;DR:** A general control of draggable points, `curve_editor`,
replaces the custom envelope trackers in QPlug's Anna and Dexter examples
and serves any curve made of points: EQ bands, transfer curves, LFO
shapes, automation lanes, an XY pad.

- `d6ab1277` `basic_curve_editor`, a `tracker<proxy_base>` over N
  `curve_point`s in a unit square with y up; a point may hold its x as a
  distance from the point before it (`relative_x`), so envelope segments
  are durations. Where a point may go is one client function,
  `constrain(pts, i, to) -> point`, with `in_unit_square`,
  `between_neighbors` and `default_constraint` to compose; `movable(i)`
  says which points can be taken hold of. Each axis of each point is a
  control of its own for a model binder, `x_of(editor, i)` and
  `y_of(editor, i)` (a `curve_value`: `value`, `on_change`, `on_gesture`,
  `refresh_target`); a point that follows another is bound to the same
  model. A gesture on an axis begins the first time a drag changes it,
  and the callbacks report where the drag put the point, since a model
  binding may set it again meanwhile. `on_change(i, pos)` for code that
  binds nothing; `on_insert` and `on_erase` let a double click add or
  remove a point. The proxy's subject draws the curve (`curve_lines`) and
  a handle styler each point (`curve_handle`); both find the editor with
  `find_parent`. Points that coincide go to the one last dragged. Twelve
  cases in `test/curve_editor_test.cpp`, driven through the headless
  view; suite 29 of 29. Replaced a first design with a per-point motion
  enum and ranges, on Joel's suggestion: one function says it all.

## 2026-10-01 -- refresh batching and the on-button opacity (develop)

**TL;DR:** Element refreshes requested together are drawn as one, which
made loading a preset in a 150-parameter plugin editor fast, and an "on"
button is drawn at 0.7 opacity instead of 0.5.

- `463b3c27` `view::refresh(element)` gathers the elements asked for until
  the next poll, dropping duplicates. Up to 4 are refreshed where they
  are; more than that, the whole view is refreshed once. Each element
  refresh searches the tree for the element, computing layout on the way,
  about 5 ms per search in a Debug build of the QPlug Dexter editor, so a
  preset load (about 450 refreshes) beachballed for seconds. The threshold
  of 4 keeps a drag redrawing only its control and its readout. Refresh
  may be called off the main thread, so the gathering is locked.
- `d199511b` the default button styler draws an "on" button's body at 0.7
  opacity, up from 0.5, at which a latched or toggled button was hard to
  tell from one that is off (Joel's choice, compared side by side in the
  buttons example). Elements test suite: 1 of 1.

## 2026-06-09 to 06-14 -- master hotfixes

**TL;DR:** Three master-only CI/build fixes on top of the 2025-09 line.

- `b52d542a` ci: fix Windows MSVC build -- use vswhere to locate Visual Studio
  instead of a hardcoded path; widen .gitignore to cover `build-*/`,
  `vcpkg_installed/`, `lib/artist/`, `ai/`.
- `c7f37447` ci: skip build for docs-only changes.
- `8a4d0913` ci: remove the Coverity scan workflow (#448) -- the scheduled scan
  had been failing and is not worth maintaining.

## 2026-06-06 -- artist submodule bumps: text-editor perf and backend-free headers

**TL;DR:** Track artist's text-engine perf work and its backend-free header
refactor through `lib/artist`.

- `de77f06e` bump lib/artist to the text-editor perf work (#370): skip full reflow
  when width is unchanged (per-keystroke editing O(1) in document size instead of
  O(paragraphs)); viewport-cull draw to visible paragraphs (drawing O(visible));
  `para_at_y` via `std::upper_bound`. Large-document editing/scrolling is now
  responsive.
- `6b6226ce` bump to artist `b8aff39` (draw member-template; backend-free engine
  header), then `85cf0f5a` bump to `408a358` (the final clean `draw(canvas&)` and
  backend-free-includable canvas/image/path headers, superseding the
  member-template step).

## 2026-06-05 -- text editor on the rope engine, artist fixes, logging/tracing

**TL;DR:** The text widgets are re-backed onto artist's multi-paragraph
`text_layout` engine so a keystroke reshapes only the touched paragraph, a
runtime-tunable logging facility plus an element-traversal tracer are added, and
several artist text fixes and Windows build warnings are picked up.

- `1f7135d0` Text editor on the rope-backed multi-paragraph engine (#370, squash
  of feature/text-editor-engine): re-back
  static_text_box/basic_text_box/basic_input_box onto `artist::text_layout` with
  the public API unchanged. insert/replace/erase route to the engine's incremental
  methods; `get_text()`/`value()` return a view into a lazily-materialized cache (a
  copy, not a reshape); undo still snapshots the u32string. Bumps lib/artist to the
  engine (artist develop `ef70b80`: rope + paragraph_index + text_layout; former
  text_layout renamed text_run). Also carries the macOS Skia host live-resize gap
  fix (disable implicit CALayer animation on the Metal sublayer).
- `14a3d2b6` logging and element-traversal tracing:
  - Logging (Part 1, always compiled, runtime-gated via `CYCFI_LOG=cat=level`):
    quill v9.0.3 (no external deps), bounded/drop async queue so it never blocks
    the UI/audio thread. Categories app/window/view/render/input/resource/layout/
    error/trace, each its own level. `base_view` exposes cross-platform on_open/
    on_size_change/on_scale_change/on_close that every host (macOS/Windows/GTK)
    calls and `view` overrides to log, so host code carries no LOG. `error_handler`
    is a global singleton with hookable non-null handlers (default LOG_ERROR) and
    an error_id enum (no_gpu_device, graphics_context_failed, render_surface_failed,
    font_load_failed, image_load_failed), wired at the render-context/font/image
    sites and working mid-construction and in plugins. Configurable log location
    via `log_init(app_name)` with per-OS dirs and a `CYCFI_LOG_DIR` override.
  - Tracing (Part 2, always compiled, runtime-gated `CYCFI_LOG=trace=debug`, off by
    default): `trace_scope` reads the context tree and emits JSON-lines
    (enter/exit/leaf) to `<app>-trace.jsonl` with call args, return values, child
    index, and the actual leaf control that handled the gesture; decorator proxies
    are skipped. `tools/trace_graph.py` reconstructs the per-gesture call tree as a
    YAML report or a Mermaid flowchart. Also adds `class_name()` overrides across
    element classes (trace labels and general debugging).
- `862362c4` bump artist (`4552432`): text no longer disappears when a string ends
  in a ligature; no .notdef box for a trailing newline after a ligature; a trailing
  hard break opens an empty line so the caret advances on a single Return
  (Skia/Quartz, matching Cairo) (#384).
- `b3a70585` bump artist: fix CJK characters dropped on line wrap (characters were
  lost at every soft wrap; Skia read past the glyph array on the force-break path).
  Verified on the text_edit example across Skia/Cairo/Quartz2D (#430).
- `82a69cf8` fix Windows build warnings (#439): drop a self-assignment in
  busy_bar_base (-Wsequence-point); parenthesize win32 scroll-direction comparisons
  and default-init `view_info::_scroll_dir` (-Wparentheses,
  -Wmissing-field-initializers); make win32 DropTarget's destructor virtual
  (-Wdelete-non-virtual-dtor).

## 2026-06-04 -- text selection and GTK partial-refresh fixes

**TL;DR:** Double-click word selection uses artist's UAX-29 word boundaries, and a
GTK partial-refresh offset bug that left edges unpainted is fixed.

- `0e373b2e` text_box: select whole words on double-click and fix the next-word
  caret. Artist `word_break` now exposes UAX-29 boundaries (a break after a word's
  last character); consume them so the first word on a line selects fully and
  Ctrl+Right lands after the word, not on its last character. Bumps the artist
  submodule for the word_break change and the earlier GTK+Cairo device_to_user fix.
- `da614b5f` gtk host: fix partial refresh invalidating the wrong region.
  `base_view::refresh(rect)` added the widget allocation offset to the
  `queue_draw_area` coordinates, but the drawing area is windowless so the
  coordinates are already widget-local; the extra offset shifted every partial
  invalidation by the decoration margin, leaving the left/top edge (e.g. a
  first-character selection highlight) unpainted until a full expose. Use
  widget-local coordinates, matching master.

## 2026-06-02 -- 2026 integration landing (Artist 2026, Skia/Cairo, Linux/Windows, CI)

**TL;DR:** The 2024 Elements line is modernized to C++20 and integrated with the
upgraded Artist 2026 backend (Skia m148 + Cairo + Quartz2D) across macOS, Linux,
and Windows, with the R2-based Skia binary distribution and a backend x platform
CI matrix; master fixes are folded in and the lib/artist submodule is pointed at
the artist develop trunk.

- `f515a9ea` Elements 2024: C++20 concepts, API modernization, and documentation
  pass. `27fdd91b` sprite button & dial styler rework (SpriteSubject concepts).
  `5b377881` fixes: vmax_size (#424) and non-resizable window (#428).
- `6586954e` back-merge from master (2025-09). `cb0034bb` cherry-pick master fixes
  (#444 selection keys, #446 Asio) and cache Cairo Windows vcpkg deps.
- `3625921a` integrate the Artist 2026 Cairo backend into Elements. `59a45730`
  Skia 2026 sync, Linux/Windows host ports, backend x platform CI matrix.
- `a5677fa4` Skia binary distribution: R2 vcpkg cache + prebuilt bundles +
  compat gate + CMake presets (mirrors the artist scheme).
- `a23edb3b` point the lib/artist submodule at artist's canonical develop trunk
  (was on a now-retired work-branch commit; tracks `9219d1f`).
- `5c069ed1` README: refresh the 2026 news for the unified develop trunk (unified
  Skia + Quartz2D + Cairo on the upgraded Artist backend; default backends and the
  automatic prebuilt-Skia fetch).
