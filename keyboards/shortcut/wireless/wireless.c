// Copyright 2024 Su (@isuua)
// Copyright 2025 emolitor (github.com/emolitor)
// SPDX-License-Identifier: GPL-2.0-or-later

#include "quantum.h"
#include "wireless.h"
#include "smsg.h"

#ifndef WLS_INQUIRY_BAT_TIME
#    define WLS_INQUIRY_BAT_TIME 3000
#endif

#ifndef WLS_KEYBOARD_REPORT_KEYS
#    define WLS_KEYBOARD_REPORT_KEYS KEYBOARD_REPORT_KEYS
#endif

#ifndef WLS_PENDING_QUEUE_SIZE
#    define WLS_PENDING_QUEUE_SIZE 16
#endif

#ifndef WLS_PENDING_TIMEOUT_MS
#    define WLS_PENDING_TIMEOUT_MS 1500
#endif

#ifndef WLS_RECONNECT_THROTTLE_MS
#    define WLS_RECONNECT_THROTTLE_MS 1000
#endif

typedef struct {
    uint8_t kb[MD_SND_CMD_KB_LEN];
    uint8_t nkro[MD_SND_CMD_NKRO_LEN];
    bool    send_nkro;
} wls_pending_report_t;

static uint8_t wls_devs = DEVS_USB;

static wls_pending_report_t wls_pending_queue[WLS_PENDING_QUEUE_SIZE];
static uint8_t              wls_pending_head       = 0;
static uint8_t              wls_pending_tail       = 0;
static uint8_t              wls_pending_count      = 0;
static uint32_t             wls_pending_first_time = 0;

static uint32_t wls_reconnect_timer = 0;

static bool    wls_wake_key_pending = false;
static uint8_t wls_wake_key_row     = 0;
static uint8_t wls_wake_key_col     = 0;

void last_matrix_activity_trigger(void);

uint8_t wireless_keyboard_leds(void);
void wireless_send_keyboard(report_keyboard_t *report);
void wireless_send_nkro(report_nkro_t *report);
void wireless_send_mouse(report_mouse_t *report);
void wireless_send_extra(report_extra_t *report);
#ifdef RAW_ENABLE
void wireless_send_raw_hid(uint8_t *data, uint8_t length);
#endif

host_driver_t wireless_driver = {
    .keyboard_leds = wireless_keyboard_leds,
    .send_keyboard = wireless_send_keyboard,
    .send_nkro     = wireless_send_nkro,
    .send_mouse    = wireless_send_mouse,
    .send_extra    = wireless_send_extra,
#ifdef RAW_ENABLE
    .send_raw_hid  = wireless_send_raw_hid,
#endif
};

void wireless_init(void) {

    md_init();
}

uint8_t wireless_keyboard_leds(void) __attribute__((weak));
uint8_t wireless_keyboard_leds(void) {

    if (*md_getp_state() == MD_STATE_CONNECTED) {
        return *md_getp_indicator();
    }

    return 0;
}

void wireless_pending_clear(void) {
    wls_pending_head       = 0;
    wls_pending_tail       = 0;
    wls_pending_count      = 0;
    wls_pending_first_time = 0;
}

void wireless_register_wakeup_key(uint8_t row, uint8_t col) {
    if (row < MATRIX_ROWS && col < MATRIX_COLS) {
        wls_wake_key_row     = row;
        wls_wake_key_col     = col;
        wls_wake_key_pending = true;
    }
}

static void wireless_request_reconnect(void) {
    if (wls_devs != DEVS_USB && sync_timer_elapsed32(wls_reconnect_timer) >= WLS_RECONNECT_THROTTLE_MS) {
        wireless_devs_change(wls_devs, wls_devs, false);
    }
}

void wireless_send_key_report(const uint8_t *kb_data, const uint8_t *nkro_data, bool send_nkro) {
    if (MD_STATE_PAIRING == *md_getp_state()) {
        wireless_pending_clear();
        return;
    }

    if (*md_getp_state() == MD_STATE_CONNECTED && wls_pending_count == 0) {
        if (kb_data != NULL) {
            md_send_kb((uint8_t *)kb_data);
        } else {
            uint8_t empty_kb[MD_SND_CMD_KB_LEN] = {0};
            md_send_kb(empty_kb);
        }
        if (send_nkro) {
            if (nkro_data != NULL) {
                md_send_nkro((uint8_t *)nkro_data);
            } else {
                uint8_t empty_nkro[MD_SND_CMD_NKRO_LEN] = {0};
                md_send_nkro(empty_nkro);
            }
        }
        return;
    }

    if (wls_pending_count == 0) {
        wls_pending_first_time = sync_timer_read32();
    } else if (wls_pending_count >= WLS_PENDING_QUEUE_SIZE) {
        wls_pending_head = (wls_pending_head + 1) % WLS_PENDING_QUEUE_SIZE;
        wls_pending_count--;
    }

    wls_pending_report_t *slot = &wls_pending_queue[wls_pending_tail];
    if (kb_data != NULL) {
        memcpy(slot->kb, kb_data, MD_SND_CMD_KB_LEN);
    } else {
        memset(slot->kb, 0, MD_SND_CMD_KB_LEN);
    }
    if (send_nkro && nkro_data != NULL) {
        memcpy(slot->nkro, nkro_data, MD_SND_CMD_NKRO_LEN);
        slot->send_nkro = true;
    } else {
        memset(slot->nkro, 0, MD_SND_CMD_NKRO_LEN);
        slot->send_nkro = send_nkro;
    }

    wls_pending_tail = (wls_pending_tail + 1) % WLS_PENDING_QUEUE_SIZE;
    wls_pending_count++;

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_request_reconnect();
    }
}

void wireless_send_keyboard(report_keyboard_t *report) __attribute__((weak));
void wireless_send_keyboard(report_keyboard_t *report) {
    uint8_t wls_report_kb[MD_SND_CMD_KB_LEN] = {0};

    _Static_assert((MD_SND_CMD_KB_LEN) - (WLS_KEYBOARD_REPORT_KEYS) >= 2, "WLS_KEYBOARD_REPORT_KEYS cannot be greater than MD_SND_CMD_KB_LEN - 2.");

    if (report != NULL) {
        memcpy(wls_report_kb, (uint8_t *)&report->mods, WLS_KEYBOARD_REPORT_KEYS + 2);
    }

    wireless_send_key_report(wls_report_kb, NULL, false);
}

void wireless_send_nkro(report_nkro_t *report) __attribute__((weak));
void wireless_send_nkro(report_nkro_t *report) {
    static report_keyboard_t temp_report_keyboard = {0};
    uint8_t wls_report_nkro[MD_SND_CMD_NKRO_LEN]  = {0};

    if (MD_STATE_PAIRING == *md_getp_state()) {
        wireless_pending_clear();
        return;
    }

#ifdef NKRO_ENABLE
    if (report != NULL) {
        report_nkro_t temp_report_nkro = *report;
        uint8_t key_count              = 0;

        temp_report_keyboard.mods = temp_report_nkro.mods;
        for (uint8_t i = 0; i < NKRO_REPORT_BITS; i++) {
            key_count += __builtin_popcount(temp_report_nkro.bits[i]);
        }

        // find key up and del it.
        uint8_t nkro_keys = key_count;
        for (uint8_t i = 0; i < WLS_KEYBOARD_REPORT_KEYS && temp_report_keyboard.keys[i]; i++) {
            report_nkro_t found_report_nkro;
            uint8_t usageid = 0x00;
            uint8_t n;

            found_report_nkro = temp_report_nkro;

            for (uint8_t c = 0; c < nkro_keys; c++) {
                for (n = 0; n < NKRO_REPORT_BITS && !found_report_nkro.bits[n]; n++) {}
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

        /*
         * Use NKRO for sending when more than 6 keys are pressed
         * to solve the issue of the lack of a protocol flag in wireless mode.
         */

        temp_report_nkro = *report;

        for (uint8_t i = 0; i < key_count; i++) {
            uint8_t usageid;
            uint8_t idx, n = 0;

            for (n = 0; n < NKRO_REPORT_BITS && !temp_report_nkro.bits[n]; n++) {}
            usageid = (n << 3) | biton(temp_report_nkro.bits[n]);
            del_key_bit(&temp_report_nkro, usageid);

            for (idx = 0; idx < WLS_KEYBOARD_REPORT_KEYS; idx++) {
                if (temp_report_keyboard.keys[idx] == usageid) {
                    break;
                }
                if (temp_report_keyboard.keys[idx] == 0x00) {
                    temp_report_keyboard.keys[idx] = usageid;
                    break;
                }
            }

            if (idx == WLS_KEYBOARD_REPORT_KEYS && (usageid < (MD_SND_CMD_NKRO_LEN * 8))) {
                wls_report_nkro[usageid / 8] |= 0x01 << (usageid % 8);
            }
        }
    } else {
        memset(&temp_report_keyboard, 0, sizeof(temp_report_keyboard));
    }
#endif

    uint8_t wls_report_kb[MD_SND_CMD_KB_LEN] = {0};
    _Static_assert((MD_SND_CMD_KB_LEN) - (WLS_KEYBOARD_REPORT_KEYS) >= 2, "WLS_KEYBOARD_REPORT_KEYS cannot be greater than MD_SND_CMD_KB_LEN - 2.");
    memcpy(wls_report_kb, (uint8_t *)&temp_report_keyboard.mods, WLS_KEYBOARD_REPORT_KEYS + 2);

    wireless_send_key_report(wls_report_kb, wls_report_nkro, true);
}

void wireless_send_mouse(report_mouse_t *report) __attribute__((weak));
void wireless_send_mouse(report_mouse_t *report) {

    if(MD_STATE_PAIRING == *md_getp_state()){
        return;
    }

    typedef struct {
        uint8_t buttons;
        int8_t x;
        int8_t y;
        int8_t v;
        int8_t h;
    } __attribute__((packed)) wls_report_mouse_t;

    wls_report_mouse_t wls_report_mouse = {0};

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_request_reconnect();
        return;
    }

    if (report != NULL) {
        wls_report_mouse.buttons = report->buttons;
        wls_report_mouse.x       = report->x;
        wls_report_mouse.y       = report->y;
        wls_report_mouse.v       = report->v;
        wls_report_mouse.h       = report->h;
    }

    md_send_mouse((uint8_t *)&wls_report_mouse);
}

void wireless_send_extra(report_extra_t *report) __attribute__((weak));
void wireless_send_extra(report_extra_t *report) {
    if(MD_STATE_PAIRING == *md_getp_state()){
        return;
    }

    uint16_t usage = 0;

    if (*md_getp_state() != MD_STATE_CONNECTED) {
        wireless_request_reconnect();
        return;
    }

    if (report != NULL) {
        usage = report->usage;

        switch (usage) {
            case 0x81:
            case 0x82:
            case 0x83: { // system usage
                usage = 0x01 << (usage - 0x81);
                md_send_system((uint8_t *)&usage);
            } break;
            default: {
                md_send_consumer((uint8_t *)&usage);
            } break;
        }
    }
}

void wireless_devs_change_user(uint8_t old_devs, uint8_t new_devs, bool reset) __attribute__((weak));
void wireless_devs_change_user(uint8_t old_devs, uint8_t new_devs, bool reset) {}

void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) __attribute__((weak));
void wireless_devs_change_kb(uint8_t old_devs, uint8_t new_devs, bool reset) {}

void wireless_devs_change(uint8_t old_devs, uint8_t new_devs, bool reset) {
    bool changed = (old_devs == DEVS_USB) ? (new_devs != DEVS_USB) : (new_devs == DEVS_USB);

    if (changed) {
        set_transport((new_devs != DEVS_USB) ? TRANSPORT_WLS : TRANSPORT_USB);
    }

    if ((wls_devs != new_devs) || reset) {
        *md_getp_state()     = MD_STATE_DISCONNECTED;
        *md_getp_indicator() = 0;
        wireless_pending_clear();
    }

    wls_devs = new_devs;
    if (new_devs != DEVS_USB) {
        wls_reconnect_timer = sync_timer_read32();
    }
    last_matrix_activity_trigger();

    md_devs_change(new_devs, reset);
    wireless_devs_change_kb(old_devs, new_devs, reset);
    wireless_devs_change_user(old_devs, new_devs, reset);
}

uint8_t wireless_get_current_devs(void) {
    return wls_devs;
}

void protocol_keyboard_task(void) {
    if (get_transport() == TRANSPORT_WLS && host_get_driver() != &wireless_driver) {
        wls_transport_enable(true);
    }

    if (wls_wake_key_pending) {
        wls_wake_key_pending = false;
        matrix_scan();
        if ((matrix_get_row(wls_wake_key_row) & ((matrix_row_t)1 << wls_wake_key_col)) == 0) {
            uint16_t keycode = keymap_key_to_keycode(get_highest_layer(default_layer_state), (keypos_t){.col = wls_wake_key_col, .row = wls_wake_key_row});
            if (keycode != KC_NO && keycode != KC_TRNS && keycode != QK_BOOT && keycode != EE_CLR) {
                action_exec(MAKE_KEYEVENT(wls_wake_key_row, wls_wake_key_col, true));
                action_exec(MAKE_KEYEVENT(wls_wake_key_row, wls_wake_key_col, false));
            }
        }
    }

    keyboard_task();
}

void wireless_pre_task(void) __attribute__((weak));
void wireless_pre_task(void) {}

void wireless_post_task(void) __attribute__((weak));
void wireless_post_task(void) {}

void wireless_task(void) {

    wireless_pre_task();
    lpwr_task();
    md_main_task();

    if (*md_getp_state() == MD_STATE_PAIRING || *md_getp_state() == MD_STATE_REJECT) {
        wireless_pending_clear();
    } else if (wls_pending_count > 0) {
        if (get_transport() != TRANSPORT_WLS || sync_timer_elapsed32(wls_pending_first_time) > WLS_PENDING_TIMEOUT_MS) {
            wireless_pending_clear();
        } else if (*md_getp_state() == MD_STATE_CONNECTED && !smsg_is_busy()) {
            wls_pending_report_t *entry = &wls_pending_queue[wls_pending_head];
            md_send_kb(entry->kb);
            if (entry->send_nkro) {
                md_send_nkro(entry->nkro);
            }
            wls_pending_head = (wls_pending_head + 1) % WLS_PENDING_QUEUE_SIZE;
            wls_pending_count--;
            wls_pending_first_time = (wls_pending_count == 0) ? 0 : sync_timer_read32();
        }
    }

    wireless_post_task();

    /* usb_remote_wakeup() should be invoked last so that we have chance
     * to switch to wireless after start-up when usb is not connected
     */
    if (get_transport() == TRANSPORT_USB) {
        usb_remote_wakeup();
    } else if (lpwr_get_state() == LPWR_NORMAL) {
        static uint32_t inqtimer = 0x00;

        if (sync_timer_elapsed32(inqtimer) >= (WLS_INQUIRY_BAT_TIME)) {
            if (md_inquire_bat()) {
                inqtimer = sync_timer_read32();
            }
        }
    }
}

void wireless_housekeeping_task_kb(void) __attribute__((weak));
void wireless_housekeeping_task_kb(void) {}

void housekeeping_task_kb(void) {
    wireless_task();
    housekeeping_task_usb_suspend();
    wireless_housekeeping_task_kb();
}
