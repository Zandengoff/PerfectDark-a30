/* a30_ui.c -- SDL-surface bridge for the reference kit (menu, ROM screens).
 *
 * The reference port draws its menus and first-start / error screens into a
 * 640x480 ARGB SDL_Surface.  The GLES2 build keeps that drawing code and
 * uploads the surface through a30_present_ui_surface() in the window backend.
 */
#include <SDL.h>
#include <stdint.h>
#include <string.h>

#define A30_UI_W 640
#define A30_UI_H 480

void a30_video_present(SDL_Surface *screen);
extern void a30_present_ui_surface(SDL_Surface *surface);
extern void frametimeRebase(void);

static SDL_Surface *sUi;

static SDL_Surface *ui_surface(void)
{
    if (sUi == NULL) {
        sUi = SDL_CreateRGBSurface(0, A30_UI_W, A30_UI_H, 32,
                                   0x00FF0000u, 0x0000FF00u, 0x000000FFu, 0);
        if (sUi != NULL) {
            SDL_FillRect(sUi, NULL, SDL_MapRGB(sUi->format, 0, 0, 0));
        }
    }
    return sUi;
}

void a30_ui_init(void)
{
    extern void handheld_menu_init(SDL_Surface *screen);
    handheld_menu_init(ui_surface());
}

void a30_menu_run(void)
{
    extern void handheld_menu_run(SDL_Surface *screen);
    handheld_menu_run(ui_surface());
    frametimeRebase();
}

SDL_Surface *gfx_miyoo_direct_begin(void)
{
    return ui_surface();
}

void gfx_miyoo_direct_end(void)
{
    a30_video_present(sUi);
}

int gfx_miyoo_rotate(void)
{
    /* The GL present pass performs the A30 panel rotation; the UI surface is
     * drawn upright just like the game picture. */
    return 0;
}

void a30_video_present(SDL_Surface *screen)
{
    if (screen != NULL) {
        a30_present_ui_surface(screen);
    }
}
