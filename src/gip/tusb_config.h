// SPDX-License-Identifier: MIT
#pragma once

// One application driver, no HID, CDC, UAC, generic vendor FIFO or USB host.
#define BOARD_TUD_RHPORT       0
#define CFG_TUD_ENABLED        1
#define CFG_TUD_MAX_SPEED      OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE 64
#define CFG_TUD_INTERFACE_MAX  1
