/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements/window.hpp>
#include <infra/support.hpp>
#import <Cocoa/Cocoa.h>

namespace elements = cycfi::elements;

// Named apart from any other Elements in the process, as the view class
// is: see base_view.mm, which also explains the two-step paste.
#if !defined(ELEMENTS_CLASS_PREFIX)
# define ELEMENTS_CLASS_PREFIX
#endif

#define ELEMENTS_PASTE_(a, b) a##b
#define ELEMENTS_PASTE(a, b) ELEMENTS_PASTE_(a, b)
#define ELEMENTS_WINDOW_CLASS ELEMENTS_PASTE(ELEMENTS_CLASS_PREFIX, ElementsWindow)

@interface ELEMENTS_WINDOW_CLASS : NSWindow
{
   elements::window* _pwin;
   NSRect _saved_frame;
}
@end

#if ELEMENTS_PASTE(ELEMENTS_CLASS_PREFIX, 1) != 1
@compatibility_alias ElementsWindow ELEMENTS_WINDOW_CLASS;
#endif

@implementation ElementsWindow

- (void) set_elements_window : (elements::window*) pwin
{
   self->_pwin = pwin;
}

- (void)zoom:(id)sender
{
   if (!self.zoomed)
      _saved_frame = self.frame;
   [super zoom : sender];
}

- (void) close
{
   [super close];
   auto title = [self title];
   if ([title length] != 0)
   {
      bool zoomed = self.zoomed;
      if (zoomed)
         [self setFrame : _saved_frame display : NO animate : false];
      [self saveFrameUsingName : title];

      bool is_fullscreen = [self styleMask] & NSWindowStyleMaskFullScreen;

      NSMutableString* key =[title mutableCopy];
      [key appendString : @"_zoom_state"];

      auto zoom_state = zoomed? (is_fullscreen? @"fullscreen" : @"zoomed") : @"standard";
      [[NSUserDefaults standardUserDefaults] setObject : zoom_state forKey : key];
      [[NSUserDefaults standardUserDefaults] synchronize];
   }
   if (_pwin && _pwin->on_close)
      _pwin->on_close();
}

@end

namespace cycfi::elements
{
   namespace
   {
      inline int window_style(int option)
      {
         return
            ((option & window::with_title)? NSWindowStyleMaskTitled : 0)
          | ((option & window::closable)? NSWindowStyleMaskClosable : 0)
          | ((option & window::miniaturizable)? NSWindowStyleMaskMiniaturizable : 0)
          | ((option & window::resizable)? NSWindowStyleMaskResizable : 0)
          ;
      }
   }

   window::window(std::string const& name, int style_, rect const& bounds)
   {
      ElementsWindow* window_ =
         [[ElementsWindow alloc]
            initWithContentRect : NSMakeRect(0, 0, 0, 0)
            styleMask : window_style(style_)
            backing : NSBackingStoreBuffered
            defer : NO
         ];
      // The window lives as long as this does: closing it only takes it
      // off the screen.
      [window_ setReleasedWhenClosed : NO];
      _window = (__bridge_retained host_window*) window_;

      window_.appearance = [NSAppearance appearanceNamed : NSAppearanceNameVibrantDark];
      [window_ setTitle : [NSString stringWithUTF8String : name.c_str()]];
      [window_ makeKeyAndOrderFront : nil];
      [window_ set_elements_window : this];

      // Make the window background transparent
      [window_ setBackgroundColor: [NSColor colorWithCalibratedRed:0 green:0 blue:0 alpha:0]];

      // A window with a title takes the frame saved under it, if there is
      // one; else, and always without a title, the bounds.
      auto title = [window_ title];
      if ([title length] == 0 || ![window_ setFrameUsingName : title])
      {
         size({bounds.width(), bounds.height()});
         position({bounds.left, bounds.top});
      }
      else
      {
         NSMutableString* key =[title mutableCopy];
         [key appendString : @"_zoom_state"];

         auto zoom_state = [[NSUserDefaults standardUserDefaults] stringForKey : key];
         if ([zoom_state isEqualToString : @"zoomed"])
            [window_ zoom : window_];
         else if ([zoom_state isEqualToString : @"fullscreen"])
            [window_ toggleFullScreen : window_];
      }
   }

   window::~window()
   {
      auto window_ = (__bridge_transfer ElementsWindow*) _window;
      [window_ set_elements_window : nullptr];
      if ([window_ isVisible])
         [window_ close];
   }

   // The size is the content's, the title bar left out, as on every host
   point window::size() const
   {
      id const& window_ = (__bridge id) _window;
      auto const content = [window_ contentRectForFrameRect : [window_ frame]];
      return {float(content.size.width), float(content.size.height)};
   }

   void window::size(point const& p)
   {
      auto pos = position();
      id const window_ = (__bridge id) _window;
      auto min = [window_ contentMinSize];
      auto max = [window_ contentMaxSize];

      auto content = [window_ contentRectForFrameRect : [window_ frame]];
      content.size.width = std::min<float>(std::max<float>(p.x, min.width), max.width);
      content.size.height = std::min<float>(std::max<float>(p.y, min.height), max.height);
      [window_ setFrame : [window_ frameRectForContentRect : content] display : YES animate : false];
      position(pos);
   }

   void window::limits(view_limits limits_)
   {
      // A titled window keeps a usable minimum size. A bare one is the size
      // asked for, as on the other hosts.
      id const window_ = (__bridge id) _window;
      bool const titled = [window_ styleMask] & NSWindowStyleMaskTitled;
      auto minx = titled? std::max<float>(150, limits_.min.x) : limits_.min.x;
      auto miny = titled? std::max<float>(100, limits_.min.y) : limits_.min.y;

      // No window can be larger than the screen: content wider or taller
      // than any (an input box asks for the full extent) gets the screen.
      auto const screen = [[NSScreen mainScreen] visibleFrame].size;
      clamp_max(minx, float(screen.width));
      clamp_max(miny, float(screen.height));
      [window_ setContentMinSize : NSSize{minx, miny}];
      [window_ setContentMaxSize : NSSize{limits_.max.x, limits_.max.y}];

      clamp_min(limits_.max.x, minx);
      clamp_min(limits_.max.y, miny);
      auto _size = [[window_ contentView] frame].size;
      clamp(_size.width, minx, limits_.max.x);
      clamp(_size.height, miny, limits_.max.y);
      [window_ setContentSize : _size];
   }

   void window::aspect_ratio(float ratio)
   {
      id const window_ = (__bridge id) _window;
      if (ratio > 0)
         [window_ setContentAspectRatio : NSSize{ratio, 1}];
      else
         [window_ setContentResizeIncrements : NSSize{1, 1}];
   }

   point window::position() const
   {
      id const window_ = (__bridge id) _window;
      auto const& frame = [window_ frame];
      NSRect sframe = [[NSScreen mainScreen] frame];

      return {
         float(frame.origin.x - sframe.origin.x)
       , float((sframe.size.height - frame.size.height) - (frame.origin.y - sframe.origin.y))
      };
   }

   void window::position(point const& p)
   {
      id window_ = (__bridge id) _window;
      NSRect sframe = [[NSScreen mainScreen] frame];

      auto frame = [window_ frame];
      frame.origin.x = sframe.origin.x + p.x;
      frame.origin.y = sframe.origin.y + (sframe.size.height - frame.size.height) - p.y;

      [window_ setFrame : frame display : YES animate : false];
   }
}

