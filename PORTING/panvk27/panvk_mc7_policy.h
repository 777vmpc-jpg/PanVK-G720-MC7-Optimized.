/* SPDX-License-Identifier: MIT
 *
 * MC7 PanVK27 G720: the hooks PanVK calls (panvk_mc7_policy.c, panvk_mc7_devinfo.c).
 */
#ifndef PANVK_MC7_POLICY_H
#define PANVK_MC7_POLICY_H

struct panvk_device;
struct panvk_physical_device;
void panvk_mc7_crowd_install(struct panvk_device *dev);

/* Applies the MC7 host profile once the host has set its title's paths. Called from
 * vkCreateInstance and vkCreateDevice: Peanuts Native loads the driver for its readiness check
 * before it sets DM_TEMP, so a load-time constructor alone misses the game. */
void panvk_mc7_policy_late(const char *when);

/* Appends one line to this run's MC7 log, if there is one. */
void panvk_mc7_policy_note(const char *line);

/* Writes the GPU facts that size PanVK's work (core mask, thread limits, texture features, BC
 * path) to the MC7 log, after a device was made. */
void panvk_mc7_policy_device(const struct panvk_physical_device *pdev,
                             const struct panvk_device *dev);

#endif
