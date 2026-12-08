/*
 * iolite-wm [-s CMD]... [-S SCALE] [-d]
 *
 *   -s CMD    run CMD (via sh -c) once the compositor is up; repeatable
 *   -S SCALE  output scale (default 3, or IOLITE_SCALE); 2.5/3.5 work too
 *   -d        debug logging
 *
 * Env: IOLITE_DEBUG_FPS=1 logs committed frames per second every 5 s.
 */
#define _DEFAULT_SOURCE		/* syscall() */
#include <dirent.h>
#include <getopt.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <linux/capability.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/util/log.h>
#include "server.h"
#include "shell.h"

void spawn(const char *cmd)
{
	pid_t pid = fork();
	if (pid == 0) {
		/* double fork: the app is reparented to init, never a zombie here */
		setsid();
		/* the event loop blocks SIGTERM/SIGINT (signalfd) and ignores SIGPIPE:
		 * apps must not inherit that, or nothing can kill them politely */
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		signal(SIGPIPE, SIG_DFL);
		if (fork() == 0) {
			execl("/bin/sh", "/bin/sh", "-c", cmd, (char *)NULL);
			_exit(127);
		}
		_exit(0);
	}
	if (pid > 0)
		waitpid(pid, NULL, 0);
	wlr_log(WLR_INFO, "spawned: %s", cmd);
}

/* An app asked to be brought forward (e.g. a link opened in it). */
static void request_activate(struct wl_listener *listener, void *data)
{
	struct wlr_xdg_activation_v1_request_activate_event *ev = data;
	struct wlr_xdg_toplevel *xdg = wlr_xdg_toplevel_try_from_wlr_surface(ev->surface);
	if (!xdg || !xdg->base->data)
		return;
	struct iol_view *view = view_from_node(&((struct wlr_scene_tree *)xdg->base->data)->node);
	if (view && view->mapped)
		shell_activate_view(view->server, view);
}

static int on_signal(int sig, void *data)
{
	struct iol_server *server = data;
	wlr_log(WLR_INFO, "signal %d: exiting", sig);
	wl_display_terminate(server->display);
	return 0;
}

/*
 * Pick the display device by driver, not by card number: the DECON driver
 * (exynos9825-decon) when it has taken the panel over, otherwise the boot
 * framebuffer (simpledrm). Card numbers move when the DECON driver evicts
 * simpledrm, and panfrost has a card node too. WLR_DRM_DEVICES, if set,
 * still wins.
 */
static void pick_drm_device(void)
{
	static const char *const preferred[] = { "exynos9825-decon", "simpledrm" };
	char found[2][32] = { "", "" };

	if (getenv("WLR_DRM_DEVICES"))
		return;
	DIR *dir = opendir("/sys/class/drm");
	if (!dir)
		return;
	struct dirent *e;
	while ((e = readdir(dir))) {
		unsigned int n;
		char tail;
		if (sscanf(e->d_name, "card%u%c", &n, &tail) != 1)
			continue;	/* card0-DSI-1 etc. are connectors */
		char link[PATH_MAX], path[64];
		snprintf(path, sizeof(path), "/sys/class/drm/card%u/device/driver", n);
		ssize_t len = readlink(path, link, sizeof(link) - 1);
		if (len <= 0)
			continue;
		link[len] = '\0';
		const char *drv = strrchr(link, '/');
		drv = drv ? drv + 1 : link;
		for (size_t i = 0; i < 2; i++)
			if (!strcmp(drv, preferred[i]) && !found[i][0])
				snprintf(found[i], sizeof(found[i]), "/dev/dri/card%u", n);
	}
	closedir(dir);
	for (size_t i = 0; i < 2; i++) {
		if (found[i][0]) {
			wlr_log(WLR_INFO, "display: %s (%s)", found[i], preferred[i]);
			setenv("WLR_DRM_DEVICES", found[i], 1);
			return;
		}
	}
	wlr_log(WLR_INFO, "display: no known driver, letting wlroots choose");
}

/* pam_systemd gives sessions on a local seat an ambient CAP_WAKE_ALARM.
 * Nothing here needs it, and every app would inherit it: bubblewrap then
 * refuses to run ("Unexpected capabilities but not setuid"), so glycin's
 * sandboxed image loaders fail and GTK apps (Firefox) abort on their first
 * icon; it also closes the apps' /proc entries to the system monitor.
 * Drop all capabilities before anything is spawned. */
static void drop_capabilities(void)
{
	struct __user_cap_header_struct hdr = { .version = _LINUX_CAPABILITY_VERSION_3 };
	struct __user_cap_data_struct data[2] = {0};

	prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0);
	if (syscall(SYS_capset, &hdr, data) < 0)
		perror("capset");
}

int main(int argc, char **argv)
{
	drop_capabilities();

	struct iol_server server = {0};
	char *cmds[16];
	int ncmds = 0, c;
	bool debug = false;

	const char *env_scale = getenv("IOLITE_SCALE");
	server.scale = env_scale ? strtof(env_scale, NULL) : 3.0f;
	server.debug_fps = getenv("IOLITE_DEBUG_FPS") && atoi(getenv("IOLITE_DEBUG_FPS"));
	/* d2s: the camera hole covers panel rows ~30..115 in the middle (measured
	 * 2026-12-07, docs/BRINGUP.md). Apps start below it; the status bar
	 * (layer surface with an exclusive zone) runs through the strip around
	 * the hole. This phone's panel is also dead in the top-right corner down
	 * to y ~240: our own apps keep that corner clear; 260 avoids it for all. */
	const char *env_top = getenv("IOLITE_SAFE_TOP");
	server.safe_top = env_top ? atoi(env_top) : 130;
	if (server.safe_top < 0) server.safe_top = 0;

	while ((c = getopt(argc, argv, "s:S:dh")) != -1) {
		switch (c) {
		case 's':
			if (ncmds < 16 && optarg[0]) cmds[ncmds++] = optarg;
			break;
		case 'S':
			server.scale = strtof(optarg, NULL);
			break;
		case 'd':
			debug = true;
			break;
		default:
			fprintf(stderr, "usage: %s [-s CMD]... [-S SCALE] [-d]\n", argv[0]);
			return c == 'h' ? 0 : 1;
		}
	}
	if (server.scale < 1.0f || server.scale > 6.0f)
		server.scale = 3.0f;
	wlr_log_init(debug ? WLR_DEBUG : WLR_INFO, NULL);

	pick_drm_device();
	server.display = wl_display_create();
	struct wl_event_loop *loop = wl_display_get_event_loop(server.display);
	server.backend = wlr_backend_autocreate(loop, &server.session);
	if (!server.backend) {
		wlr_log(WLR_ERROR, "no backend (seat/session problem?)");
		return 1;
	}
	server.renderer = fx_renderer_create(server.backend);	/* GLES2 with effects */
	if (!server.renderer) {
		wlr_log(WLR_ERROR, "no renderer");
		return 1;
	}
	wlr_renderer_init_wl_display(server.renderer, server.display);
	server.allocator = wlr_allocator_autocreate(server.backend, server.renderer);
	if (!server.allocator) {
		wlr_log(WLR_ERROR, "no allocator");
		return 1;
	}

	/* Basic plumbing every client expects. */
	wlr_compositor_create(server.display, 6, server.renderer);
	wlr_subcompositor_create(server.display);
	wlr_data_device_manager_create(server.display);
	wlr_primary_selection_v1_device_manager_create(server.display);
	wlr_viewporter_create(server.display);
	wlr_single_pixel_buffer_manager_v1_create(server.display);
	wlr_fractional_scale_manager_v1_create(server.display, 1);
	wlr_presentation_create(server.display, server.backend, 2);
	wlr_screencopy_manager_v1_create(server.display);	/* screenshots (grim) */

	/* Scene: one tree per stacking layer, see enum iol_layer. */
	server.output_layout = wlr_output_layout_create(server.display);
	wlr_xdg_output_manager_v1_create(server.display, server.output_layout);
	server.scene = wlr_scene_create();
	server.scene_layout = wlr_scene_attach_output_layout(server.scene, server.output_layout);
	for (int i = 0; i < IOL_LAYER_COUNT; i++)
		server.layers[i] = wlr_scene_tree_create(&server.scene->tree);

	server.activation = wlr_xdg_activation_v1_create(server.display);
	server.request_activate.notify = request_activate;
	wl_signal_add(&server.activation->events.request_activate, &server.request_activate);

	input_init(&server);
	view_init(&server);
	layer_init(&server);
	effects_init(&server);
	shell_init(&server);
	output_init(&server);

	const char *socket = wl_display_add_socket_auto(server.display);
	if (!socket) {
		wlr_log(WLR_ERROR, "cannot create the wayland socket");
		return 1;
	}
	if (!wlr_backend_start(server.backend)) {
		wlr_log(WLR_ERROR, "cannot start the backend");
		return 1;
	}

	setenv("WAYLAND_DISPLAY", socket, true);
	setenv("XDG_SESSION_TYPE", "wayland", true);
	setenv("XDG_CURRENT_DESKTOP", "iolite", true);
	setenv("GDK_BACKEND", "wayland", false);
	setenv("QT_QPA_PLATFORM", "wayland", false);
	/* Qt Quick holds back each touch move and asks for a frame to deliver
	 * it in: a finger moving over a still Qt app made it redraw (and us
	 * composite) every frame, ~3x the idle GPU load. Deliver them as they
	 * come instead. */
	setenv("QML_NO_TOUCH_COMPRESSION", "1", false);
	signal(SIGPIPE, SIG_IGN);
	struct wl_event_source *sigterm = wl_event_loop_add_signal(loop, SIGTERM, on_signal, &server);
	struct wl_event_source *sigint = wl_event_loop_add_signal(loop, SIGINT, on_signal, &server);

	wlr_log(WLR_INFO, "iolite-wm on WAYLAND_DISPLAY=%s, scale %.2f", socket, server.scale);
	shell_ready(&server);
	for (int i = 0; i < ncmds; i++)
		spawn(cmds[i]);

	wl_display_run(server.display);

	wl_event_source_remove(sigterm);
	wl_event_source_remove(sigint);
	wl_display_destroy_clients(server.display);
	/* wlroots asserts that nothing listens to an object it destroys */
	struct wl_listener *listeners[] = {
		&server.new_output, &server.new_xdg_toplevel, &server.new_xdg_popup,
		&server.new_layer_surface, &server.new_decoration, &server.new_virtual_keyboard,
		&server.request_activate, &server.new_input, &server.request_set_selection,
		&server.request_set_primary_selection, &server.touch_down, &server.touch_up,
		&server.touch_motion, &server.touch_cancel, &server.touch_frame,
		&server.cursor_motion, &server.cursor_motion_absolute, &server.cursor_button,
		&server.cursor_axis, &server.cursor_frame,
	};
	for (size_t i = 0; i < sizeof(listeners) / sizeof(*listeners); i++)
		if (listeners[i]->link.next)
			wl_list_remove(&listeners[i]->link);
	shell_destroy(&server);
	wlr_scene_node_destroy(&server.scene->tree.node);
	wlr_cursor_destroy(server.cursor);
	wlr_allocator_destroy(server.allocator);
	/*
	 * Mesa (26.3, panfrost through kmsro) segfaults tearing its screen down:
	 * in wlr_renderer_destroy() -> wlr_egl_destroy(), and, if that is
	 * skipped, in its own atexit destructor. Every stop then counted as a
	 * crash and started the OnFailure screen. So skip the renderer and leave
	 * with _exit(): the kernel frees the GL context, buffers and fds.
	 */
	wlr_backend_destroy(server.backend);
	wl_display_destroy(server.display);
	fflush(NULL);
	_exit(0);
}
