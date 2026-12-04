// Copyright 2025 emolitor (github.com/emolitor)
// Copyright 2024 Westberry Technology (ChangZhou) Corp., Ltd
// Copyright 2024 Wind (@yelishang)
// SPDX-License-Identifier: GPL-2.0-or-later

#include QMK_KEYBOARD_H
#include "bridge75.h"
#include "bootloader.h"

#ifndef BLINK_FAST_MS
#    define BLINK_FAST_MS 128
#endif
#ifndef BLINK_SLOW_MS
#    define BLINK_SLOW_MS 800
#endif

// Brief solid-white confirmation window (ms) after channel switch or connection
#ifndef CONNECTED_CONFIRM_MS
#    define CONNECTED_CONFIRM_MS 1500
#endif

// Settle window (ms) before off-state indicator flush after RGB disable or LED power re-enable
#define OFF_INDICATORS_SETTLE_MS 15

// Magic value to detect wakeup from deep sleep (must match lp_sleep.c)
#define WAKEUP_MAGIC 0x5AA5

#ifdef WIRELESS_ENABLE
#include "wireless.h"
#include "usb_main.h"

typedef union {
    uint32_t raw;
    struct {
        uint8_t devs : 3;
        uint8_t last_devs : 3;
        bool    sleep_off : 1;
    };
} confinfo_t;
confinfo_t confinfo;

// Long-press detection for wireless pairing (3 second hold)
#define LONG_PRESS_TIME_MS 3000

// USB mode RGB timeout (matches reference: 3 * 52 * 1000 ≈ 2.6 minutes)
#define USB_RGB_TIMEOUT_MS (3 * 52 * 1000)

// USB mode RGB sleep state tracking
static bool usb_rgb_off = false;
static bool usb_rgb_was_enabled = false;

typedef struct {
    uint32_t press_time;
    uint16_t keycode;
    uint8_t  devs;
} long_pressed_key_t;

static long_pressed_key_t long_pressed_keys[] = {
    {.keycode = BT_HOST1, .press_time = 0, .devs = DEVS_BT1},
    {.keycode = BT_HOST2, .press_time = 0, .devs = DEVS_BT2},
    {.keycode = BT_HOST3, .press_time = 0, .devs = DEVS_BT3},
    {.keycode = BT_2_4G,  .press_time = 0, .devs = DEVS_2G4},
};
#define NUM_LONG_PRESS_KEYS (sizeof(long_pressed_keys) / sizeof(long_pressed_key_t))

uint32_t post_init_timer = 0x00;

bool    blink_fast   = true;
bool    blink_slow   = true;

// Expose md_send_devinfo to support the Bridge75 Bluetooth naming quirk
// See the readme.md for more information about the quirk.
void md_send_devinfo(const char *name);

// Expose wireless_task and smsg_is_busy to allow for more aggressive
// wireless_task processing and to prevent sleep when smsg_is_busy.
void wireless_task(void);
bool smsg_is_busy(void);

// Forward declaration - defined in quantum/keyboard.c but not in header
void last_matrix_activity_trigger(void);

static uint8_t  conn_track_devs      = 0xFF;
static bool     conn_track_connected = false;
static uint32_t conn_confirm_timer   = 0;

static bool bridge75_devs_has_led(uint8_t devs) {
    switch (devs) {
        case DEVS_BT1:
        case DEVS_BT2:
        case DEVS_BT3:
        case DEVS_2G4:
            return true;
#ifdef DEVS_USB_INDEX
        case DEVS_USB:
            return true;
#endif
        default:
            return false;
    }
}

static bool bridge75_is_dev_connected(void) {
    if (confinfo.devs == DEVS_USB) {
        return gpio_read_pin(BT_CABLE_PIN) && (USB_DRIVER.state == USB_ACTIVE);
    }
    return *md_getp_state() == MD_STATE_CONNECTED;
}

static void bridge75_arm_conn_confirm(void) {
    conn_confirm_timer = timer_read32() | 1U;
    last_matrix_activity_trigger();
}

static bool bridge75_is_conn_confirm_active(void) {
    if (conn_confirm_timer == 0) {
        return false;
    }
    if (!bridge75_is_dev_connected() || timer_elapsed32(conn_confirm_timer) >= CONNECTED_CONFIRM_MS) {
        conn_confirm_timer = 0;
        return false;
    }
    return true;
}

static void bridge75_update_conn_confirm(void) {
    bool connected = bridge75_is_dev_connected();

    if (conn_track_devs == 0xFF || confinfo.devs != conn_track_devs) {
        conn_track_devs      = confinfo.devs;
        conn_track_connected = connected;
        if (connected) {
            bridge75_arm_conn_confirm();
        } else {
            conn_confirm_timer = 0;
        }
        return;
    }

    if (!conn_track_connected && connected) {
        bridge75_arm_conn_confirm();
    } else if (!connected) {
        conn_confirm_timer = 0;
    }

    conn_track_connected = connected;
    (void)bridge75_is_conn_confirm_active();
}

#ifdef RGB_MATRIX_ENABLE
static bool     off_indicators_drawn      = false;
static bool     last_rgb_enabled          = true;
static uint32_t off_indicators_timer      = 0;
static uint32_t off_indicators_holdoff    = 0;
static uint16_t off_indicators_holdoff_ms = 0;
static uint8_t  off_last_layer            = 0;
static bool     off_last_caps             = false;
static uint8_t  off_last_md_state         = 0;
static uint8_t  off_last_devs             = 0;
static bool     off_last_connected        = false;
static bool     off_last_confirm          = false;

static void bridge75_arm_off_indicators_holdoff(uint16_t delay_ms) {
    off_indicators_holdoff    = timer_read32() | 1U;
    off_indicators_holdoff_ms = delay_ms;
}

static void bridge75_off_indicators_task(void);
#endif

static void bridge75_sync_module_sleep(void) {
    if (confinfo.sleep_off) {
        md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_BT_DIS);
        md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_2G4_DIS);
    } else {
        md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_BT_EN);
        md_send_devctrl(MD_SND_CMD_DEVCTRL_SLEEP_2G4_EN);
    }
}

void eeconfig_init_kb(void) {
    confinfo.devs = DEVS_USB;
    eeconfig_update_kb(confinfo.raw);
    eeconfig_init_user();
}

void early_hardware_init_post(void) {
    // Enable LED power
    gpio_write_pin_low(LED_POWER_EN_PIN);
    gpio_set_pin_output(LED_POWER_EN_PIN);

    // Set GPIO as high input for battery charging state
    gpio_set_pin_input(BT_CABLE_PIN);
    gpio_set_pin_input_high(BT_CHARGE_PIN);
}

void keyboard_post_init_kb(void) {
    confinfo.raw = eeconfig_read_kb();
    if (!confinfo.raw) {
        eeconfig_init_kb();
    }

    // Set USB_POWER_EN_PIN state before enabling the output to avoid instability
    if (confinfo.devs == DEVS_USB && gpio_read_pin(BT_CABLE_PIN)) {
        gpio_write_pin_low(USB_POWER_EN_PIN);
    } else {
        gpio_write_pin_high(USB_POWER_EN_PIN);
    }
    gpio_set_pin_output(USB_POWER_EN_PIN);

    uint32_t wake_key_reg = PWR->GPREG1;
    PWR->GPREG1           = 0;
    if (PWR->GPREG0 == WAKEUP_MAGIC && confinfo.devs != DEVS_USB && (wake_key_reg & WAKE_KEY_MAGIC_MASK) == WAKE_KEY_MAGIC) {
        wireless_register_wakeup_key((uint8_t)((wake_key_reg >> 8) & 0xFFU), (uint8_t)(wake_key_reg & 0xFFU));
    }

    wireless_init();
    md_send_devinfo(MD_BT_NAME);
    wireless_devs_change(!confinfo.devs, confinfo.devs, false);
    post_init_timer = timer_read32() | 1U;

#ifdef RGB_MATRIX_ENABLE
    if (!rgb_matrix_is_enabled()) {
        last_rgb_enabled = false;
        bridge75_arm_off_indicators_holdoff(RGB_MATRIX_LED_FLUSH_LIMIT + OFF_INDICATORS_SETTLE_MS);
    }
#endif

    keyboard_post_init_user();
}

void usb_power_connect(void) {
    gpio_write_pin_low(USB_POWER_EN_PIN);
    wait_ms(5);
}

void usb_power_disconnect(void) {
    gpio_write_pin_high(USB_POWER_EN_PIN);
}

void suspend_power_down_kb(void) {
    gpio_write_pin_high(LED_POWER_EN_PIN);
    suspend_power_down_user();
}

void suspend_wakeup_init_kb(void) {
    // Re-enable LED power with brief stabilization delay
    // USB suspend doesn't discharge capacitors fully, so shorter delay is fine
    gpio_write_pin_low(LED_POWER_EN_PIN);
    wait_ms(10);

    wireless_devs_change(wireless_get_current_devs(), wireless_get_current_devs(), false);
    suspend_wakeup_init_user();
}

bool lpwr_is_allow_timeout_hook(void) {
    if (confinfo.sleep_off || smsg_is_busy() || gpio_read_pin(BT_CABLE_PIN)) {
        return false;
    }

    return true;
}

void lpwr_presleep_abort_hook(void) {
    gpio_write_pin_low(LED_POWER_EN_PIN);
#ifdef RGB_MATRIX_ENABLE
    if (!rgb_matrix_is_enabled()) {
        bridge75_arm_off_indicators_holdoff(OFF_INDICATORS_SETTLE_MS);
    }
#endif
}

// Check for long-press on wireless keys to trigger pairing mode
static void long_pressed_keys_hook(void) {
    for (uint8_t i = 0; i < NUM_LONG_PRESS_KEYS; i++) {
        if ((long_pressed_keys[i].press_time != 0) &&
            (timer_elapsed32(long_pressed_keys[i].press_time) >= LONG_PRESS_TIME_MS)) {
            // 3 second hold detected - trigger pairing mode (reset=true)
            // Only pair if we're already on this device
            if (confinfo.devs == long_pressed_keys[i].devs && *md_getp_state() != MD_STATE_PAIRING) {
                wireless_devs_change(confinfo.devs, long_pressed_keys[i].devs, true);
            }
            long_pressed_keys[i].press_time = 0;
        }
    }
}

void wireless_housekeeping_task_kb(void) {
    if (confinfo.sleep_off) {
        // Prevent RGB matrix timeout by keeping activity timer fresh
        last_matrix_activity_trigger();
    }

    // USB mode RGB timeout - disable RGB and cut LED power after inactivity
    // This matches the reference implementation behavior when cable is connected
    if (gpio_read_pin(BT_CABLE_PIN) && !usb_rgb_off && !confinfo.sleep_off) {
        if (last_input_activity_elapsed() >= USB_RGB_TIMEOUT_MS) {
            usb_rgb_was_enabled = rgb_matrix_is_enabled();
            rgb_matrix_disable_noeeprom();
            gpio_write_pin_high(LED_POWER_EN_PIN);
            usb_rgb_off = true;
        }
    }

    // Check for long-press on wireless keys
    long_pressed_keys_hook();

    bridge75_update_conn_confirm();

#ifdef RGB_MATRIX_ENABLE
    bridge75_off_indicators_task();
#endif
}

void wireless_post_task(void) {
    if (post_init_timer &&
        (confinfo.devs == DEVS_USB || *md_getp_state() == MD_STATE_CONNECTED || timer_elapsed32(post_init_timer) >= 500) &&
        !smsg_is_busy()) {
        md_send_devctrl(MD_SND_CMD_DEVCTRL_FW_VERSION); // get the module fw version.
        bridge75_sync_module_sleep();
        post_init_timer = 0x00;
    }
}

void md_devs_change(uint8_t devs, bool reset) {
    switch (devs) {
        case DEVS_USB: {
            md_send_devctrl(MD_SND_CMD_DEVCTRL_USB);
        } break;
        case DEVS_2G4: {
            md_send_devctrl(MD_SND_CMD_DEVCTRL_2G4);
            if (reset) {
                md_send_devctrl(MD_SND_CMD_DEVCTRL_PAIR);
            }
        } break;
        case DEVS_BT1: {
            md_send_devctrl(MD_SND_CMD_DEVCTRL_BT1);
            if (reset) {
                md_send_devctrl(MD_SND_CMD_DEVCTRL_PAIR);
            }
        } break;
        case DEVS_BT2: {
            md_send_devctrl(MD_SND_CMD_DEVCTRL_BT2);
            if (reset) {
                md_send_devctrl(MD_SND_CMD_DEVCTRL_PAIR);
            }
        } break;
        case DEVS_BT3: {
            md_send_devctrl(MD_SND_CMD_DEVCTRL_BT3);
            if (reset) {
                md_send_devctrl(MD_SND_CMD_DEVCTRL_PAIR);
            }
        } break;
        default:
            break;
    }
}

bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    // Wake from USB RGB timeout on any key press
    if (record->event.pressed && usb_rgb_off) {
        gpio_write_pin_low(LED_POWER_EN_PIN);
        if (usb_rgb_was_enabled) {
            rgb_matrix_enable_noeeprom();
        } else {
#ifdef RGB_MATRIX_ENABLE
            bridge75_arm_off_indicators_holdoff(OFF_INDICATORS_SETTLE_MS);
#endif
        }
        usb_rgb_off = false;
    }

    if (process_record_user(keycode, record) != true) {
        return false;
    }

    switch (keycode) {
        case EE_CLR: {
            // Only reset the eeprom on keypress to avoid repeating eeprom
            // clear if held down.
            if (record->event.pressed) {
                eeconfig_init();
                wireless_devs_change(!confinfo.devs, confinfo.devs, false);
            }
            return false;
        }
        case BT_USB: {
            if (record->event.pressed) {
                wireless_devs_change(wireless_get_current_devs(), DEVS_USB, false);
                if (bridge75_is_dev_connected()) {
                    bridge75_arm_conn_confirm();
                }
            }
            return false;
        }
        case BT_HOST1:
        case BT_HOST2:
        case BT_HOST3:
        case BT_2_4G: {
            // Timer-based long-press detection for wireless pairing
            // Short press: switch device immediately
            // Long press (3s): enter pairing mode (handled by long_pressed_keys_hook)
            for (uint8_t i = 0; i < NUM_LONG_PRESS_KEYS; i++) {
                if (keycode == long_pressed_keys[i].keycode) {
                    if (record->event.pressed) {
                        // Start timer and switch device immediately
                        long_pressed_keys[i].press_time = timer_read32() | 1U;
                        wireless_devs_change(wireless_get_current_devs(), long_pressed_keys[i].devs, false);
                        if (bridge75_is_dev_connected()) {
                            bridge75_arm_conn_confirm();
                        }
                    } else {
                        // Clear timer on release
                        long_pressed_keys[i].press_time = 0;
                    }
                    break;
                }
            }
            return false;
        }
        case USBSLP: {
            if (record->event.pressed) {
                confinfo.sleep_off = !confinfo.sleep_off;
                eeconfig_update_kb(confinfo.raw);
                bridge75_sync_module_sleep();
            }
            return false;
        }
    }

    return true;
}

void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {
    if (confinfo.devs != wireless_get_current_devs()) {
        confinfo.devs = wireless_get_current_devs();
        eeconfig_update_kb(confinfo.raw);
    }
}

static void set_indicator_color(uint8_t led_min, uint8_t led_max, uint8_t key_index, uint8_t r, uint8_t g, uint8_t b) {
    if (key_index >= led_min && key_index < led_max) {
        rgb_matrix_set_color(key_index, r, g, b);
    }
}

static void blink_indicator(uint8_t led_min, uint8_t led_max, uint8_t key_index, uint8_t r, uint8_t g, uint8_t b, bool on) {
    if (on) {
        set_indicator_color(led_min, led_max, key_index, r, g, b);
    } else {
        set_indicator_color(led_min, led_max, key_index, RGB_OFF);
    }
}

static void connection_indicators(uint8_t led_min, uint8_t led_max) {
    uint8_t md_state = *md_getp_state();

    switch (confinfo.devs) {
#ifdef DEVS_USB_INDEX
        case DEVS_USB: {
            if (bridge75_is_dev_connected()) {
                set_indicator_color(led_min, led_max, DEVS_USB_INDEX, RGB_ADJ_WHITE);
            } else {
                blink_indicator(led_min, led_max, DEVS_USB_INDEX, RGB_ADJ_WHITE, blink_slow);
            }
        } break;
#endif
        case DEVS_BT1: {
            if (md_state == MD_STATE_PAIRING) {
                blink_indicator(led_min, led_max, DEVS_BT1_INDEX, RGB_ADJ_SOFT_BLUE, blink_fast);
            } else if (md_state != MD_STATE_CONNECTED) {
                blink_indicator(led_min, led_max, DEVS_BT1_INDEX, RGB_ADJ_WHITE, blink_slow);
            } else {
                set_indicator_color(led_min, led_max, DEVS_BT1_INDEX, RGB_ADJ_WHITE);
            }
        } break;
        case DEVS_BT2: {
            if (md_state == MD_STATE_PAIRING) {
                blink_indicator(led_min, led_max, DEVS_BT2_INDEX, RGB_ADJ_SOFT_BLUE, blink_fast);
            } else if (md_state != MD_STATE_CONNECTED) {
                blink_indicator(led_min, led_max, DEVS_BT2_INDEX, RGB_ADJ_WHITE, blink_slow);
            } else {
                set_indicator_color(led_min, led_max, DEVS_BT2_INDEX, RGB_ADJ_WHITE);
            }
        } break;
        case DEVS_BT3: {
            if (md_state == MD_STATE_PAIRING) {
                blink_indicator(led_min, led_max, DEVS_BT3_INDEX, RGB_ADJ_SOFT_BLUE, blink_fast);
            } else if (md_state != MD_STATE_CONNECTED) {
                blink_indicator(led_min, led_max, DEVS_BT3_INDEX, RGB_ADJ_WHITE, blink_slow);
            } else {
                set_indicator_color(led_min, led_max, DEVS_BT3_INDEX, RGB_ADJ_WHITE);
            }
        } break;
        case DEVS_2G4: {
            if (md_state == MD_STATE_PAIRING) {
                blink_indicator(led_min, led_max, DEVS_2G4_INDEX, RGB_ADJ_SOFT_GREEN, blink_fast);
            } else if (md_state != MD_STATE_CONNECTED) {
                blink_indicator(led_min, led_max, DEVS_2G4_INDEX, RGB_ADJ_WHITE, blink_slow);
            } else {
                set_indicator_color(led_min, led_max, DEVS_2G4_INDEX, RGB_ADJ_WHITE);
            }
        } break;
        default:
            break;
    }
}

static void bridge75_update_blink_state(void) {
    uint32_t now = timer_read32();
    blink_fast   = ((now / BLINK_FAST_MS) & 1U) == 0U;
    blink_slow   = ((now / BLINK_SLOW_MS) & 1U) == 0U;
}

bool rgb_matrix_indicators_advanced_kb(uint8_t led_min, uint8_t led_max) {
    uint8_t current_layer = get_highest_layer(default_layer_state | layer_state);
    bridge75_update_blink_state();

    if (!rgb_matrix_indicators_advanced_user(led_min, led_max)) {
        return false;
    }

    // When in Layer 1 show the UX
    if ((current_layer == 1) || (current_layer == 3)) {
        // Set all mapped keys to orange
        uint8_t layer = get_highest_layer(layer_state);
        for (uint8_t row = 0; row < MATRIX_ROWS; ++row) {
            for (uint8_t col = 0; col < MATRIX_COLS; ++col) {
                uint8_t index = g_led_config.matrix_co[row][col];

                if (index >= led_min && index < led_max && index != NO_LED && keymap_key_to_keycode(layer, (keypos_t){col, row}) > KC_TRNS) {
                    if (current_layer == 3) {
                        rgb_matrix_set_color(index, RGB_ADJ_BLUE);
                    } else {
                        rgb_matrix_set_color(index, RGB_ADJ_ORANGE);
                    }
                }
            }
        }

        if (gpio_read_pin(BT_CABLE_PIN) && !gpio_read_pin(BT_CHARGE_PIN)) {
            // Check if we are plugged in and charging
            set_indicator_color(led_min, led_max, ESCAPE_INDEX, RGB_ADJ_WHITE);
        } else {
            uint8_t bat_level = *md_getp_bat();
            if (bat_level > 90) {
                set_indicator_color(led_min, led_max, ESCAPE_INDEX, RGB_ADJ_GREEN);
            } else if (bat_level > 50) {
                set_indicator_color(led_min, led_max, ESCAPE_INDEX, RGB_ADJ_BLUE);
            } else if (bat_level > 10) {
                set_indicator_color(led_min, led_max, ESCAPE_INDEX, RGB_ADJ_YELLOW);
            } else if (bat_level > 0) {
                set_indicator_color(led_min, led_max, ESCAPE_INDEX, RGB_ADJ_RED);
            } else {
                // Only show battery if its actually been set
                set_indicator_color(led_min, led_max, ESCAPE_INDEX, RGB_OFF);
            }
        }

        // Show active connection status
        connection_indicators(led_min, led_max);
    } else if (bridge75_devs_has_led(confinfo.devs) &&
               (!bridge75_is_dev_connected() || bridge75_is_conn_confirm_active())) {
        // Always show channel indicator when disconnected/pairing or during 1.5s connect confirm
        connection_indicators(led_min, led_max);
    }

    return true;
}

#ifdef RGB_MATRIX_ENABLE
static bool bridge75_has_active_indicators(uint8_t current_layer, bool caps_lock, bool dev_connected, bool confirm_active) {
    if ((current_layer == 1) || (current_layer == 3)) {
        return true;
    }
    if (bridge75_devs_has_led(confinfo.devs) && (!dev_connected || confirm_active)) {
        return true;
    }
    if (caps_lock) {
        return true;
    }
    return false;
}

static void bridge75_off_indicators_task(void) {
    bool rgb_enabled = rgb_matrix_is_enabled();

    // When RGB Matrix is enabled, QMK's rgb_matrix_task() owns rendering & indicators.
    if (rgb_enabled) {
        last_rgb_enabled       = true;
        off_indicators_drawn   = false;
        off_indicators_holdoff = 0;
        return;
    }

    // On transition from enabled -> disabled, give rgb_matrix_task() time to
    // complete its single RGB_MATRIX_NONE all-off flush.
    if (last_rgb_enabled) {
        last_rgb_enabled     = false;
        off_indicators_drawn = false;
        bridge75_arm_off_indicators_holdoff(OFF_INDICATORS_SETTLE_MS);
        return;
    }

    // Never drive WS2812 data line while LED power rail is cut or MCU is suspended/sleeping.
    if (usb_rgb_off || rgb_matrix_get_suspend_state() || lpwr_get_state() != LPWR_NORMAL) {
        off_indicators_drawn = false;
        return;
    }

    // Wait out settle window after RGB disable, boot, or LED power rail re-enable.
    if (off_indicators_holdoff != 0) {
        if (timer_elapsed32(off_indicators_holdoff) < off_indicators_holdoff_ms) {
            return;
        }
        off_indicators_holdoff = 0;
    }

    // Respect RGB_MATRIX_TIMEOUT unless sleep_off is enabled.
#if defined(RGB_MATRIX_TIMEOUT) && RGB_MATRIX_TIMEOUT > 0
    bool timed_out = !confinfo.sleep_off && (last_input_activity_elapsed() > (uint32_t)RGB_MATRIX_TIMEOUT);
#else
    bool timed_out = false;
#endif

    uint8_t current_layer  = get_highest_layer(default_layer_state | layer_state);
    bool    caps_lock      = host_keyboard_led_state().caps_lock;
    uint8_t md_state       = *md_getp_state();
    bool    dev_connected  = bridge75_is_dev_connected();
    bool    confirm_active = bridge75_is_conn_confirm_active();
    bool    want_show      = !timed_out && bridge75_has_active_indicators(current_layer, caps_lock, dev_connected, confirm_active);

    if (!want_show) {
        if (off_indicators_drawn) {
            rgb_matrix_set_color_all(0, 0, 0);
            rgb_matrix_update_pwm_buffers();
            off_indicators_drawn = false;
        }
        return;
    }

    bool state_changed = !off_indicators_drawn ||
                         (current_layer != off_last_layer) ||
                         (caps_lock != off_last_caps) ||
                         (md_state != off_last_md_state) ||
                         (confinfo.devs != off_last_devs) ||
                         (dev_connected != off_last_connected) ||
                         (confirm_active != off_last_confirm);

    if (!state_changed && timer_elapsed32(off_indicators_timer) < RGB_MATRIX_LED_FLUSH_LIMIT) {
        return;
    }

    rgb_matrix_set_color_all(0, 0, 0);
    rgb_matrix_indicators_kb();
    rgb_matrix_indicators_advanced_kb(0, RGB_MATRIX_LED_COUNT);
    rgb_matrix_update_pwm_buffers();

    off_indicators_drawn = true;
    off_indicators_timer = timer_read32();
    off_last_layer       = current_layer;
    off_last_caps        = caps_lock;
    off_last_md_state    = md_state;
    off_last_devs        = confinfo.devs;
    off_last_connected   = dev_connected;
    off_last_confirm     = confirm_active;
}
#endif

// Exprimental change to fix duplicate and hung key presses on wireless
void wireless_send_nkro(report_nkro_t *report) {
    static report_keyboard_t temp_report_keyboard                 = {0};
    uint8_t                  wls_report_nkro[MD_SND_CMD_NKRO_LEN] = {0};

    if (MD_STATE_PAIRING == *md_getp_state()) {
        wireless_pending_clear();
        return;
    }

#ifdef NKRO_ENABLE
    if (report != NULL) {
        report_nkro_t temp_report_nkro = *report;
        uint8_t       key_count        = 0;

        temp_report_keyboard.mods = temp_report_nkro.mods;
        for (uint8_t i = 0; i < NKRO_REPORT_BITS; i++) {
            key_count += __builtin_popcount(temp_report_nkro.bits[i]);
        }

        //
        // Use NKRO for sending when more than 6 keys are pressed
        // to solve the issue of the lack of a protocol flag in wireless mode.
        //

        for (uint8_t i = 0; i < key_count; i++) {
            uint8_t usageid;
            uint8_t idx, n = 0;

            for (n = 0; n < NKRO_REPORT_BITS && !temp_report_nkro.bits[n]; n++) {
            }
            usageid = (n << 3) | biton(temp_report_nkro.bits[n]);
            del_key_bit(&temp_report_nkro, usageid);

            for (idx = 0; idx < WLS_KEYBOARD_REPORT_KEYS; idx++) {
                if (temp_report_keyboard.keys[idx] == usageid) {
                    goto next;
                }
            }

            for (idx = 0; idx < WLS_KEYBOARD_REPORT_KEYS; idx++) {
                if (temp_report_keyboard.keys[idx] == 0x00) {
                    temp_report_keyboard.keys[idx] = usageid;
                    break;
                }
            }
        next:
            if (idx == WLS_KEYBOARD_REPORT_KEYS && (usageid < (MD_SND_CMD_NKRO_LEN * 8))) {
                wls_report_nkro[usageid / 8] |= 0x01 << (usageid % 8);
            }
        }

        temp_report_nkro = *report;

        // find key up and del it.
        uint8_t nkro_keys = key_count;
        for (uint8_t i = 0; i < WLS_KEYBOARD_REPORT_KEYS; i++) {
            report_nkro_t found_report_nkro;
            uint8_t       usageid = 0x00;
            uint8_t       n;

            found_report_nkro = temp_report_nkro;

            for (uint8_t c = 0; c < nkro_keys; c++) {
                for (n = 0; n < NKRO_REPORT_BITS && !found_report_nkro.bits[n]; n++) {
                }
                usageid = (n << 3) | biton(found_report_nkro.bits[n]);
                del_key_bit(&found_report_nkro, usageid);
                if (usageid == temp_report_keyboard.keys[i]) {
                    del_key_bit(&temp_report_nkro, usageid);
                    nkro_keys--;
                    break;
                }
            }

            if (usageid != temp_report_keyboard.keys[i]) {
                temp_report_keyboard.keys[i] = 0x00;
            }
        }

    } else {
        memset(&temp_report_keyboard, 0, sizeof(temp_report_keyboard));
    }
#endif

    if (smsg_is_busy() && *md_getp_state() == MD_STATE_CONNECTED) {
        wireless_task();
    }

    uint8_t wls_report_kb[MD_SND_CMD_KB_LEN] = {0};
    _Static_assert((MD_SND_CMD_KB_LEN) - (WLS_KEYBOARD_REPORT_KEYS) >= 2, "WLS_KEYBOARD_REPORT_KEYS cannot be greater than MD_SND_CMD_KB_LEN - 2.");
    memcpy(wls_report_kb, (uint8_t *)&temp_report_keyboard.mods, WLS_KEYBOARD_REPORT_KEYS + 2);

    wireless_send_key_report(wls_report_kb, wls_report_nkro, true);
}

// Temporarily moved to lpws_wb32.c
// Deep Sleep hack, reboot on wake
//void lpwr_clock_enable_user(void) {
//    mcu_reset();
//}

// Fast wake from deep sleep optimization
// Override bootmagic_scan to skip the bootmagic check when waking from deep sleep.
// GPREG0 survives soft reset but not power cycles, so:
// - Cold boot: GPREG0 != WAKEUP_MAGIC → run normal bootmagic (can enter bootloader)
// - Wake from sleep: GPREG0 == WAKEUP_MAGIC → skip bootmagic for fast restart
void bootmagic_scan(void) {
    if (PWR->GPREG0 != WAKEUP_MAGIC) {
        // Cold boot - run normal bootmagic check
        matrix_scan();
#if defined(DEBOUNCE) && DEBOUNCE > 0
        wait_ms(DEBOUNCE * 2);
#else
        wait_ms(30);
#endif
        matrix_scan();

        // Check if bootmagic key (ESC) is held
        if (matrix_get_row(BOOTMAGIC_ROW) & (1 << BOOTMAGIC_COLUMN)) {
            eeconfig_disable();
            bootloader_jump();
        }
    }

    // Set marker so subsequent soft resets also skip bootmagic
    PWR->GPREG0 = WAKEUP_MAGIC;
}

#endif

bool rgb_matrix_indicators_kb(void) {
    if (!rgb_matrix_indicators_user()) {
        return false;
    }
    if (host_keyboard_led_state().caps_lock ) {
        rgb_matrix_set_color(CAPSLOCK_INDEX, 0xFF, 0xFF, 0xFF);
    }
    return true;
}
