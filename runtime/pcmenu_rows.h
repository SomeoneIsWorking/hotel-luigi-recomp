/* The options of the PC menu (pcmenu.c), for a game that shows them on pages of its own. A row is named by its key in
 * graphics.ini or controllers.ini; its values are counted from 0. */
#pragma once
void pcmenu_rows_open(void);                   /* before the others; the picture's size changes when they close */
void pcmenu_rows_close(void);
int pcmenu_row(const char *key);               /* the row, -1: none */
int pcmenu_row_at(int row);                    /* its value, -1: one of the file's that is not in the list */
int pcmenu_row_next(int row, int dir);         /* the value beside it that this GPU runs, -1: none */
void pcmenu_row_set(int row, int value);
const char *pcmenu_row_name(int row);          /* its value in words */
int pcmenu_row_height(int row);                /* resolution_scale: the picture's height */
