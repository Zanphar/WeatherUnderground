// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2027, Charles McDonald
// macOS window, input and presentation layer (Cocoa + CoreGraphics + NSURLSession).
#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "app.h"
#include "canvas.h"
#include "http.h"
#include "settings.h"

// ---------------------------------------------------------------------------
// HTTPS through NSURLSession
// ---------------------------------------------------------------------------

HttpResult http_get(const std::string& url) {
    HttpResult result;
    @autoreleasepool {
        NSString* nsurl = [NSString stringWithUTF8String:url.c_str()];
        NSURL* u = nsurl ? [NSURL URLWithString:nsurl] : nil;
        if (!u) {
            result.error = "Invalid request URL.";
            return result;
        }
        NSMutableURLRequest* req = [NSMutableURLRequest requestWithURL:u
                                                           cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
                                                       timeoutInterval:16.0];
        [req setValue:@"Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15"
  forHTTPHeaderField:@"User-Agent"];
        [req setValue:@"https://www.wunderground.com/" forHTTPHeaderField:@"Referer"];
        [req setValue:@"application/json, text/html;q=0.9, */*;q=0.8" forHTTPHeaderField:@"Accept"];

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block NSData* data = nil;
        __block NSURLResponse* response = nil;
        __block NSError* error = nil;
        NSURLSessionDataTask* task = [[NSURLSession sharedSession]
            dataTaskWithRequest:req
              completionHandler:^(NSData* d, NSURLResponse* r, NSError* e) {
                  data = d;
                  response = r;
                  error = e;
                  dispatch_semaphore_signal(sem);
              }];
        [task resume];
        dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(22 * NSEC_PER_SEC)));

        if (error) {
            const char* msg = error.localizedDescription.UTF8String;
            result.error = msg ? msg : "Network request failed.";
        } else if (!response) {
            result.error = "The request timed out.";
        } else {
            NSHTTPURLResponse* http = (NSHTTPURLResponse*)response;
            result.status = (long)http.statusCode;
            if (data.length > 0) {
                result.body.assign((const char*)data.bytes, (std::size_t)data.length);
            }
        }
    }
    return result;
}

std::string pictures_directory() {
    @autoreleasepool {
        NSArray* paths = NSSearchPathForDirectoriesInDomains(NSPicturesDirectory, NSUserDomainMask, YES);
        NSString* dir = paths.count > 0 ? paths[0] : NSHomeDirectory();
        const char* utf8 = dir.UTF8String;
        return utf8 ? std::string(utf8) : std::string(".");
    }
}

void open_in_browser(const std::string& url) {
    @autoreleasepool {
        NSString* nsurl = [NSString stringWithUTF8String:url.c_str()];
        NSURL* u = nsurl ? [NSURL URLWithString:nsurl] : nil;
        if (u) [[NSWorkspace sharedWorkspace] openURL:u];
    }
}

// ---------------------------------------------------------------------------
// Rendering view
// ---------------------------------------------------------------------------

@interface WBView : NSView {
    App* _app;
    Canvas _canvas;
    int _last_pw;
    int _last_ph;
    double _last_scale;
}
- (instancetype)initWithFrame:(NSRect)frame app:(App*)app;
- (void)setApp:(App*)app;
- (void)renderNow;
@end

@implementation WBView

- (instancetype)initWithFrame:(NSRect)frame app:(App*)app {
    self = [super initWithFrame:frame];
    if (self) {
        _app = app;
        _last_pw = 0;
        _last_ph = 0;
        _last_scale = 0.0;
    }
    return self;
}

- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { (void)event; return YES; }

- (void)updateTrackingAreas {
    for (NSTrackingArea* area in [self trackingAreas]) [self removeTrackingArea:area];
    NSTrackingArea* area = [[NSTrackingArea alloc]
        initWithRect:self.bounds
             options:(NSTrackingMouseMoved | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect)
               owner:self
            userInfo:nil];
    [self addTrackingArea:area];
    [super updateTrackingAreas];
}

- (void)prepareCanvas {
    NSRect bounds = self.bounds;
    NSRect backing = [self convertRectToBacking:bounds];
    double logical_w = std::max(1.0, (double)bounds.size.width);
    double logical_h = std::max(1.0, (double)bounds.size.height);
    int pw = std::max(1, (int)std::llround((double)backing.size.width));
    int ph = std::max(1, (int)std::llround((double)backing.size.height));
    double scale = (double)pw / logical_w;
    if (pw != _last_pw || ph != _last_ph || std::fabs(scale - _last_scale) > 0.001) {
        _canvas.resize(pw, ph, scale);
        _last_pw = pw;
        _last_ph = ph;
        _last_scale = scale;
        if (_app) _app->on_resize(logical_w, logical_h);
    }
}

- (void)setApp:(App*)app {
    _app = app;
}

- (void)renderNow {
    if (!_app) return;
    [self prepareCanvas];
    // Pick up worker results immediately; the timer supplies the animation delta.
    _app->tick(0.0);
    _app->render(_canvas);
    int pw = _canvas.pixel_width();
    int ph = _canvas.pixel_height();
    if (pw <= 0 || ph <= 0) return;
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef provider = CGDataProviderCreateWithData(
        nullptr, _canvas.pixels().data(), (size_t)pw * (size_t)ph * 4, nullptr);
    CGImageRef image = CGImageCreate((size_t)pw, (size_t)ph, 8, 32, (size_t)pw * 4, space,
                                     kCGImageAlphaNoneSkipLast | kCGBitmapByteOrderDefault,
                                     provider, nullptr, false, kCGRenderingIntentDefault);
    if (image) {
        CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
        CGContextDrawImage(ctx, NSRectToCGRect(self.bounds), image);
        CGImageRelease(image);
    }
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(space);
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [self renderNow];
}

- (double)mouseX:(NSEvent*)event {
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    return p.x;
}

- (double)mouseY:(NSEvent*)event {
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    return self.bounds.size.height - p.y;
}

- (void)mouseDown:(NSEvent*)event {
    [[self window] makeFirstResponder:self];
    double x = [self mouseX:event], y = [self mouseY:event];
    _app->on_mouse_move(x, y);
    _app->on_mouse_down(x, y, 0);
    [self setNeedsDisplay:YES];
}

- (void)mouseUp:(NSEvent*)event {
    (void)event;
}

- (void)mouseMoved:(NSEvent*)event {
    double x = [self mouseX:event], y = [self mouseY:event];
    if (_app->on_mouse_move(x, y)) [self setNeedsDisplay:YES];
    int cursor = _app->cursor_at(x, y);
    if (cursor == 1) [[NSCursor pointingHandCursor] set];
    else if (cursor == 2) [[NSCursor IBeamCursor] set];
    else [[NSCursor arrowCursor] set];
}

- (void)mouseDragged:(NSEvent*)event {
    [self mouseMoved:event];
}

- (void)keyDown:(NSEvent*)event {
    NSEventModifierFlags mods = event.modifierFlags & NSEventModifierFlagDeviceIndependentFlagsMask;
    bool command = (mods & NSEventModifierFlagCommand) != 0;
    if (command) {
        NSString* chars = [event.charactersIgnoringModifiers lowercaseString];
        if (chars.length > 0) {
            unichar c = [chars characterAtIndex:0];
            if (c == 'r' || c == 'f' || c == 'u' || c == 's') {
                if (_app->on_shortcut((char)c)) [self setNeedsDisplay:YES];
            }
        }
        return;
    }
    bool handled = false;
    switch (event.keyCode) {
        case 51: handled = _app->on_key(AppKey::Backspace); break;
        case 36:
        case 76: handled = _app->on_key(AppKey::Enter); break;
        case 53: handled = _app->on_key(AppKey::Escape); break;
        case 117: handled = _app->on_key(AppKey::Delete); break;
        case 123: handled = _app->on_key(AppKey::Left); break;
        case 124: handled = _app->on_key(AppKey::Right); break;
        case 115: handled = _app->on_key(AppKey::Home); break;
        case 119: handled = _app->on_key(AppKey::End); break;
        case 48: handled = _app->on_key(AppKey::Tab); break;
        default: break;
    }
    if (handled) {
        [self setNeedsDisplay:YES];
        return;
    }
    if (mods & (NSEventModifierFlagControl | NSEventModifierFlagOption)) return;
    NSString* chars = event.characters;
    if (chars.length == 0) return;
    const char* utf8 = chars.UTF8String;
    bool printable = false;
    if (utf8 && utf8[0] >= 32) printable = true;
    if (printable && _app->on_text(std::string(utf8))) [self setNeedsDisplay:YES];
}

@end

// ---------------------------------------------------------------------------
// Application delegate, window and run loop
// ---------------------------------------------------------------------------

@interface WBDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate> {
    App* _app;
    WBView* _view;
    NSWindow* _window;
    NSTimer* _timer;
    NSStatusItem* _statusItem;
}
- (void)updateStatusItem;
- (void)showMainWindow:(id)sender;
@end

@implementation WBDelegate

- (instancetype)init {
    self = [super init];
    if (self) {
        _app = nullptr;
        _view = nil;
        _window = nil;
        _timer = nil;
        _statusItem = nil;
    }
    return self;
}

- (void)updateStatusItem {
    if (!_statusItem || !_app) return;
    std::string s = _app->status_text();
    NSString* title = s.empty() ? @"WeatherUnderground" : [NSString stringWithUTF8String:s.c_str()];
    _statusItem.button.title = title ? title : @"WeatherUnderground";
}

- (void)showMainWindow:(id)sender {
    (void)sender;
    [NSApp activateIgnoringOtherApps:YES];
    [_window makeKeyAndOrderFront:nil];
}

- (void)buildMenu {
    NSMenu* menubar = [[NSMenu alloc] init];
    NSMenuItem* appItem = [[NSMenuItem alloc] init];
    [menubar addItem:appItem];
    NSMenu* appMenu = [[NSMenu alloc] initWithTitle:@"WeatherUnderground"];
    [appMenu addItemWithTitle:@"About WeatherUnderground" action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Hide WeatherUnderground" action:@selector(hide:) keyEquivalent:@"h"];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Quit WeatherUnderground" action:@selector(terminate:) keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];
    [NSApp setMainMenu:menubar];
}

- (void)applicationDidFinishLaunching:(NSNotification*)notification {
    (void)notification;
    [self buildMenu];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];

    NSRect frame = NSMakeRect(0, 0, 1320, 900);
    bool have_saved_frame = false;
    // Restore the last frame when it still fits on a connected screen.
    {
        int sx = 0, sy = 0, sw = 0, sh = 0;
        if (load_window_rect(sx, sy, sw, sh) && sw >= 1000 && sh >= 860) {
            NSRect saved = NSMakeRect(sx, sy, sw, sh);
            for (NSScreen* screen in [NSScreen screens]) {
                NSRect visible = [screen visibleFrame];
                if (!NSIntersectsRect(saved, visible)) continue;
                double w = std::min(saved.size.width, visible.size.width);
                double h = std::min(saved.size.height, visible.size.height);
                double x = std::max(visible.origin.x, std::min(saved.origin.x, NSMaxX(visible) - w));
                double y = std::max(visible.origin.y, std::min(saved.origin.y, NSMaxY(visible) - h));
                frame = NSMakeRect(x, y, w, h);
                have_saved_frame = true;
                break;
            }
        }
    }
    _window = [[NSWindow alloc] initWithContentRect:frame
                                          styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                                     NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
                                            backing:NSBackingStoreBuffered
                                              defer:NO];
    [_window setTitle:@"WeatherUnderground"];
    [_window setContentMinSize:NSMakeSize(1000, 860)];
    [_window setBackgroundColor:[NSColor blackColor]];
    [_window setDelegate:self];
    if (have_saved_frame) [_window setFrame:frame display:NO];
    else [_window center];

    _view = [[WBView alloc] initWithFrame:frame app:nullptr];
    [_window setContentView:_view];

    // Wake and redraw only mark the view dirty. The next draw processes the
    // worker inbox (via tick(0.0)) and the timer supplies animation deltas.
    __weak WBView* weakView = _view;
    PlatformHooks hooks;
    hooks.wake = [weakView]() {
        dispatch_async(dispatch_get_main_queue(), ^{
            WBView* v = weakView;
            if (v) [v setNeedsDisplay:YES];
        });
    };
    hooks.redraw = hooks.wake;
    _app = new App(std::move(hooks));
    [_view setApp:_app];

    // Menu-bar item: shows the current temperature while the app runs, and
    // refreshes with the app's timed refresh.
    _statusItem = [[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength];
    _statusItem.button.toolTip = @"WeatherUnderground";
    NSMenu* barMenu = [[NSMenu alloc] init];
    NSMenuItem* showItem = [[NSMenuItem alloc] initWithTitle:@"Show WeatherUnderground"
                                                      action:@selector(showMainWindow:)
                                               keyEquivalent:@""];
    showItem.target = self;
    [barMenu addItem:showItem];
    [barMenu addItem:[NSMenuItem separatorItem]];
    [barMenu addItemWithTitle:@"Quit WeatherUnderground" action:@selector(terminate:) keyEquivalent:@""];
    _statusItem.menu = barMenu;

    _timer = [NSTimer timerWithTimeInterval:0.033
                                    repeats:YES
                                      block:^(NSTimer* t) {
                                          (void)t;
                                          if (_app && _view) {
                                              if (_app->tick(0.033)) [_view setNeedsDisplay:YES];
                                          }
                                          [self updateStatusItem];
                                      }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];

    [_window makeKeyAndOrderFront:nil];
    [_window makeFirstResponder:_view];
    [NSApp activateIgnoringOtherApps:YES];
    _app->start();
    [self updateStatusItem];
    [_view setNeedsDisplay:YES];
}

- (void)windowWillClose:(NSNotification*)notification {
    (void)notification;
    if (_timer) {
        [_timer invalidate];
        _timer = nil;
    }
    if (_window && ![_window isZoomed]) {
        NSRect f = [_window frame];
        save_window_rect((int)std::lround(f.origin.x), (int)std::lround(f.origin.y),
                         (int)std::lround(f.size.width), (int)std::lround(f.size.height));
    }
    if (_app) {
        App* old = _app;
        _app = nullptr;
        old->shutdown();
        delete old;
    }
    [NSApp terminate:nil];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender {
    (void)sender;
    return YES;
}

@end

int main(int argc, const char* argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSApplication* application = [NSApplication sharedApplication];
        WBDelegate* delegate = [[WBDelegate alloc] init];
        [application setDelegate:delegate];
        [application run];
    }
    return 0;
}
