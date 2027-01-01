// Run in a private temporary directory. Stub transport records whether a POST
// was made and saves the exact body for the service's integration tests.
#include <3ds.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core.h"
#include "share.h"
#include "share_pack.h"
#include "wav.h"

AppState g_app;
static int posts, gets, withdrawals;
static const char token[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
void release_all(void) {}
void shots_hush(void) {}
void mix_stop(void) {}
void seq_toggle_play(void) {}
void tape_play(bool on) { (void)on; }
SeqStatus seq_status(void) { return (SeqStatus){0}; }
BounceState bounce_state(float *at) { (void)at; return BOUNCE_OFF; }
void notice(const char *msg) { (void)msg; }
void refresh_songs(void) {
    g_app.song_count = song_list(SONGS_ROOT, g_app.songs, SONGS_MAX, false);
}
int share_http(const char *url, const char *upload, const char *dest, int limit) {
    assert(strstr(url, "https://") == url);
    assert(limit == 512);
    FILE *f = fopen(dest, "wb");
    assert(f);
    if (strstr(url, "/1/unpublish")) {
        assert(upload && !strcmp(upload, "./.share-keys/1.key"));
        withdrawals++;
        fputs("removed\n", f);
    } else if (upload) {
        posts++;
        assert(!rename(upload, "sent.vmx"));
        fprintf(f, "1\t%s\n", token);
    } else {
        gets++;
        fputs("VMS1\n", f);
        if (!withdrawals) fputs("1\t123\t4500\tSELECTED\n", f);
    }
    assert(!fclose(f));
    return upload && !withdrawals ? 201 : 200;
}

static void save(const char *name, int bpm) {
    SaveState s = {0};
    strcpy(s.name, name);
    s.bpm = bpm;
    for (int i = 0; i < SEQ_SLOTS; i++) s.slots[i].len = SEQ_STEPS;
    for (int i = 0; i < PARTS; i++) {
        sampler_edit_default(&s.parts[i].take);
        s.parts[i].pe.cur.unison = s.parts[i].pe.snap[0].unison = s.parts[i].pe.snap[1].unison = 1;
    }
    for (int i = 0; i < SHOT_PADS; i++) shot_pad_default(&s.shot[i]);
    s.arp = (SeqArp){false, ARP_UP, ARP_16TH, 1};
    s.has_edit = true;
    assert(song_save_state(SONGS_ROOT, name, &s));
}

int main(void) {
    save("PRIVATE", 101);
    save("SELECTED", 123);
    int16_t data[] = {1, -4, 50, 0};
    assert(wav_write("songs/SELECTED/shot8.wav", data, 4, SAMPLER_RATE));
    assert(wav_write("songs/SELECTED/drum4.wav", data, 4, SAMPLER_RATE));
    assert(wav_write("songs/SELECTED/part3.wav", data, 4, SAMPLER_RATE));
    assert(wav_write("songs/SELECTED/tape2.wav", data, 4, TAPE_RATE));
    assert(storage_write_file("songs/SELECTED/secret.txt", "NEVER SEND", 10));
    refresh_songs();
    g_app.song_sel = 1;
    g_app.song_rows = 5;
    strcpy(g_app.song_name, "PRIVATE");
    share_open();
    share_shutdown();
    assert(gets == 1 && posts == 0 && g_share.count == 1);
    assert(!share_mine());
    share_action(SHARE_REMOVE);
    share_action(SHARE_UNPUBLISH);
    assert(!g_share.removing && !g_share.busy);
    assert(!strcmp(g_share.local, "SELECTED"));
    share_action(SHARE_PUBLISH);  // out of sequence
    share_action(SHARE_SEND);
    share_action(SHARE_SEND);     // a double press cannot publish
    assert(g_share.confirm && !g_share.busy);
    share_action(SHARE_BACK);
    share_shutdown();
    assert(!g_share.confirm && posts == 0 && access("sent.vmx", F_OK));
    share_action(SHARE_SEND);
    share_action(SHARE_PUBLISH);
    share_shutdown();
    assert(posts == 1 && gets == 2);
    assert(share_mine());
    share_action(SHARE_REMOVE);
    assert(g_share.removing);
    share_action(SHARE_BACK);
    assert(!g_share.removing && !withdrawals);
    share_action(SHARE_REMOVE);
    share_action(SHARE_UNPUBLISH);
    share_shutdown();
    assert(withdrawals == 1 && !g_share.count && access("./.share-keys/1.key", F_OK));
    assert(!access("songs/SELECTED/song.vms", F_OK));
    SongInfo song;
    assert(share_unpack("sent.vmx", "stage", &song));
    assert(song.bpm == 123 && !strcmp(song.name, "SELECTED"));
    assert(!share_unpack("sent.vmx", "stage", &song));
    assert(access("stage/secret.txt", F_OK) && !access("stage/tape2.wav", F_OK));
    char saved[SONG_NAME_MAX + 1];
    assert(share_install(SONGS_ROOT, "stage", song.name, saved));
    assert(!strcmp(saved, "SELECTED-2"));
    assert(!access("songs/SELECTED/secret.txt", F_OK));
    assert(share_pack("songs/SELECTED-2", "copy.vmx"));
    assert(share_unpack("copy.vmx", "stage", &song) && !strcmp(song.name, "SELECTED-2"));
    share_cleanup("stage");
    share_action(SHARE_BACK);
    g_app.page = PAGE_HOME;
    share_open();
    share_shutdown();
    assert(g_share.from_mixes && !g_share.local[0]);
    share_action(SHARE_SEND);
    assert(g_share.picking && posts == 1);
    g_share.pick_index = 0;
    share_action(SHARE_SEND);
    assert(g_share.confirm && !strcmp(g_share.local, "PRIVATE"));
    share_action(SHARE_BACK);
    share_action(SHARE_BACK);
    share_action(SHARE_BACK);
    assert(!g_share.open && posts == 1);
    puts("Consent, cancel, selection, unpublish, private files, audio and duplicate installs OK");
    return 0;
}
