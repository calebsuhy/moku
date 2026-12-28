#import <Cocoa/Cocoa.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "dialog.h"

// shows panel and waits, which is how every mac program does it; the game window is on hold until then
static void run(moku_dialog* d, NSSavePanel* panel) {
    NSWindow* window = NSApp.keyWindow;
    bool ok = [panel runModal] == NSModalResponseOK && panel.URL != nil
        && [panel.URL getFileSystemRepresentation:d->path maxLength:sizeof(d->path)];
    d->state = ok ? MOKU_DIALOG_CHOSEN : MOKU_DIALOG_CLOSED;
    [window makeKeyAndOrderFront:nil]; // the panel had the keyboard
}

void moku_dialog_open(moku_dialog* d) {
    @autoreleasepool {
        run(d, [NSOpenPanel openPanel]);
    }
}

void moku_dialog_save(moku_dialog* d, const char* path) {
    @autoreleasepool {
        NSSavePanel* panel = [NSSavePanel savePanel];
        NSString* file = [NSFileManager.defaultManager stringWithFileSystemRepresentation:path length:strlen(path)];
        panel.nameFieldStringValue = file.lastPathComponent;
        if ([file isAbsolutePath]) {
            panel.directoryURL = [NSURL fileURLWithPath:file.stringByDeletingLastPathComponent];
        }
        UTType* sgf = [UTType typeWithFilenameExtension:@"sgf"];
        if (sgf != nil) {
            panel.allowedContentTypes = @[ sgf ]; // adds .sgf to a name without it
        }
        run(d, panel);
    }
}

void moku_dialog_poll(moku_dialog* d) {
    (void)d; // it is already closed again
}

void moku_dialog_stop(moku_dialog* d) {
    (void)d;
}
