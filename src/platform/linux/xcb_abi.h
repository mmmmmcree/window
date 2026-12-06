#pragma once

#include <cstddef>
#include <cstdint>

namespace lcf::win::details::platform::linux_xcb::abi {

struct xcb_connection_t;
struct xcb_extension_t;

using xcb_window_t = std::uint32_t;
using xcb_pixmap_t = std::uint32_t;
using xcb_cursor_t = std::uint32_t;
using xcb_drawable_t = std::uint32_t;
using xcb_atom_t = std::uint32_t;
using xcb_colormap_t = std::uint32_t;
using xcb_visualid_t = std::uint32_t;
using xcb_timestamp_t = std::uint32_t;
using xcb_keycode_t = std::uint8_t;
using xcb_button_t = std::uint8_t;

using xcb_randr_output_t = std::uint32_t;
using xcb_randr_crtc_t = std::uint32_t;
using xcb_randr_mode_t = std::uint32_t;

struct xcb_void_cookie_t { unsigned int sequence; };
struct xcb_intern_atom_cookie_t { unsigned int sequence; };
struct xcb_get_geometry_cookie_t { unsigned int sequence; };
struct xcb_translate_coordinates_cookie_t { unsigned int sequence; };
struct xcb_get_property_cookie_t { unsigned int sequence; };
struct xcb_grab_pointer_cookie_t { unsigned int sequence; };
struct xcb_randr_get_screen_resources_current_cookie_t { unsigned int sequence; };
struct xcb_randr_get_output_primary_cookie_t { unsigned int sequence; };
struct xcb_randr_get_output_info_cookie_t { unsigned int sequence; };
struct xcb_randr_get_crtc_info_cookie_t { unsigned int sequence; };
struct xcb_xfixes_query_version_cookie_t { unsigned int sequence; };
struct xcb_input_xi_query_version_cookie_t { unsigned int sequence; };

struct xcb_generic_event_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    std::uint32_t pad[7];
    std::uint32_t full_sequence;
};

struct xcb_generic_error_t
{
    std::uint8_t response_type;
    std::uint8_t error_code;
    std::uint16_t sequence;
    std::uint32_t resource_id;
    std::uint16_t minor_code;
    std::uint8_t major_code;
    std::uint8_t pad0;
    std::uint32_t pad[5];
    std::uint32_t full_sequence;
};

struct xcb_setup_t;

struct xcb_screen_t
{
    xcb_window_t root;
    xcb_colormap_t default_colormap;
    std::uint32_t white_pixel;
    std::uint32_t black_pixel;
    std::uint32_t current_input_masks;
    std::uint16_t width_in_pixels;
    std::uint16_t height_in_pixels;
    std::uint16_t width_in_millimeters;
    std::uint16_t height_in_millimeters;
    std::uint16_t min_installed_maps;
    std::uint16_t max_installed_maps;
    xcb_visualid_t root_visual;
    std::uint8_t backing_stores;
    std::uint8_t save_unders;
    std::uint8_t root_depth;
    std::uint8_t allowed_depths_len;
};

struct xcb_screen_iterator_t
{
    xcb_screen_t * data;
    int rem;
    int index;
};

struct xcb_intern_atom_reply_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    std::uint32_t length;
    xcb_atom_t atom;
};

struct xcb_get_geometry_reply_t
{
    std::uint8_t response_type;
    std::uint8_t depth;
    std::uint16_t sequence;
    std::uint32_t length;
    xcb_window_t root;
    std::int16_t x;
    std::int16_t y;
    std::uint16_t width;
    std::uint16_t height;
    std::uint16_t border_width;
    std::uint8_t pad0[2];
};

struct xcb_translate_coordinates_reply_t
{
    std::uint8_t response_type;
    std::uint8_t same_screen;
    std::uint16_t sequence;
    std::uint32_t length;
    xcb_window_t child;
    std::int16_t dst_x;
    std::int16_t dst_y;
};

struct xcb_get_property_reply_t
{
    std::uint8_t response_type;
    std::uint8_t format;
    std::uint16_t sequence;
    std::uint32_t length;
    xcb_atom_t type;
    std::uint32_t bytes_after;
    std::uint32_t value_len;
    std::uint8_t pad0[12];
};

struct xcb_grab_pointer_reply_t
{
    std::uint8_t response_type;
    std::uint8_t status;
    std::uint16_t sequence;
    std::uint32_t length;
};

struct xcb_query_extension_reply_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    std::uint32_t length;
    std::uint8_t present;
    std::uint8_t major_opcode;
    std::uint8_t first_event;
    std::uint8_t first_error;
};

struct xcb_key_press_event_t
{
    std::uint8_t response_type;
    xcb_keycode_t detail;
    std::uint16_t sequence;
    xcb_timestamp_t time;
    xcb_window_t root;
    xcb_window_t event;
    xcb_window_t child;
    std::int16_t root_x;
    std::int16_t root_y;
    std::int16_t event_x;
    std::int16_t event_y;
    std::uint16_t state;
    std::uint8_t same_screen;
    std::uint8_t pad0;
};

using xcb_key_release_event_t = xcb_key_press_event_t;
using xcb_button_press_event_t = xcb_key_press_event_t;
using xcb_button_release_event_t = xcb_key_press_event_t;
using xcb_motion_notify_event_t = xcb_key_press_event_t;

struct xcb_enter_notify_event_t
{
    std::uint8_t response_type;
    std::uint8_t detail;
    std::uint16_t sequence;
    xcb_timestamp_t time;
    xcb_window_t root;
    xcb_window_t event;
    xcb_window_t child;
    std::int16_t root_x;
    std::int16_t root_y;
    std::int16_t event_x;
    std::int16_t event_y;
    std::uint16_t state;
    std::uint8_t mode;
    std::uint8_t same_screen_focus;
};

using xcb_leave_notify_event_t = xcb_enter_notify_event_t;

struct xcb_focus_in_event_t
{
    std::uint8_t response_type;
    std::uint8_t detail;
    std::uint16_t sequence;
    xcb_window_t event;
    std::uint8_t mode;
    std::uint8_t pad0[3];
};

using xcb_focus_out_event_t = xcb_focus_in_event_t;

struct xcb_configure_notify_event_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    xcb_window_t event;
    xcb_window_t window;
    xcb_window_t above_sibling;
    std::int16_t x;
    std::int16_t y;
    std::uint16_t width;
    std::uint16_t height;
    std::uint16_t border_width;
    std::uint8_t override_redirect;
    std::uint8_t pad1;
};

struct xcb_client_message_data_t
{
    union {
        std::uint8_t data8[20];
        std::uint16_t data16[10];
        std::uint32_t data32[5];
    };
};

struct xcb_client_message_event_t
{
    std::uint8_t response_type;
    std::uint8_t format;
    std::uint16_t sequence;
    xcb_window_t window;
    xcb_atom_t type;
    xcb_client_message_data_t data;
};

struct xcb_property_notify_event_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    xcb_window_t window;
    xcb_atom_t atom;
    xcb_timestamp_t time;
    std::uint8_t state;
    std::uint8_t pad1[3];
};

struct xcb_map_notify_event_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    xcb_window_t event;
    xcb_window_t window;
    std::uint8_t override_redirect;
    std::uint8_t pad1[3];
};

using xcb_unmap_notify_event_t = xcb_map_notify_event_t;

struct xcb_ge_generic_event_t
{
    std::uint8_t response_type;
    std::uint8_t extension;
    std::uint16_t sequence;
    std::uint32_t length;
    std::uint16_t event_type;
    std::uint8_t pad0[22];
    std::uint32_t full_sequence;
};

struct xcb_randr_mode_info_t
{
    std::uint32_t id;
    std::uint16_t width;
    std::uint16_t height;
    std::uint32_t dot_clock;
    std::uint16_t hsync_start;
    std::uint16_t hsync_end;
    std::uint16_t htotal;
    std::uint16_t hskew;
    std::uint16_t vsync_start;
    std::uint16_t vsync_end;
    std::uint16_t vtotal;
    std::uint16_t name_len;
    std::uint32_t mode_flags;
};

struct xcb_randr_get_screen_resources_current_reply_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    std::uint32_t length;
    xcb_timestamp_t timestamp;
    xcb_timestamp_t config_timestamp;
    std::uint16_t num_crtcs;
    std::uint16_t num_outputs;
    std::uint16_t num_modes;
    std::uint16_t names_len;
    std::uint8_t pad1[8];
};

struct xcb_randr_get_output_primary_reply_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    std::uint32_t length;
    xcb_randr_output_t output;
};

struct xcb_randr_get_output_info_reply_t
{
    std::uint8_t response_type;
    std::uint8_t status;
    std::uint16_t sequence;
    std::uint32_t length;
    xcb_timestamp_t timestamp;
    xcb_randr_crtc_t crtc;
    std::uint32_t mm_width;
    std::uint32_t mm_height;
    std::uint8_t connection;
    std::uint8_t subpixel_order;
    std::uint16_t num_crtcs;
    std::uint16_t num_modes;
    std::uint16_t num_preferred;
    std::uint16_t num_clones;
    std::uint16_t name_len;
};

struct xcb_randr_get_crtc_info_reply_t
{
    std::uint8_t response_type;
    std::uint8_t status;
    std::uint16_t sequence;
    std::uint32_t length;
    xcb_timestamp_t timestamp;
    std::int16_t x;
    std::int16_t y;
    std::uint16_t width;
    std::uint16_t height;
    xcb_randr_mode_t mode;
    std::uint16_t rotation;
    std::uint16_t rotations;
    std::uint16_t num_outputs;
    std::uint16_t num_possible_outputs;
};

struct xcb_xfixes_query_version_reply_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    std::uint32_t length;
    std::uint32_t major_version;
    std::uint32_t minor_version;
    std::uint8_t pad1[16];
};

struct xcb_input_xi_query_version_reply_t
{
    std::uint8_t response_type;
    std::uint8_t pad0;
    std::uint16_t sequence;
    std::uint32_t length;
    std::uint16_t major_version;
    std::uint16_t minor_version;
    std::uint8_t pad1[20];
};

struct xcb_input_event_mask_t
{
    std::uint16_t deviceid;
    std::uint16_t mask_len;
};

struct xcb_input_fp3232_t
{
    std::int32_t integral;
    std::uint32_t frac;
};

struct xcb_input_raw_motion_event_t
{
    std::uint8_t response_type;
    std::uint8_t extension;
    std::uint16_t sequence;
    std::uint32_t length;
    std::uint16_t event_type;
    std::uint16_t deviceid;
    xcb_timestamp_t time;
    std::uint32_t detail;
    std::uint16_t sourceid;
    std::uint16_t valuators_len;
    std::uint32_t flags;
    std::uint8_t pad0[4];
    std::uint32_t full_sequence;
};

inline constexpr std::uint32_t k_xcb_none = 0u;
inline constexpr std::uint32_t k_xcb_copy_from_parent = 0u;
inline constexpr std::uint32_t k_xcb_current_time = 0u;
inline constexpr std::uint16_t k_xcb_window_class_input_output = 1u;
inline constexpr std::uint8_t k_xcb_prop_mode_replace = 0u;
inline constexpr std::uint8_t k_xcb_input_focus_parent = 2u;
inline constexpr std::uint8_t k_xcb_grab_mode_async = 1u;
inline constexpr std::uint8_t k_xcb_grab_status_success = 0u;
inline constexpr std::uint8_t k_xcb_notify_mode_normal = 0u;
inline constexpr std::uint8_t k_xcb_notify_detail_inferior = 2u;

inline constexpr xcb_atom_t k_xcb_atom_any = 0u;
inline constexpr xcb_atom_t k_xcb_atom_atom = 4u;
inline constexpr xcb_atom_t k_xcb_atom_cardinal = 6u;
inline constexpr xcb_atom_t k_xcb_atom_string = 31u;
inline constexpr xcb_atom_t k_xcb_atom_wm_name = 39u;
inline constexpr xcb_atom_t k_xcb_atom_wm_normal_hints = 40u;
inline constexpr xcb_atom_t k_xcb_atom_wm_size_hints = 41u;
inline constexpr xcb_atom_t k_xcb_atom_wm_class = 67u;

inline constexpr std::uint32_t k_xcb_cw_back_pixel = 1u << 1;
inline constexpr std::uint32_t k_xcb_cw_event_mask = 1u << 11;
inline constexpr std::uint32_t k_xcb_cw_cursor = 1u << 14;

inline constexpr std::uint16_t k_xcb_config_window_x = 1u << 0;
inline constexpr std::uint16_t k_xcb_config_window_y = 1u << 1;
inline constexpr std::uint16_t k_xcb_config_window_width = 1u << 2;
inline constexpr std::uint16_t k_xcb_config_window_height = 1u << 3;

inline constexpr std::uint32_t k_xcb_event_mask_key_press = 1u << 0;
inline constexpr std::uint32_t k_xcb_event_mask_key_release = 1u << 1;
inline constexpr std::uint32_t k_xcb_event_mask_button_press = 1u << 2;
inline constexpr std::uint32_t k_xcb_event_mask_button_release = 1u << 3;
inline constexpr std::uint32_t k_xcb_event_mask_enter_window = 1u << 4;
inline constexpr std::uint32_t k_xcb_event_mask_leave_window = 1u << 5;
inline constexpr std::uint32_t k_xcb_event_mask_pointer_motion = 1u << 6;
inline constexpr std::uint32_t k_xcb_event_mask_structure_notify = 1u << 17;
inline constexpr std::uint32_t k_xcb_event_mask_substructure_notify = 1u << 19;
inline constexpr std::uint32_t k_xcb_event_mask_substructure_redirect = 1u << 20;
inline constexpr std::uint32_t k_xcb_event_mask_focus_change = 1u << 21;
inline constexpr std::uint32_t k_xcb_event_mask_property_change = 1u << 22;

inline constexpr std::uint8_t k_xcb_key_press = 2u;
inline constexpr std::uint8_t k_xcb_key_release = 3u;
inline constexpr std::uint8_t k_xcb_button_press = 4u;
inline constexpr std::uint8_t k_xcb_button_release = 5u;
inline constexpr std::uint8_t k_xcb_motion_notify = 6u;
inline constexpr std::uint8_t k_xcb_enter_notify = 7u;
inline constexpr std::uint8_t k_xcb_leave_notify = 8u;
inline constexpr std::uint8_t k_xcb_focus_in = 9u;
inline constexpr std::uint8_t k_xcb_focus_out = 10u;
inline constexpr std::uint8_t k_xcb_unmap_notify = 18u;
inline constexpr std::uint8_t k_xcb_map_notify = 19u;
inline constexpr std::uint8_t k_xcb_configure_notify = 22u;
inline constexpr std::uint8_t k_xcb_property_notify = 28u;
inline constexpr std::uint8_t k_xcb_client_message = 33u;
inline constexpr std::uint8_t k_xcb_ge_generic = 35u;

inline constexpr std::uint16_t k_xcb_mod_mask_shift = 1u << 0;
inline constexpr std::uint16_t k_xcb_mod_mask_lock = 1u << 1;
inline constexpr std::uint16_t k_xcb_mod_mask_control = 1u << 2;
inline constexpr std::uint16_t k_xcb_mod_mask_1 = 1u << 3; // Alt
inline constexpr std::uint16_t k_xcb_mod_mask_2 = 1u << 4; // NumLock
inline constexpr std::uint16_t k_xcb_mod_mask_4 = 1u << 6; // Super

inline constexpr std::uint8_t k_xcb_randr_connection_connected = 0u;
inline constexpr std::uint16_t k_xcb_xi_all_master_devices = 1u;
inline constexpr std::uint16_t k_xcb_xi_raw_motion = 17u;

struct XcbApi
{
    bool m_loaded = false;
    bool m_has_randr = false;
    bool m_has_xfixes = false;
    bool m_has_xinput = false;

    xcb_connection_t * (*connect)(const char *, int *) = nullptr;
    void (*disconnect)(xcb_connection_t *) = nullptr;
    int (*connection_has_error)(xcb_connection_t *) = nullptr;
    int (*get_file_descriptor)(xcb_connection_t *) = nullptr;
    const xcb_setup_t * (*get_setup)(xcb_connection_t *) = nullptr;
    xcb_screen_iterator_t (*setup_roots_iterator)(const xcb_setup_t *) = nullptr;
    void (*screen_next)(xcb_screen_iterator_t *) = nullptr;
    std::uint32_t (*generate_id)(xcb_connection_t *) = nullptr;
    int (*flush)(xcb_connection_t *) = nullptr;
    xcb_generic_event_t * (*poll_for_event)(xcb_connection_t *) = nullptr;
    xcb_generic_event_t * (*poll_for_queued_event)(xcb_connection_t *) = nullptr;
    xcb_intern_atom_cookie_t (*intern_atom)(xcb_connection_t *, std::uint8_t, std::uint16_t, const char *) = nullptr;
    xcb_intern_atom_reply_t * (*intern_atom_reply)(xcb_connection_t *, xcb_intern_atom_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_void_cookie_t (*create_window)(xcb_connection_t *, std::uint8_t, xcb_window_t, xcb_window_t, std::int16_t, std::int16_t, std::uint16_t, std::uint16_t, std::uint16_t, std::uint16_t, xcb_visualid_t, std::uint32_t, const void *) = nullptr;
    xcb_void_cookie_t (*destroy_window)(xcb_connection_t *, xcb_window_t) = nullptr;
    xcb_void_cookie_t (*map_window)(xcb_connection_t *, xcb_window_t) = nullptr;
    xcb_void_cookie_t (*unmap_window)(xcb_connection_t *, xcb_window_t) = nullptr;
    xcb_void_cookie_t (*configure_window)(xcb_connection_t *, xcb_window_t, std::uint16_t, const void *) = nullptr;
    xcb_void_cookie_t (*change_window_attributes)(xcb_connection_t *, xcb_window_t, std::uint32_t, const void *) = nullptr;
    xcb_void_cookie_t (*change_property)(xcb_connection_t *, std::uint8_t, xcb_window_t, xcb_atom_t, xcb_atom_t, std::uint8_t, std::uint32_t, const void *) = nullptr;
    xcb_get_property_cookie_t (*get_property)(xcb_connection_t *, std::uint8_t, xcb_window_t, xcb_atom_t, xcb_atom_t, std::uint32_t, std::uint32_t) = nullptr;
    xcb_get_property_reply_t * (*get_property_reply)(xcb_connection_t *, xcb_get_property_cookie_t, xcb_generic_error_t **) = nullptr;
    void * (*get_property_value)(const xcb_get_property_reply_t *) = nullptr;
    int (*get_property_value_length)(const xcb_get_property_reply_t *) = nullptr;
    xcb_void_cookie_t (*send_event)(xcb_connection_t *, std::uint8_t, xcb_window_t, std::uint32_t, const char *) = nullptr;
    xcb_void_cookie_t (*set_input_focus)(xcb_connection_t *, std::uint8_t, xcb_window_t, xcb_timestamp_t) = nullptr;
    xcb_get_geometry_cookie_t (*get_geometry)(xcb_connection_t *, xcb_drawable_t) = nullptr;
    xcb_get_geometry_reply_t * (*get_geometry_reply)(xcb_connection_t *, xcb_get_geometry_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_translate_coordinates_cookie_t (*translate_coordinates)(xcb_connection_t *, xcb_window_t, xcb_window_t, std::int16_t, std::int16_t) = nullptr;
    xcb_translate_coordinates_reply_t * (*translate_coordinates_reply)(xcb_connection_t *, xcb_translate_coordinates_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_void_cookie_t (*warp_pointer)(xcb_connection_t *, xcb_window_t, xcb_window_t, std::int16_t, std::int16_t, std::uint16_t, std::uint16_t, std::int16_t, std::int16_t) = nullptr;
    xcb_grab_pointer_cookie_t (*grab_pointer)(xcb_connection_t *, std::uint8_t, xcb_window_t, std::uint16_t, std::uint8_t, std::uint8_t, xcb_window_t, xcb_cursor_t, xcb_timestamp_t) = nullptr;
    xcb_grab_pointer_reply_t * (*grab_pointer_reply)(xcb_connection_t *, xcb_grab_pointer_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_void_cookie_t (*ungrab_pointer)(xcb_connection_t *, xcb_timestamp_t) = nullptr;
    xcb_void_cookie_t (*create_pixmap)(xcb_connection_t *, std::uint8_t, xcb_pixmap_t, xcb_drawable_t, std::uint16_t, std::uint16_t) = nullptr;
    xcb_void_cookie_t (*free_pixmap)(xcb_connection_t *, xcb_pixmap_t) = nullptr;
    xcb_void_cookie_t (*create_cursor)(xcb_connection_t *, xcb_cursor_t, xcb_pixmap_t, xcb_pixmap_t, std::uint16_t, std::uint16_t, std::uint16_t, std::uint16_t, std::uint16_t, std::uint16_t, std::uint16_t, std::uint16_t) = nullptr;
    xcb_void_cookie_t (*free_cursor)(xcb_connection_t *, xcb_cursor_t) = nullptr;
    const xcb_query_extension_reply_t * (*get_extension_data)(xcb_connection_t *, xcb_extension_t *) = nullptr;

    // Optional RandR
    xcb_randr_get_screen_resources_current_cookie_t (*randr_get_screen_resources_current)(xcb_connection_t *, xcb_window_t) = nullptr;
    xcb_randr_get_screen_resources_current_reply_t * (*randr_get_screen_resources_current_reply)(xcb_connection_t *, xcb_randr_get_screen_resources_current_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_randr_output_t * (*randr_get_screen_resources_current_outputs)(const xcb_randr_get_screen_resources_current_reply_t *) = nullptr;
    int (*randr_get_screen_resources_current_outputs_length)(const xcb_randr_get_screen_resources_current_reply_t *) = nullptr;
    xcb_randr_mode_info_t * (*randr_get_screen_resources_current_modes)(const xcb_randr_get_screen_resources_current_reply_t *) = nullptr;
    int (*randr_get_screen_resources_current_modes_length)(const xcb_randr_get_screen_resources_current_reply_t *) = nullptr;
    xcb_randr_get_output_primary_cookie_t (*randr_get_output_primary)(xcb_connection_t *, xcb_window_t) = nullptr;
    xcb_randr_get_output_primary_reply_t * (*randr_get_output_primary_reply)(xcb_connection_t *, xcb_randr_get_output_primary_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_randr_get_output_info_cookie_t (*randr_get_output_info)(xcb_connection_t *, xcb_randr_output_t, xcb_timestamp_t) = nullptr;
    xcb_randr_get_output_info_reply_t * (*randr_get_output_info_reply)(xcb_connection_t *, xcb_randr_get_output_info_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_randr_get_crtc_info_cookie_t (*randr_get_crtc_info)(xcb_connection_t *, xcb_randr_crtc_t, xcb_timestamp_t) = nullptr;
    xcb_randr_get_crtc_info_reply_t * (*randr_get_crtc_info_reply)(xcb_connection_t *, xcb_randr_get_crtc_info_cookie_t, xcb_generic_error_t **) = nullptr;

    // Optional XFixes
    xcb_xfixes_query_version_cookie_t (*xfixes_query_version)(xcb_connection_t *, std::uint32_t, std::uint32_t) = nullptr;
    xcb_xfixes_query_version_reply_t * (*xfixes_query_version_reply)(xcb_connection_t *, xcb_xfixes_query_version_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_void_cookie_t (*xfixes_hide_cursor)(xcb_connection_t *, xcb_window_t) = nullptr;
    xcb_void_cookie_t (*xfixes_show_cursor)(xcb_connection_t *, xcb_window_t) = nullptr;

    // Optional XInput2
    xcb_extension_t * xinput_id = nullptr;
    xcb_input_xi_query_version_cookie_t (*input_xi_query_version)(xcb_connection_t *, std::uint16_t, std::uint16_t) = nullptr;
    xcb_input_xi_query_version_reply_t * (*input_xi_query_version_reply)(xcb_connection_t *, xcb_input_xi_query_version_cookie_t, xcb_generic_error_t **) = nullptr;
    xcb_void_cookie_t (*input_xi_select_events)(xcb_connection_t *, xcb_window_t, std::uint16_t, const xcb_input_event_mask_t *) = nullptr;
    std::uint32_t * (*input_raw_motion_valuator_mask)(const xcb_input_raw_motion_event_t *) = nullptr;
    int (*input_raw_motion_valuator_mask_length)(const xcb_input_raw_motion_event_t *) = nullptr;
    xcb_input_fp3232_t * (*input_raw_motion_axisvalues_raw)(const xcb_input_raw_motion_event_t *) = nullptr;
    int (*input_raw_motion_axisvalues_raw_length)(const xcb_input_raw_motion_event_t *) = nullptr;
};

const XcbApi & load_xcb_api() noexcept;

} // namespace lcf::win::details::platform::linux_xcb::abi
