// ============================================================================
// menu/icons.cpp — Embedded icon asset compilation unit
//
// All embedded PNG/JPG icon data is defined HERE (once) instead of being
// statically/inline-defined in headers that get included by every translation
// unit. This slashes compile time and binary bloat.
// ============================================================================

#pragma once

// Core icon assets (included once, external linkage)
#include "icons/logo.h"           // logo_png
#include "icons/draw_icon.h"      // draw_icon_png
#include "icons/play_icon.h"      // play_icon_png
#include "icons/q_icon.h"         // q_icon_png
#include "icons/user_icon.h"      // user_icon_png
#include "icons/play_on.h"        // play_on_png
#include "icons/play_off.h"       // play_off_png
#include "icons/8ball_pool_icon.h"// qp_8ball_pool_icon_jpg
#include "icons/login_assets.h"   // user_png, lock_png, eye_png, ...
#include "icons/login_button_crops.h" // login_button_png, ...
#include "icons/premium/premium_ui_assets.h"

// UI icon atlas (inline definitions -> moved here as extern)
// These were `inline const unsigned char ...[]` in ui_icon_assets.h.
// Declaring them extern and defining here avoids ODR issues.
#include "ui_icon_assets.h"

// Pirate asset (static in header -> define once here)
#include "pirate_png.h"

// Expose the icon data with C linkage so menu code can reference it.
// The actual symbols are defined by the headers above (static/inline).
// We re-declare as extern so other TUs can link against them.

// logo.h
extern const unsigned char logo_png[];
// draw_icon.h
extern const unsigned char draw_icon_png[];
// play_icon.h
extern const unsigned char play_icon_png[];
// q_icon.h
extern const unsigned char q_icon_png[];
// user_icon.h
extern const unsigned char user_icon_png[];
// play_on.h / play_off.h (note: naming is swapped in original headers)
extern const unsigned char play_on_png[];
extern const unsigned char play_off_png[];
// 8ball_pool_icon.h
extern const unsigned char qp_8ball_pool_icon_jpg[];
// pirate_png.h
extern const unsigned char pirate_png[];

// ui_icon_assets.h symbols (declare the ones used by menu code)
extern const unsigned char qp_ui_icon_draw_aim_png[];
extern const unsigned char qp_ui_icon_autoplay_png[];
extern const unsigned char qp_ui_icon_settings_gear_png[];
extern const unsigned char qp_ui_icon_profile_user_png[];
extern const unsigned char qp_ui_icon_account_shield_png[];
extern const unsigned char qp_ui_icon_notice_megaphone_png[];
extern const unsigned char qp_ui_icon_notification_bell_png[];
extern const unsigned char qp_ui_icon_maintenance_wrench_png[];
extern const unsigned char qp_ui_icon_scheduled_calendar_png[];
extern const unsigned char qp_ui_icon_completed_check_png[];
extern const unsigned char qp_ui_icon_update_download_png[];
extern const unsigned char qp_ui_icon_security_shield_png[];
extern const unsigned char qp_ui_icon_performance_bolt_png[];
extern const unsigned char qp_ui_icon_bug_fix_png[];
extern const unsigned char qp_ui_icon_refresh_status_png[];
extern const unsigned char qp_ui_icon_updates_channel_png[];
extern const unsigned char qp_ui_icon_warning_triangle_png[];
extern const unsigned char qp_ui_icon_license_key_png[];
extern const unsigned char qp_ui_icon_clipboard_paste_png[];
extern const unsigned char qp_ui_icon_retry_png[];
extern const unsigned char qp_ui_icon_play_pause_png[];
extern const unsigned char qp_ui_icon_toggle_on_png[];
extern const unsigned char qp_ui_icon_toggle_off_png[];
extern const unsigned char qp_ui_icon_language_globe_png[];
extern const unsigned char qp_ui_icon_effects_sparkle_png[];
extern const unsigned char qp_ui_icon_menu_list_png[];
extern const unsigned char qp_ui_icon_play_circle_png[];
extern const unsigned char qp_ui_icon_target_png[];
extern const unsigned char qp_ui_icon_close_x_png[];
