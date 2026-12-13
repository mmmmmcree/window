#include "platform/platform.h"

#include "platform/macos/macos_keycodes.h"

#include <window/config/defaults.h>
#include <window/error.h>

#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string_view>

namespace lcf::win::details::platform::macos_detail {

using clock_t = std::chrono::steady_clock;

inline constexpr short k_wake_event_subtype = 0x4C43;

struct CocoaDisplayData;
struct CocoaWindowData;

} // namespace lcf::win::details::platform::macos_detail

@interface LCFWindow : NSWindow
@end

@interface LCFWindowDelegate : NSObject<NSWindowDelegate>
@property (nonatomic, assign) lcf::win::details::platform::macos_detail::CocoaWindowData * windowData;
@end

@interface LCFMetalView : NSView<NSTextInputClient>
@property (nonatomic, assign) lcf::win::details::platform::macos_detail::CocoaWindowData * windowData;
@property (nonatomic, strong) NSTrackingArea * trackingArea;
@end

namespace lcf::win::details::platform::macos_detail {

struct CocoaDisplayData
{
    DisplayHost m_host {};
    CocoaWindowData * m_cursor_owner_p = nullptr;
    CocoaWindowData * m_presentation_owner_p = nullptr;
    bool m_initialized = false;
    bool m_cursor_hidden = false;
    bool m_mouse_disassociated = false;
    bool m_borderless_fs_presentation = false;
};

struct CocoaWindowData
{
    CocoaDisplayData * m_display_p = nullptr;
    NSWindow * m_ns_window = nil;
    LCFMetalView * m_view = nil;
    LCFWindowDelegate * m_delegate = nil;
    CAMetalLayer * m_metal_layer = nil;

    DisplayHost m_host {};
    std::uint32_t m_slot_index = 0u;
    WindowId m_id = WindowId::eInvalid;
    WindowStateSnapshot m_state {};

    NSRect m_saved_frame {};
    NSWindowStyleMask m_saved_style = 0;
    win::platform::WindowOptions::FullscreenStyle m_fullscreen_style = win::platform::WindowOptions::FullscreenStyle::eBorderless;
    bool m_has_saved_frame = false;
    bool m_resizable = true;
    bool m_borderless = false;
    bool m_high_dpi = true;

    MouseButtonFlags m_mouse_buttons = MouseButtonFlags::eNone;
    float m_last_mouse_x = 0.0f;
    float m_last_mouse_y = 0.0f;
    bool m_has_last_mouse = false;
};

static_assert(sizeof(CocoaDisplayData) <= sizeof(PlatformDisplayStorage));
static_assert(alignof(CocoaDisplayData) <= alignof(PlatformDisplayStorage));
static_assert(sizeof(CocoaWindowData) <= sizeof(PlatformWindowStorage));
static_assert(alignof(CocoaWindowData) <= alignof(PlatformWindowStorage));

CocoaDisplayData & as_disp(PlatformDisplayStorage & s) noexcept { return *std::launder(reinterpret_cast<CocoaDisplayData *>(s.m_bytes)); }
const CocoaDisplayData & as_disp(const PlatformDisplayStorage & s) noexcept { return *std::launder(reinterpret_cast<const CocoaDisplayData *>(s.m_bytes)); }
CocoaWindowData & as_win(PlatformWindowStorage & s) noexcept { return *std::launder(reinterpret_cast<CocoaWindowData *>(s.m_bytes)); }

CGFloat primary_screen_height() noexcept
{
    NSArray<NSScreen *> * screens = [NSScreen screens];
    if (screens.count == 0) { return static_cast<CGFloat>(config::k_fallback_display_pixel_size.m_height); }
    return screens[0].frame.size.height;
}

Position cocoa_rect_to_top_left_pos(NSRect frame) noexcept
{
    const CGFloat top_y = primary_screen_height() - (frame.origin.y + frame.size.height);
    return {static_cast<std::int32_t>(std::lround(frame.origin.x)), static_cast<std::int32_t>(std::lround(top_y))};
}

NSPoint top_left_pos_to_cocoa_origin(Position pos, NSSize size) noexcept
{
    const CGFloat y = primary_screen_height() - static_cast<CGFloat>(pos.m_y) - size.height;
    return NSMakePoint(static_cast<CGFloat>(pos.m_x), y);
}

DisplayInfo screen_to_display_info(NSScreen * screen, std::uint32_t idx) noexcept
{
    const NSRect frame = screen.frame;
    const NSRect visible = screen.visibleFrame;
    const CGFloat scale = std::max<CGFloat>(1.0, screen.backingScaleFactor);
    const CGFloat prim_h = primary_screen_height();

    float hz = 60.0f;
    NSNumber * screen_num = screen.deviceDescription[@"NSScreenNumber"];
    if (screen_num) {
        const auto display_id = static_cast<CGDirectDisplayID>(screen_num.unsignedIntValue);
        if (CGDisplayModeRef mode = CGDisplayCopyDisplayMode(display_id)) {
            const double rate = CGDisplayModeGetRefreshRate(mode);
            if (rate > 0.0) { hz = static_cast<float>(rate); }
            CGDisplayModeRelease(mode);
        }
    }

    const auto to_px = [scale](CGFloat pts) noexcept {
        return static_cast<std::uint32_t>(std::max<long>(1L, std::lround(pts * scale)));
    };
    return DisplayInfo {
        .m_id = idx,
        .m_origin = {static_cast<std::int32_t>(std::lround(frame.origin.x * scale)), static_cast<std::int32_t>(std::lround((prim_h - (frame.origin.y + frame.size.height)) * scale))},
        .m_pixel_size = {to_px(frame.size.width), to_px(frame.size.height)},
        .m_work_origin = {static_cast<std::int32_t>(std::lround(visible.origin.x * scale)), static_cast<std::int32_t>(std::lround((prim_h - (visible.origin.y + visible.size.height)) * scale))},
        .m_work_size = {to_px(visible.size.width), to_px(visible.size.height)},
        .m_scale = {static_cast<float>(scale), static_cast<float>(scale)},
        .m_refresh_rate_hz = hz,
        .m_is_primary = (idx == 0u),
    };
}

KeyModFlags translate_cocoa_mods(NSEventModifierFlags flags) noexcept
{
    KeyModFlags mods = KeyModFlags::eNone;
    if (flags & NSEventModifierFlagShift) { mods |= KeyModFlags::eShift; }
    if (flags & NSEventModifierFlagControl) { mods |= KeyModFlags::eControl; }
    if (flags & NSEventModifierFlagOption) { mods |= KeyModFlags::eAlt; }
    if (flags & NSEventModifierFlagCommand) { mods |= KeyModFlags::eSuper; }
    if (flags & NSEventModifierFlagCapsLock) { mods |= KeyModFlags::eCapsLock; }
    return mods;
}

void publish_state(CocoaWindowData & win) noexcept
{
    if (win.m_host) { win.m_host.storeWindowState(win.m_slot_index, win.m_state); }
}

void emit_event(CocoaWindowData & win, EventPayload payload) noexcept
{
    if (win.m_host) { win.m_host.pushEvent(Event {.m_window_id = win.m_id, .m_payload = payload}); }
}

void set_cursor_hidden(CocoaDisplayData & d, bool hide) noexcept
{
    if (hide == d.m_cursor_hidden) { return; }
    if (hide) { [NSCursor hide]; }
    else { [NSCursor unhide]; }
    d.m_cursor_hidden = hide;
}

void set_mouse_disassociated(CocoaDisplayData & d, bool disassociate) noexcept
{
    if (disassociate == d.m_mouse_disassociated) { return; }
    CGAssociateMouseAndMouseCursorPosition(disassociate ? false : true);
    d.m_mouse_disassociated = disassociate;
}

void warp_cursor_to_window_center(const CocoaWindowData & win) noexcept
{
    if (not win.m_ns_window) { return; }
    const NSRect content_screen = [win.m_ns_window convertRectToScreen:win.m_view.frame];
    const CGFloat cx = NSMidX(content_screen);
    const CGFloat cy = primary_screen_height() - NSMidY(content_screen);
    CGWarpMouseCursorPosition(CGPointMake(cx, cy));
}

void sync_cursor_capture(CocoaWindowData & win) noexcept
{
    if (not win.m_display_p) { return; }
    auto & d = *win.m_display_p;
    const bool active = win.m_state.m_focused and win.m_state.m_visible and not win.m_state.m_minimized;
    const CursorMode mode = win.m_state.m_cursor_mode;
    const bool need_hide = active and (mode == CursorMode::eHidden or mode == CursorMode::eLocked);
    const bool need_lock = active and (mode == CursorMode::eLocked);

    if (need_hide or need_lock) {
        d.m_cursor_owner_p = &win;
        set_cursor_hidden(d, need_hide);
        if (need_lock and not d.m_mouse_disassociated) { warp_cursor_to_window_center(win); }
        set_mouse_disassociated(d, need_lock);
    } else if (d.m_cursor_owner_p == &win) {
        set_cursor_hidden(d, false);
        set_mouse_disassociated(d, false);
        d.m_cursor_owner_p = nullptr;
    }
}

void sync_metal_layer_geometry(CocoaWindowData & win) noexcept
{
    if (not win.m_ns_window or not win.m_view) { return; }
    const CGFloat scale = win.m_high_dpi ? std::max<CGFloat>(1.0, win.m_ns_window.backingScaleFactor) : 1.0;
    const NSRect bounds = win.m_view.bounds;
    const NSRect backing = win.m_high_dpi ? [win.m_view convertRectToBacking:bounds] : bounds;

    if (win.m_metal_layer) {
        win.m_metal_layer.contentsScale = scale;
        win.m_metal_layer.drawableSize = backing.size;
    }

    win.m_state.m_scale = {static_cast<float>(scale), static_cast<float>(scale)};
    win.m_state.m_logical_size = {
        static_cast<std::uint32_t>(std::max<long>(1L, std::lround(bounds.size.width))),
        static_cast<std::uint32_t>(std::max<long>(1L, std::lround(bounds.size.height))),
    };
    win.m_state.m_pixel_size = {
        static_cast<std::uint32_t>(std::max<long>(1L, std::lround(backing.size.width))),
        static_cast<std::uint32_t>(std::max<long>(1L, std::lround(backing.size.height))),
    };
    win.m_state.m_position = cocoa_rect_to_top_left_pos(win.m_ns_window.frame);
}

NSWindowStyleMask compute_window_style(bool borderless, bool resizable) noexcept
{
    if (borderless) {
        NSWindowStyleMask style = NSWindowStyleMaskBorderless;
        if (resizable) { style |= NSWindowStyleMaskResizable; }
        return style;
    }
    NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
    if (resizable) { style |= NSWindowStyleMaskResizable; }
    return style;
}

void sync_presentation_options(CocoaWindowData & win) noexcept
{
    if (not win.m_display_p) { return; }
    auto & d = *win.m_display_p;
    const bool want_hide = win.m_state.m_fullscreen
        and win.m_fullscreen_style == win::platform::WindowOptions::FullscreenStyle::eBorderless
        and win.m_state.m_visible
        and win.m_state.m_focused;
    if (want_hide) {
        d.m_presentation_owner_p = &win;
        if (not d.m_borderless_fs_presentation) {
            [NSApp setPresentationOptions:NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar];
            d.m_borderless_fs_presentation = true;
        }
    } else if (d.m_presentation_owner_p == &win) {
        if (d.m_borderless_fs_presentation) {
            [NSApp setPresentationOptions:NSApplicationPresentationDefault];
            d.m_borderless_fs_presentation = false;
        }
        d.m_presentation_owner_p = nullptr;
    }
}

void apply_style_mask(CocoaWindowData & win, NSWindowStyleMask mask) noexcept
{
    NSString * saved_title = [win.m_ns_window.title copy];
    const BOOL was_key = [win.m_ns_window isKeyWindow];
    [win.m_ns_window setStyleMask:mask];
    if (saved_title) { [win.m_ns_window setTitle:saved_title]; }
    if (was_key or win.m_state.m_visible) {
        [win.m_ns_window makeFirstResponder:win.m_view];
        if (was_key) { [win.m_ns_window makeKeyAndOrderFront:nil]; }
    }
}

void emit_utf8_text(CocoaWindowData & win, std::string_view utf8) noexcept
{
    TextInputEvent batch {};
    const auto flush_batch = [&]() noexcept {
        if (batch.m_length > 0u) {
            emit_event(win, batch);
            batch = {};
        }
    };
    std::size_t i = 0;
    while (i < utf8.size()) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        std::size_t seq_len = 1u;
        char32_t cp = lead;
        if ((lead & 0x80u) == 0u) {
            seq_len = 1u;
        } else if ((lead & 0xE0u) == 0xC0u and i + 1u < utf8.size()) {
            seq_len = 2u;
            cp = ((lead & 0x1Fu) << 6u) | (static_cast<unsigned char>(utf8[i + 1u]) & 0x3Fu);
        } else if ((lead & 0xF0u) == 0xE0u and i + 2u < utf8.size()) {
            seq_len = 3u;
            cp = ((lead & 0x0Fu) << 12u)
                | ((static_cast<unsigned char>(utf8[i + 1u]) & 0x3Fu) << 6u)
                | (static_cast<unsigned char>(utf8[i + 2u]) & 0x3Fu);
        } else if ((lead & 0xF8u) == 0xF0u and i + 3u < utf8.size()) {
            seq_len = 4u;
            cp = ((lead & 0x07u) << 18u)
                | ((static_cast<unsigned char>(utf8[i + 1u]) & 0x3Fu) << 12u)
                | ((static_cast<unsigned char>(utf8[i + 2u]) & 0x3Fu) << 6u)
                | (static_cast<unsigned char>(utf8[i + 3u]) & 0x3Fu);
        } else {
            ++i;
            continue;
        }
        // Filter ASCII controls and Apple AppKit private-use function keys (U+F700..U+F8FF).
        const bool printable = cp >= 0x20u and cp != 0x7Fu and not (cp >= 0xF700u and cp <= 0xF8FFu);
        if (printable) {
            if (batch.m_length + seq_len > batch.m_utf8.size()) { flush_batch(); }
            std::memcpy(batch.m_utf8.data() + batch.m_length, utf8.data() + i, seq_len);
            batch.m_length = static_cast<std::uint8_t>(batch.m_length + seq_len);
        }
        i += seq_len;
    }
    flush_batch();
}

void handle_mouse_button_event(CocoaWindowData & win, NSEvent * event, MouseButton button, bool pressed) noexcept
{
    const MouseButtonFlags bit = to_mouse_button_flag(button);
    if (pressed) { win.m_mouse_buttons |= bit; }
    else { win.m_mouse_buttons &= ~bit; }
    const NSPoint pt = [win.m_view convertPoint:event.locationInWindow fromView:nil];
    const float x = static_cast<float>(pt.x);
    const float y = static_cast<float>(win.m_view.bounds.size.height - pt.y);
    const KeyModFlags mods = translate_cocoa_mods(event.modifierFlags);
    if (pressed) {
        emit_event(win, MouseButtonPressedEvent {.m_x = x, .m_y = y, .m_mods = mods, .m_button = button, .m_buttons = win.m_mouse_buttons});
    } else {
        emit_event(win, MouseButtonReleasedEvent {.m_x = x, .m_y = y, .m_mods = mods, .m_button = button, .m_buttons = win.m_mouse_buttons});
    }
}

void handle_mouse_move_event(CocoaWindowData & win, NSEvent * event) noexcept
{
    if (win.m_state.m_cursor_mode == CursorMode::eLocked and win.m_state.m_focused) {
        const float dx = static_cast<float>(event.deltaX);
        const float dy = static_cast<float>(event.deltaY);
        if (dx != 0.0f or dy != 0.0f) {
            emit_event(win, RawMouseDeltaEvent {.m_delta_x = dx, .m_delta_y = dy, .m_buttons = win.m_mouse_buttons});
        }
        return;
    }

    const NSPoint pt = [win.m_view convertPoint:event.locationInWindow fromView:nil];
    const float bounds_w = static_cast<float>(win.m_view.bounds.size.width);
    const float bounds_h = static_cast<float>(win.m_view.bounds.size.height);
    float x = static_cast<float>(pt.x);
    float y = bounds_h - static_cast<float>(pt.y);

    if (win.m_state.m_cursor_mode == CursorMode::eConfined and win.m_state.m_focused and bounds_w > 1.0f and bounds_h > 1.0f) {
        const float cx = std::clamp(x, 0.0f, bounds_w - 1.0f);
        const float cy = std::clamp(y, 0.0f, bounds_h - 1.0f);
        if (cx != x or cy != y) {
            const NSRect content_screen = [win.m_ns_window convertRectToScreen:win.m_view.frame];
            const CGFloat gx = content_screen.origin.x + cx;
            const CGFloat gy = primary_screen_height() - (content_screen.origin.y + (bounds_h - cy));
            CGWarpMouseCursorPosition(CGPointMake(gx, gy));
            x = cx;
            y = cy;
        }
    }

    const float dx = win.m_has_last_mouse ? (x - win.m_last_mouse_x) : 0.0f;
    const float dy = win.m_has_last_mouse ? (y - win.m_last_mouse_y) : 0.0f;
    win.m_last_mouse_x = x;
    win.m_last_mouse_y = y;
    win.m_has_last_mouse = true;
    emit_event(win, PointerMoveEvent {.m_x = x, .m_y = y, .m_delta_x = dx, .m_delta_y = dy, .m_buttons = win.m_mouse_buttons});
}

} // namespace lcf::win::details::platform::macos_detail

@implementation LCFWindow

- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return YES; }
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen *)screen
{
    return (self.styleMask == NSWindowStyleMaskBorderless) ? frameRect : [super constrainFrameRect:frameRect toScreen:screen];
}

@end

@implementation LCFWindowDelegate

- (BOOL)windowShouldClose:(NSWindow *)sender
{
    (void)sender;
    auto * win = self.windowData;
    if (win) {
        win->m_state.m_close_requested = true;
        lcf::win::details::platform::macos_detail::publish_state(*win);
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::CloseRequestedEvent {});
    }
    return NO;
}

- (void)windowDidResize:(NSNotification *)notification
{
    (void)notification;
    auto * win = self.windowData;
    if (not win) { return; }
    const auto prev_px = win->m_state.m_pixel_size;
    lcf::win::details::platform::macos_detail::sync_metal_layer_geometry(*win);
    if (win->m_state.m_pixel_size != prev_px) {
        ++win->m_state.m_resize_epoch;
        lcf::win::details::platform::macos_detail::publish_state(*win);
        const lcf::win::ResizeEvent rev {
            .m_pixel_size = win->m_state.m_pixel_size,
            .m_logical_size = win->m_state.m_logical_size,
            .m_epoch = win->m_state.m_resize_epoch,
        };
        lcf::win::details::platform::macos_detail::emit_event(*win, rev);
        if ([win->m_ns_window inLiveResize]) { win->m_host.notifyLiveResize(win->m_id, rev); }
    } else {
        lcf::win::details::platform::macos_detail::publish_state(*win);
    }
}

- (void)windowDidMove:(NSNotification *)notification
{
    (void)notification;
    auto * win = self.windowData;
    if (not win) { return; }
    const auto pos = lcf::win::details::platform::macos_detail::cocoa_rect_to_top_left_pos(win->m_ns_window.frame);
    if (pos != win->m_state.m_position) {
        win->m_state.m_position = pos;
        lcf::win::details::platform::macos_detail::publish_state(*win);
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::MoveEvent {.m_position = pos});
    }
}

- (void)windowDidBecomeKey:(NSNotification *)notification
{
    (void)notification;
    auto * win = self.windowData;
    if (not win) { return; }
    if (win->m_view and win->m_ns_window.firstResponder != win->m_view) {
        [win->m_ns_window makeFirstResponder:win->m_view];
    }
    if (not win->m_state.m_focused) {
        win->m_state.m_focused = true;
        lcf::win::details::platform::macos_detail::sync_presentation_options(*win);
        if (win->m_state.m_fullscreen and win->m_fullscreen_style == lcf::win::platform::WindowOptions::FullscreenStyle::eBorderless) {
            if (NSScreen * screen = win->m_ns_window.screen ?: [NSScreen mainScreen]) {
                if (not NSEqualRects(win->m_ns_window.frame, screen.frame)) { [win->m_ns_window setFrame:screen.frame display:YES]; }
            }
        }
        lcf::win::details::platform::macos_detail::publish_state(*win);
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::FocusGainedEvent {});
        lcf::win::details::platform::macos_detail::sync_cursor_capture(*win);
    }
}

- (void)windowDidResignKey:(NSNotification *)notification
{
    (void)notification;
    auto * win = self.windowData;
    if (not win) { return; }
    win->m_mouse_buttons = lcf::win::MouseButtonFlags::eNone;
    if (win->m_state.m_focused) {
        win->m_state.m_focused = false;
        lcf::win::details::platform::macos_detail::sync_presentation_options(*win);
        lcf::win::details::platform::macos_detail::publish_state(*win);
        lcf::win::details::platform::macos_detail::sync_cursor_capture(*win);
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::FocusLostEvent {});
    }
}

- (void)windowDidMiniaturize:(NSNotification *)notification
{
    (void)notification;
    auto * win = self.windowData;
    if (not win) { return; }
    win->m_state.m_minimized = true;
    lcf::win::details::platform::macos_detail::publish_state(*win);
    lcf::win::details::platform::macos_detail::sync_cursor_capture(*win);
    lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::MinimizedEvent {});
}

- (void)windowDidDeminiaturize:(NSNotification *)notification
{
    (void)notification;
    auto * win = self.windowData;
    if (not win) { return; }
    win->m_state.m_minimized = false;
    lcf::win::details::platform::macos_detail::publish_state(*win);
    lcf::win::details::platform::macos_detail::sync_cursor_capture(*win);
    lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::RestoredEvent {});
}

- (void)windowDidEnterFullScreen:(NSNotification *)notification
{
    (void)notification;
    auto * win = self.windowData;
    if (not win) { return; }
    win->m_state.m_fullscreen = true;
    lcf::win::details::platform::macos_detail::sync_metal_layer_geometry(*win);
    lcf::win::details::platform::macos_detail::publish_state(*win);
}

- (void)windowDidExitFullScreen:(NSNotification *)notification
{
    (void)notification;
    auto * win = self.windowData;
    if (not win) { return; }
    win->m_state.m_fullscreen = false;
    lcf::win::details::platform::macos_detail::sync_metal_layer_geometry(*win);
    lcf::win::details::platform::macos_detail::publish_state(*win);
}

@end

@implementation LCFMetalView

- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)wantsUpdateLayer { return YES; }
- (CALayer *)makeBackingLayer { return [CAMetalLayer layer]; }

- (void)updateTrackingAreas
{
    if (self.trackingArea) { [self removeTrackingArea:self.trackingArea]; }
    const NSTrackingAreaOptions opts =
        NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
        NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect;
    self.trackingArea = [[NSTrackingArea alloc] initWithRect:self.bounds options:opts owner:self userInfo:nil];
    [self addTrackingArea:self.trackingArea];
    [super updateTrackingAreas];
}

- (void)viewDidChangeBackingProperties
{
    [super viewDidChangeBackingProperties];
    auto * win = self.windowData;
    if (not win) { return; }
    const auto prev_scale = win->m_state.m_scale;
    lcf::win::details::platform::macos_detail::sync_metal_layer_geometry(*win);
    if (win->m_state.m_scale != prev_scale) {
        lcf::win::details::platform::macos_detail::publish_state(*win);
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::DpiChangedEvent {
            .m_scale = win->m_state.m_scale,
            .m_pixel_size = win->m_state.m_pixel_size,
            .m_logical_size = win->m_state.m_logical_size,
        });
    }
}

- (void)keyDown:(NSEvent *)event
{
    auto * win = self.windowData;
    if (not win) { return; }
    const std::uint16_t kc = event.keyCode;
    const auto key = lcf::win::details::platform::macos_detail::macos_keycode_to_key_code(kc);
    const auto mods = lcf::win::details::platform::macos_detail::translate_cocoa_mods(event.modifierFlags);
    if (event.isARepeat) {
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::KeyRepeatEvent {.m_native_scancode = kc, .m_key = key, .m_mods = mods});
    } else {
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::KeyPressedEvent {.m_native_scancode = kc, .m_key = key, .m_mods = mods});
    }
    if ((event.modifierFlags & (NSEventModifierFlagControl | NSEventModifierFlagCommand)) == 0) {
        [self interpretKeyEvents:@[event]];
    }
}

- (void)insertText:(id)string replacementRange:(NSRange)replacementRange
{
    (void)replacementRange;
    auto * win = self.windowData;
    if (not win) { return; }
    NSString * text = [string isKindOfClass:[NSAttributedString class]] ? [(NSAttributedString *)string string] : (NSString *)string;
    if (not text) { return; }
    if (const char * utf8 = [text UTF8String]) {
        lcf::win::details::platform::macos_detail::emit_utf8_text(*win, std::string_view {utf8});
    }
}

- (void)doCommandBySelector:(SEL)selector { (void)selector; }
- (void)setMarkedText:(id)string selectedRange:(NSRange)selectedRange replacementRange:(NSRange)replacementRange { (void)string; (void)selectedRange; (void)replacementRange; }
- (void)unmarkText {}
- (NSRange)selectedRange { return NSMakeRange(NSNotFound, 0); }
- (NSRange)markedRange { return NSMakeRange(NSNotFound, 0); }
- (BOOL)hasMarkedText { return NO; }
- (NSAttributedString *)attributedSubstringForProposedRange:(NSRange)range actualRange:(NSRangePointer)actualRange { (void)range; (void)actualRange; return nil; }
- (NSArray<NSAttributedStringKey> *)validAttributesForMarkedText { return @[]; }
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actualRange
{
    (void)range;
    (void)actualRange;
    return self.window ? [self.window convertRectToScreen:NSMakeRect(0, 0, 0, 0)] : NSZeroRect;
}
- (NSUInteger)characterIndexForPoint:(NSPoint)point { (void)point; return 0; }

- (void)keyUp:(NSEvent *)event
{
    auto * win = self.windowData;
    if (not win) { return; }
    const std::uint16_t kc = event.keyCode;
    lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::KeyReleasedEvent {
        .m_native_scancode = kc,
        .m_key = lcf::win::details::platform::macos_detail::macos_keycode_to_key_code(kc),
        .m_mods = lcf::win::details::platform::macos_detail::translate_cocoa_mods(event.modifierFlags),
    });
}

- (void)flagsChanged:(NSEvent *)event
{
    auto * win = self.windowData;
    if (not win) { return; }
    const std::uint16_t kc = event.keyCode;
    const auto key = lcf::win::details::platform::macos_detail::macos_keycode_to_key_code(kc);
    const NSEventModifierFlags flags = event.modifierFlags;
    bool pressed = false;
    switch (kc) {
        case 0x38:
        case 0x3C: { pressed = (flags & NSEventModifierFlagShift) != 0; } break;
        case 0x3B:
        case 0x3E: { pressed = (flags & NSEventModifierFlagControl) != 0; } break;
        case 0x3A:
        case 0x3D: { pressed = (flags & NSEventModifierFlagOption) != 0; } break;
        case 0x37:
        case 0x36: { pressed = (flags & NSEventModifierFlagCommand) != 0; } break;
        case 0x39: { pressed = (flags & NSEventModifierFlagCapsLock) != 0; } break;
        default: { return; }
    }
    const auto mods = lcf::win::details::platform::macos_detail::translate_cocoa_mods(flags);
    if (pressed) {
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::KeyPressedEvent {.m_native_scancode = kc, .m_key = key, .m_mods = mods});
    } else {
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::KeyReleasedEvent {.m_native_scancode = kc, .m_key = key, .m_mods = mods});
    }
}

- (void)mouseEntered:(NSEvent *)event
{
    (void)event;
    auto * win = self.windowData;
    if (not win) { return; }
    win->m_has_last_mouse = false;
    lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::PointerEnterEvent {});
}

- (void)mouseExited:(NSEvent *)event
{
    (void)event;
    auto * win = self.windowData;
    if (not win) { return; }
    win->m_has_last_mouse = false;
    lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::PointerLeaveEvent {});
}

- (void)mouseMoved:(NSEvent *)event { if (self.windowData) { lcf::win::details::platform::macos_detail::handle_mouse_move_event(*self.windowData, event); } }
- (void)mouseDragged:(NSEvent *)event { if (self.windowData) { lcf::win::details::platform::macos_detail::handle_mouse_move_event(*self.windowData, event); } }
- (void)rightMouseDragged:(NSEvent *)event { if (self.windowData) { lcf::win::details::platform::macos_detail::handle_mouse_move_event(*self.windowData, event); } }
- (void)otherMouseDragged:(NSEvent *)event { if (self.windowData) { lcf::win::details::platform::macos_detail::handle_mouse_move_event(*self.windowData, event); } }

- (void)mouseDown:(NSEvent *)event { if (self.windowData) { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eLeft, true); } }
- (void)mouseUp:(NSEvent *)event { if (self.windowData) { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eLeft, false); } }
- (void)rightMouseDown:(NSEvent *)event { if (self.windowData) { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eRight, true); } }
- (void)rightMouseUp:(NSEvent *)event { if (self.windowData) { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eRight, false); } }

- (void)otherMouseDown:(NSEvent *)event
{
    if (not self.windowData) { return; }
    switch (event.buttonNumber) {
        case 2: { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eMiddle, true); } break;
        case 3: { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eX1, true); } break;
        case 4: { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eX2, true); } break;
        default: break;
    }
}

- (void)otherMouseUp:(NSEvent *)event
{
    if (not self.windowData) { return; }
    switch (event.buttonNumber) {
        case 2: { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eMiddle, false); } break;
        case 3: { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eX1, false); } break;
        case 4: { lcf::win::details::platform::macos_detail::handle_mouse_button_event(*self.windowData, event, lcf::win::MouseButton::eX2, false); } break;
        default: break;
    }
}

- (void)scrollWheel:(NSEvent *)event
{
    auto * win = self.windowData;
    if (not win) { return; }
    const bool precise = event.hasPreciseScrollingDeltas;
    const float dx = static_cast<float>(precise ? event.scrollingDeltaX : event.deltaX);
    const float dy = static_cast<float>(precise ? event.scrollingDeltaY : event.deltaY);
    if (dx != 0.0f or dy != 0.0f) {
        lcf::win::details::platform::macos_detail::emit_event(*win, lcf::win::MouseScrollEvent {
            .m_delta_x = dx,
            .m_delta_y = dy,
            .m_mods = lcf::win::details::platform::macos_detail::translate_cocoa_mods(event.modifierFlags),
            .m_mode = precise ? lcf::win::ScrollMode::ePixels : lcf::win::ScrollMode::eLines,
        });
    }
}

@end

namespace lcf::win::details::platform {

using namespace macos_detail;

BackendKind backend_kind(const PlatformDisplayStorage &) noexcept { return BackendKind::eCocoa; }

std::error_code display_init(PlatformDisplayStorage & storage, DisplayHost host, const win::platform::DisplayOptions & options) noexcept
{
    @autoreleasepool {
        // macOS AppKit requires UI/event-pump ownership on Thread 0.
        if (not [NSThread isMainThread]) { return make_error_code(errc::wrong_thread); }
        auto * d = std::construct_at(reinterpret_cast<CocoaDisplayData *>(storage.m_bytes));
        d->m_host = host;
        [NSApplication sharedApplication];
        using Policy = win::platform::DisplayOptions::ActivationPolicy;
        switch (options.getActivationPolicy()) {
            case Policy::eRegular: {
                [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
                if (not [NSApp isRunning]) { [NSApp finishLaunching]; }
            } break;
            case Policy::eAccessory: {
                [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
                if (not [NSApp isRunning]) { [NSApp finishLaunching]; }
            } break;
            case Policy::eRespectExisting: break;
        }
        d->m_initialized = true;
        return {};
    }
}

void display_shutdown(PlatformDisplayStorage & storage, DisplayHost) noexcept
{
    @autoreleasepool {
        auto & d = as_disp(storage);
        set_mouse_disassociated(d, false);
        set_cursor_hidden(d, false);
        if (d.m_borderless_fs_presentation) {
            [NSApp setPresentationOptions:NSApplicationPresentationDefault];
            d.m_borderless_fs_presentation = false;
        }
        d.m_initialized = false;
        std::destroy_at(&d);
    }
}

std::expected<DisplayInfo, std::error_code> get_primary_display(const PlatformDisplayStorage &) noexcept
{
    @autoreleasepool {
        NSArray<NSScreen *> * screens = [NSScreen screens];
        if (screens.count == 0) {
            return DisplayInfo {
                .m_id = 0u,
                .m_origin = {0, 0},
                .m_pixel_size = config::k_fallback_display_pixel_size,
                .m_work_origin = {0, 0},
                .m_work_size = config::k_fallback_display_pixel_size,
                .m_scale = {1.0f, 1.0f},
                .m_refresh_rate_hz = 60.0f,
                .m_is_primary = true,
            };
        }
        return screen_to_display_info(screens[0], 0u);
    }
}

std::size_t get_display_count(const PlatformDisplayStorage &) noexcept
{
    @autoreleasepool {
        return static_cast<std::size_t>([NSScreen screens].count);
    }
}

std::expected<DisplayInfo, std::error_code> get_display(const PlatformDisplayStorage &, std::size_t index) noexcept
{
    @autoreleasepool {
        NSArray<NSScreen *> * screens = [NSScreen screens];
        if (index >= screens.count) { return std::unexpected(make_error_code(errc::invalid_argument)); }
        return screen_to_display_info(screens[index], static_cast<std::uint32_t>(index));
    }
}

std::span<DisplayInfo> query_displays(const PlatformDisplayStorage &, std::span<DisplayInfo> out) noexcept
{
    @autoreleasepool {
        NSArray<NSScreen *> * screens = [NSScreen screens];
        const std::size_t count = std::min<std::size_t>(out.size(), static_cast<std::size_t>(screens.count));
        for (std::size_t i = 0; i < count; ++i) {
            out[i] = screen_to_display_info(screens[i], static_cast<std::uint32_t>(i));
        }
        return out.first(count);
    }
}

std::expected<std::size_t, std::error_code> dispatch_os_events(PlatformDisplayStorage &, DisplayHost host) noexcept
{
    @autoreleasepool {
        std::size_t processed = 0u;
        while (NSEvent * event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:YES]) {
            if (event.type == NSEventTypeApplicationDefined and event.subtype == k_wake_event_subtype) {
                host.clearWakePending();
                continue;
            }
            [NSApp sendEvent:event];
            ++processed;
        }
        if (processed > 0u) { [NSApp updateWindows]; }
        else { host.clearWakePending(); }
        return processed;
    }
}

std::error_code wait_until(PlatformDisplayStorage &, DisplayHost host, std::optional<clock_t::time_point> deadline) noexcept
{
    @autoreleasepool {
        if (host.takeWakePending()) { return {}; }
        NSDate * until_date = nil;
        if (not deadline) {
            until_date = [NSDate distantFuture];
        } else {
            const auto now = clock_t::now();
            if (*deadline <= now) { return {}; }
            const double seconds = std::chrono::duration<double>(*deadline - now).count();
            until_date = [NSDate dateWithTimeIntervalSinceNow:seconds];
        }
        (void)[NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until_date inMode:NSDefaultRunLoopMode dequeue:NO];
        return {};
    }
}

bool has_pending_os_events(const PlatformDisplayStorage &) noexcept
{
    @autoreleasepool {
        return [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast] inMode:NSDefaultRunLoopMode dequeue:NO] != nil;
    }
}

void wake(PlatformDisplayStorage &) noexcept
{
    @autoreleasepool {
        NSEvent * event = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                             location:NSZeroPoint
                                        modifierFlags:0
                                            timestamp:0
                                         windowNumber:0
                                              context:nil
                                              subtype:k_wake_event_subtype
                                                data1:0
                                                data2:0];
        if (event) { [NSApp postEvent:event atStart:NO]; }
    }
}

std::error_code window_create(
    PlatformDisplayStorage & display, PlatformWindowStorage & win_storage, DisplayHost host,
    std::uint32_t slot_index, WindowId id, const WindowOptions & options,
    win::platform::WindowHandle & out_handle, WindowStateSnapshot & out_initial_state) noexcept
{
    @autoreleasepool {
        auto & d = as_disp(display);
        if (not d.m_initialized) { return make_error_code(errc::platform_init_failed); }

        NSScreen * primary_screen = [NSScreen mainScreen] ?: ([NSScreen screens].count > 0 ? [NSScreen screens][0] : nil);
        LogicalSize logical_size = options.getLogicalSize();
        if (const auto ratio = options.getSizeRatio()) {
            const NSRect work = primary_screen ? primary_screen.visibleFrame : NSMakeRect(0, 0, config::k_fallback_display_pixel_size.m_width, config::k_fallback_display_pixel_size.m_height);
            logical_size = {
                static_cast<std::uint32_t>(std::max<long>(1L, std::lround(work.size.width * ratio->first))),
                static_cast<std::uint32_t>(std::max<long>(1L, std::lround(work.size.height * ratio->second))),
            };
        }

        const bool borderless = has_flags(options.getFlags(), WindowFlags::eBorderless);
        const bool resizable = has_flags(options.getFlags(), WindowFlags::eResizable);
        const bool hidden = has_flags(options.getFlags(), WindowFlags::eHidden);
        const bool fullscreen = has_flags(options.getFlags(), WindowFlags::eFullscreen);
        const bool high_dpi = has_flags(options.getFlags(), WindowFlags::eHighDpi);

        const NSWindowStyleMask style = compute_window_style(borderless, resizable);
        NSRect content_rect = NSMakeRect(0, 0, logical_size.m_width, logical_size.m_height);
        LCFWindow * ns_win = [[LCFWindow alloc] initWithContentRect:content_rect
                                                          styleMask:style
                                                            backing:NSBackingStoreBuffered
                                                              defer:NO];
        if (not ns_win) { return make_error_code(errc::window_creation_failed); }

        auto * win = std::construct_at(reinterpret_cast<CocoaWindowData *>(win_storage.m_bytes));
        win->m_display_p = &d;
        win->m_ns_window = ns_win;
        win->m_host = host;
        win->m_slot_index = slot_index;
        win->m_id = id;
        win->m_resizable = resizable;
        win->m_borderless = borderless;
        win->m_high_dpi = high_dpi;
        win->m_fullscreen_style = options.getPlatformOptions().getFullscreenStyle();
        if (win->m_fullscreen_style == win::platform::WindowOptions::FullscreenStyle::eNativeSpaces) {
            [ns_win setCollectionBehavior:NSWindowCollectionBehaviorFullScreenPrimary];
        }

        LCFMetalView * view = [[LCFMetalView alloc] initWithFrame:content_rect];
        view.windowData = win;
        view.wantsLayer = YES;
        view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;
        win->m_view = view;
        win->m_metal_layer = static_cast<CAMetalLayer *>(view.layer);

        LCFWindowDelegate * delegate = [[LCFWindowDelegate alloc] init];
        delegate.windowData = win;
        win->m_delegate = delegate;

        [ns_win setContentView:view];
        [ns_win makeFirstResponder:view];
        [ns_win setDelegate:delegate];
        [ns_win setAcceptsMouseMovedEvents:YES];
        [ns_win setReleasedWhenClosed:NO];
        if (const auto min_sz = options.getMinSize()) { [ns_win setContentMinSize:NSMakeSize(min_sz->m_width, min_sz->m_height)]; }
        if (const auto max_sz = options.getMaxSize()) { [ns_win setContentMaxSize:NSMakeSize(max_sz->m_width, max_sz->m_height)]; }

        if (const auto pos = options.getPosition()) {
            [ns_win setFrameOrigin:top_left_pos_to_cocoa_origin(*pos, ns_win.frame.size)];
        } else {
            [ns_win center];
        }

        const auto title_sv = options.getTitle();
        NSString * title_str = title_sv.empty() ? @"" : [[NSString alloc] initWithBytes:title_sv.data() length:title_sv.size() encoding:NSUTF8StringEncoding];
        if (title_str) { [ns_win setTitle:title_str]; }

        win->m_state.m_resize_epoch = 1u;
        win->m_state.m_cursor_mode = options.getCursorMode();
        win->m_state.m_visible = not hidden;
        sync_metal_layer_geometry(*win);

        if (fullscreen) { (void)window_set_mode(display, win_storage, WindowMode::eBorderlessFullscreen); }
        else if (has_flags(options.getFlags(), WindowFlags::eMaximized)) { [ns_win zoom:nil]; win->m_state.m_maximized = true; }

        if (not hidden) {
            if (has_flags(options.getFlags(), WindowFlags::eMinimized)) {
                [ns_win orderFront:nil];
                [ns_win miniaturize:nil];
                win->m_state.m_minimized = true;
            } else {
                [ns_win makeKeyAndOrderFront:nil];
                [ns_win makeFirstResponder:view];
                [NSApp activateIgnoringOtherApps:YES];
                win->m_state.m_focused = [ns_win isKeyWindow];
                sync_presentation_options(*win);
                if (win->m_state.m_fullscreen and win->m_fullscreen_style == win::platform::WindowOptions::FullscreenStyle::eBorderless) {
                    if (NSScreen * screen = ns_win.screen ?: [NSScreen mainScreen]) { [ns_win setFrame:screen.frame display:YES]; }
                }
            }
        }

        sync_metal_layer_geometry(*win);
        sync_cursor_capture(*win);

        out_handle = win::platform::WindowHandle {
            .m_layer = (__bridge const void *)win->m_metal_layer,
            .m_ns_window = (__bridge void *)win->m_ns_window,
            .m_ns_view = (__bridge void *)win->m_view,
        };
        out_initial_state = win->m_state;
        return {};
    }
}

void window_destroy(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, DisplayHost) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        win.m_state.m_fullscreen = false;
        win.m_state.m_visible = false;
        win.m_state.m_focused = false;
        sync_cursor_capture(win);
        sync_presentation_options(win);
        if (win.m_view) { win.m_view.windowData = nullptr; }
        if (win.m_delegate) { win.m_delegate.windowData = nullptr; }
        if (win.m_ns_window) {
            [win.m_ns_window setDelegate:nil];
            [win.m_ns_window orderOut:nil];
            [win.m_ns_window close];
        }
        std::destroy_at(&win);
    }
}

std::error_code window_show(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        [win.m_ns_window makeKeyAndOrderFront:nil];
        [win.m_ns_window makeFirstResponder:win.m_view];
        win.m_state.m_visible = true;
        sync_presentation_options(win);
        publish_state(win);
        return {};
    }
}

std::error_code window_hide(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        [win.m_ns_window orderOut:nil];
        win.m_state.m_visible = false;
        sync_presentation_options(win);
        publish_state(win);
        sync_cursor_capture(win);
        return {};
    }
}

std::error_code window_focus(PlatformDisplayStorage &, PlatformWindowStorage & win_storage) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        [NSApp activateIgnoringOtherApps:YES];
        [win.m_ns_window makeKeyAndOrderFront:nil];
        [win.m_ns_window makeFirstResponder:win.m_view];
        return {};
    }
}

std::error_code window_set_title(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, std::string_view utf8_title) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        NSString * title_str = utf8_title.empty() ? @"" : [[NSString alloc] initWithBytes:utf8_title.data() length:utf8_title.size() encoding:NSUTF8StringEncoding];
        [win.m_ns_window setTitle:(title_str ?: @"")];
        return {};
    }
}

std::error_code window_set_logical_size(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, LogicalSize size) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        const auto prev_px = win.m_state.m_pixel_size;
        const auto prev_epoch = win.m_state.m_resize_epoch;
        [win.m_ns_window setContentSize:NSMakeSize(size.m_width, size.m_height)];
        sync_metal_layer_geometry(win);
        const bool resized_here = win.m_state.m_pixel_size != prev_px and win.m_state.m_resize_epoch == prev_epoch;
        if (resized_here) { ++win.m_state.m_resize_epoch; }
        publish_state(win);
        if (resized_here) {
            emit_event(win, ResizeEvent {
                .m_pixel_size = win.m_state.m_pixel_size,
                .m_logical_size = win.m_state.m_logical_size,
                .m_epoch = win.m_state.m_resize_epoch,
            });
        }
        return {};
    }
}

std::error_code window_set_position(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, Position position) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        [win.m_ns_window setFrameOrigin:top_left_pos_to_cocoa_origin(position, win.m_ns_window.frame.size)];
        win.m_state.m_position = cocoa_rect_to_top_left_pos(win.m_ns_window.frame);
        publish_state(win);
        return {};
    }
}

std::error_code window_set_mode(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, WindowMode mode) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        const bool want_fs = (mode == WindowMode::eBorderlessFullscreen);
        if (want_fs == win.m_state.m_fullscreen) { return {}; }
        if (win.m_fullscreen_style == win::platform::WindowOptions::FullscreenStyle::eNativeSpaces) {
            [win.m_ns_window toggleFullScreen:nil];
            win.m_state.m_fullscreen = want_fs;
            publish_state(win);
            return {};
        }
        if (want_fs) {
            win.m_saved_frame = win.m_ns_window.frame;
            win.m_saved_style = win.m_ns_window.styleMask;
            win.m_has_saved_frame = true;
            NSScreen * screen = win.m_ns_window.screen ?: [NSScreen mainScreen];
            win.m_state.m_fullscreen = true;
            // Hide Dock and menu bar before setFrame so AppKit does not clamp below the menu bar.
            sync_presentation_options(win);
            apply_style_mask(win, NSWindowStyleMaskBorderless);
            if (screen) { [win.m_ns_window setFrame:screen.frame display:YES]; }
        } else {
            win.m_state.m_fullscreen = false;
            sync_presentation_options(win);
            apply_style_mask(win, win.m_has_saved_frame ? win.m_saved_style : compute_window_style(win.m_borderless, win.m_resizable));
            if (win.m_has_saved_frame) { [win.m_ns_window setFrame:win.m_saved_frame display:YES]; }
        }
        sync_metal_layer_geometry(win);
        publish_state(win);
        return {};
    }
}

std::error_code window_set_resizable(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, bool resizable) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        win.m_resizable = resizable;
        if (not win.m_state.m_fullscreen) {
            apply_style_mask(win, compute_window_style(win.m_borderless, win.m_resizable));
        }
        return {};
    }
}

std::error_code window_set_borderless(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, bool borderless) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        win.m_borderless = borderless;
        if (not win.m_state.m_fullscreen) {
            apply_style_mask(win, compute_window_style(win.m_borderless, win.m_resizable));
        }
        return {};
    }
}

std::error_code window_set_cursor_mode(PlatformDisplayStorage &, PlatformWindowStorage & win_storage, CursorMode mode) noexcept
{
    @autoreleasepool {
        auto & win = as_win(win_storage);
        if (not win.m_ns_window) { return make_error_code(errc::window_not_created); }
        if (win.m_state.m_cursor_mode == mode) { return {}; }
        win.m_state.m_cursor_mode = mode;
        publish_state(win);
        sync_cursor_capture(win);
        emit_event(win, CursorModeChangedEvent {.m_mode = mode});
        return {};
    }
}

} // namespace lcf::win::details::platform
