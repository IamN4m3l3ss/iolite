// SPDX-License-Identifier: GPL-2.0
/*
 * afbc-test: which AFBC layouts does the display (exynos9825-decon, GF0 IDMA)
 * decode correctly? For each candidate the GPU (panfrost through kmsro)
 * renders a test pattern into a buffer of that layout, and the plane shows it.
 *
 * Pattern: red top-left, green top-right, blue bottom-left, a black-to-white
 * ramp bottom-right, and in the middle a row of N white squares, N = test
 * number. Test 0 is the plain (linear) buffer for reference.
 *
 * Run as root with iolite-wm stopped:  afbc-test [SECONDS] [TEST...]
 * (afbc-test 0 only lists the GPU's modifiers; that works with iolite-wm up)
 * Needs the decon `afbc` parameter (bit n = candidate n), which it sets and
 * clears itself.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <drm_fourcc.h>
#include <gbm.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define PARAM "/sys/module/exynos9825_decon/parameters/afbc"

#define AFBC(f) DRM_FORMAT_MOD_ARM_AFBC(f)
#define B16 AFBC_FORMAT_MOD_BLOCK_SIZE_16x16
#define B32 AFBC_FORMAT_MOD_BLOCK_SIZE_32x8
#define SP AFBC_FORMAT_MOD_SPARSE
#define SPL AFBC_FORMAT_MOD_SPLIT
#define YTR AFBC_FORMAT_MOD_YTR

/* same order as decon_afbc_mods[] in the driver; test n = candidate n-1 */
static const struct { uint64_t mod; const char *name; } cand[] = {
	{ AFBC(B16 | SP), "16x16 sparse" },
	{ AFBC(B16 | SP | YTR), "16x16 sparse ytr" },
	{ AFBC(B16 | SP | SPL), "16x16 sparse split" },
	{ AFBC(B32 | SP | SPL), "32x8 sparse split" },
	{ AFBC(B32 | SP | SPL | YTR), "32x8 sparse split ytr" },
	{ AFBC(B16 | SP | AFBC_FORMAT_MOD_TILED | AFBC_FORMAT_MOD_SC), "16x16 sparse tiled sc" },
	{ AFBC(B16 | SP | AFBC_FORMAT_MOD_TILED | AFBC_FORMAT_MOD_SC | YTR), "16x16 sparse tiled sc ytr" },
};
#define NCAND (int)(sizeof(cand) / sizeof(cand[0]))

static const char *vs =
	"attribute vec2 p; varying vec2 uv;\n"
	"void main() { uv = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }\n";
/* uv.y = 1 at the top of the screen */
static const char *fs =
	"precision mediump float; varying vec2 uv; uniform float n; uniform vec2 px;\n"
	"void main() {\n"
	"  vec3 c;\n"
	"  if (uv.y > 0.5) c = uv.x < 0.5 ? vec3(1,0,0) : vec3(0,1,0);\n"
	"  else c = uv.x < 0.5 ? vec3(0,0,1) : vec3((uv.x - 0.5) * 2.0);\n"
	"  vec2 f = uv * px;\n"
	"  float band = step(px.y * 0.47, f.y) * step(f.y, px.y * 0.53);\n"
	"  if (band > 0.0) {\n"
	"    c = vec3(0.0);\n"
	"    float s = 110.0, gap = 50.0, x0 = (px.x - n * s - (n - 1.0) * gap) * 0.5;\n"
	"    float i = floor((f.x - x0) / (s + gap));\n"
	"    float r = f.x - x0 - i * (s + gap);\n"
	"    if (i >= 0.0 && i < n && r < s && abs(f.y - px.y * 0.5) < s * 0.5) c = vec3(1.0);\n"
	"  }\n"
	"  gl_FragColor = vec4(c, 1.0);\n"
	"}\n";

static void set_param(unsigned int v)
{
	FILE *f = fopen(PARAM, "w");
	if (!f || fprintf(f, "%u\n", v) < 0 || fclose(f)) {
		perror(PARAM);
		_exit(1);
	}
}

static GLuint shader(GLenum t, const char *src)
{
	GLuint s = glCreateShader(t);
	GLint ok;
	char log[512];

	glShaderSource(s, 1, &src, NULL);
	glCompileShader(s);
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		glGetShaderInfoLog(s, sizeof(log), NULL, log);
		fprintf(stderr, "shader: %s\n", log);
		_exit(1);
	}
	return s;
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IOLBF, 0);	/* _exit() below skips the flush */
	int secs = argc > 1 ? atoi(argv[1]) : 5;
	int tests[16], ntests = 0;

	for (int i = 2; i < argc && ntests < 16; i++)
		tests[ntests++] = atoi(argv[i]);
	if (!ntests)
		for (int i = 0; i <= NCAND; i++)
			tests[ntests++] = i;

	int fd = -1;
	for (int i = 0; i < 4 && fd < 0; i++) {
		char path[32];
		snprintf(path, sizeof(path), "/dev/dri/card%d", i);
		int f = open(path, O_RDWR | O_CLOEXEC);
		if (f < 0)
			continue;
		drmVersionPtr v = drmGetVersion(f);
		if (v && !strcmp(v->name, "exynos9825-decon"))
			fd = f;
		else
			close(f);
		drmFreeVersion(v);
	}
	if (fd < 0 || (secs && drmSetMaster(fd))) {
		fprintf(stderr, "no exynos9825-decon card, or not master (stop iolite-wm)\n");
		return 1;
	}

	drmModeRes *res = drmModeGetResources(fd);
	drmModeConnector *conn = drmModeGetConnector(fd, res->connectors[0]);
	drmModeModeInfo mode = conn->modes[0];
	uint32_t crtc = res->crtcs[0], conn_id = conn->connector_id;
	int w = mode.hdisplay, h = mode.vdisplay;
	const uint32_t fmt = GBM_FORMAT_XRGB8888;

	struct gbm_device *gbm = gbm_create_device(fd);
	PFNEGLGETPLATFORMDISPLAYEXTPROC get_dpy =
		(void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
	EGLDisplay dpy = get_dpy(EGL_PLATFORM_GBM_KHR, gbm, NULL);
	eglInitialize(dpy, NULL, NULL);
	eglBindAPI(EGL_OPENGL_ES_API);

	PFNEGLQUERYDMABUFMODIFIERSEXTPROC qmods =
		(void *)eglGetProcAddress("eglQueryDmaBufModifiersEXT");
	EGLuint64KHR mods[64];
	EGLBoolean ext[64];
	EGLint nmods = 0;
	if (qmods && qmods(dpy, fmt, 64, mods, ext, &nmods))
		for (int i = 0; i < nmods; i++)
			printf("gpu: XR24 modifier 0x%016llx%s\n", (unsigned long long)mods[i],
			       ext[i] ? " (external only)" : "");

	if (!secs)
		_exit(0);	/* afbc-test 0: list the GPU's modifiers only */

	EGLint cattr[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
			   EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 0,
			   EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE };
	EGLConfig cfgs[64], cfg = NULL;
	EGLint ncfg = 0;
	eglChooseConfig(dpy, cattr, cfgs, 64, &ncfg);
	for (int i = 0; i < ncfg; i++) {
		EGLint id;
		eglGetConfigAttrib(dpy, cfgs[i], EGL_NATIVE_VISUAL_ID, &id);
		if ((uint32_t)id == fmt) {
			cfg = cfgs[i];
			break;
		}
	}
	EGLint ctxattr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxattr);
	if (!cfg || ctx == EGL_NO_CONTEXT) {
		fprintf(stderr, "no EGL config/context\n");
		_exit(1);
	}

	for (int t = 0; t < ntests; t++) {
		int n = tests[t];
		if (n < 0 || n > NCAND)
			continue;
		uint64_t mod = n ? cand[n - 1].mod : DRM_FORMAT_MOD_LINEAR;
		const char *name = n ? cand[n - 1].name : "linear";

		set_param(n ? 1u << (n - 1) : 0);
		struct gbm_surface *gs = gbm_surface_create_with_modifiers2(
			gbm, w, h, fmt, &mod, 1, GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
		if (!gs) {
			printf("test %d (%s): the GPU cannot render it, skipped\n", n, name);
			continue;
		}
		EGLSurface surf = eglCreateWindowSurface(dpy, cfg, (EGLNativeWindowType)gs, NULL);
		eglMakeCurrent(dpy, surf, surf, ctx);

		GLuint prog = glCreateProgram();
		glAttachShader(prog, shader(GL_VERTEX_SHADER, vs));
		glAttachShader(prog, shader(GL_FRAGMENT_SHADER, fs));
		glBindAttribLocation(prog, 0, "p");
		glLinkProgram(prog);
		glUseProgram(prog);
		glUniform1f(glGetUniformLocation(prog, "n"), (float)n);
		glUniform2f(glGetUniformLocation(prog, "px"), (float)w, (float)h);
		static const GLfloat quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
		glEnableVertexAttribArray(0);
		glViewport(0, 0, w, h);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		eglSwapBuffers(dpy, surf);

		struct gbm_bo *bo = gbm_surface_lock_front_buffer(gs);
		uint32_t handles[4] = { 0 }, pitches[4] = { 0 }, offsets[4] = { 0 }, fb = 0;
		uint64_t fbmods[4] = { 0 };
		int planes = gbm_bo_get_plane_count(bo);
		for (int p = 0; p < planes && p < 4; p++) {
			handles[p] = gbm_bo_get_handle_for_plane(bo, p).u32;
			pitches[p] = gbm_bo_get_stride_for_plane(bo, p);
			offsets[p] = gbm_bo_get_offset(bo, p);
			fbmods[p] = gbm_bo_get_modifier(bo);
		}
		printf("test %d (%s): bo modifier 0x%016llx, %d plane(s), pitch %u offset %u\n", n,
		       name, (unsigned long long)gbm_bo_get_modifier(bo), planes, pitches[0],
		       offsets[0]);
		if (drmModeAddFB2WithModifiers(fd, w, h, fmt, handles, pitches, offsets, fbmods, &fb,
					       DRM_MODE_FB_MODIFIERS)) {
			printf("test %d: AddFB2 failed: %s\n", n, strerror(errno));
		} else if (drmModeSetCrtc(fd, crtc, fb, 0, 0, &conn_id, 1, &mode)) {
			printf("test %d: SetCrtc failed: %s\n", n, strerror(errno));
		} else {
			printf("test %d: on screen for %d s\n", n, secs);
			fflush(stdout);
			sleep(secs);
		}
		fflush(stdout);
		eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		/* keep fb/bo/surface: freeing the one on screen would blank it */
	}
	set_param(0);
	_exit(0);	/* Mesa 26.3 kmsro crashes tearing its screen down */
}
