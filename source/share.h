#pragma once
#include <stdbool.h>
#include "songs.h"

#define SHARE_ROWS 5
typedef struct {
    int id, bpm, bytes;
    bool mine;
    char title[SONG_NAME_MAX + 1];
} SharedSong;
typedef struct {
    bool open, busy, confirm, removing, more, from_mixes, picking;
    char local[SONG_NAME_MAX + 1], status[64];
    int offset, count, selected;
    int pick_offset, pick_index;
    SharedSong rows[SHARE_ROWS];
} ShareView;
extern ShareView g_share;

typedef enum {
    SHARE_BACK, SHARE_PREV, SHARE_NEXT, SHARE_RETRY, SHARE_GET, SHARE_SEND, SHARE_PUBLISH,
    SHARE_REMOVE, SHARE_UNPUBLISH
} ShareAction;
void share_open(void);
void share_action(ShareAction a);
void share_poll(void);
void share_shutdown(void);
void share_row_label(int row, char *s, size_t n);
bool share_mine(void);
bool share_upload_label(char *s, size_t n);
int share_pick_count(void);

// Worker only. A non-null upload path makes this a POST.
int share_http(const char *url, const char *upload, const char *dest, int limit);
