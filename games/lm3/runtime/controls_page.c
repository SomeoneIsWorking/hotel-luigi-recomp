/* Settings > Controls: the lines of Skip and Pause Menu end over the Switch pad's - and +. An Xbox pad has View and Menu
 * nearer the middle and lower, so there these two lines go on to them (both looks of the page use the same keys).
 * Included by game_shim_eh.c: the game library is one file besides the lifted code. */
#include <math.h>
#include "ui_scene.h"

/* one line: a dot at its end, an upright piece and a level piece, in this order after their group's key */
typedef struct { uint32_t group; float dot_x, dot_y, up_x, up_len, side_len, inward; } Line;
enum { DOT = 0xdb390584 };
static const Line LINES[] = {
    {0xaecd24c3, 429.5f, 232.5f, 430, .65f, 2.34f, 16.5f},      /* Skip */
    {0xe40a7e6a, 91, 229.5f, 91, .7f, 2.4f, -16.5f},            /* Pause Menu */
};
#define DROP 44.f                                               /* how much lower the Xbox buttons are */
#define PIECE 100.f                                             /* the length of a piece of size 1 */

static int near_to(float a, float b) { return fabsf(a - b) < .01f; }

/* a key about to be used; xbox: the page shows an Xbox pad */
static void controls_page_key(UiKey *key, int xbox) {
    const Line *l = LINES;
    while (l < LINES + sizeof LINES / sizeof LINES[0] && l->group != key->part) l++;
    if (l == LINES + sizeof LINES / sizeof LINES[0]) return;
    uint8_t *after = (uint8_t *)key + UI_GROUP_BYTES;
    UiKey *dot = (UiKey *)after, *up = (UiKey *)(after + UI_PICTURE_BYTES), *side = (UiKey *)(after + 2 * (ptrdiff_t)UI_PICTURE_BYTES);
    int game_s = near_to(dot->pos[0], l->dot_x) && near_to(dot->pos[1], l->dot_y);
    int moved = near_to(dot->pos[0], l->dot_x + l->inward) && near_to(dot->pos[1], l->dot_y - DROP);
    if (dot->part != DOT || (!game_s && !moved)) return;        /* the same group of a page for another controller */
    float in = xbox ? l->inward : 0, drop = xbox ? DROP : 0;
    dot->pos[0] = l->dot_x + in;
    dot->pos[1] = l->dot_y - drop;
    up->pos[0] = l->up_x + in;
    up->size[0] = l->up_len + drop / PIECE;
    side->size[0] = l->side_len + fabsf(in) / PIECE;
}
