/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements/base_view.hpp>
#include <elements/subview.hpp>
#include <elements/view.hpp>
#include <elements/support/error_handler.hpp>
#include <artist/resources.hpp>
#include <artist/font.hpp>
#include <infra/assert.hpp>
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <memory>
#include <map>
#include <atomic>
#include <optional>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <infra/filesystem.hpp>
#include <elements/support/perf.hpp>
#include <chrono>

#if defined(ARTIST_SKIA)
# import <Metal/Metal.h>
# import <QuartzCore/CAMetalLayer.h>
# include <SkColorSpace.h>
# include <SkImage.h>
# include <SkPaint.h>
# include <SkSurface.h>
# include <SkCanvas.h>
# include <ganesh/GrDirectContext.h>
# include <ganesh/GrBackendSurface.h>
# include <ganesh/SkSurfaceGanesh.h>
# include <ganesh/mtl/GrMtlBackendContext.h>
# include <ganesh/mtl/GrMtlBackendSurface.h>
# include <ganesh/mtl/GrMtlDirectContext.h>
# include <ganesh/mtl/GrMtlTypes.h>
#elif defined(ARTIST_CAIRO)
# include <cairo-quartz.h>
#elif defined(ARTIST_QUARTZ_2D)
#else
# error Unknown Graphics Backend
#endif

#if ! __has_feature(objc_arc)
# error "ARC is off"
#endif

namespace ph = cycfi::elements;
namespace fs = cycfi::fs;
using key_map = std::map<ph::key_code, ph::key_action>;
using cycfi::artist::canvas;

///////////////////////////////////////////////////////////////////////////////
// Helper utils
namespace
{
   CFBundleRef get_bundle_from_executable(const char* filepath)
   {
      NSString* exec_str = [NSString stringWithCString:filepath encoding : NSUTF8StringEncoding];
      NSString* mac_os_str = [exec_str stringByDeletingLastPathComponent];
      NSString* contents_str = [mac_os_str stringByDeletingLastPathComponent];
      NSString* bundleStr = [contents_str stringByDeletingLastPathComponent];
      return CFBundleCreate(0, (CFURLRef)[NSURL fileURLWithPath:bundleStr isDirectory : YES]);
   }

   CFBundleRef get_current_bundle()
   {
      Dl_info info;
      if (dladdr((const void*)get_current_bundle, &info) && info.dli_fname)
         return get_bundle_from_executable(info.dli_fname);
      return 0;
   }

   void activate_font(fs::path font_path)
   {
      auto furl = [NSURL fileURLWithPath : [NSString stringWithUTF8String : font_path.c_str()]];
      CYCFI_ASSERT(furl, "Error: Unexpected missing font.");

      CFErrorRef error = nullptr;
      if (!CTFontManagerRegisterFontsForURL(
            (__bridge CFURLRef) furl, kCTFontManagerScopeProcess, &error))
      {
         // A false return for an already-registered font is benign (the font is
         // available), not a load failure -- don't report it.
         auto code = error ? CFErrorGetCode(error) : 0;
         if (error)
            CFRelease(error);
         if (code != kCTFontManagerErrorAlreadyRegistered)
            ph::error_handler::get().on_resource_error(
               ph::error_id::font_load_failed,
               "font registration failed: " + font_path.string());
      }
   }

   // Empty when there is no bundle to ask.
   void get_resource_path(char resource_path[])
   {
      resource_path[0] = '\0';
      CFBundleRef main_bundle = get_current_bundle();
      if (!main_bundle)
         return;
      CFURLRef resources_url = CFBundleCopyResourcesDirectoryURL(main_bundle);
      if (resources_url)
      {
         CFURLGetFileSystemRepresentation(
            resources_url, TRUE, (UInt8*) resource_path, PATH_MAX);
         CFRelease(resources_url);
      }
      CFRelease(main_bundle);
   }

   struct resource_setter
   {
      resource_setter()
      {
         // Before anything else, set the working directory so we can access
         // our resources
         char resource_path[PATH_MAX];
         get_resource_path(resource_path);
         if (!*resource_path)
            return;
         cycfi::artist::add_search_path(resource_path);

         // Load the user fonts from the Resource folder. Normally this is
         // automatically done on application startup, but for plugins, we
         // need to explicitly load the user fonts ourself. A plugin may have
         // no Resources folder, and this runs as the host loads it, where
         // nothing would catch a throw.
         std::error_code ec;
         for (fs::directory_iterator it{resource_path, ec}, end;
            !ec && it != end; it.increment(ec))
         {
            if (it->path().extension() == ".ttf")
               activate_font(it->path());
         }
      }
   };
}

namespace cycfi::elements
{
   void init_resources()
   {
      static resource_setter init_;
   }
}

namespace cycfi::artist
{
   void init_paths()
   {
      // Before anything else, set the working directory so we can access
      // our resources
      char resource_path[PATH_MAX];
      get_resource_path(resource_path);
      add_search_path(resource_path);
   }

   // This is declared in font.hpp
   fs::path get_user_fonts_directory()
   {
      char resource_path[PATH_MAX];
      get_resource_path(resource_path);
      return fs::path(resource_path);
   }
}

namespace cycfi::elements
{
   // These functions are defined in key.mm:
   key_code    translate_key(unsigned int key);
   int         translate_flags(NSUInteger flags);
   NSUInteger  translate_key_to_modifier_flag(key_code key);
}

namespace
{
   // Defines a constant for empty ranges in NSTextInputClient
   NSRange const kEmptyRange = {NSNotFound, 0};

   std::u32string utf32_of(NSString* s)
   {
      NSData* d = [s dataUsingEncoding : NSUTF32LittleEndianStringEncoding];
      return {static_cast<char32_t const*>([d bytes]), [d length] / sizeof(char32_t)};
   }

   float transformY(float y)
   {
      return CGDisplayBounds(CGMainDisplayID()).size.height - y;
   }

   ph::mouse_button get_button(NSEvent* event, NSView* self, ph::mouse_button::what what, bool down = true)
   {
      auto pos = [event locationInWindow];
      auto click_count = [event clickCount];
      auto const mods = ph::translate_flags([event modifierFlags]);
      pos = [self convertPoint:pos fromView:nil];

      return {
         down,
         int(click_count),
         what,
         mods,
         {float(pos.x), float(pos.y)}
      };
   }

   bool handle_key(key_map& keys, ph::base_view& _view, ph::key_info k)
   {
      using ph::key_action;
      bool repeated = false;

      if (k.action == key_action::release && keys[k.key] == key_action::release)
         return false;

      if (k.action == key_action::press && keys[k.key] == key_action::press)
         repeated = true;

      keys[k.key] = k.action;

      if (repeated)
         k.action = key_action::repeat;

      return _view.key(k);
   }

   void get_window_pos(NSWindow* window, int& xpos, int& ypos)
   {
      NSRect const content_rect =
         [window contentRectForFrameRect:[window frame]];

      xpos = content_rect.origin.x;
      ypos = transformY(content_rect.origin.y + content_rect.size.height);
   }

   bool handle_text(ph::base_view& _view, ph::text_info info)
   {
      if (info.codepoint < 32 || (info.codepoint > 126 && info.codepoint < 160))
         return false;
      return _view.text(info);
   }

   ////////////////////////////////////////////////////////////////////////////
   // Pasteboards: the clipboard is the general pasteboard, and a drop comes
   // on the dragging pasteboard. Both are read and written the same way.
   ////////////////////////////////////////////////////////////////////////////

   using type_map = std::vector<std::pair<std::string, NSPasteboardType>>;

   // The MIME types with a pasteboard type of their own, which the system
   // declares. Any other MIME type goes on the pasteboard under its own
   // name, which the pasteboard takes as a type of its own making.
   type_map const& known_types()
   {
      static type_map const types = []
      {
         type_map types = {
            {"text/plain", NSPasteboardTypeString},
            {"text/uri-list", NSPasteboardTypeFileURL},
            {"text/html", NSPasteboardTypeHTML},
            {"text/rtf", NSPasteboardTypeRTF},
            {"text/csv", @"public.comma-separated-values-text"},
            {"application/json", @"public.json"},
            {"application/pdf", NSPasteboardTypePDF},
            {"image/png", NSPasteboardTypePNG},
            {"image/tiff", NSPasteboardTypeTIFF},
            {"image/jpeg", @"public.jpeg"},
            {"image/gif", @"com.compuserve.gif"},
            {"image/svg+xml", @"public.svg-image"}
         };
         return types;
      }();
      return types;
   }

   NSPasteboardType pasteboard_type(std::string const& mime)
   {
      for (auto const& [m, type] : known_types())
      {
         if (m == mime)
            return type;
      }
      return [NSString stringWithUTF8String : mime.c_str()];
   }

   // The MIME type of a pasteboard type, or empty if it has none: a
   // pasteboard type of its own we do not know, or another name for one
   // we do.
   std::string mime_type(NSPasteboardType type)
   {
      for (auto const& [mime, t] : known_types())
      {
         if ([t isEqualToString : type])
            return mime;
      }
      std::string name = [type UTF8String];
      if (name.find('/') != std::string::npos)
         return name;
      return {};
   }

   std::vector<std::string> pasteboard_mime_types(NSPasteboard* pasteboard)
   {
      std::vector<std::string> types;
      for (NSPasteboardType type in [pasteboard types])
      {
         auto mime = mime_type(type);
         if (!mime.empty() && std::find(types.begin(), types.end(), mime) == types.end())
            types.push_back(mime);
      }
      return types;
   }

   std::string file_paths(NSPasteboard* pasteboard)
   {
      NSDictionary* options = @{NSPasteboardURLReadingFileURLsOnlyKey:@YES};
      NSArray* urls = [pasteboard readObjectsForClasses : @[[NSURL class]] options : options];
      std::string paths;
      for (NSURL* url in urls)
      {
         if (!paths.empty())
            paths += "\n";
         paths += std::string("file://") + [url fileSystemRepresentation];
      }
      return paths;
   }

   // Whether the pasteboard holds the MIME type. Asked of the pasteboard,
   // not looked up in its types: it may list a type under another name of
   // its own making.
   bool pasteboard_has(NSPasteboard* pasteboard, std::string const& mime)
   {
      return [pasteboard availableTypeFromArray : @[pasteboard_type(mime)]] != nil;
   }

   ph::payload read_pasteboard(NSPasteboard* pasteboard, ph::mime_types const& types)
   {
      ph::payload result;
      for (auto const& mime : types)
      {
         if (!pasteboard_has(pasteboard, mime))
            continue;

         if (mime == "text/plain")
         {
            if (NSString* text = [pasteboard stringForType : NSPasteboardTypeString])
               result[mime] = std::string{[text UTF8String]};
         }
         else if (mime == "text/uri-list")
         {
            if (auto paths = file_paths(pasteboard); !paths.empty())
               result[mime] = paths;
         }
         else if (NSData* data = [pasteboard dataForType : pasteboard_type(mime)])
         {
            auto const* p = static_cast<char const*>([data bytes]);
            if (mime.substr(0, 5) == "text/")
               result[mime] = std::string(p, [data length]);
            else
               result[mime] = std::vector<std::byte>(
                  reinterpret_cast<std::byte const*>(p),
                  reinterpret_cast<std::byte const*>(p) + [data length]);
         }
      }
      return result;
   }

   NSData* as_data(ph::payload_data const& data)
   {
      if (auto const* s = std::get_if<std::string>(&data))
         return [NSData dataWithBytes : s->data() length : s->size()];
      auto const& b = std::get<std::vector<std::byte>>(data);
      return [NSData dataWithBytes : b.data() length : b.size()];
   }

   void write_pasteboard(NSPasteboard* pasteboard, ph::payload const& data)
   {
      [pasteboard clearContents];

      // Files go first, an item each; the other formats go on the first.
      if (auto i = data.find("text/uri-list"); i != data.end())
      {
         NSMutableArray* urls = [NSMutableArray array];
         for (auto const& path : ph::get_filepaths(data))
         {
            [urls addObject : [NSURL fileURLWithFileSystemRepresentation : path.c_str()
               isDirectory : NO relativeToURL : nil]];
         }
         if ([urls count])
            [pasteboard writeObjects : urls];
      }

      for (auto const& [mime, entry] : data)
      {
         if (mime == "text/uri-list")
            continue;
         if (mime == "text/plain")
         {
            auto text = ph::get_plain_text(data);
            NSString* s = [[NSString alloc] initWithBytes : text.data()
               length : text.size() encoding : NSUTF8StringEncoding];
            if (s)
               [pasteboard setString : s forType : NSPasteboardTypeString];
         }
         else
         {
            [pasteboard setData : as_data(entry) forType : pasteboard_type(mime)];
         }
      }
   }

   // The pasteboard types a view takes drops of, which it names before any
   // drag begins: those of the MIME types its elements take, or, until it
   // is told them, the known ones.
   NSArray* drop_types(std::optional<ph::mime_types> const& accepted)
   {
      NSMutableArray* types = [NSMutableArray array];
      if (accepted)
      {
         for (auto const& mime : *accepted)
            [types addObject : pasteboard_type(mime)];
      }
      else
      {
         for (auto const& [mime, type] : known_types())
            [types addObject : type];
      }
      return types;
   }
}

///////////////////////////////////////////////////////////////////////////////
// ElementsView Interface

// The Objective-C runtime keeps one flat namespace of class names for the
// whole process, so a plugin's view class has to be named apart from any
// other Elements in the host. ELEMENTS_CLASS_PREFIX supplies the name.
//
// It takes two steps to paste: ## suppresses expansion of its operands,
// so pasting the prefix directly would name the class after the macro
// rather than its value.
#if !defined(ELEMENTS_CLASS_PREFIX)
# define ELEMENTS_CLASS_PREFIX
#endif

#define ELEMENTS_PASTE_(a, b) a##b
#define ELEMENTS_PASTE(a, b) ELEMENTS_PASTE_(a, b)
#define ELEMENTS_VIEW_CLASS ELEMENTS_PASTE(ELEMENTS_CLASS_PREFIX, ElementsView)

@interface ELEMENTS_VIEW_CLASS : NSView <NSTextInputClient>
{
   NSTimer*                         _task;         // see poll_asap
   std::atomic<bool>                _poll_posted;  // a poll on its way
   NSTrackingArea*                  _tracking_area;
   NSWindow*                        _notified_window;
   NSMutableAttributedString*       _marked_text;
   key_map                          _keys;
   bool                             _start;
   ph::base_view*                   _view;
   float                            _scale;

#if defined(ARTIST_SKIA)
   id<MTLDevice>                    _device;
   id<MTLCommandQueue>              _queue;
   CAMetalLayer*                    _metal_layer;
   sk_sp<GrDirectContext>           _gr_context;
   sk_sp<SkSurface>                 _kept;         // see draw_kept
   float                            _kept_scale;
   std::vector<SkRect>              _refreshed;    // see refreshed
   NSScreen*                        _last_screen;
#else
   NSBitmapImageRep*                _perf_rep;
#endif

   bool                             _text_inserted;
   NSRect                           _text_caret;   // in view coordinates
   bool                             _on_subview;   // pointer over one
}

- (void) set_text_caret : (NSRect) caret;

@end

// The rest of this file knows the class as ElementsView. With no prefix
// that is its name already, and an alias of a name to itself is an error,
// so the alias is only made when there is a prefix. Pasting the prefix
// onto 1 gives the literal 1 only when the prefix is empty; any other
// result is an identifier, which the preprocessor takes as 0.
#if ELEMENTS_PASTE(ELEMENTS_CLASS_PREFIX, 1) != 1
@compatibility_alias ElementsView ELEMENTS_VIEW_CLASS;
#endif

@implementation ElementsView

- (void) elements_init : (ph::base_view*) view_
{
   cycfi::elements::init_resources();

   _view = view_;
   _start = true;
   _task =
      [NSTimer scheduledTimerWithTimeInterval : 1.0 / 60 // see poll_asap
           target : self
         selector : @selector(on_tick:)
         userInfo : nil
          repeats : YES
      ];

   // The common modes include event tracking, so the timer, and with it
   // animation, keeps running while the window is resized or a menu is open.
   // The main queue is served in them too.
   [[NSRunLoop currentRunLoop] addTimer : _task forMode : NSRunLoopCommonModes];

   _tracking_area = nil;
   [self updateTrackingAreas];

   _marked_text = [[NSMutableAttributedString alloc] init];

   // Measuring (ELEMENTS_PERF) renders at 1x, so the pixel count matches a
   // scale-1 display on the other machines.
   NSRect user = {{ 0, 0}, {100, 100}};
   NSRect backing_bounds = [self convertRectToBacking : user];
   _scale = cycfi::elements::perf::enabled()?
      1.0f : backing_bounds.size.height / user.size.height;

#if defined(ARTIST_SKIA)
   // Metal device and command queue.
   _device = MTLCreateSystemDefaultDevice();
   if (!_device)
   {
      ph::error_handler::get().on_render_error(
         ph::error_id::no_gpu_device, "No Metal device found");
      throw std::runtime_error{"No Metal device found"};
   }
   _queue = [_device newCommandQueue];

   // A render-on-demand CAMetalLayer added as a *sublayer*. The view itself
   // stays layer-backed (not layer-hosting), so it keeps receiving drawRect:
   // from Elements' setNeedsDisplay:-driven invalidation; rendering happens in
   // the ARTIST_SKIA branch of drawRect:.
   _metal_layer = [CAMetalLayer layer];
   _metal_layer.device           = _device;
   _metal_layer.pixelFormat      = MTLPixelFormatBGRA8Unorm;
   _metal_layer.framebufferOnly  = NO;
   _metal_layer.contentsGravity  = kCAGravityTopLeft;
   _metal_layer.contentsScale    = _scale;
   _metal_layer.frame            = self.bounds;
   // Disable implicit CoreAnimation actions on the Metal sublayer: otherwise a
   // frame/bounds/position change (done every drawRect to track the view) is
   // animated over ~0.25s, so during live resize the layer lags the view and
   // snaps into place -- the gap-below-titlebar rubber-band on the Skia backend.
   _metal_layer.actions = @{
      @"frame"    : [NSNull null],
      @"bounds"   : [NSNull null],
      @"position" : [NSNull null],
      @"contents" : [NSNull null]
   };

   self.wantsLayer = YES;
   [self.layer addSublayer : _metal_layer];

   // Skia GrDirectContext over Metal.
   GrMtlBackendContext backend{};
   backend.fDevice.retain((__bridge GrMTLHandle)_device);
   backend.fQueue.retain((__bridge GrMTLHandle)_queue);
   _gr_context = GrDirectContexts::MakeMetal(backend);
   if (!_gr_context)
   {
      ph::error_handler::get().on_render_error(
         ph::error_id::graphics_context_failed,
         "Failed to create Skia Metal GrDirectContext");
      throw std::runtime_error{"Failed to create Skia Metal GrDirectContext"};
   }
#endif

   [self setPostsBoundsChangedNotifications : YES];
   _text_inserted = false;

   [self registerForDraggedTypes : drop_types(std::nullopt)];
}

- (void) dealloc
{
   [[NSNotificationCenter defaultCenter] removeObserver : self];
   _task = nil;
   _view = nullptr;
#if defined(ARTIST_SKIA)
   _kept.reset();
   _gr_context.reset();
#endif
}

- (void) viewDidMoveToWindow
{
   if (self.window)
   {
      [self attach_window_notifications];
      [[self window] makeFirstResponder : self];
   }
   else
   {
      [self detach_window_notifications];
   }
}

- (void) setFrameSize : (NSSize) newSize
{
   [super setFrameSize : newSize];
   if (_view)
      _view->on_size_change({float(newSize.width), float(newSize.height)});
}

- (void) viewDidChangeBackingProperties
{
   [super viewDidChangeBackingProperties];
   if (cycfi::elements::perf::enabled())
      return;
   NSRect user = {{0, 0}, {100, 100}};
   NSRect backing = [self convertRectToBacking : user];
   float scale = backing.size.height / user.size.height;
   if (scale != _scale)
   {
      _scale = scale;
#if defined(ARTIST_SKIA)
      _metal_layer.contentsScale = _scale;
#endif
      if (_view)
         _view->on_scale_change(_scale);
   }
}

- (float) hdpi_scale
{
   return _scale;
}

// The view is polled when it asks to be, from any thread, through the
// main queue: at most one poll is on its way. Left alone, the task timer
// polls it 60 times a second, for what is given to the view's io context
// without the view being told.
- (void) poll
{
   if (_view)
      _view->poll();
}

- (void) on_tick : (id) sender
{
   [self poll];
}

- (void) poll_asap
{
   if (_poll_posted.exchange(true))
      return;
   __weak ElementsView* weak_self = self;
   dispatch_async(dispatch_get_main_queue(),
      ^{
         ElementsView* self_ = weak_self;
         if (self_)
         {
            self_->_poll_posted = false;
            [self_ poll];
         }
      }
   );
}

// The window notifications follow the window the view is in, which a view
// made before it is parented (a plugin editor) does not have yet. They are
// attached when the view lands in a window and detached when it leaves,
// never with a nil window: that would mean every window, and a removal
// later, naming the window, would not find them.
- (void) attach_window_notifications
{
   auto* window_ = [self window];
   if (!window_ || window_ == _notified_window)
      return;
   [self detach_window_notifications];

   auto* center = [NSNotificationCenter defaultCenter];

   [center
      addObserver : self
         selector : @selector(windowDidBecomeKey:)
             name : NSWindowDidBecomeKeyNotification
           object : window_
   ];

   [center
      addObserver : self
         selector : @selector(windowDidResignKey:)
             name : NSWindowDidResignMainNotification
           object : window_
   ];

   [center
      addObserver : self
         selector : @selector(windowWillClose:)
             name : NSWindowWillCloseNotification
           object : window_
   ];

#if defined(ARTIST_SKIA)
   [center
      addObserver : self
         selector : @selector(windowDidMove:)
             name : NSWindowDidMoveNotification
           object : window_
   ];
#endif

   _notified_window = window_;
}

- (void) detach_window_notifications
{
   if (!_notified_window)
      return;

   auto* center = [NSNotificationCenter defaultCenter];
   [center
      removeObserver : self
                name : NSWindowDidBecomeKeyNotification
              object : _notified_window
   ];
   [center
      removeObserver : self
                name : NSWindowDidResignMainNotification
              object : _notified_window
   ];
   [center
      removeObserver : self
                name : NSWindowWillCloseNotification
              object : _notified_window
   ];
   [center
      removeObserver : self
                name : NSWindowDidMoveNotification
              object : _notified_window
   ];
   _notified_window = nil;
}

- (void) attach_notifications
{
   [self attach_window_notifications];

#if defined(ARTIST_SKIA)
   auto* center = [NSNotificationCenter defaultCenter];
   // AppKit terminates by calling exit() without deallocating the view, so the
   // Skia GrDirectContext would otherwise be destroyed during C++ static
   // teardown with live GPU resources — tripping Skia's debug leak assert.
   // Release it explicitly while Metal is still valid.
   [center
      addObserver : self
         selector : @selector(applicationWillTerminate:)
             name : NSApplicationWillTerminateNotification
           object : nil
   ];

   _last_screen = self.window.screen;
#endif

   // Deferred so on_open runs after construction (see logging docs).
   __weak ElementsView* weak_self = self;
   dispatch_async(dispatch_get_main_queue(), ^{
      ElementsView* strong_self = weak_self;
      if (strong_self && strong_self->_view)
      {
         auto b = [strong_self bounds].size;
         strong_self->_view->on_open(
            {float(b.width), float(b.height)}, strong_self->_scale);
      }
   });
}

#if defined(ARTIST_SKIA)
- (void) applicationWillTerminate : (NSNotification*) notification
{
   _kept.reset();
   if (_gr_context)
   {
      _gr_context->releaseResourcesAndAbandonContext();
      _gr_context.reset();
   }
   _metal_layer = nil;
}
#endif

- (void) detach_notifications
{
   [self detach_window_notifications];
   // Whatever else was registered, gone with the view.
   [[NSNotificationCenter defaultCenter] removeObserver : self];
}

- (void) detach_timer
{
   [_task invalidate];
}

// The C++ view is gone. A host may keep this NSView alive past it, and the
// deferred on_open, queued in attach_notifications, may still run; it
// checks _view. The rest stop with the C++ view: the timer is invalidated,
// and a view out of its window gets no drawing or events. The GPU context
// goes too, and the GPU memory with it: the NSView may live on until exit,
// past the terminate notification it no longer observes.
- (void) elements_detach
{
   _view = nullptr;
#if defined(ARTIST_SKIA)
   _kept.reset();
   if (_gr_context)
   {
      _gr_context->releaseResourcesAndAbandonContext();
      _gr_context.reset();
   }
   _metal_layer = nil;
#endif
}

- (BOOL) canBecomeKeyView
{
   return YES;
}

- (BOOL) acceptsFirstResponder
{
   return YES;
}

-(BOOL) isFlipped
{
   return YES;
}

- (BOOL) canBecomeKeyWindow
{
   return YES;
}

- (BOOL) canBecomeMainWindow
{
   return YES;
}

#if defined(ARTIST_SKIA)
// An area the view asked to refresh. AppKit hands drawRect: one rectangle
// around all of them, which for a few small areas far apart (the meters of
// a console) is most of the view. They are kept here, apart, for the next
// paint. More than max_refreshed of them are not worth a walk of the view
// each, and become one area around them all.
- (void) refreshed : (NSRect) r
{
   constexpr std::size_t max_refreshed = 32;

   auto const area = SkRect::MakeXYWH(
      r.origin.x, r.origin.y, r.size.width, r.size.height);
   for (auto const& held : _refreshed)
   {
      if (held.contains(area))
         return;
   }
   if (_refreshed.size() < max_refreshed)
   {
      _refreshed.push_back(area);
      return;
   }
   for (std::size_t i = 1; i != _refreshed.size(); ++i)
      _refreshed[0].join(_refreshed[i]);
   _refreshed[0].join(area);
   _refreshed.resize(1);
}

// The areas a paint draws, widened to whole pixels so that their clips
// have hard edges: an antialiased edge would blend the new drawing with
// the old along it. They are the areas the view asked to refresh when
// AppKit's rectangle is no more than what surrounds those; otherwise AppKit
// wants something drawn that the view did not ask for, and its rectangle
// is drawn, with any refreshed area outside it.
- (std::vector<SkRect>) areas_to_draw : (NSRect) dirty
{
   auto const asked = SkRect::MakeXYWH(
      dirty.origin.x, dirty.origin.y, dirty.size.width, dirty.size.height);
   SkRect around = SkRect::MakeEmpty();
   for (auto const& area : _refreshed)
      around.join(area);

   std::vector<SkRect> areas;
   if (!_refreshed.empty() && around.makeOutset(1, 1).contains(asked))
   {
      areas = _refreshed;
   }
   else
   {
      areas.push_back(asked);
      for (auto const& area : _refreshed)
      {
         if (!asked.contains(area))
            areas.push_back(area);
      }
   }

   for (auto& r : areas)
   {
      r.setLTRB(
         std::floor(r.left() * _scale) / _scale
       , std::floor(r.top() * _scale) / _scale
       , std::ceil(r.right() * _scale) / _scale
       , std::ceil(r.bottom() * _scale) / _scale
      );
   }
   return areas;
}

// Each drawable of the Metal layer is another texture, holding an older
// picture or none, so drawing only the dirty areas into it would leave the
// rest wrong. They are drawn into a picture of the view that is kept
// between paints instead, and each paint copies all of it to the drawable:
// a paint then costs what its dirty areas hold, not the whole view.
//
// Each dirty area (see areas_to_draw) is cleared, clipped to and drawn on
// its own, and the view culls what lies outside the clip.
//
// Returns false, with nothing drawn, when there is no picture to keep
// (it could not be made, or a benchmark is timing whole frames).
- (bool) draw_kept : (SkSurface*) target : (NSRect) dirty
{
   if (cycfi::elements::perf::enabled())
      return false;

   int const w = target->width();
   int const h = target->height();
   std::vector<SkRect> areas;

   if (!_kept || _kept->width() != w || _kept->height() != h
      || _kept_scale != _scale)
   {
      _kept = target->makeSurface(w, h);
      _kept_scale = _scale;
      if (!_kept)
         return false;
      areas.push_back(SkRect::MakeWH(w / _scale, h / _scale));
   }
   else
   {
      areas = [self areas_to_draw : dirty];
   }
   _refreshed.clear();

   SkCanvas* kept_canvas = _kept->getCanvas();
   kept_canvas->save();
   kept_canvas->scale(_scale, _scale);
   auto cnv = canvas{kept_canvas};
   for (auto const& area : areas)
   {
      auto state = cnv.new_state();
      kept_canvas->clipRect(area, false);
      kept_canvas->clear(SK_ColorTRANSPARENT);
      _view->draw(cnv);
   }
   kept_canvas->restore();

   SkPaint copy;
   copy.setBlendMode(SkBlendMode::kSrc);
   _kept->draw(target->getCanvas(), 0, 0, SkSamplingOptions(), &copy);
   return true;
}
#endif

- (void) drawRect : (NSRect)dirty
{
   [super drawRect : dirty];

#if defined(ARTIST_QUARTZ_2D)

   auto context = NSGraphicsContext.currentContext.CGContext;
   auto cnv = canvas{(cycfi::artist::canvas_impl*) context};
   auto _perf_t0 = std::chrono::steady_clock::now();
   _view->draw(cnv);
   CGContextFlush(context);
   if (!cycfi::elements::perf::enabled())
   {
      auto const b = [self bounds];
      cycfi::elements::perf::set_pixel_size(
         int(b.size.width * _scale + 0.5f), int(b.size.height * _scale + 0.5f));
      cycfi::elements::perf::record(
         std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - _perf_t0).count());
   }

#elif defined(ARTIST_SKIA)


   // Keep the Metal layer sized to the view (handles HiDPI + live resize).
   auto bounds = [self bounds];
   _metal_layer.frame = bounds;
   int w = int(std::ceil(bounds.size.width  * _scale));
   int h = int(std::ceil(bounds.size.height * _scale));
   if (w <= 0 || h <= 0)
      return;
   if (int(_metal_layer.drawableSize.width) != w ||
       int(_metal_layer.drawableSize.height) != h)
      _metal_layer.drawableSize = CGSizeMake(w, h);

   if (cycfi::elements::perf::enabled())
      _metal_layer.displaySyncEnabled = NO;   // measure throughput, not refresh
   id<CAMetalDrawable> drawable = [_metal_layer nextDrawable];
   if (drawable && _gr_context)
   {
      GrMtlTextureInfo tex_info;
      tex_info.fTexture.retain((__bridge GrMTLHandle)drawable.texture);
      auto backend_rt = GrBackendRenderTargets::MakeMtl(w, h, tex_info);

      auto surface = SkSurfaces::WrapBackendRenderTarget(
         _gr_context.get(), backend_rt,
         kTopLeft_GrSurfaceOrigin,     // Metal: Y=0 at top, no flip needed
         kBGRA_8888_SkColorType, nullptr, nullptr);

      if (surface)
      {
         auto _perf_t0 = std::chrono::steady_clock::now();
         if (![self draw_kept : surface.get() : dirty])
         {
            SkCanvas* gpu_canvas = surface->getCanvas();
            gpu_canvas->save();
            gpu_canvas->scale(_scale, _scale);
            auto cnv = canvas{gpu_canvas};
            _view->draw(cnv);
            gpu_canvas->restore();
         }

         _gr_context->flushAndSubmit(surface.get(),
            cycfi::elements::perf::enabled()? GrSyncCpu::kYes : GrSyncCpu::kNo);
         double _perf_ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - _perf_t0).count();

         id<MTLCommandBuffer> cmd = [_queue commandBuffer];
         [cmd presentDrawable : drawable];
         [cmd commit];
         cycfi::elements::perf::set_pixel_size(w, h);
         cycfi::elements::perf::record(_perf_ms);
      }
   }
#elif defined(ARTIST_CAIRO)


   auto w = [self bounds].size.width;
   auto h = [self bounds].size.height;

   auto context_ref = NSGraphicsContext.currentContext.CGContext;
   cairo_surface_t* surface = cairo_quartz_surface_create_for_cg_context(context_ref, w, h);
   cairo_t* context = cairo_create(surface);

   auto cnv = canvas{context};
   auto _perf_t0 = std::chrono::steady_clock::now();
   _view->draw(cnv);
   cairo_surface_flush(surface);
   CGContextFlush(context_ref);
   double _perf_ms = std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - _perf_t0).count();

   cairo_surface_destroy(surface);
   cairo_destroy(context);
   if (!cycfi::elements::perf::enabled())
   {
      cycfi::elements::perf::set_pixel_size(int(w * _scale + 0.5f), int(h * _scale + 0.5f));
      cycfi::elements::perf::record(_perf_ms);
   }
#endif
}

- (void) mouseDown : (NSEvent*) event
{
   _view->click(get_button(event, self, ph::mouse_button::left));
   [self displayIfNeeded];
}

- (void) otherMouseDown : (NSEvent*) event
{
   if ([event buttonNumber] == 2)
   {
      _view->click(get_button(event, self, ph::mouse_button::middle));
      [self displayIfNeeded];
   }
}

- (void) rightMouseDown : (NSEvent*) event
{
   _view->click(get_button(event, self, ph::mouse_button::right));
   [self displayIfNeeded];
}

- (void) mouseDragged : (NSEvent*) event
{
   _view->drag(get_button(event, self, ph::mouse_button::left));
   [self displayIfNeeded];
}

- (void) otherMouseDragged : (NSEvent*) event
{
   if ([event buttonNumber] == 2)
   {
      _view->drag(get_button(event, self, ph::mouse_button::middle));
      [self displayIfNeeded];
   }
}

- (void) rightMouseDragged : (NSEvent*) event
{
   _view->drag(get_button(event, self, ph::mouse_button::right));
   [self displayIfNeeded];
}

- (void) mouseUp : (NSEvent*) event
{
   _view->click(get_button(event, self, ph::mouse_button::left, false));
   [self displayIfNeeded];
}

- (void) otherMouseUp : (NSEvent*) event
{
   if ([event buttonNumber] == 2)
   {
      _view->click(get_button(event, self, ph::mouse_button::middle, false));
      [self displayIfNeeded];
   }
}

- (void) rightMouseUp : (NSEvent*) event
{
   _view->click(get_button(event, self, ph::mouse_button::right, false));
   [self displayIfNeeded];
}

- (void) updateTrackingAreas
{
   if (_tracking_area != nil)
      [self removeTrackingArea : _tracking_area];

   NSTrackingAreaOptions const options =
         NSTrackingMouseEnteredAndExited |
         NSTrackingActiveAlways |
         NSTrackingMouseMoved
      ;

   _tracking_area =
      [[NSTrackingArea alloc]
         initWithRect : [self bounds]
              options : options
                owner : self
             userInfo : nil
      ];

    [self addTrackingArea : _tracking_area];
    [super updateTrackingAreas];
}

- (void) mouseEntered : (NSEvent*) event
{
   [[self window] setAcceptsMouseMovedEvents : YES];
   auto pos = [event locationInWindow];
   pos = [self convertPoint : pos fromView : nil];
   ph::point const p{float(pos.x), float(pos.y)};
   _on_subview = _view->on_subview(p);
   if (!_on_subview)
      _view->cursor(p, ph::cursor_tracking::entering);
   [self displayIfNeeded];
}

- (void) mouseExited : (NSEvent*) event
{
   [[self window] setAcceptsMouseMovedEvents : NO];
   auto pos = [event locationInWindow];
   pos = [self convertPoint : pos fromView : nil];
   ph::point const p{float(pos.x), float(pos.y)};
   if (!_on_subview)
      _view->cursor(p, ph::cursor_tracking::leaving);
   _on_subview = false;
   [self displayIfNeeded];
}

// The tracking area covers the subviews too. Over one, the pointer has
// left the view as far as its elements are concerned.
- (void) mouseMoved : (NSEvent*) event
{
   auto pos = [event locationInWindow];
   pos = [self convertPoint : pos fromView : nil];
   ph::point const p{float(pos.x), float(pos.y)};
   bool const on_subview = _view->on_subview(p);
   if (on_subview != _on_subview)
   {
      _on_subview = on_subview;
      _view->cursor(p, on_subview?
         ph::cursor_tracking::leaving : ph::cursor_tracking::entering);
   }
   else if (!on_subview)
   {
      _view->cursor(p, ph::cursor_tracking::hovering);
   }
   [self displayIfNeeded];
   [super mouseMoved: event];
}

- (void) scrollWheel : (NSEvent*) event
{
   float delta_x = [event scrollingDeltaX];
   float delta_y = [event scrollingDeltaY];

   // A subview that does not take the wheel passes it up the responder
   // chain, here. It is not the elements' to take.
   auto pos = [event locationInWindow];
   pos = [self convertPoint:pos fromView:nil];
   ph::point const p{float(pos.x), float(pos.y)};
   bool const moved = fabs(delta_x) > 0.0 || fabs(delta_y) > 0.0;
   if (moved && !_view->on_subview(p))
      _view->scroll({delta_x, delta_y}, p);
   [self displayIfNeeded];
}

- (void) keyDown : (NSEvent*) event
{
   auto key = ph::translate_key([event keyCode]);
   auto mods = ph::translate_flags([event modifierFlags]);

   // MacOS specific translations
   if (key == ph::key_code::up && (mods & ph::mod_action))
   {
      mods &= ~ph::mod_action;
      key = ph::key_code::home;
   }
   else if (key == ph::key_code::down && (mods & ph::mod_action))
   {
      mods &= ~ph::mod_action;
      key = ph::key_code::end;
   }
   // While an input method is composing, its keys are its own: Return,
   // the arrows and Backspace work on the composition, not the text.
   if ([self hasMarkedText])
   {
      [self interpretKeyEvents : [NSArray arrayWithObject : event]];
      return;
   }

   bool handled = handle_key(_keys, *_view, {key, ph::key_action::press, mods});
   _text_inserted = false;
   [self interpretKeyEvents : [NSArray arrayWithObject : event]];
   if (!handled && !_text_inserted)
      [[self nextResponder] keyUp : event];
}

// A key struck with Command is a key equivalent, and Cocoa offers it to
// the key window's views and then to the menus before it would ever
// arrive as keyDown. A view hosted in another application, a plugin in
// a DAW say, never sees such a key through keyDown at all: the host's
// own commands take it first. Claiming it here, the view is asked
// first. Only a Command chord is looked at, and only one the view
// handles is claimed; the rest go on to the host as before.
- (BOOL) performKeyEquivalent : (NSEvent*) event
{
   if (!([event modifierFlags] & NSEventModifierFlagCommand))
      return [super performKeyEquivalent : event];

   auto key = ph::translate_key([event keyCode]);
   auto mods = ph::translate_flags([event modifierFlags]);
   if (handle_key(_keys, *_view, {key, ph::key_action::press, mods}))
   {
      // The release never comes as an event of its own, so it is
      // recorded now, or the next press of the key would read as a
      // repeat.
      _keys[key] = ph::key_action::release;
      return YES;
   }
   return [super performKeyEquivalent : event];
}

// The Edit menu's commands come to the first responder by selector. Each
// reaches the view as the key it stands for, so whatever has the focus
// handles it as it handles the key. Implementing them is also what
// enables the menu's items.
- (void) edit_key : (ph::key_code) key mods : (int) mods
{
   handle_key(_keys, *_view, {key, ph::key_action::press, mods});
   _keys[key] = ph::key_action::release;
}

- (void) undo : (id) sender
{
   [self edit_key : ph::key_code::z mods : ph::mod_super | ph::mod_action];
}

- (void) redo : (id) sender
{
   [self edit_key : ph::key_code::z
      mods : ph::mod_super | ph::mod_action | ph::mod_shift];
}

- (void) cut : (id) sender
{
   [self edit_key : ph::key_code::x mods : ph::mod_super | ph::mod_action];
}

- (void) copy : (id) sender
{
   [self edit_key : ph::key_code::c mods : ph::mod_super | ph::mod_action];
}

- (void) paste : (id) sender
{
   [self edit_key : ph::key_code::v mods : ph::mod_super | ph::mod_action];
}

- (void) delete : (id) sender
{
   [self edit_key : ph::key_code::backspace mods : 0];
}

- (void) selectAll : (id) sender
{
   [self edit_key : ph::key_code::a mods : ph::mod_super | ph::mod_action];
}

// Undo and Redo are enabled only when the view has a change to undo or
// redo; the other Edit items always are.
- (BOOL) validateMenuItem : (NSMenuItem*) menu_item
{
   auto* v = dynamic_cast<ph::view*>(_view);
   if ([menu_item action] == @selector(undo:))
      return v && v->has_undo();
   if ([menu_item action] == @selector(redo:))
      return v && v->has_redo();
   return YES;
}

- (void) flagsChanged : (NSEvent*) event
{
   auto const modifier_flags =
      [event modifierFlags] & NSEventModifierFlagDeviceIndependentFlagsMask;
   auto const key = ph::translate_key([event keyCode]);
   auto const mods = ph::translate_flags(modifier_flags);
   auto const key_flag = ph::translate_key_to_modifier_flag(key);

   ph::key_action action;
   if (key_flag & modifier_flags)
   {
     if (_keys[key] == ph::key_action::press)
        action = ph::key_action::release;
     else
        action = ph::key_action::press;
   }
   else
   {
     action = ph::key_action::release;
   }

   handle_key(_keys, *_view, {key, action, mods});
}

- (void) keyUp : (NSEvent*) event
{
   auto const key = ph::translate_key([event keyCode]);
   auto const mods = ph::translate_flags([event modifierFlags]);

   bool handled = handle_key(_keys, *_view, {key, ph::key_action::release, mods});
   if (!handled)
      [[self nextResponder] keyUp : event];
}

- (BOOL) hasMarkedText
{
   return [_marked_text length] > 0;
}

- (NSRange) markedRange
{
   if ([_marked_text length] > 0)
      return NSMakeRange(0, [_marked_text length]);
   else
      return kEmptyRange;
}

- (NSRange) selectedRange
{
    return kEmptyRange;
}

- (void)setMarkedText : (id)string
        selectedRange : (NSRange)selectedRange
     replacementRange : (NSRange)replacementRange
{
   if ([string isKindOfClass:[NSAttributedString class]])
      (void)[_marked_text initWithAttributedString:string];
   else
      (void)[_marked_text initWithString:string];

   NSString* text = [_marked_text string];
   auto const upto = std::min<NSUInteger>(selectedRange.location, [text length]);
   ph::composition_info info;
   info.text = utf32_of(text);
   info.cursor = utf32_of([text substringToIndex : upto]).size();
   _view->composition(info);
}

- (void) unmarkText
{
   [[_marked_text mutableString] setString:@""];
   _view->composition({});
}

- (void) set_text_caret : (NSRect) caret
{
   _text_caret = caret;
}

- (NSArray*) validAttributesForMarkedText
{
   return [NSArray array];
}

- (NSAttributedString*) attributedSubstringForProposedRange : (NSRange)range
                                                actualRange : (NSRangePointer)actualRange
{
   return nil;
}

- (NSUInteger) characterIndexForPoint : (NSPoint)point
{
   return 0;
}

- (NSRect) firstRectForCharacterRange : (NSRange)range
                          actualRange : (NSRangePointer)actualRange
{
   if (NSIsEmptyRect(_text_caret))
   {
      int xpos, ypos;
      get_window_pos([self window], xpos, ypos);
      NSRect const content_rect = [[self window] frame];
      return NSMakeRect(xpos, transformY(ypos + content_rect.size.height), 0.0, 0.0);
   }
   NSRect const in_window = [self convertRect : _text_caret toView : nil];
   return [[self window] convertRectToScreen : in_window];
}

- (void) insertText : (id)string replacementRange : (NSRange)replacementRange
{
   auto*       event = [NSApp currentEvent];
   auto const  mods = ph::translate_flags([event modifierFlags]);
   auto*       characters = ([string isKindOfClass:[NSAttributedString class]]) ?
                 [string string] : (NSString*) string;

   if ([self hasMarkedText])
   {
      [[_marked_text mutableString] setString:@""];
      _view->composition({});
   }

   NSUInteger i, length = [characters length];
   for (i = 0;  i < length;  i++)
   {
      const unichar codepoint = [characters characterAtIndex:i];
      if ((codepoint & 0xff00) == 0xf700)
         continue;
      _text_inserted = handle_text(*_view, {codepoint, mods});
   }
}

- (void) doCommandBySelector : (SEL) selector
{
}

-(void) windowDidBecomeKey : (NSNotification*) notification
{
   if (_view)
      _view->begin_focus();
}

-(void) windowDidResignKey : (NSNotification*) notification
{
   if (_view)
      _view->end_focus();
}

-(void) windowWillClose : (NSNotification*) notification
{
   if (_view)
      _view->on_close();
}

#if defined(ARTIST_SKIA)
// Workaround SKIA flickering when the window is moved to a different screen in MacOS

-(void) windowDidMove : (NSNotification*) notification
{
   // Check if the current screen is different from the last known screen
   if (![self.window.screen isEqual : _last_screen])
   {
      _last_screen = self.window.screen;

      NSRect newFrame = self.frame;
      newFrame.size.width += 1;
      newFrame.size.height += 1;
      [self setFrame:newFrame];
   }
}

#endif

// While the drag hovers, the drop names the types on offer, with no data;
// the data is read on the drop.
-(void) makeDropInfo : (id <NSDraggingInfo>) sender : (ph::drop_info*) info : (bool) with_data
{
   auto pos = [sender draggingLocation];
   pos = [self convertPoint : pos fromView : nil];
   info->where = ph::point{float(pos.x), float(pos.y)};

   // The MIME types on offer that the view takes drops of.
   NSPasteboard* pasteboard = [sender draggingPasteboard];
   std::vector<std::string> types;
   if (auto const& accepted = _view->accepted_drop_types())
   {
      for (auto const& mime : *accepted)
      {
         if (pasteboard_has(pasteboard, mime))
            types.push_back(mime);
      }
   }
   else
   {
      types = pasteboard_mime_types(pasteboard);
   }
   if (with_data)
   {
      info->data = read_pasteboard(pasteboard, ph::mime_types(types.begin(), types.end()));
   }
   else
   {
      for (auto const& type : types)
         info->data[type] = std::string{};
   }
}

- (BOOL) performDragOperation : (id <NSDraggingInfo>) sender
{
   ph::drop_info info;
   [self makeDropInfo : sender : &info : true];
   if (info.data.size())
   {
      if (_view->drop(info))
         return YES;
   }
   return NO;
}

- (BOOL) wantsPeriodicDraggingUpdates
{
   return YES;
}

- (NSDragOperation) draggingEntered : (id <NSDraggingInfo>) sender
{
   ph::drop_info info;
   [self makeDropInfo : sender : &info : false];
   if (info.data.size())
      _view->track_drop(info, ph::cursor_tracking::entering);
   return NSDragOperationGeneric;
}

- (NSDragOperation) draggingUpdated : (id<NSDraggingInfo>) sender
{
   ph::drop_info info;
   [self makeDropInfo : sender : &info : false];
   if (info.data.size())
      _view->track_drop(info, ph::cursor_tracking::hovering);
   return NSDragOperationGeneric;
}

- (void) draggingExited : (id <NSDraggingInfo>) sender
{
   ph::drop_info info;
   [self makeDropInfo : sender : &info : false];
   if (info.data.size())
      _view->track_drop(info, ph::cursor_tracking::leaving);
}

#if !defined(ARTIST_SKIA)
// A benchmark frame for Quartz 2D and Cairo. AppKit records drawRect: drawing
// and rasterizes it later, outside any time the view can take. So the view's
// own drawing is rasterized into a bitmap now, which is the draw and flush
// time, and the bitmap is presented after the timer stops. The bitmap is 1x,
// so the pixel count matches a scale-1 display on the other machines.
- (void) perf_frame
{
   auto const bounds = self.bounds;
   if (!_perf_rep || _perf_rep.size.width != bounds.size.width
      || _perf_rep.size.height != bounds.size.height)
      _perf_rep = [[NSBitmapImageRep alloc]
         initWithBitmapDataPlanes : nullptr
                       pixelsWide : NSInteger(bounds.size.width)
                       pixelsHigh : NSInteger(bounds.size.height)
                    bitsPerSample : 8
                  samplesPerPixel : 4
                         hasAlpha : YES
                         isPlanar : NO
                   colorSpaceName : NSDeviceRGBColorSpace
                      bytesPerRow : 0
                     bitsPerPixel : 0
      ];

   auto t0 = std::chrono::steady_clock::now();
   [self cacheDisplayInRect : bounds toBitmapImageRep : _perf_rep];
   double ms = std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - t0).count();

   self.wantsLayer = YES;
   [CATransaction begin];
   [CATransaction setDisableActions : YES];
   self.layer.contents = (__bridge id) _perf_rep.CGImage;
   [CATransaction commit];
   [CATransaction flush];

   cycfi::elements::perf::set_pixel_size(int(_perf_rep.pixelsWide), int(_perf_rep.pixelsHigh));
   cycfi::elements::perf::record(ms);
}
#endif

@end // @implementation ElementsView

namespace cycfi::elements
{
   namespace
   {
      ElementsView* get_mac_view(ph::host_view_handle h)
      {
         return (__bridge ElementsView*) h;
      }
   }

   base_view::base_view(extent size_)
   {
      auto frame = NSMakeRect(0, 0, size_.x, size_.y);
      ElementsView* content = [[ElementsView alloc] initWithFrame : frame];
      content.autoresizingMask = NSViewWidthSizable |  NSViewHeightSizable;

      _view = (__bridge host_view_handle) content;
      [content elements_init : this];
      [get_mac_view(host()) attach_notifications];
   }

   base_view::base_view(host_window_handle h)
   {
      NSWindow* window_ = (__bridge NSWindow*) h;
      ElementsView* content = [[ElementsView alloc] init];
      _view = (__bridge host_view_handle) content;
      content.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
      [content elements_init : this];

      [window_ setContentView : content];
      [get_mac_view(host()) attach_notifications];
   }

   base_view::base_view(host_view_handle h)
   {
      auto const default_frame = NSMakeRect(0, 0, 100, 100);
      NSView* parent_view = (__bridge NSView*) h;
      auto parent_frame = parent_view? [parent_view frame] : default_frame;
      auto frame = NSMakeRect(0, 0, parent_frame.size.width, parent_frame.size.height);
      ElementsView* content = [[ElementsView alloc] initWithFrame : frame];
      content.autoresizingMask = NSViewWidthSizable |  NSViewHeightSizable;

      _view = (__bridge host_view_handle) content;
      [content elements_init : this];
      if (parent_view)
         [parent_view addSubview : content];
      [get_mac_view(host()) attach_notifications];
   }

   void base_view::poll_asap()
   {
      [get_mac_view(host()) poll_asap];
   }

   base_view::~base_view()
   {
      detach_subviews();
      auto ns_view = get_mac_view(host());
      [ns_view elements_detach];
      [ns_view detach_notifications];
      [ns_view detach_timer];
      [ns_view removeFromSuperview];
      _view = nil;
   }

   point base_view::cursor_pos() const
   {
      auto  ns_view = get_mac_view(host());
      auto  pos = [[ns_view window] mouseLocationOutsideOfEventStream];
      pos = [ns_view convertPoint : pos fromView : nil];
      return {float(pos.x), float(pos.y)};
   }

   extent base_view::size() const
   {
      auto frame = [get_mac_view(host()) frame];
      return {float(frame.size.width), float(frame.size.height)};
   }

   void base_view::size(elements::extent size_)
   {
      [get_mac_view(host()) setFrameSize : NSSize{size_.x, size_.y}];
   }

   void base_view::refresh()
   {
#if !defined(ARTIST_SKIA)
      if (perf::enabled())
      {
         [get_mac_view(host()) perf_frame];
         return;
      }
#endif
      [get_mac_view(host()) setNeedsDisplay : YES];
   }

   void base_view::refresh(rect area)
   {
      auto const r = CGRectMake(
         area.left, area.top, area.width(), area.height());
#if defined(ARTIST_SKIA)
      [get_mac_view(host()) refreshed : r];
#endif
      [get_mac_view(host()) setNeedsDisplayInRect : r];
   }

   void base_view::accept_drop_types(mime_types const& types)
   {
      _drop_types = types;
      auto ns_view = get_mac_view(host());
      [ns_view unregisterDraggedTypes];
      [ns_view registerForDraggedTypes : drop_types(_drop_types)];
   }

   void base_view::text_caret(rect bounds)
   {
      [get_mac_view(host()) set_text_caret
         : NSMakeRect(bounds.left, bounds.top, bounds.width(), bounds.height())
      ];
   }

   // Types of the pasteboard's own making, a custom MIME type's, are not
   // listed here: clipboard_contains finds them.
   std::vector<std::string> clipboard_types()
   {
      return pasteboard_mime_types([NSPasteboard generalPasteboard]);
   }

   bool clipboard_contains(std::string_view mime_type)
   {
      return pasteboard_has([NSPasteboard generalPasteboard], std::string{mime_type});
   }

   payload get_clipboard(mime_types const& types)
   {
      return read_pasteboard([NSPasteboard generalPasteboard], types);
   }

   void set_clipboard(payload const& data)
   {
      write_pasteboard([NSPasteboard generalPasteboard], data);
   }

   void set_cursor(cursor_type type)
   {
      switch (type)
      {
         case cursor_type::arrow:
            [[NSCursor arrowCursor] set];
            break;
         case cursor_type::ibeam:
            [[NSCursor IBeamCursor] set];
            break;
         case cursor_type::cross_hair:
            [[NSCursor crosshairCursor] set];
            break;
         case cursor_type::hand:
            [[NSCursor openHandCursor] set];
            break;
         case cursor_type::h_resize:
            [[NSCursor resizeLeftRightCursor] set];
            break;
         case cursor_type::v_resize:
            [[NSCursor resizeUpDownCursor] set];
            break;
      }
   }

   point scroll_direction()
   {
      float dir = [[[NSUserDefaults standardUserDefaults] objectForKey:@"com.apple.swipescrolldirection"] boolValue]? +1.0f : -1.0f;
      return {dir, dir};
   }

   int poll_fd()
   {
      return -1;
   }
}

// A subview's native view: plain, and flipped like the Elements view, so
// content put in it sits from its top left.
#define ELEMENTS_SUBVIEW_CLASS \
   ELEMENTS_PASTE(ELEMENTS_CLASS_PREFIX, ElementsSubview)

@interface ELEMENTS_SUBVIEW_CLASS : NSView
@end

#if ELEMENTS_PASTE(ELEMENTS_CLASS_PREFIX, 1) != 1
@compatibility_alias ElementsSubview ELEMENTS_SUBVIEW_CLASS;
#endif

@implementation ElementsSubview

- (BOOL) isFlipped
{
   return YES;
}

@end

namespace cycfi::elements::detail
{
   namespace
   {
      NSView* get_subview(host_view_handle sv)
      {
         return (__bridge NSView*) sv;
      }

      NSRect to_frame(rect r)
      {
         return NSMakeRect(r.left, r.top, r.width(), r.height());
      }
   }

   // The handle owns the native view until destroy_subview.
   host_view_handle make_subview(rect bounds)
   {
      ElementsSubview* sv =
         [[ElementsSubview alloc] initWithFrame : to_frame(bounds)];
      return (__bridge_retained host_view_handle) sv;
   }

   void destroy_subview(host_view_handle sv)
   {
      NSView* v = (__bridge_transfer NSView*) sv;
      [v removeFromSuperview];
   }

   void attach_subview(host_view_handle parent, host_view_handle sv)
   {
      [get_subview(parent) addSubview : get_subview(sv)];
   }

   void detach_subview(host_view_handle sv)
   {
      [get_subview(sv) removeFromSuperview];
   }

   void subview_bounds(host_view_handle sv, rect bounds)
   {
      [get_subview(sv) setFrame : to_frame(bounds)];
   }

   void subview_visible(host_view_handle sv, bool visible)
   {
      [get_subview(sv) setHidden : !visible];
   }
}
