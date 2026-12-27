#include "sr.h"

Game g_game;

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

static void load_ini(void) {
    FILE *f;
    char line[160];
    f = fopen("PACK.INI", "r");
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
    unsigned long timeMs;
    unsigned int vk;
    unsigned int lane;
    g_game.noteCount = 0;
    f = fopen("CHART.TXT", "r");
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

int game_init(void) {
    memset(&g_game, 0, sizeof(g_game));
    strcpy(g_game.id, "SONG");
    strcpy(g_game.title, "SYMPHONIC RAIN");
    strcpy(g_game.subtitle, "WIN31 FUN PORT");
    g_game.laneCount = 8;
    g_game.durationMs = 10000;
    g_game.state = STATE_TITLE;
    load_ini();
    if (!load_chart()) {
        sr_log("game: CHART.TXT missing or empty");
        return 0;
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
        audio_play(g_game.audioFile);
    }
    sr_log("game: play started");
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
            game_start(now);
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
