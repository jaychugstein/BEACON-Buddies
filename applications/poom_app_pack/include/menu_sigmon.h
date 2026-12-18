// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Jay Chugstein

#ifndef MENU_SIGMON_H
#define MENU_SIGMON_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Opens BEACON BUDDIES, the signal-catching monster game.
 *
 * The POOM listens (never transmits, connects or probes) for Wi-Fi, Bluetooth LE and Zigbee/Thread,
 * and every gadget it hears is a creature to track down and catch. Holding the POOM still matters
 * (it reads the motion chip). Progress is saved in the POOM's flash (NVS): only counts, nicknames and
 * salted hashes of devices already caught, never addresses or network names.
 */
void menu_sigmon_show(void);

#ifdef __cplusplus
}
#endif

#endif /* MENU_SIGMON_H */
