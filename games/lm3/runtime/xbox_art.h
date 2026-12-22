/* The Xbox buttons and pad as coloured pictures, built in from the port-assets repository (runtime/gen/xbox_art.*). */
#pragma once
#include <stdint.h>
/* the picture of physical button p of the Pro Controller (rebind.h's order); by_letter as nnpad_prompts_by_letter */
int xbox_art_button(int p, int by_letter);      /* p: 0..15 */
/* the part of picture `art` that has ink, in its side */
void xbox_art_ink(int art, float *w, float *h);
/* picture `art` over an RGBA image w wide and h high: the middle of its ink at cx, cy, its side `side` texels long */
void xbox_art_draw(uint8_t *rgba, int w, int h, int art, float cx, float cy, float side);
