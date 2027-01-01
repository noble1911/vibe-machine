// riffs.c -- keep personal riffs outside the song directory. No samples,
// patches or song metadata travel with a riff.
#include "riffs.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "core.h"

#define MAX_RIFFS 256
#define FACTORY_COUNT (GROOVE_GENRES * GROOVES)
typedef struct {
    char name[24];
    int genre, kind, bars, id;
    RiffPreview preview;
} Entry;

static Entry s_saved[MAX_RIFFS];
static int s_count;
static bool s_scanned;

// Build the miniature once, when a preset page changes or a file is read.
// The audio thread and both renderers only ever see the finished pattern.
static void render_preview(Entry *e, const SeqPattern *p) {
    RiffPreview *m = &e->preview;
    const int len = seq_len(p), scale = len > RIFF_COLUMNS ? 2 : 1;
    *m = (RiffPreview){.width = (uint8_t)(len / scale)};
    if (e->kind == GROOVE_DRUMS) {
        // Kick, snare/clap, tom, rim, closed hat, open hat and crash.
        static const int row[SEQ_LANES] = {0, 1, 4, 5, 1, 3, 2, 6};
        for (int s = 0; s < len; s++)
            for (int lane = 0; lane < SEQ_LANES; lane++)
                if (p->drums[s] & (1 << lane)) m->dots[s / scale] |= 1 << row[lane];
        return;
    }
    int lo = 127, hi = 0;
    for (int i = 0; i < p->count; i++) {
        if (p->notes[i].pitch < lo) lo = p->notes[i].pitch;
        if (p->notes[i].pitch > hi) hi = p->notes[i].pitch;
    }
    for (int i = 0; i < p->count; i++) {
        const SeqRollNote *n = &p->notes[i];
        const int y = hi == lo ? RIFF_ROWS / 2 : ((n->pitch - lo) * (RIFF_ROWS - 1) + (hi - lo) / 2) / (hi - lo);
        for (int s = n->step; s < n->step + n->len && s < len; s++) {
            m->dots[s / scale] |= 1 << y;
            if (s / scale > n->step / scale) m->held[s / scale] |= 1 << y;
        }
    }
}

// VMR1, then genre + 1 (0 = untagged), kind, steps, note count, payload
// and FNV-1a. As in storage.c, multi-byte fields are little endian.
// Each note takes 5 bytes. A drum step takes 10 plus the shared accent mask.
#define VMR_SIZE (8 + 8 + SEQ_STEPS_MAX * 10 + 4)
_Static_assert(SEQ_NOTES * 5 <= VMR_SIZE - 12, "room for a full roll");
static uint32_t riff_sum(const uint8_t *buf, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) h = (h ^ buf[i]) * 16777619u;
    return h;
}

static void riff_path(char *path, const char *name) {
    snprintf(path, STORAGE_PATH_MAX, RIFF_ROOT "/%s.vmr", name);
}

static bool write_riff(const char *path, const Entry *e, const SeqPattern *p) {
    uint8_t buf[VMR_SIZE] = {'V','M','R','1', (uint8_t)(e->genre + 1), (uint8_t)e->kind, p->len, p->count};
    size_t pos = 8;
    if (e->kind == GROOVE_DRUMS) {
        memcpy(buf + pos, &p->accents, 8);
        pos += 8;
        for (int s = 0; s < p->len; s++, pos += 10) {
            buf[pos] = p->drums[s];
            buf[pos + 1] = p->ghost[s];
            memcpy(buf + pos + 2, &p->late[s], 4);
            memcpy(buf + pos + 6, &p->again[s], 4);
        }
    } else {
        for (int i = 0; i < p->count; i++, pos += 5) {
            const SeqRollNote *n = &p->notes[i];
            const uint8_t fields[5] = {n->step, n->pitch, n->len, n->vel, n->flags};
            memcpy(buf + pos, fields, 5);
        }
    }
    const uint32_t sum = riff_sum(buf, pos);
    memcpy(buf + pos, &sum, 4);
    return storage_write_file(path, buf, pos + 4);
}

typedef struct { Entry item; SeqPattern pattern; } Riff;
static bool read_one(const char *path, void *out) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t buf[VMR_SIZE + 1];
    const size_t size = fread(buf, 1, sizeof(buf), f);
    const bool ok = !ferror(f);
    fclose(f);
    if (!ok || size < 12 || size > VMR_SIZE || memcmp(buf, "VMR1", 4)) return false;
    const int genre = buf[4] - 1, kind = buf[5], len = buf[6], count = buf[7];
    if (genre >= GROOVE_GENRES || kind >= GROOVE_KINDS || (len != 16 && len != 32 && len != 64)) return false;
    const bool drums = kind == GROOVE_DRUMS;
    if (drums ? count != 0 : count < 1 || count > SEQ_NOTES) return false;
    if (size != 12u + (drums ? 8u + len * 10u : count * 5u)) return false;
    const uint32_t sum = riff_sum(buf, size - 4);
    if (memcmp(buf + size - 4, &sum, 4)) return false;
    Riff *r = out;
    SeqPattern *p = &r->pattern;
    memset(p, 0, sizeof(*p));
    p->len = (uint8_t)len;
    p->count = (uint8_t)count;
    size_t pos = 8;
    if (drums) {
        bool any = false;
        memcpy(&p->accents, buf + pos, 8);
        pos += 8;
        for (int s = 0; s < len; s++, pos += 10) {
            p->drums[s] = buf[pos];
            p->ghost[s] = buf[pos + 1];
            memcpy(&p->late[s], buf + pos + 2, 4);
            memcpy(&p->again[s], buf + pos + 6, 4);
            any |= p->drums[s] != 0;
        }
        if (!any) return false;
    } else {
        for (int i = 0; i < count; i++, pos += 5) {
            const uint8_t *b = buf + pos;
            if (b[0] >= len || b[1] > 127 || !b[2] || b[2] > SEQ_STEPS_MAX || !b[3] || (b[4] & 12)) return false;
            p->notes[i] = (SeqRollNote){b[0], b[1], b[2], b[3], 0, b[4]};
        }
    }
    r->item.genre = genre;
    r->item.kind = kind;
    r->item.bars = seq_bars(p);
    // Two files may hold identical notes under different names.
    const uint32_t key = riff_sum((const uint8_t *)r->item.name, strlen(r->item.name));
    r->item.id = FACTORY_COUNT + (int)((sum ^ key) & 0x3fffffff);
    render_preview(&r->item, p);
    return true;
}

static int compare_entries(const void *a, const void *b) {
    return strcmp(((const Entry *)a)->name, ((const Entry *)b)->name);
}

static int find_saved(const char *name) {
    for (int i = 0; i < s_count; i++)
        if (!strcmp(name, s_saved[i].name)) return i;
    return -1;
}

// Scan once, never while drawing. Include the recoverable siblings left
// when power was lost half-way through a replace.
static void scan(void) {
    if (s_scanned) return;
    s_count = 0;
    DIR *dir = opendir(RIFF_ROOT);
    if (!dir) return;
    struct dirent *d;
    while (s_count < MAX_RIFFS && (d = readdir(dir))) {
        const char *dot = strchr(d->d_name, '.');
        // FAT can report short names with their extension capitalised.
        if (!dot || (strcasecmp(dot, ".vmr") && strcasecmp(dot, ".vmr.bak") && strcasecmp(dot, ".vmr.new"))) continue;
        const size_t n = (size_t)(dot - d->d_name);
        if (!n || n > SONG_NAME_MAX) continue;
        char name[SONG_NAME_MAX + 1] = {0}, clean[SONG_NAME_MAX + 1], path[STORAGE_PATH_MAX];
        memcpy(name, d->d_name, n);
        song_clean_name(name, clean);
        if (strcmp(name, clean) || find_saved(name) >= 0) continue;
        riff_path(path, name);
        Riff r = {0};
        strcpy(r.item.name, name);
        if (!storage_read_newest(path, read_one, &r)) continue;
        s_saved[s_count++] = r.item;
    }
    closedir(dir);
    qsort(s_saved, s_count, sizeof(Entry), compare_entries);
    s_scanned = true;
}

// A drum pattern always goes to drums. Bass, keys and synth are filters
// for any melodic part, each with its own last selection.
static bool s_mine, s_genres, s_saving, s_replace, s_all_parts;
static int s_genre[2] = {0, -1};
static int s_kind[PARTS] = {GROOVE_BASS, GROOVE_KEYS, GROOVE_SYNTH};
static int s_track, s_page, s_total;
static Entry s_page_items[RIFF_PAGE];
static Riff s_draft;
static int s_source, s_slot;
static SeqPattern s_snapshot;
static int s_snapshot_id[PARTS + 1];
static int kind_for(int track) { return track == PARTS ? GROOVE_DRUMS : s_kind[track]; }
int riffs_track(void) { return s_saving ? s_source : s_track; }

RiffTrack riffs_info(int track) {
    const SeqPattern *p = s_saving ? &s_snapshot : &g_app.pattern;
    const int id = s_saving ? s_snapshot_id[track] : groove_here(track);
    const bool drums = track == PARTS;
    static const int colours[] = {1, 3, 2, 0};
    RiffTrack info = {.colour = colours[track], .sound = -1, .empty = true};
    if (drums) {
        info.instrument = g_app.kit.edited ? "CUSTOM KIT" : drum_kit_name(g_app.kit.kit);
        for (int s = 0; s < seq_len(p); s++) if (p->drums[s]) info.empty = false;
    } else {
        info.sound = track == g_app.part ? g_app.sound : g_app.parts[track].sound;
        info.instrument = info.sound == SOUND_CREW && g_app.crew[track].name[0] ?
                          g_app.crew[track].name : sound_get(info.sound)->name;
        for (int i = 0; i < p->count; i++)
            if (p->notes[i].part == track && p->notes[i].step < seq_len(p)) info.empty = false;
    }
    info.name = info.empty ? "EMPTY" : drums ? "YOUR BEAT" : "YOUR NOTES";
    if (id >= 0 && id < FACTORY_COUNT) info.name = groove_name(id / GROOVES, id % GROOVES);
    if (id >= FACTORY_COUNT)
        for (int i = 0; i < s_count; i++)
            if (s_saved[i].id == id) { info.name = s_saved[i].name; break; }
    return info;
}

int riffs_slot(void) { return s_saving ? s_slot : g_app.seq.slot; }

const char *riffs_hint(void) {
    const int track = riffs_track();
    if (s_genres) return s_saving ? "Choose a tag for this riff" : "Pick a genre or browse all genres";
    else if (s_saving) return "Only this track is saved. Your song stays as it is.";
    else if (s_mine) return "Tap a saved riff to load it with your current sound";
    else if (track == PARTS && g_app.kit.edited) return "Tap a beat to change the hits. Your custom kit stays.";
    else if (track == PARTS) return g_app.groove_sounds ? "Load the beat and its suggested kit" : "Load the beat and keep your kit";
    else return g_app.groove_sounds ? "Load the riff and its suggested instrument" : "Load the notes and keep your instrument";
}

static void refresh(int page) {
    const int genre = s_genre[s_mine], kind = kind_for(s_track);
    s_page = page;
    s_total = 0;
    memset(s_page_items, 0, sizeof(s_page_items));
    if (s_mine) {
        scan();
        for (int i = 0; i < s_count; i++) {
            const Entry *e = &s_saved[i];
            const bool match = s_all_parts && s_track != PARTS ? e->kind != GROOVE_DRUMS : e->kind == kind;
            if (!match || (genre >= 0 && e->genre != genre)) continue;
            const int row = s_total++ - page * RIFF_PAGE;
            if (row >= 0 && row < RIFF_PAGE) s_page_items[row] = *e;
        }
    } else {
        s_total = (genre < 0 ? GROOVE_GENRES : 1) * GROOVES_PER_KIND;
        for (int row = 0; row < RIFF_PAGE; row++) {
            const int k = page * RIFF_PAGE + row;
            if (k >= s_total) break;
            const int g = genre < 0 ? k / GROOVES_PER_KIND : genre, i = kind * GROOVES_PER_KIND + k % GROOVES_PER_KIND;
            Entry *e = &s_page_items[row];
            e->genre = g;
            e->kind = kind;
            e->id = g * GROOVES + i;
            snprintf(e->name, sizeof(e->name), "%s", groove_name(g, i));
            SeqPattern p;
            groove_make(g, i, &p);
            e->bars = seq_bars(&p);
            render_preview(e, &p);
        }
    }
}

void riffs_open(int track) {
    s_genres = s_saving = s_replace = false;
    s_track = track >= 0 && track <= PARTS ? track : g_app.part;
    refresh(0);
}

static void draft_source(int track) {
    s_source = track;
    s_draft.item.kind = kind_for(track);
    SeqPattern *p = &s_draft.pattern;
    memset(p, 0, sizeof(*p));
    p->len = (uint8_t)seq_len(&s_snapshot);
    if (track == PARTS) {
        for (int s = 0; s < p->len; s++) {
            p->drums[s] = s_snapshot.drums[s];
            p->ghost[s] = s_snapshot.ghost[s];
            p->late[s] = s_snapshot.late[s];
            p->again[s] = s_snapshot.again[s];
            p->accents |= s_snapshot.accents & (1ull << s);
        }
    } else {
        for (int i = 0; i < s_snapshot.count; i++) {
            SeqRollNote n = s_snapshot.notes[i];
            if (n.part != track || n.step >= p->len) continue;
            n.part = 0;
            p->notes[p->count++] = n;
        }
    }
}

static bool has_notes(void) {
    const SeqPattern *p = &s_draft.pattern;
    if (p->count) return true;
    for (int i = 0; i < p->len; i++) if (p->drums[i]) return true;
    return false;
}

static void store_draft(void) {
    Entry *e = &s_draft.item;
    char path[STORAGE_PATH_MAX];
    riff_path(path, e->name);
    scan();
    if (!s_replace && storage_exists(path)) {
        s_replace = true;
        return;
    }
    s_replace = false;
    int index = find_saved(e->name);
    if (index < 0 && s_count == MAX_RIFFS) {
        notice("RIFF LIBRARY FULL");
        return;
    }
    mkdir(RIFF_ROOT, 0777);
    if (!write_riff(path, e, &s_draft.pattern) || !storage_read_newest(path, read_one, &s_draft)) {
        notice("COULD NOT SAVE RIFF");
        return;
    }
    if (index < 0) index = s_count++;
    s_saved[index] = *e;
    groove_saved(s_slot, &s_snapshot, s_source, e->id);
    s_scanned = true;
    qsort(s_saved, s_count, sizeof(Entry), compare_entries);
    s_saving = false;
    s_mine = true;
    s_all_parts = false;
    s_track = s_source;
    if (s_track < PARTS) s_kind[s_track] = e->kind;
    s_genre[true] = -1;
    int before = 0;
    for (int i = 0; i < s_count && strcmp(e->name, s_saved[i].name); i++) before += s_saved[i].kind == e->kind;
    refresh(before / RIFF_PAGE);
    notice("SAVED TO MY RIFFS");
}

void riffs_named(const char *name) {
    if (!s_saving || s_replace || !name || !name[0] || !has_notes()) return;
    song_clean_name(name, s_draft.item.name);
    store_draft();
}

static bool pick(const Entry *e) {
    if (!s_mine) return groove_pick(e->genre, e->id % GROOVES);
    Riff r = {0};
    char path[STORAGE_PATH_MAX];
    riff_path(path, e->name);
    strcpy(r.item.name, e->name);
    if (!storage_read_newest(path, read_one, &r) || r.item.kind != e->kind || r.item.id != e->id) {
        s_scanned = false;
        refresh(0);
        notice("RIFF CHANGED OR DAMAGED");
        return false;
    }
    return place_riff(&r.pattern, s_track, e->id);
}

RiffResult riffs_tap(int action) {
    if (action == RF_CLOSE) return RIFF_CLOSE;
    if (action == RF_BACK) {
        if (s_genres) s_genres = false;
        else if (s_replace) s_replace = false;
        else s_saving = false;
    } else if (s_replace) {
        if (action == RF_REPLACE) store_draft();
    } else if (s_genres) {
        if (action >= RF_ALL && action < RF_TRACK) {
            const int g = action - RF_GENRE;
            if (s_saving) s_draft.item.genre = g;
            else {
                s_genre[s_mine] = g;
                refresh(0);
            }
            s_genres = false;
        }
    } else if (action == RF_GENRES) {
        s_genres = true;
    } else if (action >= RF_TRACK && action < RF_KIND) {
        const int t = action - RF_TRACK;
        if (s_saving) draft_source(t);
        else {
            s_track = t;
            refresh(0);
            return RIFF_TRACK;
        }
    } else if (action >= RF_KIND && action < RF_PICK) {
        if (s_saving && s_source < PARTS && action != RF_KIND) s_draft.item.kind = action - RF_KIND;
        else if (!s_saving && s_track < PARTS) {
            if (action == RF_KIND && !s_mine) return RIFF_STAY;
            s_all_parts = action == RF_KIND;
            if (!s_all_parts) s_kind[s_track] = action - RF_KIND;
            refresh(0);
        }
    } else if (s_saving) {
        if (action == RF_NAME && has_notes()) return RIFF_KEYBOARD;
    } else if (action == RF_SAVE) {
        s_saving = true;
        s_slot = seq_status().slot;
        seq_get_slot(s_slot, &s_snapshot);  // song mode can move on while naming it
        for (int t = 0; t <= PARTS; t++) s_snapshot_id[t] = groove_at(s_slot, &s_snapshot, t);
        s_draft.item.genre = s_genre[s_mine];
        draft_source(s_track);
    } else if (action == RF_FACTORY || action == RF_MINE) {
        s_mine = action == RF_MINE;
        s_all_parts = s_mine;
        if (s_mine) s_genre[true] = -1;
        refresh(0);
    } else if (action == RF_PREV_GENRE || action == RF_NEXT_GENRE) {
        const int n = GROOVE_GENRES + 1;
        s_genre[s_mine] = (s_genre[s_mine] + 1 + (action == RF_NEXT_GENRE ? 1 : n - 1)) % n - 1;
        refresh(0);
    } else if (action == RF_TEMPO && !s_mine && s_genre[false] >= 0) groove_tempo(s_genre[false]);
    else if (action == RF_SOUND && !s_mine) g_app.groove_sounds = !g_app.groove_sounds;
    else if (action == RF_UNDO) undo_step(false);
    else if (action == RF_PREV && s_page > 0) refresh(s_page - 1);
    else if (action == RF_NEXT && (s_page + 1) * RIFF_PAGE < s_total) refresh(s_page + 1);
    else if (action >= RF_PICK && action < RF_PICK + RIFF_PAGE) {
        const Entry *e = &s_page_items[action - RF_PICK];
        if (e->name[0]) {
            if (s_track < PARTS && g_app.part != s_track) switch_part(s_track);
            if (pick(e)) return RIFF_TRACK;
        }
    }
    return RIFF_STAY;
}

// One set of hit boxes and labels. Android scales these to its native sheet.
static RiffCell *cell(RiffLayout *layout, int x, int y, int w, int h, int action, int colour, bool selected, const char *text) {
    if (layout->count >= RIFF_CELLS) return NULL;
    RiffCell *c = &layout->cells[layout->count++];
    *c = (RiffCell){.x=x, .y=y, .w=w, .h=h, .action=action, .colour=colour, .selected=selected};
    snprintf(c->label, sizeof(c->label), "%.47s", text);
    return c;
}

static void tracks(RiffLayout *layout, int y, int track, int kind) {
    static const char *const names[] = {"PART 1", "PART 2", "PART 3", "DRUMS"};
    for (int k = 0; k <= PARTS; k++) {
        const int t = (k + PARTS) % (PARTS + 1);
        const RiffTrack info = riffs_info(t);
        RiffCell *b = cell(layout, 4 + k * 79, y, 74, 31, RF_TRACK + t, info.colour, track == t, names[t]);
        if (b) snprintf(b->detail, sizeof(b->detail), "%.39s", info.instrument);
    }
    if (track == PARTS) {
        cell(layout, 4, y + 36, 311, 19, RF_LABEL, -1, false, s_saving ? "DRUM HITS ONLY" : "BEATS   /   DRUMS ONLY");
    } else {
        const bool all = s_mine && !s_saving;
        const int w = all ? 68 : 91;
        cell(layout, 4, y + 36, 37, 19, RF_LABEL, -1, false, "TYPE");
        for (int k = all ? 0 : 1; k < GROOVE_KINDS; k++) {
            const int x = 44 + (all ? k : k - 1) * w;
            const bool active = all && s_all_parts ? k == 0 : k == kind;
            cell(layout, x, y + 36, w - 2, 19, RF_KIND + k, 4, active, k ? groove_kind_name(k) : "ALL");
        }
    }
}

void riffs_layout(RiffLayout *layout, bool close_button) {
    layout->count = 0;
    const int genre = s_saving ? s_draft.item.genre : s_genre[s_mine];
    const char *tag = genre < 0 ? (s_saving ? "NO GENRE" : "ALL GENRES") : groove_genre_name(genre);
    char buf[48];
    if (close_button) cell(layout, 269, 2, 46, 21, RF_CLOSE, 0, false, "DONE");
    const int edge = close_button ? 264 : 315;
    if (s_genres || s_saving) {
        cell(layout, 4, 2, 62, 21, RF_BACK, 2, false, "< BACK");
        snprintf(buf, sizeof(buf), "SAVE RIFF FROM %c", 'A' + s_slot);
        cell(layout, 69, 2, edge - 69, 21, RF_LABEL, -1, false, s_genres ? "CHOOSE GENRE" : buf);
    }
    if (s_genres) {
        cell(layout, 4, 32, 311, 28, RF_ALL, 1, genre < 0, s_saving ? "NO GENRE" : "ALL GENRES");
        for (int g = 0; g < GROOVE_GENRES; g++)
            cell(layout, 4 + (g % 3) * 105, 67 + g / 3 * 37, 101, 31, RF_GENRE + g, g, g == genre, groove_genre_name(g));
    } else if (s_replace) {
        cell(layout, 4, 46, 311, 24, RF_LABEL, -1, false, "REPLACE THIS SAVED RIFF?");
        cell(layout, 4, 75, 311, 28, RF_LABEL, -1, false, s_draft.item.name);
        cell(layout, 4, 136, 152, 36, RF_BACK, 2, false, "CANCEL");
        cell(layout, 162, 136, 153, 36, RF_REPLACE, 0, false, "REPLACE");
    } else if (s_saving) {
        cell(layout, 4, 30, 311, 20, RF_LABEL, -1, false, "CHOOSE ONE TRACK AND CATEGORY");
        tracks(layout, 51, s_source, s_draft.item.kind);
        snprintf(buf, sizeof(buf), "GENRE   %s   >", tag);
        cell(layout, 4, 113, 311, 25, RF_GENRES, 4, false, buf);
        const int bars = seq_bars(&s_snapshot);
        snprintf(buf, sizeof(buf), "%d BAR%s   /   %s", bars, bars == 1 ? "" : "S", s_source == PARTS ? "HITS AND ACCENTS" : "NOTES ONLY");
        cell(layout, 4, 143, 311, 21, RF_LABEL, -1, false, buf);
        if (has_notes()) cell(layout, 4, 173, 311, 35, RF_NAME, 1, false, "NAME AND SAVE");
        else cell(layout, 4, 173, 311, 35, RF_LABEL, -1, false, "EMPTY TRACK. PICK ANOTHER");
    } else {
        cell(layout, 4, 2, 88, 21, RF_FACTORY, 2, !s_mine, "PRESETS");
        cell(layout, 97, 2, 89, 21, RF_MINE, 2, s_mine, "MY RIFFS");
        cell(layout, 191, 2, edge - 191, 21, RF_SAVE, 1, false, "SAVE RIFF");
        tracks(layout, 28, s_track, kind_for(s_track));
        cell(layout, 4, 88, 19, 19, RF_PREV_GENRE, 4, false, "<");
        const int end = s_mine ? 296 : 127;
        cell(layout, 27, 88, end - 31, 19, RF_GENRES, 4, false, tag);
        cell(layout, end, 88, 19, 19, RF_NEXT_GENRE, 4, false, ">");
        if (!s_mine) {
            if (genre >= 0) {
                snprintf(buf, sizeof(buf), "SET %d BPM", groove_bpm(genre));
                cell(layout, 151, 88, 81, 19, RF_TEMPO, 2, false, buf);
            } else cell(layout, 151, 88, 81, 19, RF_LABEL, -1, false, "PICK GENRE");
            if (s_track == PARTS && g_app.kit.edited)
                cell(layout, 237, 88, 78, 19, RF_LABEL, -1, false, "YOUR KIT");
            else {
                snprintf(buf, sizeof(buf), "%s %s", s_track == PARTS ? "KIT" : "SOUND", g_app.groove_sounds ? "ON" : "OFF");
                cell(layout, 237, 88, 78, 19, RF_SOUND, 1, g_app.groove_sounds, buf);
            }
        }
        const int id = groove_here(s_track);
        const int pages = (s_total + RIFF_PAGE - 1) / RIFF_PAGE;
        if (!s_total) {
            cell(layout, 4, 117, 311, 24, RF_LABEL, -1, false, "NO SAVED RIFFS HERE");
            cell(layout, 4, 147, 311, 23, RF_LABEL, -1, false, "TRY ANOTHER FILTER OR SAVE RIFF");
        }
        for (int row = 0; row < RIFF_PAGE && s_page_items[row].name[0]; row++) {
            const Entry *e = &s_page_items[row];
            RiffCell *box = cell(layout, 4 + (row % 2) * 158, 113 + row / 2 * 38, 153, 33, RF_PICK + row, e->kind, id == e->id, e->name);
            if (!box) break;
            box->preview = &e->preview;
            const char *what = e->genre < 0 ? groove_kind_name(e->kind) : groove_genre_name(e->genre);
            if (s_mine && s_all_parts && s_track != PARTS)
                snprintf(box->detail, sizeof(box->detail), "%s %dB", groove_kind_name(e->kind), e->bars);
            else if (genre < 0) snprintf(box->detail, sizeof(box->detail), "%s %dB", what, e->bars);
            else snprintf(box->detail, sizeof(box->detail), "%d BAR%s", e->bars, e->bars == 1 ? "" : "S");
        }
        if (pages > 1) {
            if (s_page) cell(layout, 4, 189, 59, 21, RF_PREV, 2, false, "< PREV");
            snprintf(buf, sizeof(buf), "%d / %d", s_page + 1, pages);
            cell(layout, 66, 189, 81, 21, RF_LABEL, -1, false, buf);
            if (s_page + 1 < pages) cell(layout, 150, 189, 61, 21, RF_NEXT, 2, false, "NEXT >");
        } else {
            if (s_track == PARTS) snprintf(buf, sizeof(buf), "LOAD INTO %c   /   DRUMS", 'A' + g_app.seq.slot);
            else snprintf(buf, sizeof(buf), "LOAD INTO %c   /   PART %d", 'A' + g_app.seq.slot, s_track + 1);
            cell(layout, 4, 189, 207, 21, RF_LABEL, -1, false, buf);
        }
        cell(layout, 218, 189, 97, 21, RF_UNDO, 0, false, "UNDO");
    }
}
