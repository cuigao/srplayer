#ifndef SR_H
#define SR_H

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define SCREEN_W 320
#define SCREEN_H 240
#define SCREEN_RAW_BYTES 38400UL

#define MAX_NOTES 512
#define PERFECT_MS 13
#define GREAT_MS 53
#define GOOD_MS 107

typedef enum GameStateTag {
    STATE_TITLE = 0,
    STATE_PLAY = 1,
    STATE_RESULT = 2
} GameState;

typedef struct NoteTag {
    DWORD timeMs;
    WORD vk;
    WORD lane;
    BYTE state;    /* 0 pending, 1 hit, 2 missed */
    DWORD stateMs; /* timeGetTime() when state changed */
} Note;

typedef struct GameTag {
    GameState state;
    char id[24];
    char title[48];
    char subtitle[48];
    char bgFile[16];
    char audioFile[16];
    WORD noteCount;
    WORD laneCount;
    DWORD durationMs;
    Note notes[MAX_NOTES];
    DWORD startMs;
    DWORD elapsedMs;
    WORD score;
    WORD combo;
    WORD maxCombo;
    WORD gauge;
    WORD perfect;
    WORD great;
    WORD good;
    WORD miss;
    BYTE failed;
    BYTE lastGrade;
    DWORD lastGradeMs;
    WORD pendingCount;
} Game;

extern Game g_game;

/* game.c */
int game_init(void);
void game_start(DWORD now);
void game_update(DWORD now);
void game_key_down(WORD vk, DWORD now);
void game_shutdown(void);

/* render.c */
int render_init(void);
void render_shutdown(void);
void render_frame(void);
void render_present(HDC hdc, int clientW, int clientH);

/* audio.c */
void audio_play(const char *path);
void audio_update(void);
void audio_stop(void);

/* main.c */
void sr_log(const char *text);

#endif
