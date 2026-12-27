#include "sr.h"
#include <mmsystem.h>
#include "font5x7.h"

/* Standard Windows 3.1 16-color palette (must match tools/art_style.py). */
static const unsigned char PAL16[16][3] = {
    {0, 0, 0}, {128, 0, 0}, {0, 128, 0}, {128, 128, 0},
    {0, 0, 128}, {128, 0, 128}, {0, 128, 128}, {192, 192, 192},
    {128, 128, 128}, {255, 0, 0}, {0, 255, 0}, {255, 255, 0},
    {0, 0, 255}, {255, 0, 255}, {0, 255, 255}, {255, 255, 255}
};

static const unsigned char BAYER4[4][4] = {
    {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
};

typedef struct Dib16Tag {
    BITMAPINFOHEADER bmiHeader;
    RGBQUAD bmiColors[16];
} Dib16;

static HGLOBAL g_canvasHandle = NULL;
static HGLOBAL g_bgHandle = NULL;
static char FAR *g_canvas = NULL;
static char FAR *g_bg = NULL;
static Dib16 g_dib;

static void put_px(char FAR *buf, int x, int y, int color) {
    int row;
    unsigned long off;
    char FAR *p;
    unsigned char b;
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) {
        return;
    }
    row = SCREEN_H - 1 - y;
    off = (unsigned long)row * (unsigned long)(SCREEN_W / 2) +
          (unsigned long)(x >> 1);
    p = buf + off;
    b = (unsigned char)*p;
    if (x & 1) {
        b = (unsigned char)((b & 0xF0) | (color & 0x0F));
    } else {
        b = (unsigned char)((b & 0x0F) | ((color & 0x0F) << 4));
    }
    *p = (char)b;
}

static void px(int x, int y, int color) {
    put_px(g_canvas, x, y, color);
}

static void fill_rect(int x, int y, int w, int h, int color) {
    int i, j;
    for (j = 0; j < h; ++j) {
        for (i = 0; i < w; ++i) {
            px(x + i, y + j, color);
        }
    }
}

static void dither_rect(int x, int y, int w, int h, int c1, int c2) {
    int i, j;
    for (j = 0; j < h; ++j) {
        for (i = 0; i < w; ++i) {
            int pick = ((i + j) & 1) ? c2 : c1;
            px(x + i, y + j, pick);
        }
    }
}

static void draw_text_scale(int x, int y, const char *text, int color,
                            int shadow, int scale) {
    int n = (int)strlen(text);
    int i, row, col, sx, sy;
    for (i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)text[i];
        const unsigned char *glyph;
        if (ch >= 'a' && ch <= 'z') {
            ch = (unsigned char)(ch - 'a' + 'A');
        }
        if (ch < 32 || ch > 127) {
            ch = '?';
        }
        glyph = FONT5X7[ch - 32];
        for (row = 0; row < 7; ++row) {
            for (col = 0; col < 5; ++col) {
                if (glyph[row] & (1 << (4 - col))) {
                    for (sy = 0; sy < scale; ++sy) {
                        for (sx = 0; sx < scale; ++sx) {
                            if (shadow >= 0) {
                                px(x + i * 6 * scale + col * scale + sx + 1,
                                   y + row * scale + sy + 1, shadow);
                            }
                        }
                    }
                }
            }
        }
        for (row = 0; row < 7; ++row) {
            for (col = 0; col < 5; ++col) {
                if (glyph[row] & (1 << (4 - col))) {
                    for (sy = 0; sy < scale; ++sy) {
                        for (sx = 0; sx < scale; ++sx) {
                            px(x + i * 6 * scale + col * scale + sx,
                               y + row * scale + sy, color);
                        }
                    }
                }
            }
        }
    }
}

static void draw_text_center(int y, const char *text, int color, int shadow,
                             int scale) {
    int w = (int)strlen(text) * 6 * scale - scale;
    int x = (SCREEN_W - w) / 2;
    draw_text_scale(x, y, text, color, shadow, scale);
}

static void generate_fallback_bg(void) {
    int x, y;
    for (y = 0; y < SCREEN_H; ++y) {
        for (x = 0; x < SCREEN_W; ++x) {
            int order = BAYER4[y & 3][x & 3];
            int idx;
            if (y < 138) {
                idx = (y * 2 + order > 120) ? 6 : 4;
                if (((x + y * 3) % 47) == 0) {
                    idx = 14;
                }
            } else if (y < 154) {
                idx = (order > 8) ? 7 : 6;
            } else {
                idx = ((y - 154) * 2 + order > 170) ? 3 : 2;
            }
            put_px(g_bg, x, y, idx);
        }
    }
}

int render_init(void) {
    int i;
    g_canvasHandle = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT,
                                 (DWORD)SCREEN_RAW_BYTES);
    g_bgHandle = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT,
                             (DWORD)SCREEN_RAW_BYTES);
    if (g_canvasHandle == NULL || g_bgHandle == NULL) {
        return 0;
    }
    g_canvas = (char FAR *)GlobalLock(g_canvasHandle);
    g_bg = (char FAR *)GlobalLock(g_bgHandle);
    if (g_canvas == NULL || g_bg == NULL) {
        return 0;
    }
    memset(&g_dib, 0, sizeof(g_dib));
    g_dib.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    g_dib.bmiHeader.biWidth = SCREEN_W;
    g_dib.bmiHeader.biHeight = SCREEN_H;
    g_dib.bmiHeader.biPlanes = 1;
    g_dib.bmiHeader.biBitCount = 4;
    g_dib.bmiHeader.biCompression = BI_RGB;
    g_dib.bmiHeader.biSizeImage = SCREEN_RAW_BYTES;
    g_dib.bmiHeader.biClrUsed = 16;
    g_dib.bmiHeader.biClrImportant = 16;
    for (i = 0; i < 16; ++i) {
        g_dib.bmiColors[i].rgbRed = PAL16[i][0];
        g_dib.bmiColors[i].rgbGreen = PAL16[i][1];
        g_dib.bmiColors[i].rgbBlue = PAL16[i][2];
        g_dib.bmiColors[i].rgbReserved = 0;
    }
    if (g_game.bgFile[0] != '\0') {
        FILE *f = fopen(g_game.bgFile, "rb");
        if (f != NULL) {
            size_t got = fread(g_bg, 1, SCREEN_RAW_BYTES, f);
            fclose(f);
            if (got != (size_t)SCREEN_RAW_BYTES) {
                sr_log("render: BG short read; fallback");
                generate_fallback_bg();
            } else {
                char b[96];
                sprintf(b, "render: BG loaded first=%02X %02X last=%02X %02X",
                        (unsigned char)g_bg[0], (unsigned char)g_bg[1],
                        (unsigned char)g_bg[38398], (unsigned char)g_bg[38399]);
                sr_log(b);
            }
        } else {
            sr_log("render: BG open failed; fallback");
            generate_fallback_bg();
        }
    } else {
        sr_log("render: BG empty; fallback");
        generate_fallback_bg();
    }
    return 1;
}

void render_shutdown(void) {
    if (g_canvasHandle != NULL) {
        GlobalUnlock(g_canvasHandle);
        GlobalFree(g_canvasHandle);
        g_canvasHandle = NULL;
    }
    if (g_bgHandle != NULL) {
        GlobalUnlock(g_bgHandle);
        GlobalFree(g_bgHandle);
        g_bgHandle = NULL;
    }
    g_canvas = NULL;
    g_bg = NULL;
}

static void use_bg(void) {
    unsigned long i;
    for (i = 0; i < SCREEN_RAW_BYTES; ++i) {
        g_canvas[i] = g_bg[i];
    }
}

static void render_title(DWORD now) {
    int blink = (int)((now / 400) & 1);
    use_bg();
    fill_rect(0, 0, SCREEN_W, 16, 0);
    draw_text_center(4, "SYMPHONIC RAIN - WIN31 FUN PORT", 14, 0, 1);
    dither_rect(12, 46, SCREEN_W - 24, 62, 0, 4);
    if ((int)strlen(g_game.title) <= 24) {
        draw_text_center(54, g_game.title, 11, 0, 2);
    } else {
        draw_text_center(58, g_game.title, 11, 0, 1);
    }
    draw_text_center(82, g_game.subtitle, 15, 0, 1);
    fill_rect(40, 176, SCREEN_W - 80, 42, 0);
    draw_text_center(184, "PRESS SPACE TO START", blink ? 11 : 15, 0, 1);
    draw_text_center(200, "ESC: QUIT", 7, 0, 1);
}

static void render_play(DWORD now) {
    int i;
    int fieldX = 10;
    int fieldW = 300;
    int hitY = 198;
    int fieldTop = 36;
    int fieldBottom = 214;
    int laneCount = (int)g_game.laneCount;

    use_bg();
    fill_rect(0, 0, SCREEN_W, 30, 0);
    fill_rect(0, 30, SCREEN_W, 1, 7);
    {
        char buf[48];
        sprintf(buf, "SCORE %05d", (int)g_game.score);
        draw_text_scale(4, 4, buf, 15, -1, 1);
        sprintf(buf, "P%d G%d D%d M%d", (int)g_game.perfect,
                 (int)g_game.great, (int)g_game.good, (int)g_game.miss);
        draw_text_scale(4, 16, buf, 7, -1, 1);
        sprintf(buf, "COMBO %d", (int)g_game.combo);
        draw_text_scale(154, 16, buf, 15, -1, 1);
    }
    fill_rect(230, 5, 84, 9, 7);
    fill_rect(231, 6, 82, 7, 4);
    {
        int gw = (int)g_game.gauge * 82 / 100;
        if (gw > 0) {
            fill_rect(231, 6, gw, 7, 10);
        }
    }
    draw_text_scale(196, 4, "GAUGE", 7, -1, 1);

    /* Playfield lanes and dotted separators. */
    fill_rect(fieldX - 1, fieldTop - 1, fieldW + 2, fieldBottom - fieldTop + 2, 8);
    fill_rect(fieldX, fieldTop, fieldW, fieldBottom - fieldTop, 4);
    dither_rect(fieldX, fieldTop, fieldW, fieldBottom - fieldTop, 4, 0);
    for (i = 0; i <= laneCount; ++i) {
        int x = fieldX + (i * fieldW) / laneCount;
        int y;
        for (y = fieldTop; y <= fieldBottom; y += 2) {
            px(x, y, 8);
        }
    }
    fill_rect(fieldX, hitY, fieldW, 2, 11);
    fill_rect(fieldX, hitY + 2, fieldW, 1, 3);

    for (i = 0; i < g_game.noteCount; ++i) {
        Note *n = &g_game.notes[i];
        long dt;
        long dy;
        int y;
        int x0, x1, w, col;
        if (n->state != 0) {
            continue;
        }
        dt = (long)n->timeMs - (long)g_game.elapsedMs;
        dy = dt * 110 / 1000;
        y = hitY - (int)dy;
        if (y < fieldTop || y > fieldBottom - 8) {
            continue;
        }
        x0 = fieldX + ((int)n->lane * fieldW) / laneCount;
        x1 = fieldX + (((int)n->lane + 1) * fieldW) / laneCount;
        w = x1 - x0;
        if (w < 4) {
            x0 = fieldX + ((int)n->lane * fieldW) / laneCount;
            w = 3;
        } else {
            x0 += 1;
            w -= 2;
        }
        if (n->lane < 10) {
            col = 10;
        } else if (n->lane < 20) {
            col = 14;
        } else {
            col = 13;
        }
        fill_rect(x0 - 1, y - 1, w + 2, 10, 0);
        fill_rect(x0, y, w, 8, col);
        fill_rect(x0, y, w, 2, 15);
    }

    if (now - g_game.lastGradeMs < 450 && g_game.lastGradeMs != 0) {
        const char *label = "MISS";
        int col = 9;
        if (g_game.lastGrade == 3) {
            label = "PERFECT";
            col = 11;
        } else if (g_game.lastGrade == 2) {
            label = "GREAT";
            col = 10;
        } else if (g_game.lastGrade == 1) {
            label = "GOOD";
            col = 7;
        }
        draw_text_center(146, label, col, 0, 2);
    }

    fill_rect(0, 226, SCREEN_W, 14, 0);
    {
        int pw = (int)((g_game.elapsedMs * 300) / (g_game.durationMs ?
                                                  g_game.durationMs : 1));
        if (pw > 300) {
            pw = 300;
        }
        if (pw > 0) {
            fill_rect(10, 231, pw, 4, 14);
        }
        draw_text_scale(4, 228, "ESC: MENU", 7, -1, 1);
    }
}

static void render_result(void) {
    char buf[64];
    int px0 = 40;
    int py0 = 38;
    use_bg();
    dither_rect(0, 0, SCREEN_W, SCREEN_H, 0, 8);
    fill_rect(px0, py0, 240, 164, 0);
    fill_rect(px0 + 2, py0 + 2, 236, 160, 4);
    fill_rect(px0 + 4, py0 + 4, 232, 156, 7);
    fill_rect(px0 + 6, py0 + 6, 228, 152, 4);
    draw_text_center(py0 + 12, "RESULT", 11, 0, 2);
    draw_text_center(py0 + 32, g_game.title, 15, 0, 1);
    draw_text_center(py0 + 46, g_game.failed ? "FAILED" : "CLEAR!", 
                     g_game.failed ? 9 : 10, 0, 1);
    sprintf(buf, "PERFECT %d  GREAT %d", (int)g_game.perfect,
             (int)g_game.great);
    draw_text_center(py0 + 64, buf, 15, 0, 1);
    sprintf(buf, "GOOD %d  MISS %d", (int)g_game.good,
             (int)g_game.miss);
    draw_text_center(py0 + 78, buf, 15, 0, 1);
    sprintf(buf, "SCORE %05d  MAX COMBO %d", (int)g_game.score,
             (int)g_game.maxCombo);
    draw_text_center(py0 + 96, buf, 11, 0, 1);
    draw_text_center(py0 + 116, "R: RETRY   ESC: EXIT", 7, 0, 1);
}

void render_frame(void) {
    if (g_canvas == NULL) {
        return;
    }
    if (g_game.state == STATE_TITLE) {
        render_title(timeGetTime());
    } else if (g_game.state == STATE_PLAY) {
        render_play(timeGetTime());
    } else {
        render_result();
    }
}

void render_present(HDC hdc, int clientW, int clientH) {
    int scale;
    int destW, destH, ox, oy;
    static int logged = 0;
    if (g_canvas == NULL) {
        return;
    }
    if (!logged) {
        char b[96];
        logged = 1;
        sprintf(b, "render: client=%dx%d first=%02X", clientW, clientH,
                (unsigned char)g_canvas[0]);
        sr_log(b);
    }
    scale = clientW / SCREEN_W;
    if (clientH / SCREEN_H < scale) {
        scale = clientH / SCREEN_H;
    }
    if (scale < 1) {
        scale = 1;
    }
    destW = SCREEN_W * scale;
    destH = SCREEN_H * scale;
    ox = (clientW - destW) / 2;
    oy = (clientH - destH) / 2;
    SetStretchBltMode(hdc, COLORONCOLOR);
    StretchDIBits(hdc, ox, oy, destW, destH, 0, 0, SCREEN_W, SCREEN_H,
                  (const void FAR *)g_canvas, (LPBITMAPINFO)&g_dib,
                  DIB_RGB_COLORS, SRCCOPY);
}
