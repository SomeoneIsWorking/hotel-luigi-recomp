/* See rom_source.h. */
#include "rom_source.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#define LUIGIS_MANSION_3 0x0100DCA0064A6000ull
#define PATH_BYTES 4096
#define FILES_MAX 4096 /* the game has 239 files */

static int g_opened; /* 0 not yet, 1 open, -1 failed */
static char g_error[PATH_BYTES + 512], g_folder[PATH_BYTES];
static SwitchPackage *g_package;
static SwitchPackageEntry g_file[FILES_MAX]; /* one slot per file of the packages, by its first opening */
static volatile long g_files;

static int value_of(const char *text, char *out, const char *name) { /* the line "name=value" of source.txt */
    size_t n = strlen(name);
    out[0] = 0;
    for (const char *line = text; line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL) {
        if (strncmp(line, name, n) != 0 || line[n] != '=') {
            continue;
        }
        size_t len = strcspn(line + n + 1, "\r\n");
        if (len >= PATH_BYTES) {
            return 0;
        }
        memcpy(out, line + n + 1, len);
        out[len] = 0;
        return len != 0;
    }
    return 0;
}

static int open_source(const char *romfs) {
    char path[PATH_BYTES], text[5 * PATH_BYTES] = "";
    static char game[PATH_BYTES], update[PATH_BYTES], keys[PATH_BYTES], titles[PATH_BYTES];
    snprintf(path, sizeof path, "%s/source.txt", romfs);
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(g_folder, sizeof g_folder, "%s", romfs);
        return 1;
    }
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    if (value_of(text, g_folder, "folder")) {
#ifdef _WIN32 /* source.txt is UTF-8, nnfs.c opens files in the system's code page */
        wchar_t wide[PATH_BYTES];
        MultiByteToWideChar(CP_UTF8, 0, g_folder, -1, wide, PATH_BYTES);
        WideCharToMultiByte(CP_ACP, 0, wide, -1, g_folder, sizeof g_folder, NULL, NULL);
#endif
        return 1;
    }
    if (!value_of(text, game, "game") || !value_of(text, keys, "keys")) {
        snprintf(g_error, sizeof g_error, "%s names no game file and key file", path);
        return 0;
    }
    value_of(text, update, "update");
    value_of(text, titles, "titles");
    SwitchPackagePaths paths = {
        .game = game, .update = update, .keys = keys, .titles = titles, .application = LUIGIS_MANSION_3};
    g_package = switch_package_open(&paths, g_error, sizeof g_error);
    return g_package != NULL;
}

int rom_source_open(const char *romfs) {
    if (!g_opened) {
        g_opened = open_source(romfs) ? 1 : -1;
    }
    return g_opened > 0;
}
const char *rom_source_error(void) {
    return g_error;
}
const char *rom_source_folder(void) {
    return g_package ? NULL : g_folder;
}
const SwitchPackage *rom_source_package(void) {
    return g_package;
}

void *rom_source_file(const SwitchPackageEntry *entry) {
    for (long i = 0; i < g_files; i++) {
        if (g_file[i].offset == entry->offset && g_file[i].name == entry->name) {
            return &g_file[i];
        }
    }
    if (g_files >= FILES_MAX) {
        return NULL;
    }
    g_file[g_files] = *entry;
    return &g_file[g_files++];
}
const SwitchPackageEntry *rom_source_entry(const void *handle) {
    uintptr_t at = (uintptr_t)handle, first = (uintptr_t)g_file;
    return at >= first && at < first + sizeof g_file ? handle : NULL;
}
int64_t rom_source_read(const SwitchPackageEntry *entry, void *buffer, uint64_t size, uint64_t offset) {
    if (offset >= entry->size) {
        return 0;
    }
    if (size > entry->size - offset) {
        size = entry->size - offset;
    }
    return switch_package_read(g_package, buffer, (size_t)size, entry->offset + offset);
}
