#import <Cocoa/Cocoa.h>
#include "WindowedModeMac.h"

void QOL_ApplyWindowedMode() {
    NSWindow* window = [[NSApplication sharedApplication] mainWindow];
    if (!window) {
        NSArray<NSWindow*>* windows = [[NSApplication sharedApplication] windows];
        if (windows.count > 0) window = windows[0];
    }
    if (!window) return;

    [window setCollectionBehavior:NSWindowCollectionBehaviorFullScreenPrimary];

    if ([window styleMask] & NSWindowStyleMaskFullScreen) {
        [window toggleFullScreen:nil];
    }
}