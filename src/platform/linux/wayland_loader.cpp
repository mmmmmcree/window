#include "platform/linux/wayland_abi.h"

#include <dlfcn.h>

namespace lcf::win::details::platform::linux_wayland::abi {

namespace {

template <typename T>
bool load_sym(void * handle, const char * name, T & out) noexcept
{
    out = reinterpret_cast<T>(dlsym(handle, name));
    return out != nullptr;
}

const wl_interface * s_null_types[] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};

extern const wl_interface s_xdg_surface_interface;
extern const wl_interface s_xdg_toplevel_interface;
extern const wl_interface s_rel_pointer_interface;
extern const wl_interface s_locked_pointer_interface;
extern const wl_interface s_confined_pointer_interface;
extern const wl_interface s_toplevel_decoration_interface;

// Populated once during init_wayland_api() after resolving libwayland-client core interfaces.
const wl_interface * s_xdg_wm_base_get_surface_types[] = {&s_xdg_surface_interface, nullptr};
const wl_interface * s_xdg_surface_get_toplevel_types[] = {&s_xdg_toplevel_interface};
const wl_interface * s_xdg_toplevel_set_parent_types[] = {&s_xdg_toplevel_interface};
const wl_interface * s_xdg_toplevel_set_fullscreen_types[] = {nullptr};
const wl_interface * s_rel_ptr_mgr_get_types[] = {&s_rel_pointer_interface, nullptr};
const wl_interface * s_lock_ptr_types[] = {&s_locked_pointer_interface, nullptr, nullptr, nullptr, nullptr};
const wl_interface * s_confine_ptr_types[] = {&s_confined_pointer_interface, nullptr, nullptr, nullptr, nullptr};
const wl_interface * s_deco_mgr_get_types[] = {&s_toplevel_decoration_interface, &s_xdg_toplevel_interface};

const wl_message s_xdg_wm_base_requests[] = {
    {"destroy", "", s_null_types},
    {"create_positioner", "n", s_null_types},
    {"get_xdg_surface", "no", s_xdg_wm_base_get_surface_types},
    {"pong", "u", s_null_types},
};
const wl_message s_xdg_wm_base_events[] = {
    {"ping", "u", s_null_types},
};
const wl_interface s_xdg_wm_base_interface = {"xdg_wm_base", 2, 4, s_xdg_wm_base_requests, 1, s_xdg_wm_base_events};

const wl_message s_xdg_surface_requests[] = {
    {"destroy", "", s_null_types},
    {"get_toplevel", "n", s_xdg_surface_get_toplevel_types},
    {"get_popup", "n?oo", s_null_types},
    {"set_window_geometry", "iiii", s_null_types},
    {"ack_configure", "u", s_null_types},
};
const wl_message s_xdg_surface_events[] = {
    {"configure", "u", s_null_types},
};
const wl_interface s_xdg_surface_interface = {"xdg_surface", 2, 5, s_xdg_surface_requests, 1, s_xdg_surface_events};

const wl_message s_xdg_toplevel_requests[] = {
    {"destroy", "", s_null_types},
    {"set_parent", "?o", s_xdg_toplevel_set_parent_types},
    {"set_title", "s", s_null_types},
    {"set_app_id", "s", s_null_types},
    {"show_window_menu", "ouii", s_null_types},
    {"move", "ou", s_null_types},
    {"resize", "ouu", s_null_types},
    {"set_max_size", "ii", s_null_types},
    {"set_min_size", "ii", s_null_types},
    {"set_maximized", "", s_null_types},
    {"unset_maximized", "", s_null_types},
    {"set_fullscreen", "?o", s_xdg_toplevel_set_fullscreen_types},
    {"unset_fullscreen", "", s_null_types},
    {"set_minimized", "", s_null_types},
};
const wl_message s_xdg_toplevel_events[] = {
    {"configure", "iia", s_null_types},
    {"close", "", s_null_types},
};
const wl_interface s_xdg_toplevel_interface = {"xdg_toplevel", 2, 14, s_xdg_toplevel_requests, 2, s_xdg_toplevel_events};

const wl_message s_rel_ptr_mgr_requests[] = {
    {"destroy", "", s_null_types},
    {"get_relative_pointer", "no", s_rel_ptr_mgr_get_types},
};
const wl_interface s_rel_ptr_mgr_interface = {"zwp_relative_pointer_manager_v1", 1, 2, s_rel_ptr_mgr_requests, 0, nullptr};

const wl_message s_rel_ptr_requests[] = {
    {"destroy", "", s_null_types},
};
const wl_message s_rel_ptr_events[] = {
    {"relative_motion", "uuffff", s_null_types},
};
const wl_interface s_rel_pointer_interface = {"zwp_relative_pointer_v1", 1, 1, s_rel_ptr_requests, 1, s_rel_ptr_events};

const wl_message s_ptr_constraints_requests[] = {
    {"destroy", "", s_null_types},
    {"lock_pointer", "noo?ou", s_lock_ptr_types},
    {"confine_pointer", "noo?ou", s_confine_ptr_types},
};
const wl_interface s_ptr_constraints_interface = {"zwp_pointer_constraints_v1", 1, 3, s_ptr_constraints_requests, 0, nullptr};

const wl_message s_locked_ptr_requests[] = {
    {"destroy", "", s_null_types},
    {"set_cursor_position_hint", "ff", s_null_types},
    {"set_region", "?o", s_null_types},
};
const wl_message s_locked_ptr_events[] = {
    {"locked", "", s_null_types},
    {"unlocked", "", s_null_types},
};
const wl_interface s_locked_pointer_interface = {"zwp_locked_pointer_v1", 1, 3, s_locked_ptr_requests, 2, s_locked_ptr_events};

const wl_message s_confined_ptr_requests[] = {
    {"destroy", "", s_null_types},
    {"set_region", "?o", s_null_types},
};
const wl_message s_confined_ptr_events[] = {
    {"confined", "", s_null_types},
    {"unconfined", "", s_null_types},
};
const wl_interface s_confined_pointer_interface = {"zwp_confined_pointer_v1", 1, 2, s_confined_ptr_requests, 2, s_confined_ptr_events};

const wl_message s_deco_mgr_requests[] = {
    {"destroy", "", s_null_types},
    {"get_toplevel_decoration", "no", s_deco_mgr_get_types},
};
const wl_interface s_deco_mgr_interface = {"zxdg_decoration_manager_v1", 1, 2, s_deco_mgr_requests, 0, nullptr};

const wl_message s_toplevel_deco_requests[] = {
    {"destroy", "", s_null_types},
    {"unset_mode", "", s_null_types},
    {"set_mode", "u", s_null_types},
};
const wl_message s_toplevel_deco_events[] = {
    {"configure", "u", s_null_types},
};
const wl_interface s_toplevel_decoration_interface = {"zxdg_toplevel_decoration_v1", 1, 3, s_toplevel_deco_requests, 1, s_toplevel_deco_events};

WaylandApi init_wayland_api() noexcept
{
    WaylandApi api {};
    void * lib_wl = dlopen("libwayland-client.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (not lib_wl) { return api; }

    bool ok = true;
    ok = ok and load_sym(lib_wl, "wl_display_connect", api.display_connect);
    ok = ok and load_sym(lib_wl, "wl_display_disconnect", api.display_disconnect);
    ok = ok and load_sym(lib_wl, "wl_display_get_fd", api.display_get_fd);
    ok = ok and load_sym(lib_wl, "wl_display_dispatch_pending", api.display_dispatch_pending);
    ok = ok and load_sym(lib_wl, "wl_display_flush", api.display_flush);
    ok = ok and load_sym(lib_wl, "wl_display_roundtrip", api.display_roundtrip);
    ok = ok and load_sym(lib_wl, "wl_display_prepare_read", api.display_prepare_read);
    ok = ok and load_sym(lib_wl, "wl_display_read_events", api.display_read_events);
    ok = ok and load_sym(lib_wl, "wl_display_cancel_read", api.display_cancel_read);
    ok = ok and load_sym(lib_wl, "wl_display_get_error", api.display_get_error);
    ok = ok and load_sym(lib_wl, "wl_proxy_marshal_flags", api.proxy_marshal_flags);
    ok = ok and load_sym(lib_wl, "wl_proxy_add_listener", api.proxy_add_listener);
    ok = ok and load_sym(lib_wl, "wl_proxy_destroy", api.proxy_destroy);
    ok = ok and load_sym(lib_wl, "wl_proxy_get_version", api.proxy_get_version);

    ok = ok and load_sym(lib_wl, "wl_registry_interface", api.iface_registry);
    ok = ok and load_sym(lib_wl, "wl_callback_interface", api.iface_callback);
    ok = ok and load_sym(lib_wl, "wl_compositor_interface", api.iface_compositor);
    ok = ok and load_sym(lib_wl, "wl_surface_interface", api.iface_surface);
    ok = ok and load_sym(lib_wl, "wl_shm_interface", api.iface_shm);
    ok = ok and load_sym(lib_wl, "wl_output_interface", api.iface_output);
    ok = ok and load_sym(lib_wl, "wl_seat_interface", api.iface_seat);
    ok = ok and load_sym(lib_wl, "wl_pointer_interface", api.iface_pointer);
    ok = ok and load_sym(lib_wl, "wl_keyboard_interface", api.iface_keyboard);
    (void)load_sym(lib_wl, "wl_region_interface", api.iface_region);
    if (not ok) { return WaylandApi {}; }

    s_xdg_wm_base_get_surface_types[1] = api.iface_surface;
    s_xdg_toplevel_set_fullscreen_types[0] = api.iface_output;
    s_rel_ptr_mgr_get_types[1] = api.iface_pointer;
    s_lock_ptr_types[1] = api.iface_surface;
    s_lock_ptr_types[2] = api.iface_pointer;
    s_lock_ptr_types[3] = api.iface_region;
    s_confine_ptr_types[1] = api.iface_surface;
    s_confine_ptr_types[2] = api.iface_pointer;
    s_confine_ptr_types[3] = api.iface_region;

    api.iface_xdg_wm_base = &s_xdg_wm_base_interface;
    api.iface_xdg_surface = &s_xdg_surface_interface;
    api.iface_xdg_toplevel = &s_xdg_toplevel_interface;
    api.iface_rel_pointer_mgr = &s_rel_ptr_mgr_interface;
    api.iface_rel_pointer = &s_rel_pointer_interface;
    api.iface_pointer_constraints = &s_ptr_constraints_interface;
    api.iface_locked_pointer = &s_locked_pointer_interface;
    api.iface_confined_pointer = &s_confined_pointer_interface;
    api.iface_decoration_mgr = &s_deco_mgr_interface;
    api.iface_toplevel_decoration = &s_toplevel_decoration_interface;
    api.m_loaded = true;

    if (void * lib_cursor = dlopen("libwayland-cursor.so.0", RTLD_LAZY | RTLD_LOCAL)) {
        bool cur_ok = true;
        cur_ok = cur_ok and load_sym(lib_cursor, "wl_cursor_theme_load", api.cursor_theme_load);
        cur_ok = cur_ok and load_sym(lib_cursor, "wl_cursor_theme_destroy", api.cursor_theme_destroy);
        cur_ok = cur_ok and load_sym(lib_cursor, "wl_cursor_theme_get_cursor", api.cursor_theme_get_cursor);
        cur_ok = cur_ok and load_sym(lib_cursor, "wl_cursor_image_get_buffer", api.cursor_image_get_buffer);
        api.m_has_cursor = cur_ok;
    }

    if (void * lib_decor = dlopen("libdecor-0.so.0", RTLD_LAZY | RTLD_LOCAL)) {
        bool decor_ok = true;
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_new", api.libdecor_new);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_unref", api.libdecor_unref);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_get_fd", api.libdecor_get_fd);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_dispatch", api.libdecor_dispatch);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_decorate", api.libdecor_decorate);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_unref", api.libdecor_frame_unref);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_map", api.libdecor_frame_map);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_title", api.libdecor_frame_set_title);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_app_id", api.libdecor_frame_set_app_id);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_min_content_size", api.libdecor_frame_set_min_content_size);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_max_content_size", api.libdecor_frame_set_max_content_size);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_capabilities", api.libdecor_frame_set_capabilities);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_unset_capabilities", api.libdecor_frame_unset_capabilities);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_visibility", api.libdecor_frame_set_visibility);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_minimized", api.libdecor_frame_set_minimized);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_maximized", api.libdecor_frame_set_maximized);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_unset_maximized", api.libdecor_frame_unset_maximized);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_set_fullscreen", api.libdecor_frame_set_fullscreen);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_unset_fullscreen", api.libdecor_frame_unset_fullscreen);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_frame_commit", api.libdecor_frame_commit);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_state_new", api.libdecor_state_new);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_state_free", api.libdecor_state_free);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_configuration_get_content_size", api.libdecor_configuration_get_content_size);
        decor_ok = decor_ok and load_sym(lib_decor, "libdecor_configuration_get_window_state", api.libdecor_configuration_get_window_state);
        api.m_has_libdecor = decor_ok;
    }

    return api;
}

} // namespace

const WaylandApi & load_wayland_api() noexcept
{
    static const WaylandApi s_api = init_wayland_api();
    return s_api;
}

} // namespace lcf::win::details::platform::linux_wayland::abi
