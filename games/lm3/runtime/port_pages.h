/* The port's pages of the game's Settings: port_pages.c (runtime) says what they hold, settings_pages.c (game library)
 * shows them on the game's own page. */
#pragma once
enum { PORT_ROWS = 3, PORT_TEXT = 32 };                 /* a page of the game's Settings has three rows; a page of more is a list that scrolls */
typedef struct { char label[PORT_TEXT], value[PORT_TEXT]; int less, more; } PortRow;      /* less, more: the value can go that way */
typedef struct {
    const char *entry;                                  /* the plate in the Settings list */
    int count;
    const char *(*name)(int page);
    int (*row)(int page, int row, PortRow *out);        /* 0: the page has no such row now */
    void (*step)(int page, int row, int dir);           /* dir: -1 less, 1 more */
    void (*press)(int page, int row);
    void (*opened)(void);
    void (*closed)(void);
    int (*controllers)(void);                           /* how many there are for players, the keyboard's included */
    void (*players_stay)(void);                         /* the game's next search for controllers takes the players as they are */
} PortPages;
