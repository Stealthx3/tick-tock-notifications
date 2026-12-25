// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// notifications-dpms: turns one output of a nested KWin off or on through
// KWin's org_kde_kwin_dpms (the protocol PowerDevil and kscreen-doctor use),
// for the end-to-end tests only. kscreen-doctor's --dpms-excluded matches
// the model name, which KWin's virtual outputs do not have, so it cannot
// leave one of them on.
//
// Usage: notifications-dpms OUTPUT on|off   (OUTPUT: a wl_output name, "Virtual-1")

#include "wayland-dpms-client-protocol.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-client.h>

#define MAX_OUTPUTS 8

static struct org_kde_kwin_dpms_manager *manager;
static struct wl_output *outputs[MAX_OUTPUTS];
static char *names[MAX_OUTPUTS];
static int count;

static void outputGeometry(void *data, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph, int32_t sub, const char *make, const char *model,
                           int32_t transform)
{
    (void)data, (void)o, (void)x, (void)y, (void)pw, (void)ph, (void)sub, (void)make, (void)model, (void)transform;
}
static void outputMode(void *data, struct wl_output *o, uint32_t flags, int32_t w, int32_t h, int32_t refresh)
{
    (void)data, (void)o, (void)flags, (void)w, (void)h, (void)refresh;
}
static void outputDone(void *data, struct wl_output *o)
{
    (void)data, (void)o;
}
static void outputScale(void *data, struct wl_output *o, int32_t factor)
{
    (void)data, (void)o, (void)factor;
}
static void outputName(void *data, struct wl_output *o, const char *name)
{
    (void)o;
    names[(intptr_t)data] = strdup(name);
}
static void outputDescription(void *data, struct wl_output *o, const char *description)
{
    (void)data, (void)o, (void)description;
}
static const struct wl_output_listener outputListener = {outputGeometry, outputMode, outputDone, outputScale, outputName, outputDescription};

static void global(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    (void)data;
    if (strcmp(interface, org_kde_kwin_dpms_manager_interface.name) == 0) {
        manager = wl_registry_bind(registry, name, &org_kde_kwin_dpms_manager_interface, 1);
    } else if (strcmp(interface, wl_output_interface.name) == 0 && version >= 4 && count < MAX_OUTPUTS) {
        outputs[count] = wl_registry_bind(registry, name, &wl_output_interface, 4);
        wl_output_add_listener(outputs[count], &outputListener, (void *)(intptr_t)count);
        count++;
    }
}
static void globalRemove(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data, (void)registry, (void)name;
}
static const struct wl_registry_listener registryListener = {global, globalRemove};

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[2], "on") != 0 && strcmp(argv[2], "off") != 0)) {
        fprintf(stderr, "usage: %s OUTPUT on|off\n", argv[0]);
        return 2;
    }
    struct wl_display *display = wl_display_connect(NULL);
    if (!display) {
        fprintf(stderr, "notifications-dpms: no Wayland display\n");
        return 1;
    }
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registryListener, NULL);
    wl_display_roundtrip(display); // the globals
    wl_display_roundtrip(display); // the outputs' names
    if (!manager) {
        fprintf(stderr, "notifications-dpms: no org_kde_kwin_dpms_manager\n");
        return 1;
    }
    for (int i = 0; i < count; i++) {
        if (names[i] && strcmp(names[i], argv[1]) == 0) {
            struct org_kde_kwin_dpms *dpms = org_kde_kwin_dpms_manager_get(manager, outputs[i]);
            org_kde_kwin_dpms_set(dpms, strcmp(argv[2], "on") == 0 ? ORG_KDE_KWIN_DPMS_MODE_ON : ORG_KDE_KWIN_DPMS_MODE_OFF);
            wl_display_roundtrip(display);
            org_kde_kwin_dpms_release(dpms);
            wl_display_roundtrip(display);
            wl_display_disconnect(display);
            return 0;
        }
    }
    fprintf(stderr, "notifications-dpms: no output %s\n", argv[1]);
    return 1;
}
