/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License (https://opensource.org/licenses/MIT)
=============================================================================*/
#include <elements/file_dialog.hpp>
#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

namespace cycfi::elements
{
   namespace
   {
      NSString* to_ns(std::string const& s)
      {
         return [NSString stringWithUTF8String : s.c_str()];
      }

      // macOS filters by type, not by name, so the names go unused.
      void setup(NSSavePanel* panel, std::vector<file_type> const& types
       , fs::path const& start)
      {
         NSMutableArray<UTType*>* allowed = [NSMutableArray array];
         for (auto const& t : types)
         {
            for (auto const& ext : t.extensions)
            {
               if (UTType* u =
                  [UTType typeWithFilenameExtension : to_ns(ext)])
               {
                  [allowed addObject : u];
               }
            }
         }
         if (allowed.count != 0)
            panel.allowedContentTypes = allowed;
         if (!start.empty())
         {
            panel.directoryURL =
               [NSURL fileURLWithPath : to_ns(start.string())
                  isDirectory : YES];
         }
      }

      std::optional<fs::path> run(NSSavePanel* panel)
      {
         if ([panel runModal] != NSModalResponseOK || !panel.URL)
            return std::nullopt;
         return fs::path{panel.URL.fileSystemRepresentation};
      }
   }

   std::optional<fs::path>
   open_file_dialog(std::vector<file_type> const& types
    , fs::path const& start)
   {
      @autoreleasepool
      {
         NSOpenPanel* panel = [NSOpenPanel openPanel];
         panel.canChooseFiles = YES;
         panel.canChooseDirectories = NO;
         panel.allowsMultipleSelection = NO;
         setup(panel, types, start);
         return run(panel);
      }
   }

   std::optional<fs::path>
   save_file_dialog(std::string const& name
    , std::vector<file_type> const& types, fs::path const& start)
   {
      @autoreleasepool
      {
         NSSavePanel* panel = [NSSavePanel savePanel];
         panel.canCreateDirectories = YES;
         if (!name.empty())
            panel.nameFieldStringValue = to_ns(name);
         setup(panel, types, start);
         return run(panel);
      }
   }
}
