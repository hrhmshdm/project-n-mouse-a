/*
 * Copyright (c) 2026 hrhmshdm
 * SPDX-License-Identifier: MIT
 *
 * Custom one-shot encoder mouse scroll behavior with:
 * - Single-tick reverse-glitch (chattering) suppression (all layers)
 * - Optional velocity-based scroll acceleration (Windows L1 only)
 * - Optional flick inertia scrolling with instant cancel on button press,
 *   layer change, BLE profile change, or reverse wheel brake (Windows L1 only)
 */

#define DT_DRV_COMPAT zmk_behavior_nmouse_scroll

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <drivers/behavior.h>
#include <dt-bindings/zmk/pointing.h>
#include <zmk/behavior.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/hid.h>
#include <zmk/keymap.h>
#include <zmk/sensors.h>
#include <zmk/virtual_key_position.h>

#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/events/ble_active_profile_changed.h>
#endif

#include "nmouse_tuning.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#ifndef ZMK_KEYMAP_SENSORS_LEN
#define ZMK_KEYMAP_SENSORS_LEN 4
#endif

#ifndef ZMK_KEYMAP_LAYERS_LEN
#define ZMK_KEYMAP_LAYERS_LEN 16
#endif

#define ACCEL_RESET_IDLE_MS      150
#define INERTIA_TRIGGER_MAX_MS   45
#define INERTIA_INIT_MIN_MS      20
#define INERTIA_MAX_STEPS        30

struct inertia_profile {
    uint16_t decay_pct;
    uint16_t add_ms;
    uint16_t stop_ms;
};

/* Levels 1..5 tuned for Windows default 3-lines-per-notch scroll */
static const struct inertia_profile inertia_profiles[NMOUSE_INERTIA_MAX] = {
    {.decay_pct = 145, .add_ms = 8, .stop_ms = 130}, /* 1: Light */
    {.decay_pct = 130, .add_ms = 5, .stop_ms = 160}, /* 2: Standard */
    {.decay_pct = 122, .add_ms = 4, .stop_ms = 190}, /* 3: Medium-Strong */
    {.decay_pct = 116, .add_ms = 3, .stop_ms = 220}, /* 4: Strong */
    {.decay_pct = 112, .add_ms = 2, .stop_ms = 260}, /* 5: Free-spin feel */
};

struct wheel_inertia_state {
    bool active;
    uint8_t layer;
    int8_t phys_dir;
    int16_t step_h;
    int16_t step_v;
    uint16_t interval_ms;
    uint8_t steps_left;
    uint8_t level;
};

static struct wheel_inertia_state g_inertia = {0};

static void inertia_work_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(g_inertia_work, inertia_work_cb);

static void send_scroll_oneshot(int16_t h, int16_t v) {
    zmk_hid_mouse_scroll_set(h, v);
    zmk_endpoint_send_mouse_report();

    zmk_hid_mouse_scroll_set(0, 0);
    zmk_endpoint_send_mouse_report();
}

static void inertia_cancel(void) {
    unsigned int key = irq_lock();
    g_inertia.active = false;
    g_inertia.steps_left = 0;
    irq_unlock(key);
    k_work_cancel_delayable(&g_inertia_work);
}

static void inertia_work_cb(struct k_work *work) {
    ARG_UNUSED(work);

    struct nmouse_tuning_cfg rt_cfg;
    nmouse_tuning_get(&rt_cfg);

    unsigned int key = irq_lock();
    if (!g_inertia.active || g_inertia.steps_left == 0 || rt_cfg.inertia_lvl == 0) {
        g_inertia.active = false;
        irq_unlock(key);
        return;
    }

    uint8_t layer = g_inertia.layer;
    int16_t sh = g_inertia.step_h;
    int16_t sv = g_inertia.step_v;
    uint8_t lvl = CLAMP(rt_cfg.inertia_lvl, 1, NMOUSE_INERTIA_MAX);
    const struct inertia_profile *prof = &inertia_profiles[lvl - 1];

    uint32_t next_ms = ((uint32_t)g_inertia.interval_ms * prof->decay_pct) / 100U + prof->add_ms;
    g_inertia.steps_left--;

    bool cont = (g_inertia.steps_left > 0 && next_ms <= prof->stop_ms);
    if (cont) {
        g_inertia.interval_ms = (uint16_t)next_ms;
    } else {
        g_inertia.active = false;
    }
    irq_unlock(key);

    /* Ensure the originating layer (L1) is still active and no higher nav/scroll layer is held */
    if (!zmk_keymap_layer_active(layer) || zmk_keymap_highest_layer_active() != layer) {
        inertia_cancel();
        return;
    }

    send_scroll_oneshot(sh, sv);

    if (cont) {
        k_work_reschedule(&g_inertia_work, K_MSEC(next_ms));
    }
}

static int inertia_cancel_event_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos_ev = as_zmk_position_state_changed(eh);
    if (pos_ev != NULL) {
        /* Cancel immediately on any button/key press (prevents Ctrl+scroll zoom accidents) */
        if (pos_ev->state && g_inertia.active) {
            inertia_cancel();
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

    if (as_zmk_layer_state_changed(eh) != NULL) {
        if (g_inertia.active) {
            inertia_cancel();
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

#if IS_ENABLED(CONFIG_ZMK_BLE)
    if (as_zmk_ble_active_profile_changed(eh) != NULL) {
        if (g_inertia.active) {
            inertia_cancel();
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(nmouse_wheel_inertia_cancel, inertia_cancel_event_listener);
ZMK_SUBSCRIPTION(nmouse_wheel_inertia_cancel, zmk_position_state_changed);
ZMK_SUBSCRIPTION(nmouse_wheel_inertia_cancel, zmk_layer_state_changed);
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(nmouse_wheel_inertia_cancel, zmk_ble_active_profile_changed);
#endif

struct behavior_nmouse_scroll_config {
    int32_t reverse_filter_ms;
    bool accel_enabled;
    int32_t accel_mid_ms;
    int32_t accel_fast_ms;
    int32_t accel_mid_mult;
    int32_t accel_fast_mult;
};

struct nmouse_scroll_state {
    int64_t last_tick_ms;
    int8_t last_dir;
    uint8_t accel_streak;
    bool has_last_tick;
    bool reverse_suppressed;
};

struct behavior_nmouse_scroll_data {
    int64_t remainder_udeg[ZMK_KEYMAP_SENSORS_LEN][ZMK_KEYMAP_LAYERS_LEN];
    int32_t triggers[ZMK_KEYMAP_SENSORS_LEN][ZMK_KEYMAP_LAYERS_LEN];
    struct nmouse_scroll_state state[ZMK_KEYMAP_SENSORS_LEN];
};

static int behavior_nmouse_scroll_accept_data(
    struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event,
    const struct zmk_sensor_config *sensor_config, size_t channel_data_size,
    const struct zmk_sensor_channel_data *channel_data) {
    if (channel_data_size == 0 || channel_data == NULL) {
        return -EINVAL;
    }

    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (dev == NULL) {
        return -ENODEV;
    }

    int sensor_index = ZMK_SENSOR_POSITION_FROM_VIRTUAL_KEY_POSITION(event.position);
    if (sensor_index < 0 || sensor_index >= ZMK_KEYMAP_SENSORS_LEN ||
        event.layer >= ZMK_KEYMAP_LAYERS_LEN) {
        return -EINVAL;
    }

    struct behavior_nmouse_scroll_data *data = dev->data;
    const struct sensor_value value = channel_data[0].value;
    int64_t delta_udeg = (int64_t)value.val1 * 1000000LL + (int64_t)value.val2;

    int64_t *rem = &data->remainder_udeg[sensor_index][event.layer];
    if ((delta_udeg > 0 && *rem < 0) || (delta_udeg < 0 && *rem > 0)) {
        *rem = 0;
    }

    *rem += delta_udeg;

    int32_t tpr = (sensor_config != NULL && sensor_config->triggers_per_rotation > 0)
                      ? sensor_config->triggers_per_rotation
                      : 24;
    int64_t trigger_udeg = 360000000LL / tpr;
    if (trigger_udeg <= 0) {
        trigger_udeg = 15000000LL;
    }

    int32_t triggers = (int32_t)(*rem / trigger_udeg);
    *rem %= trigger_udeg;
    data->triggers[sensor_index][event.layer] = triggers;

    return 0;
}

static int behavior_nmouse_scroll_process(struct zmk_behavior_binding *binding,
                                          struct zmk_behavior_binding_event event,
                                          enum behavior_sensor_binding_process_mode mode) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (dev == NULL) {
        return -ENODEV;
    }

    int sensor_index = ZMK_SENSOR_POSITION_FROM_VIRTUAL_KEY_POSITION(event.position);
    if (sensor_index < 0 || sensor_index >= ZMK_KEYMAP_SENSORS_LEN ||
        event.layer >= ZMK_KEYMAP_LAYERS_LEN) {
        return -EINVAL;
    }

    const struct behavior_nmouse_scroll_config *cfg = dev->config;
    struct behavior_nmouse_scroll_data *data = dev->data;

    int32_t triggers = data->triggers[sensor_index][event.layer];
    data->triggers[sensor_index][event.layer] = 0;

    if (mode != BEHAVIOR_SENSOR_BINDING_PROCESS_MODE_TRIGGER || triggers == 0) {
        return ZMK_BEHAVIOR_TRANSPARENT;
    }

    struct nmouse_scroll_state *st = &data->state[sensor_index];
    int8_t dir = (triggers > 0) ? 1 : -1;
    int32_t abs_trig = (triggers > 0) ? triggers : -triggers;

    /* If inertia is coasting and user nudges opposite direction, brake cleanly to a halt */
    if (g_inertia.active && dir != g_inertia.phys_dir) {
        inertia_cancel();
        st->last_dir = 0;
        st->accel_streak = 0;
        st->reverse_suppressed = false;
        st->has_last_tick = false;
        return ZMK_BEHAVIOR_OPAQUE;
    }

    int64_t now = k_uptime_get();
    int64_t dt = st->has_last_tick ? (now - st->last_tick_ms) : INT64_MAX;
    if (dt < 0) {
        dt = 0;
    }

    struct nmouse_tuning_cfg rt_cfg;
    nmouse_tuning_get(&rt_cfg);
    int32_t reverse_filter_ms = (int32_t)rt_cfg.rev_filter_ms;

    /*
     * Single-tick reverse-glitch suppression:
     * Ignore at most one single reverse tick arriving within reverse_filter_ms
     * of the last accepted tick without updating last_dir/last_tick_ms, so a
     * deliberate fast reversal is accepted immediately on the 2nd tick.
     */
    if (reverse_filter_ms > 0 && st->last_dir != 0 && dir != st->last_dir &&
        dt <= reverse_filter_ms && !st->reverse_suppressed && abs_trig == 1) {
        st->reverse_suppressed = true;
        LOG_DBG("Suppressed reverse glitch (dt=%lld ms)", (long long)dt);
        return ZMK_BEHAVIOR_OPAQUE;
    }

    st->reverse_suppressed = false;

    if (dir != st->last_dir || !st->has_last_tick || dt > ACCEL_RESET_IDLE_MS) {
        st->accel_streak = 1;
        if (g_inertia.active) {
            inertia_cancel();
        }
    } else if (st->accel_streak < UINT8_MAX) {
        st->accel_streak++;
    }

    st->last_dir = dir;
    st->last_tick_ms = now;
    st->has_last_tick = true;

    int64_t eff_dt = dt / abs_trig;
    int32_t mult = 1;
    if (cfg->accel_enabled && rt_cfg.accel_en && st->accel_streak >= 2) {
        if (st->accel_streak >= 3 && eff_dt <= cfg->accel_fast_ms) {
            mult = (int32_t)rt_cfg.accel_fast;
        } else if (eff_dt <= cfg->accel_mid_ms) {
            mult = (int32_t)rt_cfg.accel_mid;
        }
    }

    uint32_t param = (triggers > 0) ? binding->param1 : binding->param2;
    int16_t raw_h = MOVE_X_DECODE(param);
    int16_t raw_v = MOVE_Y_DECODE(param);

#if IS_ENABLED(CONFIG_ZMK_POINTING_SMOOTH_SCROLLING)
    const int32_t step = 16;
    const int32_t max_val = 32767;
#else
    const int32_t step = 1;
    const int32_t max_val = 127;
#endif

    int32_t h_dir = (raw_h > 0) ? 1 : ((raw_h < 0) ? -1 : 0);
    int32_t v_dir = (raw_v > 0) ? 1 : ((raw_v < 0) ? -1 : 0);

    int32_t out_h = CLAMP(h_dir * step * mult * abs_trig, -max_val, max_val);
    int32_t out_v = CLAMP(v_dir * step * mult * abs_trig, -max_val, max_val);

    send_scroll_oneshot((int16_t)out_h, (int16_t)out_v);

    /* Arm or refresh Windows L1 flick inertia on fast consecutive ticks */
    if (cfg->accel_enabled && rt_cfg.inertia_lvl > 0 && st->accel_streak >= 3 &&
        eff_dt <= INERTIA_TRIGGER_MAX_MS) {
        uint8_t lvl = CLAMP(rt_cfg.inertia_lvl, 1, NMOUSE_INERTIA_MAX);
        const struct inertia_profile *prof = &inertia_profiles[lvl - 1];
        uint16_t base_ms = (uint16_t)CLAMP(eff_dt, INERTIA_INIT_MIN_MS, INERTIA_TRIGGER_MAX_MS);
        uint16_t first_delay =
            (uint16_t)(((uint32_t)base_ms * prof->decay_pct) / 100U + prof->add_ms);

        unsigned int key = irq_lock();
        g_inertia.active = true;
        g_inertia.layer = event.layer;
        g_inertia.phys_dir = dir;
        g_inertia.step_h = (int16_t)(h_dir * step);
        g_inertia.step_v = (int16_t)(v_dir * step);
        g_inertia.interval_ms = first_delay;
        g_inertia.steps_left = INERTIA_MAX_STEPS;
        g_inertia.level = lvl;
        irq_unlock(key);

        k_work_reschedule(&g_inertia_work, K_MSEC(first_delay));
    } else if (!cfg->accel_enabled && g_inertia.active) {
        inertia_cancel();
    }

    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_nmouse_scroll_driver_api = {
    .sensor_binding_accept_data = behavior_nmouse_scroll_accept_data,
    .sensor_binding_process = behavior_nmouse_scroll_process,
};

#define NMOUSE_SCROLL_INST(n)                                                                      \
    static const struct behavior_nmouse_scroll_config behavior_nmouse_scroll_config_##n = {        \
        .reverse_filter_ms = DT_INST_PROP(n, reverse_filter_ms),                                   \
        .accel_enabled = DT_INST_PROP(n, accel_enabled),                                           \
        .accel_mid_ms = DT_INST_PROP(n, accel_mid_ms),                                             \
        .accel_fast_ms = DT_INST_PROP(n, accel_fast_ms),                                           \
        .accel_mid_mult = DT_INST_PROP(n, accel_mid_mult),                                         \
        .accel_fast_mult = DT_INST_PROP(n, accel_fast_mult),                                       \
    };                                                                                             \
    static struct behavior_nmouse_scroll_data behavior_nmouse_scroll_data_##n = {};                \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, &behavior_nmouse_scroll_data_##n,                       \
                            &behavior_nmouse_scroll_config_##n, POST_KERNEL,                       \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,                                   \
                            &behavior_nmouse_scroll_driver_api);

DT_INST_FOREACH_STATUS_OKAY(NMOUSE_SCROLL_INST)
