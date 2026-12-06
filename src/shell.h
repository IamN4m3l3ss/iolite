/*
 * The shell: everything that is iolite rather than "a compositor".
 *
 * The core calls these hooks; shell.c decides. Touch and key hooks return
 * true when the shell consumed the event (it then never reaches an app).
 * Coordinates are layout (logical) pixels; the panel is server->output->full.
 */
#ifndef IOLITE_SHELL_H
#define IOLITE_SHELL_H

#include "server.h"

void shell_init(struct iol_server *server);
void shell_destroy(struct iol_server *server);

/* The panel's full/usable area changed (startup, layer-shell exclusive zones). */
void shell_output_changed(struct iol_server *server);

/* App windows. */
void shell_view_mapped(struct iol_server *server, struct iol_view *view);
void shell_view_unmapped(struct iol_server *server, struct iol_view *view);

/* Hardware keys (gpio-keys: KEY_POWER, KEY_VOLUMEUP, KEY_VOLUMEDOWN). keycode is
 * the evdev code from <linux/input-event-codes.h>. */
bool shell_key(struct iol_server *server, uint32_t keycode, xkb_keysym_t sym,
	bool pressed, uint32_t time_msec);

/* Touch. A touch point the shell takes at down stays the shell's until up. */
bool shell_touch_down(struct iol_server *server, int32_t id, double lx, double ly,
	uint32_t time_msec);
void shell_touch_motion(struct iol_server *server, int32_t id, double lx, double ly,
	uint32_t time_msec);
void shell_touch_up(struct iol_server *server, int32_t id, uint32_t time_msec);
void shell_touch_cancel(struct iol_server *server, int32_t id);

#endif
