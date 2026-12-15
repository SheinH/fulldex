// FullDex for iPhone and iPad: Add ROMs. iOS's own file picker (Files, iCloud Drive, other apps' storage), as many
// files as the player chooses, each copied in by iOS and handed to the list as a dropped file: the same way as a ROM
// opened with FullDex from the Files app, AirDrop or Safari (SDL_DROPFILE, pc_launcher.cpp's ImportFile).
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <SDL.h>
#include <cstdio>
#include "ios_import.h"

@interface FdRomPickerDelegate : NSObject <UIDocumentPickerDelegate>
@end

@implementation FdRomPickerDelegate
- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    for (NSURL* url in urls)
    {
        // (asCopy: iOS has copied each into this app's own storage already; the list copies it on into the ROMs folder)
        const BOOL scoped = [url startAccessingSecurityScopedResource];
        const char* path = url.fileSystemRepresentation;
        if (path)
        {
            SDL_Event e;
            SDL_zero(e);
            e.type = SDL_DROPFILE;
            e.drop.file = SDL_strdup(path); // (the list frees it)
            if (SDL_PushEvent(&e) < 0) SDL_free(e.drop.file);
            fprintf(stderr, "[import] chosen: %s\n", path);
        }
        if (scoped) [url stopAccessingSecurityScopedResource];
    }
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller
{
    fprintf(stderr, "[import] nothing chosen\n");
}
@end

static UIViewController* TopController()
{
    UIWindow* key = nil;
    for (UIScene* s in UIApplication.sharedApplication.connectedScenes)
    {
        if (![s isKindOfClass:[UIWindowScene class]]) continue;
        for (UIWindow* w in ((UIWindowScene*)s).windows)
            if (w.isKeyWindow) { key = w; break; }
        if (!key && ((UIWindowScene*)s).windows.count) key = ((UIWindowScene*)s).windows.firstObject;
        if (key) break;
    }
    UIViewController* c = key.rootViewController;
    while (c.presentedViewController) c = c.presentedViewController;
    return c;
}

bool IosPickRoms()
{
    static FdRomPickerDelegate* delegate = [FdRomPickerDelegate new];
    UIViewController* top = TopController();
    if (!top) { fprintf(stderr, "[import] no window to show the picker over\n"); return false; }
    // (Any file: iOS knows .nds, .gba and .gb by their extensions only, so filtering by type would hide them.
    // The list takes ROMs, zips of them, patches and saves, and says FILE NOT IMPORTED for anything else.)
    UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeItem ] asCopy:YES];
    picker.allowsMultipleSelection = YES;
    picker.delegate = delegate;
    picker.modalPresentationStyle = UIModalPresentationFormSheet;
    [top presentViewController:picker animated:YES completion:nil];
    return true;
}
