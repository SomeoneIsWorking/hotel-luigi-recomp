/* Where the game's own files (rom:/) come from. <romfs folder>/source.txt, written by setup, names the player's files, which
 * are read where they are:
 *   game=<xci or nsp>  update=<nsp or xci>  keys=<prod.keys>    the packages, decrypted while reading; update may be
 *   titles=<title.keys>                                         missing, titles only names one that lies elsewhere
 *   folder=<folder>                                             the romfs folder of an extracted dump
 * Without source.txt the romfs folder itself holds the files. */
#ifndef ROM_SOURCE_H
#define ROM_SOURCE_H
#include <stddef.h>
#include <stdint.h>
#include "third_party/switch-package-reader/src/switch_package.h"

/* Opens the source of the romfs folder once; later calls return the first answer. 0 on failure, with a sentence in rom_source_error(). */
int rom_source_open(const char *romfs);
const char *rom_source_error(void);
const char *rom_source_folder(void);                     /* the host folder with the files, NULL when they are in packages */
const SwitchPackage *rom_source_package(void);           /* NULL when they are in a folder */

/* A file of the packages as an open handle: a value no host handle has. */
void *rom_source_file(const SwitchPackageEntry *entry);
const SwitchPackageEntry *rom_source_entry(const void *handle);      /* NULL: not such a handle */
int64_t rom_source_read(const SwitchPackageEntry *entry, void *buffer, uint64_t size, uint64_t offset);  /* bytes read, -1 on an error */
#endif
