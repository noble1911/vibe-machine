#ifdef VM_SHARE
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef __3DS__
#include <pthread.h>
#endif
#include "core.h"
#include "share.h"
#include "share_pack.h"

#define ENDPOINT "https://games.noblehaus.uk/vibe-machine/v1/songs"
#define KEYS STORAGE_DIR "/.share-keys"
#define INBOX STORAGE_DIR "/.share-in"
#define OUTBOX STORAGE_DIR "/.share-out"
#define STAGE STORAGE_DIR "/.share-stage"

ShareView g_share;
typedef enum { CATALOG, DOWNLOAD, PUBLISH, REMOVE_ONLINE } Task;
// Only the worker touches this copy after launch, until the UI joins it.
static struct {
    Task task;
    int offset;
    bool done, installed;
    ShareView view;
#ifdef __3DS__
    Thread thread;
#else
    pthread_t thread;
#endif
} job;

// The removal receipt is scoped to one publication. It stays on this device,
// outside the song directory, even when a local copy is deleted.
static void key_path(char *path, int id) {
    snprintf(path, 160, KEYS "/%d.key", id);
}
static bool has_key(int id) {
    char path[160], key[65];
    key_path(path, id);
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t n = fread(key, 1, sizeof(key), f);
    fclose(f);
    if (n != 64) return false;
    key[64] = 0;
    return strspn(key, "0123456789abcdef") == 64;
}
static bool store_key(int id, const char *key) {
    char path[160];
    key_path(path, id);
    mkdir(KEYS, 0700);
    if (strlen(key) != 64 || strspn(key, "0123456789abcdef") != 64) return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(key, 1, 64, f) == 64;
    if (fclose(f)) ok = false;
    if (!ok) remove(path);
    return ok;
}

static bool catalog(ShareView *v) {
    FILE *f = fopen(INBOX, "rb");
    if (!f) return false;
    char line[64], clean[SONG_NAME_MAX + 1];
    bool ok = fgets(line, sizeof(line), f) && !strcmp(line, "VMS1\n");
    int count = 0;
    SharedSong rows[SHARE_ROWS + 1] = {0};
    while (ok && fgets(line, sizeof(line), f)) {
        if (count > SHARE_ROWS) { ok = false; break; }
        SharedSong *s = &rows[count++];
        int consumed = 0;
        if (sscanf(line, "%9d\t%3d\t%8d\t%16[A-Z0-9 -]%n", &s->id, &s->bpm,
                   &s->bytes, s->title, &consumed) != 4 || strcmp(line + consumed, "\n") ||
            s->id <= 0 || s->bpm < SEQ_BPM_MIN || s->bpm > SEQ_BPM_MAX ||
            s->bytes < 112 || s->bytes > SHARE_MAX) { ok = false; break; }
        song_clean_name(s->title, clean);
        ok = !strcmp(s->title, clean);
        s->mine = has_key(s->id);
    }
    ok = ok && !ferror(f);
    fclose(f);
    if (!ok) return false;
    memcpy(v->rows, rows, sizeof(v->rows));
    v->more = count > SHARE_ROWS;
    v->count = v->more ? SHARE_ROWS : count;
    v->selected = count ? 0 : -1;
    return true;
}

static void perform(void) {
    ShareView *v = &job.view;
    char url[160], path[160];
    int code;
    if (job.task == REMOVE_ONLINE) {
        SharedSong *song = &v->rows[v->selected];
        if (!has_key(song->id)) { strcpy(v->status, "Missing removal key"); return; }
        key_path(path, song->id);
        snprintf(url, sizeof(url), ENDPOINT "/%d/unpublish", song->id);
        code = share_http(url, path, INBOX, 512);
        if (code == 200) {
            remove(path);
            snprintf(v->status, sizeof(v->status), "Unpublished   %.16s", song->title);
            v->count = v->offset = 0;
            v->more = false;
            v->selected = -1;
            if (share_http(ENDPOINT, NULL, INBOX, 512) == 200) catalog(v);
            return;
        }
    } else if (job.task == PUBLISH) {
        song_path(SONGS_ROOT, v->local, NULL, path, sizeof(path));
        if (!share_pack(path, OUTBOX)) {
            strcpy(v->status, "Check song files or save again first");
            return;
        }
        code = share_http(ENDPOINT, OUTBOX, INBOX, 512);
        if (code == 201 || code == 200) {
            FILE *f = fopen(INBOX, "rb");
            int id = 0;
            char key[65] = {0};
            int fields = f ? fscanf(f, "%9d\t%64[0-9a-f]", &id, key) : 0;
            if (f) fclose(f);
            if (fields >= 1 && id > 0) {
                snprintf(v->status, sizeof(v->status), "%s #%d   %s",
                         code == 201 ? "Published" : "Already online", id, v->local);
                if (code == 201 && !store_key(id, key))
                    snprintf(v->status, sizeof(v->status), "Published #%d. Removal key not saved!", id);
                if (share_http(ENDPOINT, NULL, INBOX, 512) == 200 && catalog(v)) v->offset = 0;
            } else strcpy(v->status, "Check online list before retrying");
            return;
        }
    } else if (job.task == DOWNLOAD) {
        const SharedSong *song = &v->rows[v->selected];
        snprintf(url, sizeof(url), ENDPOINT "/%d", song->id);
        code = share_http(url, NULL, INBOX, song->bytes);
        if (code == 200) {
            SongInfo info;
            struct stat st;
            if (stat(INBOX, &st) || st.st_size != song->bytes || !share_unpack(INBOX, STAGE, &info)) {
                strcpy(v->status, "Check failed or storage full");
                return;
            }
            char name[SONG_NAME_MAX + 1];
            if (strcmp(info.name, song->title) || info.bpm != song->bpm ||
                !share_install(SONGS_ROOT, STAGE, info.name, name)) {
                share_cleanup(STAGE);
                strcpy(v->status, "Could not install song");
                return;
            }
            job.installed = true;
            strcpy(v->local, name);
            snprintf(v->status, sizeof(v->status), "Saved %s%s", name, v->from_mixes ? "" : "   -   Back to load");
            return;
        }
    } else {
        snprintf(url, sizeof(url), ENDPOINT "?offset=%d", job.offset);
        code = share_http(url, NULL, INBOX, 512);
        if (code == 200 && catalog(v)) {
            v->offset = job.offset;
            strcpy(v->status, v->count ? "Select a song to download" : "No songs here yet");
            return;
        }
    }
    if (code == 429) strcpy(v->status, "Too many requests. Try later.");
    else if (code == 403) strcpy(v->status, "Not allowed. Refresh the list.");
    else if (code == 404) strcpy(v->status, "Song unavailable. Refresh the list.");
    else if (code == 422 || code == 413) strcpy(v->status, "Song rejected. Check your save.");
    else if (code == 507) strcpy(v->status, "Online library full");
    else if (code == -2) strcpy(v->status, "TLS failed. Check system date.");
    else if (code <= 0) snprintf(v->status, sizeof(v->status), "Check Wi-Fi and retry (%d)", -code);
    else snprintf(v->status, sizeof(v->status), "Server error %d", code);
}

#ifdef __3DS__
static void worker(void *unused) {
#else
static void *worker(void *unused) {
#endif
    (void)unused;
    perform();
    remove(INBOX);
    if (job.task == PUBLISH) remove(OUTBOX);
    __atomic_store_n(&job.done, true, __ATOMIC_RELEASE);
#ifndef __3DS__
    return NULL;
#endif
}

static void launch(Task task, int offset) {
    ShareView *v = &g_share;
    job.done = job.installed = false;
    job.task = task;
    job.view = *v;
    job.offset = offset;
#ifdef __3DS__
    s32 priority = 0x30;
    svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    job.thread = threadCreate(worker, NULL, 192 * 1024, priority, -2, false);
    v->busy = job.thread != NULL;
#else
    v->busy = pthread_create(&job.thread, NULL, worker, NULL) == 0;
#endif
    if (!v->busy) strcpy(v->status, "Could not start. Check free memory.");
    else strcpy(v->status, task == CATALOG ? "Fetching songs..." :
                          task == REMOVE_ONLINE ? "Removing online copy..." :
                          task == DOWNLOAD ? "Downloading and checking..." : "Publishing selected save...");
}

static void select_local(void) {
    for (int i = 0; i < g_app.song_count; i++)
        if (!strcmp(g_app.songs[i].name, g_share.local)) {
            g_app.song_sel = i;
            if (i < g_app.song_scroll) g_app.song_scroll = i;
            if (i >= g_app.song_scroll + g_app.song_rows) g_app.song_scroll = i + 1 - g_app.song_rows;
            break;
        }
}

static void finish(void) {
    if (!g_share.busy) return;
#ifdef __3DS__
    threadJoin(job.thread, U64_MAX);
    threadFree(job.thread);
#else
    pthread_join(job.thread, NULL);
#endif
    g_share = job.view;
    if (job.installed) {
        refresh_songs();
        select_local();
    }
}

void share_poll(void) {
    if (g_share.busy && __atomic_load_n(&job.done, __ATOMIC_ACQUIRE)) finish();
}
void share_shutdown(void) { finish(); }

void share_open(void) {
    if (g_share.open || g_app.lib_samples || g_app.busy) return;
    if (g_app.mic_rec || g_app.mixdown || g_app.tape.recording || g_app.tape_armed ||
        bounce_state(NULL) != BOUNCE_OFF || (g_app.seq.playing && g_app.seq.recording)) {
        notice("FINISH RECORDING FIRST");
        return;
    }
    release_all();
    shots_hush();
    if (seq_status().playing) seq_toggle_play();
    tape_play(false);
    g_share = (ShareView){.open = true, .selected = -1, .from_mixes = g_app.page == PAGE_HOME};
    if (g_share.from_mixes) {
        mix_stop();
        refresh_songs();
    } else if (g_app.song_sel >= 0 && g_app.song_sel < g_app.song_count)
        strcpy(g_share.local, g_app.songs[g_app.song_sel].name);
    launch(CATALOG, 0);
}

void share_action(ShareAction a) {
    ShareView *v = &g_share;
    if (!v->open || v->busy) return;
    if (v->removing) {
        if (a == SHARE_BACK) v->removing = false;
        if (a == SHARE_UNPUBLISH && share_mine()) {
            v->removing = false;
            launch(REMOVE_ONLINE, v->offset);
        }
        return;
    }
    if (v->confirm) {
        if (a == SHARE_BACK) v->confirm = false;
        if (a == SHARE_PUBLISH && v->local[0]) {
            v->confirm = v->picking = false;
            launch(PUBLISH, v->offset);
        }
        return;
    }
    if (v->picking) {
        if (a == SHARE_BACK) v->picking = false;
        if (a == SHARE_PREV && v->pick_offset >= SHARE_ROWS) v->pick_offset -= SHARE_ROWS;
        if (a == SHARE_NEXT && v->pick_offset + SHARE_ROWS < g_app.song_count) v->pick_offset += SHARE_ROWS;
        if (a == SHARE_PREV || a == SHARE_NEXT) v->pick_index = v->pick_offset;
        if (a == SHARE_SEND && v->pick_index >= 0 && v->pick_index < g_app.song_count) {
            strcpy(v->local, g_app.songs[v->pick_index].name);
            v->confirm = true;
        }
        return;
    }
    if (a == SHARE_BACK) v->open = false;
    if (a == SHARE_RETRY) launch(CATALOG, 0);
    if (a == SHARE_PREV && v->offset >= SHARE_ROWS) launch(CATALOG, v->offset - SHARE_ROWS);
    if (a == SHARE_NEXT && v->more) launch(CATALOG, v->offset + SHARE_ROWS);
    if (a == SHARE_REMOVE && share_mine()) v->removing = true;
    if (a == SHARE_SEND && v->from_mixes) {
        if (!g_app.song_count) return;
        v->picking = true;
        v->pick_index = g_app.song_sel >= 0 ? g_app.song_sel : 0;
        v->pick_offset = v->pick_index / SHARE_ROWS * SHARE_ROWS;
    } else if (a == SHARE_SEND && v->local[0]) v->confirm = true;
    if (a == SHARE_GET && v->selected >= 0 && v->selected < v->count) {
        if (g_app.song_count >= SONGS_MAX) strcpy(v->status, "Local song list full");
        else launch(DOWNLOAD, v->offset);
    }
}

void share_row_label(int row, char *s, size_t n) {
    const SharedSong *song = &g_share.rows[row];
    snprintf(s, n, "#%d   %.16s     %d BPM   %d KB%s", song->id, song->title,
             song->bpm, (song->bytes + 1023) / 1024, song->mine ? "   YOURS" : "");
}

bool share_mine(void) {
    return g_share.selected >= 0 && g_share.selected < g_share.count && g_share.rows[g_share.selected].mine;
}

bool share_upload_label(char *s, size_t n) {
    if (g_share.from_mixes) {
        snprintf(s, n, "%s", g_app.song_count ? "PICK A SAVED SONG TO UPLOAD" : "SAVE A SONG FIRST TO UPLOAD");
        return g_app.song_count > 0;
    } else if (g_share.local[0]) snprintf(s, n, "UPLOAD SAVED   %.16s", g_share.local);
    else snprintf(s, n, "SAVE A SONG FIRST TO UPLOAD");
    return g_share.local[0];
}

int share_pick_count(void) {
    int n = g_app.song_count - g_share.pick_offset;
    return n > SHARE_ROWS ? SHARE_ROWS : n;
}
#endif
