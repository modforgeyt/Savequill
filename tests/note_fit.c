// Checks that every game's page note and the ban warning fit in the left panel of the
// game page (the same sums as save_panel in main.c). Uses DejaVu Sans, which is wider than
// the Switch's own font, so a pass here also fits on the console.
#include <stdio.h>
#include <stdlib.h>
#include <SDL2/SDL.h>
#include "../source/gfx.h"
#include "../source/splat.h"
#include "../source/ui.h"

int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: note_fit FONT.ttf\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *font = malloc((size_t)n);
    if (!font || fread(font, 1, (size_t)n, f) != (size_t)n) { fclose(f); return 2; }
    fclose(f);
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 2; }
    SDL_Window *win = SDL_CreateWindow("t", 0, 0, 1280, 720, 0);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE) : NULL;
    if (!ren || !gfx_init(ren, font, (size_t)n)) { fprintf(stderr, "init failed\n"); return 2; }

    /* save_panel's area and sums. */
    SDL_Rect a = { 30, TOPBAR_H, SIDEBAR_W - 30, BOTTOM_Y - TOPBAR_H };
    int w = a.w - 60, y = a.y + 30 + 180 + 34, bottom = a.y + a.h - 16;
    const char *warn_text = BAN_WARNING_TEXT;
    int bad = 0;
    for (int k = GAME_OTHER; k <= GAME_LAST; k++) {
        bool warn = game_save_encrypted((GameKind)k) || game_has_collectables((GameKind)k);
        int wh = warn ? gfx_text_wrap(FONT_SMALL, warn_text, 0, 0, w, (Color){0, 0, 0, 255}, false) + 12 : 0;
        int nh = gfx_text_wrap(FONT_SMALL, game_note((GameKind)k), 0, 0, w, (Color){0, 0, 0, 255}, false);
        if (y + nh + wh > bottom) {
            printf("game %d note too long by %d px: %s\n", k, y + nh + wh - bottom, game_note((GameKind)k));
            bad++;
        }
    }
    gfx_exit();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    free(font);
    printf(bad ? "note_fit: %d too long\n" : "note_fit: ok\n", bad);
    return bad != 0;
}
