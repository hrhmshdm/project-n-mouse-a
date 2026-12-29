/*
 * Copyright (c) 2026 hrhmshdm
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdint.h>

enum nmouse_tune_action {
    NMOUSE_TUNE_ROT_CCW = 0,
    NMOUSE_TUNE_ROT_CW = 1,
    NMOUSE_TUNE_SPEED_DOWN = 2,
    NMOUSE_TUNE_SPEED_UP = 3,
    NMOUSE_TUNE_RESET = 4,
};

void nmouse_tuning_apply_action(uint8_t action);
