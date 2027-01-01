#pragma once
#include "songs.h"

// A portable saved song. Fixed slots, no paths, compression or executable files.
#define SHARE_MAX (16 * 1024 * 1024)
bool share_pack(const char *dir, const char *file);
bool share_unpack(const char *file, const char *empty_dir, SongInfo *info);
void share_cleanup(const char *dir);
bool share_install(const char *root, const char *stage, const char *name, char saved[SONG_NAME_MAX + 1]);
