// Copyright 2024 Su (@isuua)
// Copyright 2025 emolitor (github.com/emolitor)
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "transport.h"
#include "lowpower.h"
#include "module.h"

#define WAKE_KEY_MAGIC      0x5A5A0000UL
#define WAKE_KEY_MAGIC_MASK 0xFFFF0000UL

void wireless_init(void);
void wireless_devs_change(uint8_t old_devs, uint8_t new_devs, bool reset);
uint8_t wireless_get_current_devs(void);
void wireless_pre_task(void);
void wireless_post_task(void);
void wireless_send_key_report(const uint8_t *kb_data, const uint8_t *nkro_data, bool send_nkro);
void wireless_pending_clear(void);
void wireless_register_wakeup_key(uint8_t row, uint8_t col);

// USB suspend handling (retarget_suspend.c)
void housekeeping_task_usb_suspend(void);
