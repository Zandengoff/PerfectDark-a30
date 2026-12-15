/* a30_platform.c -- small platform hooks the Miyoo reference layer expects.
 *
 * The reference port implemented these in its software-renderer video layer
 * (port/miyoo/video_miyoo.c).  The GLES2 build keeps the PC port's video.c,
 * so the handful of symbols the reference game/kit changes still reference
 * are provided here.
 */
#include <PR/ultratypes.h>
#include <SDL.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>

/* pdsched.c / pdmain.c performance counters (PD_PERF). */
u64 g_PerfAudioUs;
u64 g_PerfSleepUs;

/* SIGTERM is the OS asking us to quit (power-off/launcher).  The game loop
 * answers it with the kit's exit save. */
static volatile sig_atomic_t sTermRequested;

static void a30_term_handler(int sig)
{
    (void)sig;
    sTermRequested = 1;
}

__attribute__((constructor)) static void a30_install_term_handler(void)
{
    signal(SIGTERM, a30_term_handler);
}

int handheld_power_pending(void)
{
    return sTermRequested;
}

/* The reference software video layer provided these; the GLES2 build keeps
 * the PC port's video.c and stubs the software-only knobs. */
int gfx_soft_bilinear = 1;
int gfx_soft_magbilin = 0;
void gfx_sdl12_set_display_mode(int mode) { (void)mode; }
void gfx_sdl12_set_res_dynamic(int on) { (void)on; }
void gfx_sdl12_set_res_pct(int pct) { (void)pct; }

uint32_t *gfx_soft_get_framebuffer(int *w, int *h)
{
    if (w) *w = 0;
    if (h) *h = 0;
    return NULL;
}

int gfx_miyoo_backdrop_size(int *w, int *h)
{
    if (w) *w = 0;
    if (h) *h = 0;
    return 0;
}

int gfx_miyoo_backdrop(uint32_t *dst, int w, int h, int pitch)
{
    (void)dst; (void)w; (void)h; (void)pitch;
    return 0;
}

void gfx_miyoo_present_now(void)
{
}

/* pd_glue.c calls this on EXIT GAME.  The software reference video backend
 * provided it; the GL backend has nothing to tear down before exit(). */
int gfx_wm_shutdown(void)
{
    return 0;
}

/* savestate.c: right after a load the texture cache points at the old run's
 * memory; drop it and let the restored game data re-import textures. */
void gfx_savestate_fixup(void)
{
    extern void reset_texture_state(void);
    extern void gfx_a30_reload_gl_pointers(void);
    extern void hh_os_state_loaded(void) __attribute__((weak));
    gfx_a30_reload_gl_pointers();
    reset_texture_state();
    if (hh_os_state_loaded != NULL) {
        hh_os_state_loaded();
    }
}

/* menugfx.c: the pause-menu backdrop.  The software renderer averaged the
 * current frame down to a small RGBA5551 buffer.  Without framebuffer copies
 * on the A30 GLES2 path we fill it black for now; the menu still opens and the
 * blur is a visual-only effect. */
void videoCaptureBlur(u8 *dst, s32 w, s32 h)
{
    if (dst != NULL) {
        memset(dst, 0, (size_t)w * (size_t)h * 2u);
    }
}
