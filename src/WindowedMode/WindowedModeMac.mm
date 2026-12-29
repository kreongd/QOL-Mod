#import <Cocoa/Cocoa.h>
#include "WindowedModeMac.h"

static NSWindow* g_windowedModeWindow = nil;
static NSWindowStyleMask g_originalStyleMask = 0;
static BOOL g_hasOrigionalStyle = NO;
static id g_restoreObserver = nil;

static NSWindow* getGameWindow() {
    NSApplication* application = [NSApplication sharedApplication];
    if (!application) return nil;

    NSWindow* window = [application keyWindow];
    if (!window) window = [application mainWindow];
    if (!window) {
        for (NSWindow* canidate in application.windows) {
            if (canidate.isVisible) {
                window = canidate;
                break;
            }
        }
    }
    return window;
}

bool QOL_SetWindowedMode(bool enabled) {
    if (enabled) {
        NSWindow* window = getGameWindow();
        if (!window) return false;

        if (!g_hasOrigionalStyle || g_windowedModeWindow != window) {
            g_windowedModeWindow = window;
            g_originalStyleMask = window.styleMask;
            g_hasOrigionalStyle = YES;
        }

        NSWindowStyleMask style = window.styleMask;
        style |= NSWindowStyleMaskResizable;
        style |= NSWindowStyleMaskTitled;
        [window setStyleMask:style];

        if ((window.styleMask & NSWindowStyleMaskFullScreen) != 0) [window toggleFullScreen:nil];
        return true;
    }

    if (!g_hasOrigionalStyle || !g_windowedModeWindow) return true;
    NSWindow* window = g_windowedModeWindow;

    if (g_restoreObserver) {
        [[NSNotificationCenter defaultCenter] removeObserver:g_restoreObserver];
        g_restoreObserver = nil;
    }

    NSWindowStyleMask restoreStyle = g_originalStyleMask & ~NSWindowStyleMaskFullScreen;
    if ((window.styleMask & NSWindowStyleMaskFullScreen) != 0) {
        g_restoreObserver =
            [[NSNotificationCenter defaultCenter]
                addObserverForName:NSWindowDidExitFullScreenNotification
                object:window
                queue:[NSOperationQueue mainQueue]
                usingBlock:^(NSNotification* notification) {
                    [window setStyleMask:restoreStyle];

                    [[NSNotificationCenter defaultCenter]
                        removeObserver:g_restoreObserver];
                    
                    g_restoreObserver = nil;
                    g_windowedModeWindow = nil;
                    g_hasOrigionalStyle = NO;
                }];
        [window toggleFullScreen:nil];
    } else {
        [window setStyleMask:restoreStyle];

        g_windowedModeWindow = nil;
        g_hasOrigionalStyle = NO;
    }
    return true;
}
