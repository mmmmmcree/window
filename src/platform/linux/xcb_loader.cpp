#include "platform/linux/xcb_abi.h"

#include <dlfcn.h>

namespace lcf::win::details::platform::linux_xcb::abi {

namespace {

template <typename Fn>
bool load_sym(void * handle, const char * name, Fn & out) noexcept
{
    out = reinterpret_cast<Fn>(dlsym(handle, name));
    return out != nullptr;
}

XcbApi init_xcb_api() noexcept
{
    XcbApi api {};
    void * lib_xcb = dlopen("libxcb.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (not lib_xcb) { return api; }

    bool ok = true;
    ok = ok and load_sym(lib_xcb, "xcb_connect", api.connect);
    ok = ok and load_sym(lib_xcb, "xcb_disconnect", api.disconnect);
    ok = ok and load_sym(lib_xcb, "xcb_connection_has_error", api.connection_has_error);
    ok = ok and load_sym(lib_xcb, "xcb_get_file_descriptor", api.get_file_descriptor);
    ok = ok and load_sym(lib_xcb, "xcb_get_setup", api.get_setup);
    ok = ok and load_sym(lib_xcb, "xcb_setup_roots_iterator", api.setup_roots_iterator);
    ok = ok and load_sym(lib_xcb, "xcb_screen_next", api.screen_next);
    ok = ok and load_sym(lib_xcb, "xcb_generate_id", api.generate_id);
    ok = ok and load_sym(lib_xcb, "xcb_flush", api.flush);
    ok = ok and load_sym(lib_xcb, "xcb_poll_for_event", api.poll_for_event);
    ok = ok and load_sym(lib_xcb, "xcb_poll_for_queued_event", api.poll_for_queued_event);
    ok = ok and load_sym(lib_xcb, "xcb_intern_atom", api.intern_atom);
    ok = ok and load_sym(lib_xcb, "xcb_intern_atom_reply", api.intern_atom_reply);
    ok = ok and load_sym(lib_xcb, "xcb_create_window", api.create_window);
    ok = ok and load_sym(lib_xcb, "xcb_destroy_window", api.destroy_window);
    ok = ok and load_sym(lib_xcb, "xcb_map_window", api.map_window);
    ok = ok and load_sym(lib_xcb, "xcb_unmap_window", api.unmap_window);
    ok = ok and load_sym(lib_xcb, "xcb_configure_window", api.configure_window);
    ok = ok and load_sym(lib_xcb, "xcb_change_window_attributes", api.change_window_attributes);
    ok = ok and load_sym(lib_xcb, "xcb_change_property", api.change_property);
    ok = ok and load_sym(lib_xcb, "xcb_get_property", api.get_property);
    ok = ok and load_sym(lib_xcb, "xcb_get_property_reply", api.get_property_reply);
    ok = ok and load_sym(lib_xcb, "xcb_get_property_value", api.get_property_value);
    ok = ok and load_sym(lib_xcb, "xcb_get_property_value_length", api.get_property_value_length);
    ok = ok and load_sym(lib_xcb, "xcb_send_event", api.send_event);
    ok = ok and load_sym(lib_xcb, "xcb_set_input_focus", api.set_input_focus);
    ok = ok and load_sym(lib_xcb, "xcb_get_geometry", api.get_geometry);
    ok = ok and load_sym(lib_xcb, "xcb_get_geometry_reply", api.get_geometry_reply);
    ok = ok and load_sym(lib_xcb, "xcb_translate_coordinates", api.translate_coordinates);
    ok = ok and load_sym(lib_xcb, "xcb_translate_coordinates_reply", api.translate_coordinates_reply);
    ok = ok and load_sym(lib_xcb, "xcb_warp_pointer", api.warp_pointer);
    ok = ok and load_sym(lib_xcb, "xcb_grab_pointer", api.grab_pointer);
    ok = ok and load_sym(lib_xcb, "xcb_grab_pointer_reply", api.grab_pointer_reply);
    ok = ok and load_sym(lib_xcb, "xcb_ungrab_pointer", api.ungrab_pointer);
    ok = ok and load_sym(lib_xcb, "xcb_create_pixmap", api.create_pixmap);
    ok = ok and load_sym(lib_xcb, "xcb_free_pixmap", api.free_pixmap);
    ok = ok and load_sym(lib_xcb, "xcb_create_cursor", api.create_cursor);
    ok = ok and load_sym(lib_xcb, "xcb_free_cursor", api.free_cursor);
    ok = ok and load_sym(lib_xcb, "xcb_get_extension_data", api.get_extension_data);
    if (not ok) { return XcbApi {}; }
    api.m_loaded = true;

    if (void * lib_randr = dlopen("libxcb-randr.so.0", RTLD_LAZY | RTLD_LOCAL)) {
        bool randr_ok = true;
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_screen_resources_current", api.randr_get_screen_resources_current);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_screen_resources_current_reply", api.randr_get_screen_resources_current_reply);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_screen_resources_current_outputs", api.randr_get_screen_resources_current_outputs);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_screen_resources_current_outputs_length", api.randr_get_screen_resources_current_outputs_length);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_screen_resources_current_modes", api.randr_get_screen_resources_current_modes);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_screen_resources_current_modes_length", api.randr_get_screen_resources_current_modes_length);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_output_primary", api.randr_get_output_primary);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_output_primary_reply", api.randr_get_output_primary_reply);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_output_info", api.randr_get_output_info);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_output_info_reply", api.randr_get_output_info_reply);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_crtc_info", api.randr_get_crtc_info);
        randr_ok = randr_ok and load_sym(lib_randr, "xcb_randr_get_crtc_info_reply", api.randr_get_crtc_info_reply);
        api.m_has_randr = randr_ok;
    }

    if (void * lib_xfixes = dlopen("libxcb-xfixes.so.0", RTLD_LAZY | RTLD_LOCAL)) {
        bool xfixes_ok = true;
        xfixes_ok = xfixes_ok and load_sym(lib_xfixes, "xcb_xfixes_query_version", api.xfixes_query_version);
        xfixes_ok = xfixes_ok and load_sym(lib_xfixes, "xcb_xfixes_query_version_reply", api.xfixes_query_version_reply);
        xfixes_ok = xfixes_ok and load_sym(lib_xfixes, "xcb_xfixes_hide_cursor", api.xfixes_hide_cursor);
        xfixes_ok = xfixes_ok and load_sym(lib_xfixes, "xcb_xfixes_show_cursor", api.xfixes_show_cursor);
        api.m_has_xfixes = xfixes_ok;
    }

    if (void * lib_xinput = dlopen("libxcb-xinput.so.0", RTLD_LAZY | RTLD_LOCAL)) {
        bool xi_ok = true;
        xi_ok = xi_ok and load_sym(lib_xinput, "xcb_input_id", api.xinput_id);
        xi_ok = xi_ok and load_sym(lib_xinput, "xcb_input_xi_query_version", api.input_xi_query_version);
        xi_ok = xi_ok and load_sym(lib_xinput, "xcb_input_xi_query_version_reply", api.input_xi_query_version_reply);
        xi_ok = xi_ok and load_sym(lib_xinput, "xcb_input_xi_select_events", api.input_xi_select_events);
        xi_ok = xi_ok and load_sym(lib_xinput, "xcb_input_raw_motion_valuator_mask", api.input_raw_motion_valuator_mask);
        xi_ok = xi_ok and load_sym(lib_xinput, "xcb_input_raw_motion_valuator_mask_length", api.input_raw_motion_valuator_mask_length);
        xi_ok = xi_ok and load_sym(lib_xinput, "xcb_input_raw_motion_axisvalues_raw", api.input_raw_motion_axisvalues_raw);
        xi_ok = xi_ok and load_sym(lib_xinput, "xcb_input_raw_motion_axisvalues_raw_length", api.input_raw_motion_axisvalues_raw_length);
        api.m_has_xinput = xi_ok;
    }

    return api;
}

} // namespace

const XcbApi & load_xcb_api() noexcept
{
    static const XcbApi s_api = init_xcb_api();
    return s_api;
}

} // namespace lcf::win::details::platform::linux_xcb::abi
