#pragma once

#include <cstddef>
#include <cstdint>

namespace lcf::win::details::platform::linux_wayland::abi {

struct wl_display;
struct wl_callback;
struct wl_proxy;
struct wl_registry;
struct wl_compositor;
struct wl_surface;
struct wl_shm;
struct wl_buffer;
struct wl_output;
struct wl_seat;
struct wl_pointer;
struct wl_keyboard;
struct wl_region;
struct wl_cursor_theme;

struct xdg_wm_base;
struct xdg_surface;
struct xdg_toplevel;
struct zwp_relative_pointer_manager_v1;
struct zwp_relative_pointer_v1;
struct zwp_pointer_constraints_v1;
struct zwp_locked_pointer_v1;
struct zwp_confined_pointer_v1;
struct zxdg_decoration_manager_v1;
struct zxdg_toplevel_decoration_v1;

struct libdecor;
struct libdecor_frame;
struct libdecor_state;
struct libdecor_configuration;

using wl_fixed_t = std::int32_t;

constexpr float wl_fixed_to_float(wl_fixed_t f) noexcept { return static_cast<float>(f) / 256.0f; }

struct wl_array
{
    std::size_t size;
    std::size_t alloc;
    void * data;
};

struct wl_interface;

struct wl_message
{
    const char * name;
    const char * signature;
    const wl_interface ** types;
};

struct wl_interface
{
    const char * name;
    int version;
    int method_count;
    const wl_message * methods;
    int event_count;
    const wl_message * events;
};

struct wl_cursor_image
{
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t hotspot_x;
    std::uint32_t hotspot_y;
    std::uint32_t delay;
};

struct wl_cursor
{
    unsigned int image_count;
    wl_cursor_image ** images;
    char * name;
};

struct wl_registry_listener
{
    void (*global)(void * data, wl_registry * registry, std::uint32_t name, const char * interface, std::uint32_t version);
    void (*global_remove)(void * data, wl_registry * registry, std::uint32_t name);
};

struct wl_callback_listener
{
    void (*done)(void * data, wl_callback * cb, std::uint32_t callback_data);
};

struct wl_output_listener
{
    void (*geometry)(void * data, wl_output * output, std::int32_t x, std::int32_t y, std::int32_t phys_w, std::int32_t phys_h, std::int32_t subpixel, const char * make, const char * model, std::int32_t transform);
    void (*mode)(void * data, wl_output * output, std::uint32_t flags, std::int32_t width, std::int32_t height, std::int32_t refresh);
    void (*done)(void * data, wl_output * output);
    void (*scale)(void * data, wl_output * output, std::int32_t factor);
};

struct wl_surface_listener
{
    void (*enter)(void * data, wl_surface * surface, wl_output * output);
    void (*leave)(void * data, wl_surface * surface, wl_output * output);
};

struct wl_seat_listener
{
    void (*capabilities)(void * data, wl_seat * seat, std::uint32_t capabilities);
    void (*name)(void * data, wl_seat * seat, const char * name);
};

struct wl_pointer_listener
{
    void (*enter)(void * data, wl_pointer * pointer, std::uint32_t serial, wl_surface * surface, wl_fixed_t sx, wl_fixed_t sy);
    void (*leave)(void * data, wl_pointer * pointer, std::uint32_t serial, wl_surface * surface);
    void (*motion)(void * data, wl_pointer * pointer, std::uint32_t time, wl_fixed_t sx, wl_fixed_t sy);
    void (*button)(void * data, wl_pointer * pointer, std::uint32_t serial, std::uint32_t time, std::uint32_t button, std::uint32_t state);
    void (*axis)(void * data, wl_pointer * pointer, std::uint32_t time, std::uint32_t axis, wl_fixed_t value);
    void (*frame)(void * data, wl_pointer * pointer);
    void (*axis_source)(void * data, wl_pointer * pointer, std::uint32_t axis_source);
    void (*axis_stop)(void * data, wl_pointer * pointer, std::uint32_t time, std::uint32_t axis);
    void (*axis_discrete)(void * data, wl_pointer * pointer, std::uint32_t axis, std::int32_t discrete);
};

struct wl_keyboard_listener
{
    void (*keymap)(void * data, wl_keyboard * keyboard, std::uint32_t format, std::int32_t fd, std::uint32_t size);
    void (*enter)(void * data, wl_keyboard * keyboard, std::uint32_t serial, wl_surface * surface, wl_array * keys);
    void (*leave)(void * data, wl_keyboard * keyboard, std::uint32_t serial, wl_surface * surface);
    void (*key)(void * data, wl_keyboard * keyboard, std::uint32_t serial, std::uint32_t time, std::uint32_t key, std::uint32_t state);
    void (*modifiers)(void * data, wl_keyboard * keyboard, std::uint32_t serial, std::uint32_t mods_depressed, std::uint32_t mods_latched, std::uint32_t mods_locked, std::uint32_t group);
    void (*repeat_info)(void * data, wl_keyboard * keyboard, std::int32_t rate, std::int32_t delay);
};

struct xdg_wm_base_listener
{
    void (*ping)(void * data, xdg_wm_base * base, std::uint32_t serial);
};

struct xdg_surface_listener
{
    void (*configure)(void * data, xdg_surface * surface, std::uint32_t serial);
};

struct xdg_toplevel_listener
{
    void (*configure)(void * data, xdg_toplevel * toplevel, std::int32_t width, std::int32_t height, wl_array * states);
    void (*close)(void * data, xdg_toplevel * toplevel);
};

struct zwp_relative_pointer_v1_listener
{
    void (*relative_motion)(void * data, zwp_relative_pointer_v1 * rel, std::uint32_t utime_hi, std::uint32_t utime_lo, wl_fixed_t dx, wl_fixed_t dy, wl_fixed_t dx_unaccel, wl_fixed_t dy_unaccel);
};

struct zwp_locked_pointer_v1_listener
{
    void (*locked)(void * data, zwp_locked_pointer_v1 * locked_ptr);
    void (*unlocked)(void * data, zwp_locked_pointer_v1 * locked_ptr);
};

struct zwp_confined_pointer_v1_listener
{
    void (*confined)(void * data, zwp_confined_pointer_v1 * confined_ptr);
    void (*unconfined)(void * data, zwp_confined_pointer_v1 * confined_ptr);
};

struct zxdg_toplevel_decoration_v1_listener
{
    void (*configure)(void * data, zxdg_toplevel_decoration_v1 * decoration, std::uint32_t mode);
};

struct libdecor_interface
{
    void (*error)(libdecor * context, int error, const char * message);
    void (*reserved0)(void);
    void (*reserved1)(void);
    void (*reserved2)(void);
    void (*reserved3)(void);
    void (*reserved4)(void);
    void (*reserved5)(void);
    void (*reserved6)(void);
    void (*reserved7)(void);
    void (*reserved8)(void);
    void (*reserved9)(void);
};

struct libdecor_frame_interface
{
    void (*configure)(libdecor_frame * frame, libdecor_configuration * configuration, void * user_data);
    void (*close)(libdecor_frame * frame, void * user_data);
    void (*commit)(libdecor_frame * frame, void * user_data);
    void (*dismiss_popup)(libdecor_frame * frame, const char * seat_name, void * user_data);
    void (*reserved0)(void);
    void (*reserved1)(void);
    void (*reserved2)(void);
    void (*reserved3)(void);
    void (*reserved4)(void);
    void (*reserved5)(void);
    void (*reserved6)(void);
    void (*reserved7)(void);
    void (*reserved8)(void);
    void (*reserved9)(void);
};

inline constexpr std::uint32_t k_wl_marshal_flag_destroy = 1u << 0;
inline constexpr std::uint32_t k_wl_seat_capability_pointer = 1u;
inline constexpr std::uint32_t k_wl_seat_capability_keyboard = 2u;
inline constexpr std::uint32_t k_wl_output_mode_current = 1u;
inline constexpr std::uint32_t k_wl_pointer_axis_vertical = 0u;
inline constexpr std::uint32_t k_wl_pointer_axis_horizontal = 1u;
inline constexpr std::uint32_t k_wl_pointer_axis_source_wheel = 0u;
inline constexpr std::uint32_t k_xdg_toplevel_state_maximized = 1u;
inline constexpr std::uint32_t k_xdg_toplevel_state_fullscreen = 2u;
inline constexpr std::uint32_t k_xdg_toplevel_state_resizing = 3u;
inline constexpr std::uint32_t k_xdg_toplevel_state_activated = 4u;
inline constexpr std::uint32_t k_zwp_pointer_constraints_lifetime_persistent = 2u;
inline constexpr std::uint32_t k_zxdg_decoration_mode_client_side = 1u;
inline constexpr std::uint32_t k_zxdg_decoration_mode_server_side = 2u;

inline constexpr std::uint32_t k_libdecor_window_state_active = 1u << 0;
inline constexpr std::uint32_t k_libdecor_window_state_maximized = 1u << 1;
inline constexpr std::uint32_t k_libdecor_window_state_fullscreen = 1u << 2;

inline constexpr std::uint32_t k_libdecor_action_move = 1u << 0;
inline constexpr std::uint32_t k_libdecor_action_resize = 1u << 1;
inline constexpr std::uint32_t k_libdecor_action_minimize = 1u << 2;
inline constexpr std::uint32_t k_libdecor_action_fullscreen = 1u << 3;
inline constexpr std::uint32_t k_libdecor_action_close = 1u << 4;

struct WaylandApi
{
    bool m_loaded = false;
    bool m_has_cursor = false;
    bool m_has_libdecor = false;

    wl_display * (*display_connect)(const char *) = nullptr;
    void (*display_disconnect)(wl_display *) = nullptr;
    int (*display_get_fd)(wl_display *) = nullptr;
    int (*display_dispatch_pending)(wl_display *) = nullptr;
    int (*display_flush)(wl_display *) = nullptr;
    int (*display_roundtrip)(wl_display *) = nullptr;
    int (*display_prepare_read)(wl_display *) = nullptr;
    int (*display_read_events)(wl_display *) = nullptr;
    void (*display_cancel_read)(wl_display *) = nullptr;
    int (*display_get_error)(wl_display *) = nullptr;
    wl_proxy * (*proxy_marshal_flags)(wl_proxy *, std::uint32_t, const wl_interface *, std::uint32_t, std::uint32_t, ...) = nullptr;
    int (*proxy_add_listener)(wl_proxy *, void (**)(void), void *) = nullptr;
    void (*proxy_destroy)(wl_proxy *) = nullptr;
    std::uint32_t (*proxy_get_version)(wl_proxy *) = nullptr;

    const wl_interface * iface_registry = nullptr;
    const wl_interface * iface_callback = nullptr;
    const wl_interface * iface_compositor = nullptr;
    const wl_interface * iface_surface = nullptr;
    const wl_interface * iface_shm = nullptr;
    const wl_interface * iface_output = nullptr;
    const wl_interface * iface_seat = nullptr;
    const wl_interface * iface_pointer = nullptr;
    const wl_interface * iface_keyboard = nullptr;
    const wl_interface * iface_region = nullptr;

    const wl_interface * iface_xdg_wm_base = nullptr;
    const wl_interface * iface_xdg_surface = nullptr;
    const wl_interface * iface_xdg_toplevel = nullptr;
    const wl_interface * iface_rel_pointer_mgr = nullptr;
    const wl_interface * iface_rel_pointer = nullptr;
    const wl_interface * iface_pointer_constraints = nullptr;
    const wl_interface * iface_locked_pointer = nullptr;
    const wl_interface * iface_confined_pointer = nullptr;
    const wl_interface * iface_decoration_mgr = nullptr;
    const wl_interface * iface_toplevel_decoration = nullptr;

    // Optional libwayland-cursor
    wl_cursor_theme * (*cursor_theme_load)(const char *, int, wl_shm *) = nullptr;
    void (*cursor_theme_destroy)(wl_cursor_theme *) = nullptr;
    wl_cursor * (*cursor_theme_get_cursor)(wl_cursor_theme *, const char *) = nullptr;
    wl_buffer * (*cursor_image_get_buffer)(wl_cursor_image *) = nullptr;

    // Optional libdecor-0
    libdecor * (*libdecor_new)(wl_display *, libdecor_interface *) = nullptr;
    void (*libdecor_unref)(libdecor *) = nullptr;
    int (*libdecor_get_fd)(libdecor *) = nullptr;
    int (*libdecor_dispatch)(libdecor *, int) = nullptr;
    libdecor_frame * (*libdecor_decorate)(libdecor *, wl_surface *, libdecor_frame_interface *, void *) = nullptr;
    void (*libdecor_frame_unref)(libdecor_frame *) = nullptr;
    void (*libdecor_frame_map)(libdecor_frame *) = nullptr;
    void (*libdecor_frame_set_title)(libdecor_frame *, const char *) = nullptr;
    void (*libdecor_frame_set_app_id)(libdecor_frame *, const char *) = nullptr;
    void (*libdecor_frame_set_min_content_size)(libdecor_frame *, int, int) = nullptr;
    void (*libdecor_frame_set_max_content_size)(libdecor_frame *, int, int) = nullptr;
    void (*libdecor_frame_set_capabilities)(libdecor_frame *, std::uint32_t) = nullptr;
    void (*libdecor_frame_unset_capabilities)(libdecor_frame *, std::uint32_t) = nullptr;
    void (*libdecor_frame_set_visibility)(libdecor_frame *, bool) = nullptr;
    void (*libdecor_frame_set_minimized)(libdecor_frame *) = nullptr;
    void (*libdecor_frame_set_maximized)(libdecor_frame *) = nullptr;
    void (*libdecor_frame_unset_maximized)(libdecor_frame *) = nullptr;
    void (*libdecor_frame_set_fullscreen)(libdecor_frame *, wl_output *) = nullptr;
    void (*libdecor_frame_unset_fullscreen)(libdecor_frame *) = nullptr;
    void (*libdecor_frame_commit)(libdecor_frame *, libdecor_state *, libdecor_configuration *) = nullptr;
    libdecor_state * (*libdecor_state_new)(int, int) = nullptr;
    void (*libdecor_state_free)(libdecor_state *) = nullptr;
    bool (*libdecor_configuration_get_content_size)(const libdecor_configuration *, libdecor_frame *, int *, int *) = nullptr;
    bool (*libdecor_configuration_get_window_state)(const libdecor_configuration *, std::uint32_t *) = nullptr;
};

const WaylandApi & load_wayland_api() noexcept;

} // namespace lcf::win::details::platform::linux_wayland::abi
