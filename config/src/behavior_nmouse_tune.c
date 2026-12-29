/*
 * Copyright (c) 2026 hrhmshdm
 * SPDX-License-Identifier: MIT
 *
 * Behavior to adjust or reset N-Mouse runtime rotation & speed settings
 * (exposes zero-param Studio-compatible behaviors with display-name).
 */

#define DT_DRV_COMPAT zmk_behavior_nmouse_tune

#include <zephyr/device.h>
#include <zephyr/logging/log.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include "nmouse_tuning.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

struct behavior_nmouse_tune_config {
    uint8_t action;
};

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
static const struct behavior_parameter_metadata empty_metadata = {
    .sets_len = 0,
    .sets = NULL,
};
#endif

static int on_keymap_binding_pressed(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    ARG_UNUSED(event);

    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (dev == NULL) {
        return -ENODEV;
    }

    const struct behavior_nmouse_tune_config *cfg = dev->config;
    nmouse_tuning_apply_action(cfg->action);

    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_keymap_binding_released(struct zmk_behavior_binding *binding,
                                      struct zmk_behavior_binding_event event) {
    ARG_UNUSED(binding);
    ARG_UNUSED(event);
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_nmouse_tune_driver_api = {
    .binding_pressed = on_keymap_binding_pressed,
    .binding_released = on_keymap_binding_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &empty_metadata,
#endif
};

#define NMOUSE_TUNE_INST(n)                                                                        \
    static const struct behavior_nmouse_tune_config behavior_nmouse_tune_config_##n = {            \
        .action = DT_INST_PROP(n, action),                                                         \
    };                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, &behavior_nmouse_tune_config_##n, POST_KERNEL,    \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,                                   \
                            &behavior_nmouse_tune_driver_api);

DT_INST_FOREACH_STATUS_OKAY(NMOUSE_TUNE_INST)
