/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements/app.hpp>
#import <Cocoa/Cocoa.h>
#include <cctype>

#if ! __has_feature(objc_arc)
# error "ARC is off"
#endif

namespace elements = cycfi::elements;
using menu_items = std::vector<elements::app::item>;
using command_list = std::vector<elements::app::item const*>;

// Named apart from any other Elements in the process, as the view class
// is: see base_view.mm, which also explains the two-step paste.
#if !defined(ELEMENTS_CLASS_PREFIX)
# define ELEMENTS_CLASS_PREFIX
#endif

#define ELEMENTS_PASTE_(a, b) a##b
#define ELEMENTS_PASTE(a, b) ELEMENTS_PASTE_(a, b)
#define ELEMENTS_MENU_TARGET_CLASS \
   ELEMENTS_PASTE(ELEMENTS_CLASS_PREFIX, ElementsMenuTarget)

// What every item of the app's own receives its action from: the item's
// tag is its place in the command list.
@interface ELEMENTS_MENU_TARGET_CLASS : NSObject
{
@public
   command_list _commands;
}
@end

#if ELEMENTS_PASTE(ELEMENTS_CLASS_PREFIX, 1) != 1
@compatibility_alias ElementsMenuTarget ELEMENTS_MENU_TARGET_CLASS;
#endif

namespace
{
   // Stop the run loop, so run() returns. The event posted wakes the loop
   // to see the stop.
   void stop_run_loop()
   {
      [NSApp stop : nil];
      NSEvent* wake = [NSEvent
         otherEventWithType : NSEventTypeApplicationDefined
         location : NSZeroPoint
         modifierFlags : 0
         timestamp : 0
         windowNumber : 0
         context : nil
         subtype : 0
         data1 : 0
         data2 : 0];
      [NSApp postEvent : wake atStart : YES];
   }
}

@implementation ElementsMenuTarget

- (elements::app::item const*) command : (NSMenuItem*) menu_item
{
   auto const i = [menu_item tag];
   if (i < 0 || std::size_t(i) >= _commands.size())
      return nullptr;
   return _commands[std::size_t(i)];
}

- (void) select_item : (id) sender
{
   if (auto c = [self command : sender]; c && c->on_select)
      c->on_select();
}

// Quit returns from run(), as stop() does, so what follows it runs.
- (void) quit : (id) sender
{
   stop_run_loop();
}

// Asked as the menu opens, and before a key equivalent is taken.
- (BOOL) validateMenuItem : (NSMenuItem*) menu_item
{
   if ([menu_item action] == @selector(quit:))
      return YES;
   auto c = [self command : menu_item];
   if (!c)
      return NO;
   if (c->is_checked)
      [menu_item setState : c->is_checked()?
         NSControlStateValueOn : NSControlStateValueOff];
   return c->is_enabled? c->is_enabled() : YES;
}

@end

namespace
{
   NSString* to_ns(std::string const& s)
   {
      return [NSString stringWithUTF8String : s.c_str()];
   }

   NSString* to_ns(unichar ch)
   {
      return [NSString stringWithCharacters : &ch length : 1];
   }

   // A shortcut as Cocoa spells it: the key as a string, the modifiers as
   // a mask. A printable key is its character, lower case.
   NSString* key_equivalent(elements::shortcut_key k
    , NSEventModifierFlags& mask)
   {
      using elements::key_code;
      mask = 0;
      if (k.key == key_code::unknown)
         return @"";

      if (k.modifiers & elements::mod_shift)
         mask |= NSEventModifierFlagShift;
      if (k.modifiers & elements::mod_control)
         mask |= NSEventModifierFlagControl;
      if (k.modifiers & elements::mod_alt)
         mask |= NSEventModifierFlagOption;
      if (k.modifiers & elements::mod_super)
         mask |= NSEventModifierFlagCommand;

      auto const code = int(k.key);
      if (code >= 32 && code <= 126)
         return to_ns(unichar(std::tolower(code)));
      if (k.key >= key_code::f1 && k.key <= key_code::f12)
         return to_ns(unichar(NSF1FunctionKey + (code - int(key_code::f1))));

      switch (k.key)
      {
         case key_code::escape:
            return to_ns(unichar(0x1B));
         case key_code::enter:
            return to_ns(unichar('\r'));
         case key_code::tab:
            return to_ns(unichar('\t'));
         case key_code::backspace:
            return to_ns(unichar(NSBackspaceCharacter));
         case key_code::_delete:
            return to_ns(unichar(NSDeleteFunctionKey));
         case key_code::right:
            return to_ns(unichar(NSRightArrowFunctionKey));
         case key_code::left:
            return to_ns(unichar(NSLeftArrowFunctionKey));
         case key_code::down:
            return to_ns(unichar(NSDownArrowFunctionKey));
         case key_code::up:
            return to_ns(unichar(NSUpArrowFunctionKey));
         case key_code::page_up:
            return to_ns(unichar(NSPageUpFunctionKey));
         case key_code::page_down:
            return to_ns(unichar(NSPageDownFunctionKey));
         case key_code::home:
            return to_ns(unichar(NSHomeFunctionKey));
         case key_code::end:
            return to_ns(unichar(NSEndFunctionKey));
         default:
            return @"";
      }
   }

   // An item the system answers, sent to the first responder.
   NSMenuItem* add(NSMenu* menu, NSString* title, SEL action
    , NSString* key = @""
    , NSEventModifierFlags mask = NSEventModifierFlagCommand)
   {
      NSMenuItem* i = [[NSMenuItem alloc] initWithTitle : title
         action : action keyEquivalent : key];
      [i setKeyEquivalentModifierMask : mask];
      [menu addItem : i];
      return i;
   }

   void add_items(NSMenu* menu, menu_items const& items
    , ElementsMenuTarget* target)
   {
      for (auto const& it : items)
      {
         if (it.is_separator)
         {
            [menu addItem : [NSMenuItem separatorItem]];
            continue;
         }

         if (!it.submenu.empty())
         {
            NSMenuItem* i = [NSMenuItem new];
            [i setTitle : to_ns(it.title)];
            NSMenu* sub = [[NSMenu alloc] initWithTitle : to_ns(it.title)];
            add_items(sub, it.submenu, target);
            [i setSubmenu : sub];
            [menu addItem : i];
            continue;
         }

         NSEventModifierFlags mask;
         NSString* key = key_equivalent(it.key, mask);
         NSMenuItem* i = add(menu, to_ns(it.title)
          , @selector(select_item:), key, mask);
         [i setTarget : target];
         [i setTag : NSInteger(target->_commands.size())];
         target->_commands.push_back(&it);
      }
   }

   NSMenu* make_app_menu(std::string const& name, menu_items const* extra
    , ElementsMenuTarget* target)
   {
      NSMenu* m = [NSMenu new];
      add(m, [@"About " stringByAppendingString : to_ns(name)]
       , @selector(orderFrontStandardAboutPanel:));
      [m addItem : [NSMenuItem separatorItem]];
      if (extra && !extra->empty())
      {
         add_items(m, *extra, target);
         [m addItem : [NSMenuItem separatorItem]];
      }

      NSMenu* services = [NSMenu new];
      [add(m, @"Services", nil) setSubmenu : services];
      [NSApp setServicesMenu : services];
      [m addItem : [NSMenuItem separatorItem]];

      add(m, [@"Hide " stringByAppendingString : to_ns(name)]
       , @selector(hide:), @"h");
      add(m, @"Hide Others", @selector(hideOtherApplications:), @"h"
       , NSEventModifierFlagCommand | NSEventModifierFlagOption);
      add(m, @"Show All", @selector(unhideAllApplications:));
      [m addItem : [NSMenuItem separatorItem]];
      auto quit = add(m, [@"Quit " stringByAppendingString : to_ns(name)]
       , @selector(quit:), @"q");
      [quit setTarget : target];
      return m;
   }

   NSMenu* make_edit_menu()
   {
      NSMenu* m = [[NSMenu alloc] initWithTitle : @"Edit"];
      add(m, @"Undo", @selector(undo:), @"z");
      add(m, @"Redo", @selector(redo:), @"z"
       , NSEventModifierFlagCommand | NSEventModifierFlagShift);
      [m addItem : [NSMenuItem separatorItem]];
      add(m, @"Cut", @selector(cut:), @"x");
      add(m, @"Copy", @selector(copy:), @"c");
      add(m, @"Paste", @selector(paste:), @"v");
      add(m, @"Delete", @selector(delete:));
      add(m, @"Select All", @selector(selectAll:), @"a");
      return m;
   }

   NSMenu* make_window_menu()
   {
      NSMenu* m = [[NSMenu alloc] initWithTitle : @"Window"];
      add(m, @"Minimize", @selector(performMiniaturize:), @"m");
      add(m, @"Zoom", @selector(performZoom:));
      [m addItem : [NSMenuItem separatorItem]];
      add(m, @"Bring All to Front", @selector(arrangeInFront:));
      [NSApp setWindowsMenu : m];
      return m;
   }
}

namespace cycfi::elements
{
   // Note: Unlike Windows and Linux, MacOS contains the app name and id in the
   //       plist.info file. We ignore the ctor params here and use those instead.
   app::app(std::string name)
    : _app_name(std::move(name))
   {
      [NSApplication sharedApplication];
      [NSApp setActivationPolicy : NSApplicationActivationPolicyRegular];

      // The name given, or the process's own without one
      if (_app_name.empty())
         _app_name = [[NSRunningApplication currentApplication].localizedName UTF8String];

      _menu_target = (__bridge_retained void*) [ElementsMenuTarget new];
      menubar(_menus);
   }

   app::~app()
   {
      if (_menu_target)
         CFBridgingRelease(_menu_target);
   }

   // The bar is built anew: the application menu, then the menus given.
   // The command list points into _menus, which stays as it is until the
   // next call.
   void app::menubar(std::vector<menu> menus)
   {
      _menus = std::move(menus);
      auto target = (__bridge ElementsMenuTarget*) _menu_target;
      target->_commands.clear();

      menu_items const* extra = nullptr;
      for (auto const& m : _menus)
      {
         if (m.kind == menu::application)
            extra = &m.items;
      }

      NSMenu* bar = [NSMenu new];
      NSMenuItem* app_item = [NSMenuItem new];
      [app_item setSubmenu : make_app_menu(_app_name, extra, target)];
      [bar addItem : app_item];

      for (auto const& m : _menus)
      {
         NSMenu* sub = nil;
         switch (m.kind)
         {
            case menu::application:
               continue;
            case menu::edit:
               sub = make_edit_menu();
               break;
            case menu::window:
               sub = make_window_menu();
               break;
            case menu::custom:
               sub = [[NSMenu alloc] initWithTitle : to_ns(m.title)];
               add_items(sub, m.items, target);
               break;
         }
         NSMenuItem* i = [NSMenuItem new];
         [i setTitle : to_ns(m.title)];
         [i setSubmenu : sub];
         [bar addItem : i];
      }

      [NSApp setMainMenu : bar];
      _menubar = (__bridge void*) bar;
   }

   void app::run()
   {
      on_start();
      [NSApp activateIgnoringOtherApps : YES];
      [NSApp run];
   }

   // Stop the run loop, so run() returns, as on every host.
   void app::stop()
   {
      on_stop();
      stop_run_loop();
   }
}
