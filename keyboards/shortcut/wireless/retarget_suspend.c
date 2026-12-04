// Copyright 2023 JoyLee (@itarze)
// Copyright 2025 emolitor (github.com/emolitor)
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef NO_USB_STARTUP_CHECK

#include <ch.h>
#include <hal.h>

#include "usb_main.h"

/* TMK includes */
#include "action_util.h"
#include "mousekey.h"
#include "print.h"

#include "suspend.h"
#include "wait.h"

#include "quantum.h"
#include "wireless.h"

static inline usbstate_t usb_driver_state(void) {
    return *(volatile const usbstate_t *)&USB_DRIVER.state;
}

void housekeeping_task_usb_suspend(void) {

    if (wireless_get_current_devs() == DEVS_USB) {
        if ((usb_driver_state() == USB_SUSPENDED) && (USB_DRIVER.saved_state == USB_ACTIVE)) {
            print("[s]");
            while (usb_driver_state() == USB_SUSPENDED) {
                /* Do this in the suspended state */
                suspend_power_down(); // on AVR this deep sleeps for 15ms
                /* Remote wakeup */
                if (suspend_wakeup_condition()) {
                    usbWakeupHost(&USB_DRIVER);
                    if (USB_DRIVER.status & 2U) {
                        for (uint8_t i = 0; i < 20 && usb_driver_state() == USB_SUSPENDED; i++) {
                            wait_ms(5);
                        }
                        if (usb_driver_state() == USB_SUSPENDED) {
                            restart_usb_driver(&USB_DRIVER);
                        }
                    } else {
                        restart_usb_driver(&USB_DRIVER);
                    }
                }
            }
            /* Woken up */
            // variables has been already cleared by the wakeup hook
            send_keyboard_report();
#ifdef MOUSEKEY_ENABLE
            mousekey_send();
#endif /* MOUSEKEY_ENABLE */
        }
    }
}
#endif
