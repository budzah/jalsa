/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Budzah */
/* JALSA: a Khaleeji performance firmware for the M-VAVE FM-1. This header is the app's half of the
 * contract with the platform (base/device/unity.c, base/host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "JALSA"
/* mixed into the chip's number to make the USB serial (fm1.toml usb_serial): JALSA on an FM-1 is not the device that another
 * firmware on the same FM-1 was, so a computer asks its name afresh. 12 bytes, never to be changed */
#define FM1B_USB_SERIAL_MIX "226B52EE17199F0D551F5A74"
#define APP_SPLASH_RGB RGB(228, 71, 43)
#define APP_BLOCK 128u                   /* frames per audio block: 2.9 ms, to keep key to sound under 10 ms */
#define APP_TICK                         /* 1 kHz: the clock out, each tick at its moment */
#define APP_TOUCH                        /* velocity and pressure where the keys give them; nothing depends on it */
#define APP_CANVAS_PX (240u * 108u)      /* the largest band drawn at once: the window */

/* the store: JALSA's setups, the panel calibration (the platform's), and what belongs to the instrument and not to a
 * setup (the language, the player's own patterns); and their flash offsets. A new object goes last: its number is written in its record. */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_PREFS, OBJ_STEPS, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDA000u, 0xD8000u}

/* the contract: the platform calls these */
void app_init(void);                     /* boot: the engine, then the saved settings (or defaults) */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* audio interrupt: n stereo frames, 24-bit */
void app_tick(void);                     /* the timer's interrupt, 1 kHz */
void app_panic(void);                    /* silence now (before an update rewrites the flash) */
void app_ui_init(void);                  /* the first screen, after the splash */
void app_frame(void);                    /* the UI: input and a redraw, about 60 times a second */
void app_input_only(void);               /* between frames: input only */
void app_say(const char *a, const char *b);   /* a short message to a screen reader */
#define APP_SPLASH
void app_splash(void);                   /* the power-on card, in place of the platform's name on paper */

/* the host simulator's checks (base/host/plat_host.c "expect"): see app_expect in app.c for the names */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
