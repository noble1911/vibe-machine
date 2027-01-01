// VMX1: signature, 24 little-endian byte counts, then the non-empty slots.
// Only named song data crosses the network. Never send autosaves, backups or a
// directory listing. Both the server and clients use this same importer.
#include "share_pack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

static const char *const names[] = {
    "song.vms", "part1.wav", "part2.wav", "part3.wav",
    "tape1.wav", "tape2.wav", "tape3.wav", "tape4.wav",
    "drum1.wav", "drum2.wav", "drum3.wav", "drum4.wav",
    "drum5.wav", "drum6.wav", "drum7.wav", "drum8.wav",
    "shot1.wav", "shot2.wav", "shot3.wav", "shot4.wav",
    "shot5.wav", "shot6.wav", "shot7.wav", "shot8.wav"
};
enum { FILES = sizeof(names) / sizeof(*names) };
static bool path_for(char *path, const char *dir, int i) {
    return snprintf(path, 256, "%s/%s", dir, names[i]) < 256;
}
static bool tape(int i) { return i >= 4 && i < 8; }

static bool size_ok(int i, uint32_t n) {
    if (!i) return n >= 12 && n <= 28672 + 12;
    int limit = tape(i) ? TAPE_FRAMES : i < 4 ? SAMPLER_MAX_FRAMES : i < 16 ? 2 * SAMPLER_RATE : SHOT_MAX_FRAMES;
    return !n || (!(n & 1) && n > 44 && n <= (uint32_t)limit * 2 + 44);
}
static uint32_t u32(const unsigned char *p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static bool transfer(FILE *in, FILE *out, int i, uint32_t n) {
    unsigned char buf[8192];
    const uint32_t rate = tape(i) ? TAPE_RATE : SAMPLER_RATE;
    for (bool first = true; n; first = false) {
        size_t count = n < sizeof(buf) ? n : sizeof(buf);
        if (fread(buf, 1, count, in) != count) return false;
        if (first && i) {
            if (memcmp(buf, "RIFF", 4) || u32(buf + 4) != n - 8 || memcmp(buf + 8, "WAVEfmt ", 8) ||
                u32(buf + 16) != 16 || u32(buf + 20) != 65537 || u32(buf + 24) != rate ||
                u32(buf + 28) != 2 * rate || u32(buf + 32) != 0x00100002 ||
                memcmp(buf + 36, "data", 4) || u32(buf + 40) != n - 44) return false;
        } else if (first) {
            if (memcmp(buf, "VIBE\022\0", 6) || 12u + buf[6] + 256u * buf[7] != n) return false;
        }
        if (fwrite(buf, 1, count, out) != count) return false;
        n -= count;
    }
    return true;
}
bool share_pack(const char *dir, const char *file) {
    char path[256];
    const char *slash = strrchr(dir, '/');
    const char *name = slash ? slash + 1 : dir;
    char clean[SONG_NAME_MAX + 1];
    song_clean_name(name, clean);
    if (strcmp(name, clean)) return false;
    uint32_t lengths[FILES] = {0};
    struct stat st;
    for (int i = 0; i < FILES; i++) {
        if (!path_for(path, dir, i)) return false;
        if (stat(path, &st)) {
            if (i && errno == ENOENT) continue;
            return false;
        }
        if (!S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > SHARE_MAX || !size_ok(i, st.st_size)) return false;
        lengths[i] = st.st_size;
    }
    FILE *out = fopen(file, "wb");
    if (!out) return false;
    bool ok = fwrite("VMX1", 1, 4, out) == 4 && fwrite(lengths, sizeof(lengths), 1, out) == 1;
    for (int i = 0; ok && i < FILES; i++) {
        if (!lengths[i]) continue;
        path_for(path, dir, i);
        if (!i) {
            unsigned char *data = malloc(28672 + 12);
            ok = data && storage_export_shared(path, name, data, lengths[i]) &&
                 fwrite(data, 1, lengths[i], out) == lengths[i];
            free(data);
            continue;
        }
        FILE *in = fopen(path, "rb");
        ok = in && transfer(in, out, i, lengths[i]) && fgetc(in) == EOF && !ferror(in);
        if (in) fclose(in);
    }
    if (fclose(out)) ok = false;
    if (!ok) remove(file);
    return ok;
}
void share_cleanup(const char *dir) {
    char path[256];
    for (int i = 0; i < FILES; i++) if (path_for(path, dir, i)) remove(path);
    rmdir(dir);
}

bool share_unpack(const char *file, const char *dir, SongInfo *info) {
    char path[256], clean[SONG_NAME_MAX + 1], magic[4];
    uint32_t lengths[FILES];
    if (mkdir(dir, 0700)) return false;  // never write into an existing song
    FILE *in = fopen(file, "rb");
    bool ok = in && fread(magic, 1, 4, in) == 4 && !memcmp(magic, "VMX1", 4) &&
              fread(lengths, sizeof(lengths), 1, in) == 1;
    for (int i = 0; ok && i < FILES; i++) {
        ok = size_ok(i, lengths[i]) && path_for(path, dir, i);
        if (!ok || !lengths[i]) continue;
        FILE *out = fopen(path, "wb");
        ok = out && transfer(in, out, i, lengths[i]);
        if (out && fclose(out)) ok = false;
    }
    if (ok) ok = fgetc(in) == EOF && !ferror(in);
    if (in) fclose(in);
    SaveState *s = ok ? malloc(sizeof(*s)) : NULL;
    ok = s && path_for(path, dir, 0) && storage_load_shared(path, s);
    if (ok) {
        song_clean_name(s->name, clean);
        ok = !strcmp(s->name, clean);
        if (ok) {
            strcpy(info->name, clean);
            info->bpm = s->bpm;
        }
    }
    free(s);
    if (!ok) share_cleanup(dir);
    return ok;
}

bool share_install(const char *root, const char *stage, const char *name, char saved[SONG_NAME_MAX + 1]) {
    char path[256], clean[SONG_NAME_MAX + 1];
    struct stat st;
    song_clean_name(name, clean);
    if (strcmp(clean, name)) return false;
    for (int k = 1; k <= SONGS_MAX + 1; k++) {
        if (k == 1) strcpy(saved, clean);
        else {
            char suffix[12];
            snprintf(suffix, sizeof(suffix), "-%d", k);
            int end = SONG_NAME_MAX - strlen(suffix);
            if (end > (int)strlen(clean)) end = (int)strlen(clean);
            while (end && clean[end - 1] == ' ') end--;
            snprintf(saved, SONG_NAME_MAX + 1, "%.*s%s", end, clean, suffix);
        }
        if (snprintf(path, sizeof(path), "%s/%s", root, saved) >= (int)sizeof(path)) return false;
        if (!stat(path, &st)) continue;
        return errno == ENOENT && rename(stage, path) == 0;
    }
    return false;
}
