/*
 * Copyright (c) 2026 hrhmshdm
 * SPDX-License-Identifier: MIT
 *
 * Runtime sensor rotation & pointer speed scaling input processor
 * with Q10 fixed-point arithmetic, remainder tracking, and Zephyr Settings persistence.
 */

#define DT_DRV_COMPAT zmk_input_processor_nmouse_tuning

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/util.h>

#include <drivers/input_processor.h>

#include "nmouse_tuning.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define NMOUSE_ROT_MIN_DEG (-30)
#define NMOUSE_ROT_MAX_DEG (30)
#define NMOUSE_ROT_STEP_DEG (2)

#define NMOUSE_SPEED_DEFAULT_IDX 2
#define NMOUSE_MAX_LISTENERS 4

/* Q10 (1024 = 1.0x) pointer speed presets: 0.6x, 0.8x, 1.0x, 1.25x, 1.5x, 2.0x */
static const int32_t speed_table_q10[] = {
    614,
    819,
    1024,
    1280,
    1536,
    2048,
};

#define NMOUSE_SPEED_COUNT ((uint8_t)ARRAY_SIZE(speed_table_q10))

/* Q10 cos/sin lookup table for 0..30 deg in 2-deg steps */
static const int32_t cos_table_q10[16] = {
    1024, 1023, 1022, 1018, 1014, 1008, 1002, 994,
    984,  974,  962,  949,  935,  920,  904,  887,
};

static const int32_t sin_table_q10[16] = {
    0,   36,  71,  107, 143, 178, 213, 248,
    282, 316, 350, 384, 417, 449, 481, 512,
};

struct nmouse_tuning_cfg {
    int8_t rot_deg;
    uint8_t speed_idx;
};

static struct nmouse_tuning_cfg tuning_cfg = {
    .rot_deg = 0,
    .speed_idx = NMOUSE_SPEED_DEFAULT_IDX,
};

static uint32_t tuning_gen = 0;

struct nmouse_tuning_listener_state {
    int32_t pending_x;
    int32_t pending_y;
    int32_t rem_x;
    int32_t rem_y;
    uint32_t seen_gen;
    uint8_t bypass_events;
};

struct nmouse_tuning_data {
    struct nmouse_tuning_listener_state listeners[NMOUSE_MAX_LISTENERS];
};

static void sanitize_tuning_cfg(void) {
    if (tuning_cfg.rot_deg < NMOUSE_ROT_MIN_DEG) {
        tuning_cfg.rot_deg = NMOUSE_ROT_MIN_DEG;
    } else if (tuning_cfg.rot_deg > NMOUSE_ROT_MAX_DEG) {
        tuning_cfg.rot_deg = NMOUSE_ROT_MAX_DEG;
    }
    /* Align to 2-degree table step */
    tuning_cfg.rot_deg = (int8_t)((tuning_cfg.rot_deg / NMOUSE_ROT_STEP_DEG) * NMOUSE_ROT_STEP_DEG);

    if (tuning_cfg.speed_idx >= NMOUSE_SPEED_COUNT) {
        tuning_cfg.speed_idx = NMOUSE_SPEED_DEFAULT_IDX;
    }
}

#if IS_ENABLED(CONFIG_SETTINGS)
static void tuning_save_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    int rc = settings_save_one("nmouse_tune/cfg", &tuning_cfg, sizeof(tuning_cfg));
    if (rc < 0) {
        LOG_ERR("Failed to save nmouse tuning (%d)", rc);
    }
}

static K_WORK_DELAYABLE_DEFINE(tuning_save_work, tuning_save_work_cb);

static void tuning_schedule_save(void) {
    k_work_reschedule(&tuning_save_work, K_MSEC(200));
}

static int tuning_settings_set(const char *name, size_t len, settings_read_cb read_cb,
                               void *cb_arg) {
    const char *next;
    if (settings_name_steq(name, "cfg", &next) && !next) {
        if (len != sizeof(tuning_cfg)) {
            return -EINVAL;
        }
        int rc = read_cb(cb_arg, &tuning_cfg, sizeof(tuning_cfg));
        if (rc >= 0) {
            sanitize_tuning_cfg();
            tuning_gen++;
            LOG_INF("Loaded nmouse tuning: rot=%d deg, speed_idx=%u", tuning_cfg.rot_deg,
                    tuning_cfg.speed_idx);
            return 0;
        }
        return rc;
    }
    return -ENOENT;
}

SETTINGS_STATIC_HANDLER_DEFINE(nmouse_tune, "nmouse_tune", NULL, tuning_settings_set, NULL, NULL);
#else
static void tuning_schedule_save(void) {}
#endif

void nmouse_tuning_apply_action(uint8_t action) {
    switch (action) {
    case NMOUSE_TUNE_ROT_CCW:
        if (tuning_cfg.rot_deg > NMOUSE_ROT_MIN_DEG) {
            tuning_cfg.rot_deg -= NMOUSE_ROT_STEP_DEG;
        }
        break;
    case NMOUSE_TUNE_ROT_CW:
        if (tuning_cfg.rot_deg < NMOUSE_ROT_MAX_DEG) {
            tuning_cfg.rot_deg += NMOUSE_ROT_STEP_DEG;
        }
        break;
    case NMOUSE_TUNE_SPEED_DOWN:
        if (tuning_cfg.speed_idx > 0) {
            tuning_cfg.speed_idx--;
        }
        break;
    case NMOUSE_TUNE_SPEED_UP:
        if (tuning_cfg.speed_idx + 1 < NMOUSE_SPEED_COUNT) {
            tuning_cfg.speed_idx++;
        }
        break;
    case NMOUSE_TUNE_RESET:
        tuning_cfg.rot_deg = 0;
        tuning_cfg.speed_idx = NMOUSE_SPEED_DEFAULT_IDX;
        break;
    default:
        return;
    }

    sanitize_tuning_cfg();
    tuning_gen++;
    tuning_schedule_save();

    LOG_INF("Updated nmouse tuning: rot=%d deg, speed_idx=%u", tuning_cfg.rot_deg,
            tuning_cfg.speed_idx);
}

static int nmouse_tuning_handle_event(const struct device *dev, struct input_event *event,
                                      uint32_t param1, uint32_t param2,
                                      struct zmk_input_processor_state *state) {
    ARG_UNUSED(param2);

    if (event->type != INPUT_EV_REL ||
        (event->code != INPUT_REL_X && event->code != INPUT_REL_Y)) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    struct nmouse_tuning_data *data = dev->data;
    uint8_t lidx =
        (state != NULL && state->input_device_index < NMOUSE_MAX_LISTENERS) ? state->input_device_index
                                                                            : 0;
    struct nmouse_tuning_listener_state *st = &data->listeners[lidx];

    /* Let re-injected transformed X/Y events pass straight through */
    if (st->bypass_events > 0) {
        st->bypass_events--;
        return ZMK_INPUT_PROC_CONTINUE;
    }

    if (st->seen_gen != tuning_gen) {
        st->pending_x = 0;
        st->pending_y = 0;
        st->rem_x = 0;
        st->rem_y = 0;
        st->seen_gen = tuning_gen;
    }

    int8_t rot_deg = tuning_cfg.rot_deg;
    bool apply_scale = (param1 != 0);
    int32_t scale = apply_scale ? speed_table_q10[tuning_cfg.speed_idx] : 1024;

    /* Fast path: no rotation and 1.0x scale */
    if (rot_deg == 0 && scale == 1024) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    /* Scaling-only path: independent axes, no event re-injection needed */
    if (rot_deg == 0) {
        int32_t *rem = (event->code == INPUT_REL_X) ? &st->rem_x : &st->rem_y;
        int32_t acc = *rem + ((int32_t)event->value * scale);
        int32_t out = acc / 1024;
        *rem = acc % 1024;
        event->value = out;
        if (out == 0 && !event->sync) {
            return ZMK_INPUT_PROC_STOP;
        }
        return ZMK_INPUT_PROC_CONTINUE;
    }

    /* Rotation path: accumulate X and Y until sync, then rotate (+ optional scale) */
    if (event->code == INPUT_REL_X) {
        st->pending_x += event->value;
    } else {
        st->pending_y += event->value;
    }

    if (!event->sync) {
        return ZMK_INPUT_PROC_STOP;
    }

    int32_t x = st->pending_x;
    int32_t y = st->pending_y;
    st->pending_x = 0;
    st->pending_y = 0;

    int32_t abs_deg = (rot_deg >= 0) ? rot_deg : -rot_deg;
    int32_t tidx = abs_deg / NMOUSE_ROT_STEP_DEG;
    if (tidx >= (int32_t)ARRAY_SIZE(cos_table_q10)) {
        tidx = (int32_t)ARRAY_SIZE(cos_table_q10) - 1;
    }

    int32_t c = cos_table_q10[tidx];
    int32_t s = (rot_deg >= 0) ? sin_table_q10[tidx] : -sin_table_q10[tidx];

    int32_t rx_q10 = (x * c) - (y * s);
    int32_t ry_q10 = (x * s) + (y * c);

    if (scale != 1024) {
        rx_q10 = (rx_q10 * scale) / 1024;
        ry_q10 = (ry_q10 * scale) / 1024;
    }

    int32_t acc_x = st->rem_x + rx_q10;
    int32_t acc_y = st->rem_y + ry_q10;

    int32_t out_x = acc_x / 1024;
    int32_t out_y = acc_y / 1024;
    st->rem_x = acc_x % 1024;
    st->rem_y = acc_y % 1024;

    if (out_x == 0 && out_y == 0) {
        return ZMK_INPUT_PROC_STOP;
    }

    if (out_x != 0 && out_y == 0) {
        event->code = INPUT_REL_X;
        event->value = out_x;
        return ZMK_INPUT_PROC_CONTINUE;
    }

    if (out_x == 0 && out_y != 0) {
        event->code = INPUT_REL_Y;
        event->value = out_y;
        return ZMK_INPUT_PROC_CONTINUE;
    }

    /* Both axes non-zero: re-inject paired X (no sync) + Y (sync) with bypass guard */
    st->bypass_events += 2;
    int rc_x = input_report_rel(event->dev, INPUT_REL_X, out_x, false, K_NO_WAIT);
    if (rc_x < 0) {
        st->bypass_events = (st->bypass_events >= 2) ? (st->bypass_events - 2) : 0;
        event->code = INPUT_REL_Y;
        event->value = out_y;
        return ZMK_INPUT_PROC_CONTINUE;
    }

    int rc_y = input_report_rel(event->dev, INPUT_REL_Y, out_y, true, K_NO_WAIT);
    if (rc_y < 0) {
        st->bypass_events = (st->bypass_events >= 1) ? (st->bypass_events - 1) : 0;
        event->code = INPUT_REL_Y;
        event->value = out_y;
        return ZMK_INPUT_PROC_CONTINUE;
    }

    return ZMK_INPUT_PROC_STOP;
}

static const struct zmk_input_processor_driver_api nmouse_tuning_driver_api = {
    .handle_event = nmouse_tuning_handle_event,
};

#define NMOUSE_TUNING_INST(n)                                                                      \
    static struct nmouse_tuning_data nmouse_tuning_data_##n = {};                                  \
    DEVICE_DT_INST_DEFINE(n, NULL, NULL, &nmouse_tuning_data_##n, NULL, POST_KERNEL,               \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &nmouse_tuning_driver_api);

DT_INST_FOREACH_STATUS_OKAY(NMOUSE_TUNING_INST)
