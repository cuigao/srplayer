#include "sr.h"

Game g_game;
static LibraryEntry g_library[MAX_LIBRARY];
static char g_songDir[24];

char *sr_path(char *dst, const char *name) {
    if (g_songDir[0] != '\0') {
        sprintf(dst, "%s\\%s", g_songDir, name);
    } else {
        strcpy(dst, name);
    }
    return dst;
}

const LibraryEntry *game_library_entry(int index) {
    if (index < 0 || index >= g_game.libraryCount) {
        return NULL;
    }
    return &g_library[index];
}

int game_library_count(void) {
    return g_game.libraryCount;
}

static void trim_line(char *s) {
    int n;
    n = (int)strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' ||
                     s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static void copy_upper(char *dst, const char *src, int maxLen) {
    int i = 0;
    while (src[i] && i < maxLen - 1) {
        char c = src[i];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        dst[i++] = c;
    }
    dst[i] = '\0';
}

static int key_index(const char *key, const char *prefix) {
    int n = (int)strlen(prefix);
    int i;
    if (strncmp(key, prefix, (size_t)n) != 0) {
        return -1;
    }
    if (key[n] == '\0') {
        return -1;
    }
    for (i = n; key[i] != '\0'; ++i) {
        if (key[i] < '0' || key[i] > '9') {
            return -1;
        }
    }
    return atoi(key + n);
}

static void load_library(void) {
    FILE *f;
    char line[160];
    int i;
    memset(g_library, 0, sizeof(g_library));
    g_game.libraryCount = 0;
    f = fopen("LIBRARY.INI", "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char *eq;
        char *key;
        char *val;
        int idx;
        trim_line(line);
        eq = strchr(line, '=');
        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        key = line;
        val = eq + 1;
        if (strcmp(key, "COUNT") == 0) {
            int count = atoi(val);
            if (count > MAX_LIBRARY) {
                count = MAX_LIBRARY;
            }
            if (count < 0) {
                count = 0;
            }
            g_game.libraryCount = count;
            continue;
        }
        if ((idx = key_index(key, "SONG")) >= 0 && idx < MAX_LIBRARY) {
            copy_upper(g_library[idx].id, val, sizeof(g_library[idx].id));
        } else if ((idx = key_index(key, "TITLE")) >= 0 && idx < MAX_LIBRARY) {
            copy_upper(g_library[idx].title, val, sizeof(g_library[idx].title));
        } else if ((idx = key_index(key, "SUBTITLE")) >= 0 && idx < MAX_LIBRARY) {
            copy_upper(g_library[idx].subtitle, val, sizeof(g_library[idx].subtitle));
        } else if ((idx = key_index(key, "NOTES")) >= 0 && idx < MAX_LIBRARY) {
            g_library[idx].notes = (WORD)atoi(val);
        } else if ((idx = key_index(key, "CG")) >= 0 && idx < MAX_LIBRARY) {
            g_library[idx].cgImages = (WORD)atoi(val);
        } else if ((idx = key_index(key, "DURATION")) >= 0 && idx < MAX_LIBRARY) {
            g_library[idx].durationMs = (DWORD)atol(val);
        } else if ((idx = key_index(key, "AUDIO")) >= 0 && idx < MAX_LIBRARY) {
            g_library[idx].hasAudio = (BYTE)atoi(val);
        }
    }
    fclose(f);
    for (i = 0; i < g_game.libraryCount; ++i) {
        if (g_library[i].id[0] == '\0') {
            g_game.libraryCount = i;
            break;
        }
    }
}

static void load_ini(void) {
    FILE *f;
    char line[160];
    char path[64];
    f = fopen(sr_path(path, "PACK.INI"), "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char *eq;
        trim_line(line);
        eq = strchr(line, '=');
        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        if (strcmp(line, "ID") == 0) {
            copy_upper(g_game.id, eq + 1, sizeof(g_game.id));
        } else if (strcmp(line, "TITLE") == 0) {
            copy_upper(g_game.title, eq + 1, sizeof(g_game.title));
        } else if (strcmp(line, "SUBTITLE") == 0) {
            copy_upper(g_game.subtitle, eq + 1, sizeof(g_game.subtitle));
        } else if (strcmp(line, "LANES") == 0) {
            g_game.laneCount = (WORD)atoi(eq + 1);
        } else if (strcmp(line, "DURATIONMS") == 0) {
            g_game.durationMs = (DWORD)atol(eq + 1);
        } else if (strcmp(line, "BG") == 0) {
            copy_upper(g_game.bgFile, eq + 1, sizeof(g_game.bgFile));
        } else if (strcmp(line, "AUDIO") == 0) {
            copy_upper(g_game.audioFile, eq + 1, sizeof(g_game.audioFile));
        }
    }
    fclose(f);
}

static int load_chart(void) {
    FILE *f;
    char line[120];
    char path[64];
    unsigned long timeMs;
    unsigned int vk;
    unsigned int lane;
    g_game.noteCount = 0;
    f = fopen(sr_path(path, "CHART.TXT"), "r");
    if (f == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (line[0] == '#' || line[0] == '\0' || line[0] == '\n') {
            continue;
        }
        if (sscanf(line, "%lu,%u,%u", &timeMs, &vk, &lane) != 3) {
            continue;
        }
        if (g_game.noteCount >= MAX_NOTES) {
            break;
        }
        g_game.notes[g_game.noteCount].timeMs = (DWORD)timeMs;
        g_game.notes[g_game.noteCount].vk = (WORD)vk;
        g_game.notes[g_game.noteCount].lane = (WORD)lane;
        g_game.notes[g_game.noteCount].state = 0;
        g_game.notes[g_game.noteCount].stateMs = 0;
        g_game.noteCount++;
    }
    fclose(f);
    if (g_game.laneCount == 0) {
        int i;
        unsigned int maxLane = 7;
        for (i = 0; i < g_game.noteCount; ++i) {
            if (g_game.notes[i].lane > maxLane) {
                maxLane = g_game.notes[i].lane;
            }
        }
        g_game.laneCount = (WORD)(maxLane + 1);
    }
    return g_game.noteCount > 0;
}

static int load_song_by_id(const char *id) {
    sprintf(g_songDir, "SONGS\\%s", id);
    g_game.title[0] = '\0';
    g_game.subtitle[0] = '\0';
    g_game.audioFile[0] = '\0';
    g_game.laneCount = 8;
    g_game.durationMs = 10000;
    load_ini();
    if (!load_chart()) {
        sr_log("game: song pack load failed");
        return 0;
    }
    return 1;
}

int game_init(void) {
    memset(&g_game, 0, sizeof(g_game));
    g_songDir[0] = '\0';
    strcpy(g_game.id, "SONG");
    strcpy(g_game.title, "SYMPHONIC RAIN");
    strcpy(g_game.subtitle, "WIN31 FUN PORT");
    g_game.laneCount = 8;
    g_game.durationMs = 10000;
    g_game.state = STATE_TITLE;
    load_library();
    if (g_game.libraryCount > 0) {
        if (!load_song_by_id(g_library[0].id)) {
            return 0;
        }
        g_game.selectIndex = 0;
        g_game.selectScroll = 0;
    } else {
        if (!load_chart()) {
            sr_log("game: CHART.TXT missing or empty");
            return 0;
        }
    }
    sr_log("game: pack loaded");
    return 1;
}

static void reset_play(DWORD now) {
    int i;
    for (i = 0; i < g_game.noteCount; ++i) {
        g_game.notes[i].state = 0;
        g_game.notes[i].stateMs = 0;
    }
    g_game.state = STATE_PLAY;
    g_game.startMs = now;
    g_game.elapsedMs = 0;
    g_game.score = 0;
    g_game.combo = 0;
    g_game.maxCombo = 0;
    g_game.gauge = 20;
    g_game.perfect = 0;
    g_game.great = 0;
    g_game.good = 0;
    g_game.miss = 0;
    g_game.failed = 0;
    g_game.lastGrade = 0;
    g_game.lastGradeMs = 0;
    g_game.pendingCount = g_game.noteCount;
}

void game_start(DWORD now) {
    reset_play(now);
    audio_stop();
    if (g_game.audioFile[0] != '\0') {
        char path[64];
        audio_play(sr_path(path, g_game.audioFile));
    }
    sr_log("game: play started");
}

static void clamp_select_scroll(void) {
    const int rows = 7;
    if (g_game.selectIndex < g_game.selectScroll) {
        g_game.selectScroll = g_game.selectIndex;
    }
    if (g_game.selectIndex >= g_game.selectScroll + rows) {
        g_game.selectScroll = g_game.selectIndex - rows + 1;
    }
    if (g_game.selectScroll < 0) {
        g_game.selectScroll = 0;
    }
    if (g_game.libraryCount > 0 &&
        g_game.selectScroll > g_game.libraryCount - rows) {
        g_game.selectScroll = g_game.libraryCount - rows;
        if (g_game.selectScroll < 0) {
            g_game.selectScroll = 0;
        }
    }
}

void game_select_move(int delta) {
    if (g_game.libraryCount <= 0) {
        return;
    }
    g_game.selectIndex += delta;
    while (g_game.selectIndex < 0) {
        g_game.selectIndex += g_game.libraryCount;
    }
    while (g_game.selectIndex >= g_game.libraryCount) {
        g_game.selectIndex -= g_game.libraryCount;
    }
    clamp_select_scroll();
}

void game_start_selected(DWORD now) {
    const LibraryEntry *e;
    if (g_game.libraryCount <= 0) {
        game_start(now);
        return;
    }
    e = game_library_entry(g_game.selectIndex);
    if (e == NULL) {
        return;
    }
    if (!load_song_by_id(e->id)) {
        return;
    }
    render_reload_song();
    game_start(now);
}

int game_escape(void) {
    if (g_game.state == STATE_SELECT) {
        g_game.state = STATE_TITLE;
        return 1;
    }
    if (g_game.state == STATE_PLAY) {
        audio_stop();
        if (g_game.libraryCount > 0) {
            g_game.state = STATE_SELECT;
            clamp_select_scroll();
        } else {
            g_game.state = STATE_TITLE;
        }
        return 1;
    }
    if (g_game.state == STATE_RESULT) {
        if (g_game.libraryCount > 0) {
            g_game.state = STATE_SELECT;
            clamp_select_scroll();
            return 1;
        }
        return 0;
    }
    return 0;
}

static int update_misses(DWORD now) {
    int i;
    int changed = 0;
    for (i = 0; i < g_game.noteCount; ++i) {
        Note *n = &g_game.notes[i];
        if (n->state == 0 && g_game.elapsedMs > n->timeMs + GOOD_MS) {
            n->state = 2;
            n->stateMs = now;
            if (g_game.pendingCount > 0) {
                g_game.pendingCount--;
            }
            g_game.miss++;
            g_game.combo = 0;
            if (g_game.gauge > 5) {
                g_game.gauge = (WORD)(g_game.gauge - 5);
            } else {
                g_game.gauge = 0;
                g_game.failed = 1;
            }
            g_game.lastGrade = 0;
            g_game.lastGradeMs = now;
            changed = 1;
        }
    }
    return changed;
}

void game_update(DWORD now) {
    if (g_game.state == STATE_PLAY) {
        g_game.elapsedMs = now - g_game.startMs;
        update_misses(now);
        if (g_game.elapsedMs >= g_game.durationMs) {
            char b[128];
            audio_stop();
            g_game.state = STATE_RESULT;
            sprintf(b, "game: result score=%d P=%d G=%d gd=%d M=%d gauge=%d elapsed=%lu",
                    (int)g_game.score, (int)g_game.perfect, (int)g_game.great,
                    (int)g_game.good, (int)g_game.miss, (int)g_game.gauge,
                    (unsigned long)g_game.elapsedMs);
            sr_log(b);
        }
    }
}

void game_key_down(WORD vk, DWORD now) {
    if (g_game.state == STATE_TITLE) {
        if (vk == VK_SPACE || vk == VK_RETURN) {
            if (g_game.libraryCount > 0) {
                g_game.state = STATE_SELECT;
                clamp_select_scroll();
            } else {
                game_start(now);
            }
        }
        return;
    }
    if (g_game.state == STATE_SELECT) {
        if (vk == VK_UP) {
            game_select_move(-1);
        } else if (vk == VK_DOWN) {
            game_select_move(1);
        } else if (vk == VK_SPACE || vk == VK_RETURN) {
            game_start_selected(now);
        }
        return;
    }
    if (g_game.state == STATE_RESULT) {
        if (vk == 'R' || vk == VK_SPACE || vk == VK_RETURN) {
            game_start(now);
        }
        return;
    }
    if (g_game.state != STATE_PLAY) {
        return;
    }
    g_game.elapsedMs = now - g_game.startMs;
    {
        int i;
        int best = -1;
        long bestDiff = 0x7FFFFFFFL;
        for (i = 0; i < g_game.noteCount; ++i) {
            Note *n = &g_game.notes[i];
            long diff;
            if (n->state != 0 || n->vk != vk) {
                continue;
            }
            diff = (long)n->timeMs - (long)g_game.elapsedMs;
            if (diff < 0) {
                diff = -diff;
            }
            if (diff <= GOOD_MS && diff < bestDiff) {
                bestDiff = diff;
                best = i;
            }
        }
        if (best >= 0) {
            Note *n = &g_game.notes[best];
            long signedDiff = (long)n->timeMs - (long)g_game.elapsedMs;
            char logBuf[96];
            n->state = 1;
            n->stateMs = now;
            if (g_game.pendingCount > 0) {
                g_game.pendingCount--;
            }
            g_game.combo++;
            if (g_game.combo > g_game.maxCombo) {
                g_game.maxCombo = g_game.combo;
            }
            if (bestDiff <= PERFECT_MS) {
                g_game.perfect++;
                g_game.score = (WORD)(g_game.score + 1000);
                g_game.gauge = (WORD)(g_game.gauge + 3);
                g_game.lastGrade = 3;
            } else if (bestDiff <= GREAT_MS) {
                g_game.great++;
                g_game.score = (WORD)(g_game.score + 700);
                g_game.gauge = (WORD)(g_game.gauge + 2);
                g_game.lastGrade = 2;
            } else {
                g_game.good++;
                g_game.score = (WORD)(g_game.score + 300);
                g_game.gauge = (WORD)(g_game.gauge + 1);
                g_game.lastGrade = 1;
            }
            if (g_game.gauge > 60) {
                g_game.gauge = 60;
            }
            g_game.lastGradeMs = now;
            sprintf(logBuf, "game: hit note=%d diff=%ld grade=%d",
                    best, signedDiff, (int)g_game.lastGrade);
            sr_log(logBuf);
        } else {
            char logBuf[80];
            sprintf(logBuf, "game: key vk=%u no note elapsed=%lu",
                    (unsigned int)vk, (unsigned long)g_game.elapsedMs);
            sr_log(logBuf);
        }
    }
}

void game_shutdown(void) {
    audio_stop();
}
