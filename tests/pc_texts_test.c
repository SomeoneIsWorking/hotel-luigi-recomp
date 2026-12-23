/* pc_texts.h: every replacement fits its place, a table is changed once and only in its language.
 * cc -std=c11 -o pc_texts_test tests/pc_texts_test.c && ./pc_texts_test [text table files]: each file a table as the game's
 * archive holds it, whose changed texts are printed as UTF-16 lines to <file>.txt */
#include "../games/lm3/runtime/pc_texts.h"
#include <stdio.h>
#include <stdlib.h>

static int failed;
static void check(int ok, const char *what) { printf("%s: %s\n", ok ? "ok" : "FAILED", what); failed |= !ok; }
static int same(const uint16_t *a, const uint16_t *b) { size_t n = pc_text_length(a); return n == pc_text_length(b) && !memcmp(a, b, n * 2); }

static void file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { check(0, path); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    uint32_t *t = malloc((size_t)n);
    if (!t || fread(t, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(t); check(0, path); return; }
    fclose(f);
    uint16_t *texts = (uint16_t *)(t + 3 + t[1] * 2);
    check(pc_texts_apply(t[0], t[1], t + 3, texts) == 3, path);
    char out[1024];
    snprintf(out, sizeof out, "%s.txt", path);
    if ((f = fopen(out, "wb"))) {
        for (uint32_t i = 0; i < t[1]; i++) {
            uint32_t id = t[3 + i * 2];
            if (id == TEXT_CONTROLLERS || id == TEXT_SAVING || id == TEXT_ONE_PLACE) { fwrite(texts + t[4 + i * 2], 2, pc_text_length(texts + t[4 + i * 2]), f); fwrite(u"\n", 2, 1, f); }
        }
        fclose(f);
    }
    free(t);
}
int main(int argc, char **argv) {
    int fits = 1;
    for (size_t k = 0; k < sizeof PC_TEXTS / sizeof PC_TEXTS[0]; k++) fits &= pc_text_length(PC_TEXTS[k].now) <= pc_text_length(PC_TEXTS[k].was);
    check(fits, "no replacement is longer than what it replaces");
    uint16_t texts[] = u"before\0Please do not turn off your console while\0after";
    uint32_t entries[] = {1, 0, TEXT_SAVING, 7, 0xFFFFFFFF, 49};
    check(pc_texts_apply(L_DE, 3, entries, texts) == 0, "another language's words are not looked for");
    check(pc_texts_apply(L_EN_US, 3, entries, texts) == 1 && same(texts + 7, u"Please do not close the game while"), "the words are replaced");
    check(same(texts, u"before") && same(texts + 49, u"after"), "the texts around it stay");
    check(pc_texts_apply(L_EN_US, 3, entries, texts) == 0, "a second time changes nothing");
    for (int i = 1; i < argc; i++) file(argv[i]);
    return failed;
}
