/* sdl_compat.h -- the SDL 1.2 / SDL 2 split for the shared Miyoo kit code.
 *
 * The Miyoo Mini family ships SDL 1.2 (fbcon, the screen is an SDL_Surface and SDL_Flip shows it).
 * The Miyoo A30 ships SDL2 ("mali" video driver: a window + renderer + streaming texture). The kit
 * (menu, remap, ROM screen, gfx backend) keeps drawing into a 640x480 software SDL_Surface; on the
 * A30 that surface is shown by gfx_a30.c (a30_video_present), which turns it onto the portrait
 * 480x640 panel. The few SDL 1.2 names that SDL2 lacks are mapped here.
 *
 * Include this instead of <SDL/SDL.h> in port/miyoo and port/miyoo/kit code. */
#ifndef MIYOO_SDL_COMPAT_H
#define MIYOO_SDL_COMPAT_H

#if defined(TARGET_A30)

#include <SDL.h>

/* SDL 1.2's mutex/cond shorthands (SDL2 spells them SDL_LockMutex / SDL_UnlockMutex). */
#define SDL_mutexP(m) SDL_LockMutex(m)
#define SDL_mutexV(m) SDL_UnlockMutex(m)

/* The A30's screen: gfx_a30.c turns a 640x480 ARGB surface onto the 480x640 panel. */
SDL_Surface *a30_video_init(void);
void a30_video_present(SDL_Surface *screen);
void a30_video_shutdown(void);
#define SDL_Flip(s) a30_video_present(s)

#else /* the Miyoo Mini family: SDL 1.2 */

#include <SDL/SDL.h>

#endif

#endif /* MIYOO_SDL_COMPAT_H */
