// FullDex for iPhone and iPad: what the PC's file pickers do, with iOS's own.
//  ROMs (Add ROMs): the Files picker, as many as the player chooses, each handed to the list as a dropped file, the
//    way a ROM opened with FullDex from the Files app, AirDrop or Safari comes (SDL_DROPFILE: ImportFile).
//  A theme (Import A Theme): the Files picker, one .zip.
//  A picture (Your Picture, a game's Import A Picture): the Photos picker (no permission asked), as a JPEG or PNG.
// Those last two come back as IosPickEvent() events: user.code what was asked for, user.data1 the file (SDL_free it).
#import <UIKit/UIKit.h>
#import <PhotosUI/PhotosUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <SDL.h>
#include <cstdio>
#include "ios_import.h"

static void Hand(int kind, const char* path)
{
    if (!path) return;
    SDL_Event e;
    SDL_zero(e);
    if (kind == IOS_PICK_ROMS)
    {
        e.type = SDL_DROPFILE;
        e.drop.file = SDL_strdup(path); // (the list frees it)
        if (SDL_PushEvent(&e) < 0) SDL_free(e.drop.file);
    }
    else
    {
        e.type = IosPickEvent();
        e.user.code = kind;
        e.user.data1 = SDL_strdup(path);
        if (SDL_PushEvent(&e) < 0) SDL_free(e.user.data1);
    }
    fprintf(stderr, "[import] chosen (%d): %s\n", kind, path);
}


// (A folder of the player's own: its kind's name, and where its bookmark is kept.)
static const char* FolderKind(int kind)
{
    return kind == IOS_PICK_STATES_FOLDER ? "states" : kind == IOS_PICK_CHEATS_FOLDER ? "cheats" : kind == IOS_PICK_SETTINGS_FOLDER ? "settings" : kind == IOS_PICK_SAVES_FOLDER ? "saves" : nullptr;
}
static NSString* BookmarkPath(const char* kind)
{
    NSString* docs = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
    return [docs stringByAppendingPathComponent:[NSString stringWithFormat:@".fulldex-%s-folder.bookmark", kind]];
}
static void KeepFolder(int kind, NSURL* url)
{
    // (used until FullDex closes; the bookmark makes it usable again at the next start)
    if (![url startAccessingSecurityScopedResource]) fprintf(stderr, "[import] the folder gave no access (it may still work)\n");
    NSError* error = nil;
    NSData* mark = [url bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:&error];
    if (mark) [mark writeToFile:BookmarkPath(FolderKind(kind)) atomically:YES];
    else fprintf(stderr, "[import] the folder could not be kept: %s\n", error.localizedDescription.UTF8String ?: "?");
    Hand(kind, url.fileSystemRepresentation);
}

@interface FdPickerDelegate : NSObject <UIDocumentPickerDelegate, PHPickerViewControllerDelegate>
@property(nonatomic) int kind;
@end

@implementation FdPickerDelegate
- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    if (FolderKind(self.kind))
    {
        if (urls.count) KeepFolder(self.kind, urls.firstObject);
        return;
    }
    for (NSURL* url in urls)
    {
        // (asCopy: iOS has copied each into this app's own storage already)
        const BOOL scoped = [url startAccessingSecurityScopedResource];
        Hand(self.kind, url.fileSystemRepresentation);
        if (scoped) [url stopAccessingSecurityScopedResource];
    }
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)controller
{
    fprintf(stderr, "[import] nothing chosen\n");
}
- (void)picker:(PHPickerViewController*)picker didFinishPicking:(NSArray<PHPickerResult*>*)results API_AVAILABLE(ios(14))
{
    [picker dismissViewControllerAnimated:YES completion:nil];
    const int kind = self.kind;
    for (PHPickerResult* r in results)
    {
        NSItemProvider* p = r.itemProvider;
        // (A JPEG, which Photos makes from a HEIC photo itself; a PNG, a screenshot's, as it is: the list reads those two.)
        NSString* type = [p hasItemConformingToTypeIdentifier:UTTypePNG.identifier] ? UTTypePNG.identifier : UTTypeJPEG.identifier;
        NSString* ext = [type isEqualToString:UTTypePNG.identifier] ? @"png" : @"jpg";
        [p loadFileRepresentationForTypeIdentifier:type completionHandler:^(NSURL* url, NSError* error) {
            if (!url) { fprintf(stderr, "[import] the picture could not be read: %s\n", error.localizedDescription.UTF8String ?: "?"); return; }
            // (the file is iOS's only until this returns: copied into this app's own temporary folder first)
            NSString* to = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"fulldex-picture-%@.%@", NSUUID.UUID.UUIDString, ext]];
            NSError* copyError = nil;
            if ([NSFileManager.defaultManager copyItemAtURL:url toURL:[NSURL fileURLWithPath:to] error:&copyError]) Hand(kind, to.fileSystemRepresentation);
            else fprintf(stderr, "[import] the picture could not be copied: %s\n", copyError.localizedDescription.UTF8String ?: "?");
        }];
    }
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

unsigned int IosPickEvent()
{
    static Uint32 type = 0;
    if (!type) type = SDL_RegisterEvents(1);
    return type;
}

bool IosPick(int kind)
{
    static FdPickerDelegate* delegate = [FdPickerDelegate new];
    UIViewController* top = TopController();
    if (!top) { fprintf(stderr, "[import] no window to show the picker over\n"); return false; }
    IosPickEvent(); // (registered before any result comes back)
    delegate.kind = kind;
    if (kind == IOS_PICK_LOOK || kind == IOS_PICK_GAME_ART)
    {
        PHPickerConfiguration* conf = [PHPickerConfiguration new];
        conf.filter = PHPickerFilter.imagesFilter;
        conf.selectionLimit = 1;
        PHPickerViewController* picker = [[PHPickerViewController alloc] initWithConfiguration:conf];
        picker.delegate = delegate;
        [top presentViewController:picker animated:YES completion:nil];
        return true;
    }
    // (ROMs: any file, as iOS knows .nds, .gba and .gb by their extensions only and a type filter would hide them; the
    // list takes ROMs, zips of them, patches, saves and themes, and says FILE NOT IMPORTED for anything else.)
    if (FolderKind(kind))
    {
        UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeFolder ]];
        picker.delegate = delegate;
        picker.modalPresentationStyle = UIModalPresentationFormSheet;
        [top presentViewController:picker animated:YES completion:nil];
        return true;
    }
    NSArray<UTType*>* types = kind == IOS_PICK_THEME ? @[ UTTypeZIP ] : @[ UTTypeItem ];
    UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:types asCopy:YES];
    picker.allowsMultipleSelection = kind == IOS_PICK_ROMS;
    picker.delegate = delegate;
    picker.modalPresentationStyle = UIModalPresentationFormSheet;
    [top presentViewController:picker animated:YES completion:nil];
    return true;
}

bool IosPickRoms() { return IosPick(IOS_PICK_ROMS); }

void IosRestoreFolders(std::vector<std::pair<std::string, std::string>>& out)
{
    for (int kind = IOS_PICK_STATES_FOLDER; kind <= IOS_PICK_SAVES_FOLDER; kind++)
    {
        NSData* mark = [NSData dataWithContentsOfFile:BookmarkPath(FolderKind(kind))];
        if (!mark) continue;
        BOOL stale = NO;
        NSError* error = nil;
        NSURL* url = [NSURL URLByResolvingBookmarkData:mark options:0 relativeToURL:nil bookmarkDataIsStale:&stale error:&error];
        if (!url) { fprintf(stderr, "[import] %s folder no longer there: %s\n", FolderKind(kind), error.localizedDescription.UTF8String ?: "?"); continue; }
        [url startAccessingSecurityScopedResource];
        if (stale)
        {
            NSData* again = [url bookmarkDataWithOptions:0 includingResourceValuesForKeys:nil relativeToURL:nil error:nil];
            if (again) [again writeToFile:BookmarkPath(FolderKind(kind)) atomically:YES];
        }
        out.emplace_back(FolderKind(kind), url.fileSystemRepresentation);
        fprintf(stderr, "[import] %s folder: %s\n", FolderKind(kind), url.fileSystemRepresentation);
    }
}

void IosForgetFolder(const char* kind)
{
    [NSFileManager.defaultManager removeItemAtPath:BookmarkPath(kind) error:nil];
}
