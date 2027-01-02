###############################################################################
#  Copyright (c) 2016-2026 Joel de Guzman
#
#  Distributed under the MIT License (https://opensource.org/licenses/MIT)
###############################################################################
cmake_minimum_required(VERSION 3.16.0)

# Configure with ELEMENTS_HOST_UI_LIBRARY=headless (and ELEMENTS_RECORDING=ON
# for journal-based checks) to run with no display. On a windowing host the
# tests make a real, unshown window, which on Linux needs a session or
# xvfb-run.
set(elements_test_sources
   test_main.cpp

   # The library's own tests
   lib/draw_cull_test.cpp
   lib/view_refresh_test.cpp
   lib/view_timer_test.cpp
   lib/kept_picture_test.cpp
   lib/view_canvas_test.cpp
   lib/linux_host_test.cpp
   lib/poll_fd_test.cpp
   lib/submenu_test.cpp
   lib/menubar_test.cpp
   lib/file_dialog_test.cpp
   lib/subview_test.cpp
   lib/button_tracking_test.cpp
   lib/curve_editor_test.cpp
   lib/undo_anchor_test.cpp
   lib/image_grid_test.cpp
   lib/button_body_test.cpp
   lib/icon_button_test.cpp
   lib/view_teardown_test.cpp
   lib/tri_thumb_test.cpp
   lib/thumbwheel_test.cpp
   lib/label_setters_test.cpp
   lib/heading_levels_test.cpp
   lib/max_size_test.cpp
   lib/input_box_test.cpp
   lib/text_box_caret_test.cpp
   lib/text_stress_test.cpp
   lib/utf8_test.cpp
   lib/image_test.cpp
   lib/status_bar_test.cpp
   lib/scroller_test.cpp
   lib/view_layers_test.cpp
   lib/child_window_test.cpp
   lib/split_test.cpp
   lib/dock_test.cpp
   lib/clipboard_test.cpp
   lib/popup_test.cpp
   lib/combo_box_test.cpp
   lib/fit_test.cpp
   lib/drag_and_drop_test.cpp
   lib/insertion_test.cpp
   lib/flow_drag_and_drop_test.cpp
   lib/flow_justify_test.cpp
   lib/drop_inserter_edit_test.cpp
   lib/insertion_of_test.cpp

   # The documentation's page tests, one per page, by section
   pages/aspects_test.cpp
   pages/view_test.cpp
   pages/support/canvas_test.cpp
   pages/support/context_test.cpp
   pages/support/theme_test.cpp
   pages/support/receivers_test.cpp
   pages/support/draw_utils_test.cpp
   pages/support/text_utils_test.cpp
   pages/support/icons_test.cpp
   pages/support/payload_test.cpp
   pages/support/clipboard_test.cpp
   pages/support/diagnostics_test.cpp
   pages/elements/element_test.cpp
   pages/elements/proxies_test.cpp
   pages/elements/indirection_test.cpp
   pages/elements/traversal_test.cpp
   pages/elements/composites_test.cpp
   pages/elements/selection_test.cpp
   pages/elements/trackers_test.cpp
   pages/elements/buttons_test.cpp
   pages/elements/sliders_test.cpp
   pages/elements/dials_test.cpp
   pages/elements/thumbwheels_test.cpp
   pages/elements/labels_test.cpp
   pages/elements/text_test.cpp
   pages/elements/images_test.cpp
   pages/elements/status_bars_test.cpp
   pages/elements/leds_test.cpp
   pages/elements/ports_test.cpp
   pages/elements/child_windows_test.cpp
   pages/elements/splits_test.cpp
   pages/elements/docking_test.cpp
   pages/elements/popups_test.cpp
   pages/elements/tooltips_test.cpp
   pages/elements/menus_test.cpp
   pages/elements/lists_test.cpp
   pages/elements/drag_and_drop_test.cpp
   pages/elements/visibility_test.cpp
   pages/elements/curve_editor_test.cpp
   pages/elements/swatches_test.cpp
   pages/application/app_test.cpp
   pages/application/window_test.cpp
   pages/tutorials_test.cpp
   pages/layout/sizing_test.cpp
   pages/layout/stretch_test.cpp
   pages/layout/span_test.cpp
   pages/layout/alignment_test.cpp
   pages/layout/margins_test.cpp
   pages/layout/scale_test.cpp
   pages/layout/fit_test.cpp
   pages/layout/floating_test.cpp
   pages/layout/tiles_test.cpp
   pages/layout/grids_test.cpp
   pages/layout/layers_test.cpp
   pages/layout/decks_test.cpp
   pages/layout/flow_test.cpp
   pages/layout/collapsible_test.cpp
   pages/styles/styles_test.cpp
   pages/styles/marks_test.cpp
   pages/styles/dialogs_test.cpp
   pages/styles/groups_test.cpp
   pages/styles/notebooks_test.cpp
   pages/styles/toggles_test.cpp
   pages/styles/sliders_style_test.cpp
   pages/styles/tracks_test.cpp
   pages/styles/captions_test.cpp
   pages/styles/text_entry_test.cpp
   pages/styles/curve_editor_style_test.cpp
   pages/styles/swatches_style_test.cpp
   pages/styles/menus_test.cpp
   pages/styles/decorations_test.cpp
   pages/styles/buttons_test.cpp
)

add_executable(elements_test ${elements_test_sources})
if (APPLE)
   # It runs the AppKit loop itself, to stop it without ending the process.
   set_source_files_properties(lib/view_teardown_test.cpp PROPERTIES
      COMPILE_FLAGS "-x objective-c++ -fobjc-arc")
   # It reads the menu bar back from AppKit.
   set_source_files_properties(lib/menubar_test.cpp PROPERTIES
      COMPILE_FLAGS "-x objective-c++ -fobjc-arc")
   # It reads the subviews back from AppKit.
   set_source_files_properties(lib/subview_test.cpp PROPERTIES
      COMPILE_FLAGS "-x objective-c++ -fobjc-arc")
   # It paints the view through AppKit's view.
   set_source_files_properties(lib/kept_picture_test.cpp PROPERTIES
      COMPILE_FLAGS "-x objective-c++ -fobjc-arc")
endif()

target_link_libraries(elements_test PRIVATE elements)

# The Linux host test pumps the window's events itself, as app::run does.
if (ELEMENTS_HOST_UI_LIBRARY STREQUAL "x11")
   find_package(X11 REQUIRED)
   target_link_libraries(elements_test PRIVATE X11::X11)
endif()

# The menu bar test reads the bar back from GTK; the tests pump GLib's loop.
if (ELEMENTS_HOST_UI_LIBRARY STREQUAL "gtk")
   find_package(PkgConfig REQUIRED)
   pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
   target_link_libraries(elements_test PRIVATE PkgConfig::GTK3)
endif()
target_include_directories(elements_test PRIVATE ${CMAKE_CURRENT_LIST_DIR})

# Artist's Quartz backend measures and draws text through Core Text and
# AppKit whatever the host is. The Cocoa host brings those in itself; the
# headless host brings in no windowing system at all, so the test names
# them.
if (APPLE)
   # SHELL: keeps each -framework with the name that follows it.
   target_link_options(elements_test PRIVATE
      "SHELL:-framework AppKit"
      "SHELL:-framework CoreFoundation"
      "SHELL:-framework CoreText"
   )
endif()

if (MSVC)
   set_property(TARGET elements_test PROPERTY
      MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
   )
   target_compile_options(elements_test PRIVATE /utf-8)

   # Windows has no rpath: a DLL is found next to the executable or on PATH.
   if (NOT CMAKE_VERSION VERSION_LESS 3.21)
      add_custom_command(
         TARGET elements_test POST_BUILD
         COMMAND ${CMAKE_COMMAND} -E
            $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:elements_test>>,copy_if_different,true>
            $<TARGET_RUNTIME_DLLS:elements_test> $<TARGET_FILE_DIR:elements_test>
         COMMAND_EXPAND_LISTS
      )
   endif()

   # Artist's prebuilt Skia and Cairo are DLLs that TARGET_RUNTIME_DLLS does
   # not list; copy them as ElementsConfigApp does for an app.
   get_property(prebuilt_dlls GLOBAL PROPERTY ARTIST_SKIA_RUNTIME_DLLS)
   get_property(cairo_dlls GLOBAL PROPERTY ARTIST_CAIRO_RUNTIME_DLLS)
   list(APPEND prebuilt_dlls ${cairo_dlls})
   if (prebuilt_dlls)
      add_custom_command(
         TARGET elements_test POST_BUILD
         COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${prebuilt_dlls} $<TARGET_FILE_DIR:elements_test>
         COMMAND_EXPAND_LISTS
      )
   endif()
endif()

# Where the documentation page tests write their figures.
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/results)
target_compile_definitions(elements_test PRIVATE
   RESULTS_PATH="${CMAKE_CURRENT_BINARY_DIR}/results/"
   EXAMPLES_PATH="${CMAKE_CURRENT_LIST_DIR}/../examples/"
)

# The fonts the widgets ask for at startup, laid out flat in resources/ as
# an application's are: on Windows and macOS, the font scan does not go into
# subdirectories.
file(GLOB ELEMENTS_TEST_FONTS ${CMAKE_CURRENT_LIST_DIR}/../resources/fonts/*)
file(
   COPY ${ELEMENTS_TEST_FONTS}
   DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/resources
)

include(CTest)
add_test(NAME elements_test COMMAND elements_test)

# A plugin's bundle with no Resources folder: the test sits where a
# plugin's code does, in Contents/MacOS, with no Contents/Resources.
if (APPLE)
   add_executable(no_resources_test lib/no_resources_test.cpp)
   target_link_libraries(no_resources_test PRIVATE elements)
   target_link_options(no_resources_test PRIVATE
      "SHELL:-framework AppKit"
      "SHELL:-framework CoreFoundation"
      "SHELL:-framework CoreText"
   )
   set_target_properties(no_resources_test PROPERTIES
      RUNTIME_OUTPUT_DIRECTORY
         ${CMAKE_CURRENT_BINARY_DIR}/no_resources.bundle/Contents/MacOS
   )
   add_test(NAME no_resources_test COMMAND no_resources_test)
endif()
