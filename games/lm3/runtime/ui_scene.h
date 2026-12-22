/* The keys the game's 2D scenes are made of (menus, HUD): a part's place, size and picture at a time. A scene is read from
 * its file once and stays in memory; a page takes its parts from the keys each time it opens (0x7f8fb0, one key a call). */
#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct {
    uint32_t part, zero;         /* the hash of the part's name */
    float time;
    uint32_t what;               /* which of the fields below the key sets, and what kind of part it is */
    float pos[3], turn[3], size[3], pivot[3];
} UiKey;                         /* a group's key ends at +0x48; a picture's goes on with its colour and picture, to +0x70 */
enum { UI_GROUP_BYTES = 0x48, UI_PICTURE_BYTES = 0x70 };
_Static_assert(offsetof(UiKey, size) == 0x28 && offsetof(UiKey, pivot) == 0x34, "the game's layout");
