#include "sr.h"
#include <mmsystem.h>
#include "font5x7.h"

/* SR-like 4:3 layout derived from the original 1280x720 layout:
 *   top CG        320x150 (original bg 1280x454)
 *   bottom left    67x90  score panel (original 267x270)
 *   bottom right  253x90  horizontal staff/sheet (original 1013x270)
 *   hit line x = 67 + 124 * 253/1013 ~= 98
 */
#define SCREEN_BYTES 38400UL
#define BOTTOM_W 320
#define BOTTOM_H 90
#define BOTTOM_BYTES 14400
#define PANEL_W 67
#define SHEET_X 67
#define SHEET_W 253
#define BOTTOM_Y 150
#define HIT_X 98

#define CG_W 320
#define CG_H 150
#define CG_BYTES 24000
#define MAX_CG_EVENTS 64

#define NOTE_W 12
#define NOTE_H 26
#define NOTE_COLOR_BYTES 156
#define NOTE_MASK_BYTES 52
#define NOTE_REC_BYTES 208
#define NOTE_COUNT 10

#define CLEF_W 22
#define CLEF_H 58
#define CLEF_COLOR_BYTES 638
#define CLEF_MASK_BYTES 174
#define CLEF_REC_BYTES 812

#define LAMP_W 12
#define LAMP_H 14
#define LAMP_COLOR_BYTES 84
#define LAMP_MASK_BYTES 28
#define LAMP_FRAME_BYTES 112
#define LAMP_REC_BYTES 224

#define NOTE_Y_BY_COL { 43, 38, 33, 27, 32, 27, 21, 16, 27, 32 }
#define NOTE_SPRITE_BY_COL { 0, 1, 2, 3, 8, 7, 6, 5, 3, 8 }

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

typedef struct CgEventTag {
    DWORD timeMs;
    char file[16];
    WORD transition;
} CgEvent;

static HGLOBAL g_canvasHandle = NULL;
static char FAR *g_canvas = NULL;
static Dib16 g_dib;

static unsigned char g_bottom[BOTTOM_BYTES];
static unsigned char g_noteData[NOTE_REC_BYTES * NOTE_COUNT];
static unsigned char g_clefData[CLEF_REC_BYTES];
static unsigned char g_lampData[LAMP_REC_BYTES];
static int g_haveBottom = 0;
static int g_haveNotes = 0;
static int g_haveClef = 0;
static int g_haveLamp = 0;

static CgEvent g_cgEvents[MAX_CG_EVENTS];
static int g_cgEventCount = 0;
static HGLOBAL g_cgHandle[2];
static char FAR *g_cgBuf[2];
static int g_cgCurSlot = 0;
static int g_cgCurEvent = 0;
static int g_cgTransActive = 0;
static int g_cgTransSlot = 1;
static DWORD g_cgTransStart = 0;
static DWORD g_cgTransDuration = 0;
static int g_cgReady = 0;
#define CARD_W 176
#define CARD_H 72
#define CARD_BYTES 6336
static unsigned char g_cardData[CARD_BYTES];
static int g_cardForIndex = -1;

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
        if (shadow >= 0) {
            for (row = 0; row < 7; ++row) {
                for (col = 0; col < 5; ++col) {
                    if (glyph[row] & (1 << (4 - col))) {
                        for (sy = 0; sy < scale; ++sy) {
                            for (sx = 0; sx < scale; ++sx) {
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

static void draw_text_outlined(int x, int y, const char *text, int color,
                                int outline, int scale) {
    int dx, dy;
    for (dy = -1; dy <= 1; ++dy) {
        for (dx = -1; dx <= 1; ++dx) {
            if (dx != 0 || dy != 0) {
                draw_text_scale(x + dx, y + dy, text, outline, -1, scale);
            }
        }
    }
    draw_text_scale(x, y, text, color, -1, scale);
}

static char vk_char(WORD vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return (char)vk;
    }
    switch (vk) {
    case 0xBA: return ';';
    case 0xBC: return ',';
    case 0xBE: return '.';
    case 0xBF: return '/';
    default: return '?';
    }
}

static void draw_sprite(const unsigned char *data, int colorBytes,
                        int maskRowBytes, int w, int h, int x, int y,
                        int clipX0, int clipY0, int clipX1, int clipY1) {
    const unsigned char *mask = data + colorBytes;
    int rowBytes = w / 2;
    int xx, yy;
    for (yy = 0; yy < h; ++yy) {
        int sy = y + yy;
        if (sy < clipY0 || sy >= clipY1) {
            continue;
        }
        for (xx = 0; xx < w; ++xx) {
            int sx = x + xx;
            unsigned char byte;
            int color;
            if (sx < clipX0 || sx >= clipX1) {
                continue;
            }
            if ((mask[yy * maskRowBytes + (xx >> 3)] &
                 (1 << (7 - (xx & 7)))) == 0) {
                continue;
            }
            byte = data[yy * rowBytes + (xx >> 1)];
            if (xx & 1) {
                color = byte & 0x0F;
            } else {
                color = (byte >> 4) & 0x0F;
            }
            px(sx, sy, color);
        }
    }
}

static void fallback_bottom_c(void) {
    int x, y;
    memset(g_bottom, 0, sizeof(g_bottom));
    for (y = 0; y < BOTTOM_H; ++y) {
        for (x = 0; x < BOTTOM_W; ++x) {
            int order = BAYER4[y & 3][x & 3];
            int idx;
            if (x < PANEL_W) {
                if (x < 3 || x >= PANEL_W - 3 || y < 3 || y >= BOTTOM_H - 3) {
                    idx = ((x + y) % 3 == 0) ? 11 : (((x + y) % 3 == 1) ? 3 : 1);
                } else if (y < 16) {
                    idx = (order > 7) ? 11 : 3;
                } else if (y < 42) {
                    idx = 1;
                } else if (y < 50) {
                    idx = (order > 6) ? 1 : 5;
                } else {
                    idx = (order > 7) ? 8 : 0;
                }
            } else {
                int sx = x - PANEL_W;
                if (y < 3) {
                    idx = (order > 5) ? 11 : 3;
                } else if (y == 21 || y == 22 || y == 32 || y == 33 ||
                           y == 42 || y == 43 || y == 53 || y == 54 ||
                           y == 64 || y == 65) {
                    idx = (order > 4) ? 3 : 0;
                } else if ((sx == 24 || sx == 25) && y >= 17 && y <= 70) {
                    idx = (order > 6) ? 8 : 3;
                } else {
                    idx = (order > 3) ? 7 : 15;
                }
            }
            {
                int row = BOTTOM_H - 1 - y;
                unsigned char *p = g_bottom + row * (BOTTOM_W / 2) + (x >> 1);
                if (x & 1) {
                    *p = (unsigned char)((*p & 0xF0) | (idx & 0x0F));
                } else {
                    *p = (unsigned char)((*p & 0x0F) | ((idx & 0x0F) << 4));
                }
            }
        }
    }
}

static void fill_fallback_cg(char FAR *buf) {
    int x, y;
    int horizon = 100;
    for (y = 0; y < CG_H; ++y) {
        for (x = 0; x < CG_W; ++x) {
            int order = BAYER4[y & 3][x & 3];
            int idx;
            if (y < horizon) {
                int t = y;
                idx = (t * 2 + order > 150) ? 6 : 4;
                if (y > 50 && order > 10) {
                    idx = 6;
                }
                if (((x + y * 3) % 47) == 0 && ((y + x) % 7) < 3) {
                    idx = (order > 7) ? 14 : 7;
                }
                {
                    int dx = x - 238;
                    int dy = y - 48;
                    if (dx * dx + dy * dy < 484) {
                        idx = (order > 5) ? 11 : 3;
                    }
                }
            } else if (y < horizon + 12) {
                idx = (order > 7) ? 7 : 6;
            } else {
                int v = y - horizon;
                if (x < 92) {
                    idx = (order > 5) ? 6 : 4;
                } else if (v * 2 + order > 110) {
                    idx = (order > 8) ? 3 : 2;
                } else {
                    idx = (order > 7) ? 8 : 0;
                }
            }
            {
                int row = CG_H - 1 - y;
                unsigned char *p = (unsigned char *)(buf + row * (CG_W / 2) +
                                                      (x >> 1));
                if (x & 1) {
                    *p = (unsigned char)((*p & 0xF0) | (idx & 0x0F));
                } else {
                    *p = (unsigned char)((*p & 0x0F) | ((idx & 0x0F) << 4));
                }
            }
        }
    }
}

static void trim_line(char *s) {
    int n = (int)strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' ||
                     s[n - 1] == ' ' || s[n - 1] == '\t')) {
        s[--n] = '\0';
    }
}

static void parse_cg_script(void) {
    FILE *f;
    char line[96];
    char path[64];
    g_cgEventCount = 0;
    f = fopen(sr_path(path, "CG.SCR"), "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL &&
           g_cgEventCount < MAX_CG_EVENTS) {
        char *c1;
        char *c2;
        char *name;
        trim_line(line);
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }
        c1 = strchr(line, ',');
        if (c1 == NULL) {
            continue;
        }
        *c1 = '\0';
        c2 = strchr(c1 + 1, ',');
        if (c2 == NULL) {
            continue;
        }
        *c2 = '\0';
        name = c1 + 1;
        while (*name == ' ' || *name == '\t') {
            ++name;
        }
        if (*name == '\0') {
            continue;
        }
        g_cgEvents[g_cgEventCount].timeMs = (DWORD)atol(line);
        strncpy(g_cgEvents[g_cgEventCount].file, name, 15);
        g_cgEvents[g_cgEventCount].file[15] = '\0';
        g_cgEvents[g_cgEventCount].transition = (WORD)atoi(c2 + 1);
        ++g_cgEventCount;
    }
    fclose(f);
}

static int load_cg_file(int slot, const char *name) {
    FILE *f;
    size_t got;
    char path[64];
    if (name == NULL || name[0] == '\0') {
        return 0;
    }
    f = fopen(sr_path(path, name), "rb");
    if (f == NULL) {
        return 0;
    }
    got = fread(g_cgBuf[slot], 1, CG_BYTES, f);
    fclose(f);
    return got == (size_t)CG_BYTES;
}

int render_reload_song(void) {
    g_haveBottom = 0;
    {
        FILE *f;
        char path[64];
        f = fopen(sr_path(path, "BOTTOM.DAT"), "rb");
        if (f != NULL) {
            size_t got = fread(g_bottom, 1, BOTTOM_BYTES, f);
            fclose(f);
            g_haveBottom = (got == (size_t)BOTTOM_BYTES);
        }
        if (!g_haveBottom) {
            fallback_bottom_c();
            sr_log("render: BOTTOM.DAT fallback");
        }
    }
    g_haveNotes = 0;
    {
        FILE *f;
        char path[64];
        f = fopen(sr_path(path, "NOTE.DAT"), "rb");
        if (f != NULL) {
            size_t got = fread(g_noteData, 1, sizeof(g_noteData), f);
            fclose(f);
            g_haveNotes = (got == sizeof(g_noteData));
        }
        if (!g_haveNotes) {
            sr_log("render: NOTE.DAT missing; rectangular notes fallback");
        }
    }
    g_haveClef = 0;
    {
        FILE *f;
        char path[64];
        f = fopen(sr_path(path, "CLEF.DAT"), "rb");
        if (f != NULL) {
            size_t got = fread(g_clefData, 1, sizeof(g_clefData), f);
            fclose(f);
            g_haveClef = (got == sizeof(g_clefData));
        }
    }
    g_haveLamp = 0;
    {
        FILE *f;
        char path[64];
        f = fopen(sr_path(path, "LAMP.DAT"), "rb");
        if (f != NULL) {
            size_t got = fread(g_lampData, 1, sizeof(g_lampData), f);
            fclose(f);
            g_haveLamp = (got == sizeof(g_lampData));
        }
    }

    parse_cg_script();
    g_cgCurSlot = 0;
    g_cgCurEvent = 0;
    g_cgTransActive = 0;
    if (g_cgEventCount == 0) {
        strcpy(g_cgEvents[0].file, "");
        g_cgEvents[0].timeMs = 0;
        g_cgEvents[0].transition = 0;
        g_cgEventCount = 1;
    }
    if (!load_cg_file(0, g_cgEvents[0].file)) {
        fill_fallback_cg(g_cgBuf[0]);
        sr_log("render: CG fallback");
    }
    g_cardForIndex = -1;
    sr_log("render: new SR layout initialized");
    return 1;
}

int render_init(void) {
    int i;
    g_canvasHandle = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT,
                                 SCREEN_BYTES);
    if (g_canvasHandle == NULL) {
        return 0;
    }
    g_canvas = (char FAR *)GlobalLock(g_canvasHandle);
    if (g_canvas == NULL) {
        return 0;
    }
    memset(&g_dib, 0, sizeof(g_dib));
    g_dib.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    g_dib.bmiHeader.biWidth = SCREEN_W;
    g_dib.bmiHeader.biHeight = SCREEN_H;
    g_dib.bmiHeader.biPlanes = 1;
    g_dib.bmiHeader.biBitCount = 4;
    g_dib.bmiHeader.biCompression = BI_RGB;
    g_dib.bmiHeader.biSizeImage = SCREEN_BYTES;
    g_dib.bmiHeader.biClrUsed = 16;
    g_dib.bmiHeader.biClrImportant = 16;
    for (i = 0; i < 16; ++i) {
        g_dib.bmiColors[i].rgbRed = PAL16[i][0];
        g_dib.bmiColors[i].rgbGreen = PAL16[i][1];
        g_dib.bmiColors[i].rgbBlue = PAL16[i][2];
        g_dib.bmiColors[i].rgbReserved = 0;
    }
    for (i = 0; i < 2; ++i) {
        g_cgHandle[i] = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT,
                                    (DWORD)CG_BYTES);
        if (g_cgHandle[i] == NULL) {
            return 0;
        }
        g_cgBuf[i] = (char FAR *)GlobalLock(g_cgHandle[i]);
        if (g_cgBuf[i] == NULL) {
            return 0;
        }
    }
    g_cgReady = 1;
    g_cardForIndex = -1;
    return render_reload_song();
}

void render_shutdown(void) {
    int i;
    if (g_cgReady) {
        for (i = 0; i < 2; ++i) {
            if (g_cgHandle[i] != NULL) {
                if (g_cgBuf[i] != NULL) {
                    GlobalUnlock(g_cgHandle[i]);
                }
                GlobalFree(g_cgHandle[i]);
                g_cgHandle[i] = NULL;
            }
            g_cgBuf[i] = NULL;
        }
        g_cgReady = 0;
    }
    if (g_canvasHandle != NULL) {
        if (g_canvas != NULL) {
            GlobalUnlock(g_canvasHandle);
        }
        GlobalFree(g_canvasHandle);
        g_canvasHandle = NULL;
    }
    g_canvas = NULL;
}

static void copy_cg_direct(int slot) {
    int i;
    char FAR *dst = g_canvas + BOTTOM_BYTES;
    char FAR *src = g_cgBuf[slot];
    for (i = 0; i < CG_BYTES; ++i) {
        dst[i] = src[i];
    }
}

static void draw_cg_top(DWORD elapsedMs, DWORD now) {
    int target;
    int i;
    if (!g_cgReady) {
        return;
    }
    target = 0;
    for (i = 0; i < g_cgEventCount; ++i) {
        if (g_cgEvents[i].timeMs <= elapsedMs) {
            target = i;
        }
    }
    if (!g_cgTransActive && target != g_cgCurEvent) {
        int newSlot = 1 - g_cgCurSlot;
        if (load_cg_file(newSlot, g_cgEvents[target].file)) {
            g_cgCurEvent = target;
            if (g_cgEvents[target].transition == 0) {
                g_cgCurSlot = newSlot;
                copy_cg_direct(g_cgCurSlot);
                return;
            }
            g_cgTransSlot = newSlot;
            g_cgTransActive = 1;
            g_cgTransStart = now;
            g_cgTransDuration = 280;
        } else {
            g_cgCurEvent = target;
        }
    }
    if (!g_cgTransActive) {
        copy_cg_direct(g_cgCurSlot);
        return;
    }
    {
        DWORD t = now - g_cgTransStart;
        char FAR *dst = g_canvas + BOTTOM_BYTES;
        if (t >= g_cgTransDuration) {
            g_cgCurSlot = g_cgTransSlot;
            g_cgTransActive = 0;
            copy_cg_direct(g_cgCurSlot);
            return;
        }
        {
            DWORD prog = (t * 16UL) / g_cgTransDuration;
            int r;
            if (prog > 16) {
                prog = 16;
            }
            for (r = 0; r < CG_H; ++r) {
                char FAR *po = g_cgBuf[g_cgCurSlot] + r * (CG_W / 2);
                char FAR *pn = g_cgBuf[g_cgTransSlot] + r * (CG_W / 2);
                char FAR *pd = dst + r * (CG_W / 2);
                int x;
                for (x = 0; x < CG_W / 2; ++x) {
                    unsigned char o = (unsigned char)po[x];
                    unsigned char n = (unsigned char)pn[x];
                    int xp = x * 2;
                    int hi = ((DWORD)BAYER4[r & 3][xp & 3] < prog) ?
                             ((n >> 4) & 0x0F) : ((o >> 4) & 0x0F);
                    int lo = ((DWORD)BAYER4[r & 3][(xp + 1) & 3] < prog) ?
                             (n & 0x0F) : (o & 0x0F);
                    pd[x] = (char)((hi << 4) | lo);
                }
            }
        }
    }
}

static void use_bottom(void) {
    int i;
    for (i = 0; i < BOTTOM_BYTES; ++i) {
        g_canvas[i] = (char)g_bottom[i];
    }
}

static void render_title(DWORD now) {
    int blink = (int)((now / 400) & 1);
    use_bottom();
    draw_cg_top(0, now);
    dither_rect(12, 40, SCREEN_W - 24, 68, 0, 4);
    dither_rect(0, 112, SCREEN_W, 36, 0, 4);
    if (g_game.libraryCount > 0) {
        draw_text_center(49, "SYMPHONIC RAIN", 11, 0, 2);
        draw_text_center(79, "WIN31 FUN PORT", 15, 0, 1);
    } else if ((int)strlen(g_game.title) <= 24) {
        draw_text_center(49, g_game.title, 11, 0, 2);
        draw_text_center(79, g_game.subtitle, 15, 0, 1);
    } else {
        draw_text_center(52, g_game.title, 11, 0, 1);
        draw_text_center(79, g_game.subtitle, 15, 0, 1);
    }
    draw_text_scale(4, 4, "SYMPHONIC RAIN - WIN31 FUN PORT", 14, 0, 1);
    if (g_game.libraryCount > 0) {
        draw_text_center(117, "PRESS SPACE TO SONG SELECT", blink ? 11 : 15, 0, 1);
    } else {
        draw_text_center(117, "PRESS SPACE TO START", blink ? 11 : 15, 0, 1);
    }
    draw_text_center(132, "ESC: QUIT", 7, 0, 1);
}

static void copy_short(char *dst, const char *src, int maxChars) {
    int i = 0;
    if (maxChars < 0) {
        maxChars = 0;
    }
    while (src[i] && i < maxChars) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

static void load_card(int index) {
    const LibraryEntry *e;
    char path[64];
    FILE *f;
    size_t got = 0;
    if (index == g_cardForIndex) {
        return;
    }
    g_cardForIndex = index;
    memset(g_cardData, 0, sizeof(g_cardData));
    e = game_library_entry(index);
    if (e == NULL) {
        return;
    }
    sprintf(path, "SONGS\\%s\\CARD.DAT", e->id);
    f = fopen(path, "rb");
    if (f != NULL) {
        got = fread(g_cardData, 1, CARD_BYTES, f);
        fclose(f);
    }
    if (got != (size_t)CARD_BYTES) {
        int x, y;
        for (y = 0; y < CARD_H; ++y) {
            for (x = 0; x < CARD_W; ++x) {
                int idx = ((x + y) & 1) ? 4 : 0;
                int row = CARD_H - 1 - y;
                unsigned char *p = g_cardData + row * (CARD_W / 2) + (x >> 1);
                if (x & 1) {
                    *p = (unsigned char)((*p & 0xF0) | idx);
                } else {
                    *p = (unsigned char)((*p & 0x0F) | (idx << 4));
                }
            }
        }
    }
}

static void draw_card(int x0, int y0) {
    int x, y;
    for (y = 0; y < CARD_H; ++y) {
        int row = CARD_H - 1 - y;
        const unsigned char *p = g_cardData + row * (CARD_W / 2);
        for (x = 0; x < CARD_W; ++x) {
            unsigned char b = p[x >> 1];
            int idx = (x & 1) ? (b & 0x0F) : ((b >> 4) & 0x0F);
            px(x0 + x, y0 + y, idx);
        }
    }
}

static void draw_frame_panel(int x, int y, int w, int h) {
    fill_rect(x, y, w, h, 0);
    fill_rect(x + 1, y + 1, w - 2, h - 2, 3);
    fill_rect(x + 2, y + 2, w - 4, h - 4, 11);
    fill_rect(x + 3, y + 3, w - 6, h - 6, 1);
}

static void render_select(DWORD now) {
    int i;
    int count = g_game.libraryCount;
    int sel = g_game.selectIndex;
    int scroll = g_game.selectScroll;
    const LibraryEntry *e = game_library_entry(sel);
    char buf[64];
    (void)now;
    dither_rect(0, 0, SCREEN_W, SCREEN_H, 0, 4);
    fill_rect(0, 0, SCREEN_W, 18, 0);
    fill_rect(0, 18, SCREEN_W, 2, 11);
    draw_text_scale(5, 6, "SONG SELECT", 11, 0, 1);
    sprintf(buf, "%02d/%02d", sel + 1, count);
    draw_text_scale(SCREEN_W - 36, 6, buf, 15, 0, 1);

    draw_frame_panel(6, 24, 122, 184);
    fill_rect(9, 27, 116, 178, 1);
    for (i = 0; i < 7; ++i) {
        int idx = scroll + i;
        int y = 32 + i * 24;
        if (idx >= count) {
            break;
        }
        if (idx == sel) {
            fill_rect(11, y, 112, 20, 4);
            fill_rect(11, y, 112, 1, 15);
            fill_rect(11, y + 19, 112, 1, 15);
        }
        {
            const LibraryEntry *le = game_library_entry(idx);
            if (le != NULL) {
                sprintf(buf, "%s %.15s", le->id, le->title);
            } else {
                buf[0] = '\0';
            }
        }
        copy_short(buf, buf, 18);
        draw_text_scale(14, y + 6, buf, idx == sel ? 11 : 8, 0, 1);
    }
    if (scroll > 0) {
        draw_text_scale(116, 24, "^", 11, 0, 1);
    }
    if (scroll + 7 < count) {
        draw_text_scale(116, 202, "v", 11, 0, 1);
    }

    fill_rect(132, 24, 182, 184, 0);
    fill_rect(133, 25, 180, 182, 3);
    fill_rect(134, 26, 178, 180, 11);
    fill_rect(136, 28, 174, 176, 4);
    load_card(sel);
    fill_rect(135, 31, 176, 72, 0);
    draw_card(136, 32);
    fill_rect(136, 106, 174, 1, 11);
    if (e != NULL) {
        copy_short(buf, e->title, 27);
        draw_text_scale(138, 112, buf, 15, 0, 1);
        copy_short(buf, e->subtitle, 27);
        draw_text_scale(138, 124, buf, 7, 0, 1);
        sprintf(buf, "NOTES %d", (int)e->notes);
        draw_text_scale(138, 140, buf, 15, 0, 1);
        sprintf(buf, "LENGTH %02d:%02d",
                (int)(e->durationMs / 60000UL),
                (int)((e->durationMs / 1000UL) % 60UL));
        draw_text_scale(138, 152, buf, 15, 0, 1);
        sprintf(buf, "CG %d   TRACK %d", (int)e->cgImages, sel + 1);
        draw_text_scale(138, 164, buf, 15, 0, 1);
        draw_text_scale(138, 182, "ENTER: PLAY", 11, 0, 1);
    }
    fill_rect(0, 212, SCREEN_W, 28, 0);
    fill_rect(0, 212, SCREEN_W, 1, 11);
    draw_text_center(217, "UP/DOWN: SELECT  ENTER: PLAY", 15, 0, 1);
    draw_text_center(229, "ESC: BACK", 7, 0, 1);
}

static void draw_panel(DWORD now) {
    char buf[16];
    int i;
    int first_sig = 8;
    unsigned long score = (unsigned long)g_game.score;
    int gauge = (int)g_game.gauge;
    int big, small;
    int pulse = (g_game.lastGradeMs != 0 &&
                 now - g_game.lastGradeMs < 140);

    draw_text_scale(5, BOTTOM_Y + 21, "SCORE", 15, 0, 1);
    draw_text_scale(5, BOTTOM_Y + 44, "GAUGE", 15, 0, 1);
    sprintf(buf, "%09lu", score);
    for (i = 0; i < 8; ++i) {
        if (buf[i] != '0') {
            first_sig = i;
            break;
        }
    }
    for (i = 0; i < 9; ++i) {
        int col = (i >= first_sig) ? 15 : 8;
        char one[2];
        if (pulse) {
            col = 11;
        }
        one[0] = buf[i];
        one[1] = '\0';
        draw_text_scale(6 + i * 6, BOTTOM_Y + 33, one, col, -1, 1);
    }

    gauge = gauge > 59 ? 59 : gauge;
    big = gauge / 10;
    if (big > 5) {
        big = 5;
    }
    small = gauge % 10;
    {
        static const int bigX[5] = { 5, 17, 29, 41, 53 };
        static const int smallX[10] = { 4, 10, 16, 22, 28, 34, 40, 46, 52, 58 };
        for (i = 0; i < 5; ++i) {
            int lit = i < big;
            int col = 7;
            fill_rect(bigX[i], BOTTOM_Y + 55, 8, 11, 0);
            if (lit) {
                if (gauge >= 40) {
                    col = (((int)(now / 120) + i) & 1) ? 11 : 10;
                } else {
                    col = 10;
                }
                if (pulse) {
                    col = 15;
                }
            } else {
                col = 8;
            }
            fill_rect(bigX[i] + 1, BOTTOM_Y + 56, 6, 9, col);
        }
        for (i = 0; i < 10; ++i) {
            int lit = i < small;
            int col = lit ? ((pulse) ? 15 : 10) : 8;
            fill_rect(smallX[i], BOTTOM_Y + 72, 4, 5, 0);
            fill_rect(smallX[i] + 1, BOTTOM_Y + 73, 2, 3, col);
        }
    }
}

static void draw_clef(DWORD now) {
    int y = 139;
    if (!g_haveClef) {
        return;
    }
    if (g_game.lastGradeMs != 0 && now - g_game.lastGradeMs < 140) {
        y -= 2;
    }
    draw_sprite(g_clefData, CLEF_COLOR_BYTES, 3, CLEF_W, CLEF_H,
                67, y, 0, 0, SCREEN_W, SCREEN_H);
}

static void draw_notes(DWORD now) {
    static const int noteY[10] = NOTE_Y_BY_COL;
    static const int spriteByCol[10] = NOTE_SPRITE_BY_COL;
    int i;
    long elapsed = (long)g_game.elapsedMs;
    for (i = 0; i < g_game.noteCount; ++i) {
        Note *n = &g_game.notes[i];
        int col;
        int sprite;
        int x;
        int y;
        long num;
        long off;
        int drawing = 0;
        char letter;
        if (n->lane >= 100) {
            continue;
        }
        if (n->state == 0) {
            drawing = 1;
        } else if (n->stateMs != 0 && now - n->stateMs < 160) {
            drawing = 2;
        }
        if (!drawing) {
            continue;
        }
        num = ((long)n->timeMs - elapsed) * 3L;
        if (num >= 0) {
            off = num / 40L;
        } else {
            off = -(((-num) + 39L) / 40L);
        }
        x = HIT_X + (int)off;
        if (x > SCREEN_W || x + NOTE_W < SHEET_X) {
            continue;
        }
        col = (int)n->lane % 10;
        sprite = spriteByCol[col];
        y = BOTTOM_Y + noteY[col];
        if (drawing == 2) {
            y += 2;
        }
        if (g_haveNotes) {
            const unsigned char *rec = g_noteData + sprite * NOTE_REC_BYTES;
            draw_sprite(rec, NOTE_COLOR_BYTES, 2, NOTE_W, NOTE_H, x, y,
                        SHEET_X, BOTTOM_Y, SCREEN_W, SCREEN_H);
        } else {
            int colr = (col < 5) ? 11 : 14;
            fill_rect(x, y + 16, 8, 6, colr);
            fill_rect(x + 6, y, 2, 18, colr);
        }
        if (drawing == 1) {
            letter = vk_char(n->vk);
            {
                char t[2];
                t[0] = letter;
                t[1] = '\0';
                draw_text_outlined(x + 3, y + (sprite >= 5 ? 2 : 15), t,
                                   15, 0, 1);
            }
        }
    }
}

static void draw_lamp(DWORD now) {
    int bright;
    const unsigned char *rec;
    if (!g_haveLamp) {
        return;
    }
    bright = (g_game.lastGradeMs != 0 && now - g_game.lastGradeMs < 220);
    rec = g_lampData + (bright ? LAMP_FRAME_BYTES : 0);
    draw_sprite(rec, LAMP_COLOR_BYTES, 2, LAMP_W, LAMP_H,
                HIT_X - 2, BOTTOM_Y - (bright ? 1 : 0),
                0, 0, SCREEN_W, SCREEN_H);
}

static void draw_feedback(DWORD now) {
    const char *label = "MISS";
    int col = 9;
    int w, x;
    if (g_game.lastGradeMs == 0 || now - g_game.lastGradeMs >= 450) {
        return;
    }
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
    w = (int)strlen(label) * 6 - 1;
    x = (SHEET_X + SCREEN_W) / 2 - w / 2;
    draw_text_scale(x, 226, label, col, 0, 1);
}

static void render_play(DWORD now) {
    use_bottom();
    draw_cg_top(g_game.elapsedMs, now);
    draw_panel(now);
    draw_clef(now);
    draw_notes(now);
    draw_lamp(now);
    draw_feedback(now);
}

static void render_result(DWORD now) {
    int px0 = 40;
    int py0 = 22;
    char buf[64];
    use_bottom();
    draw_cg_top(g_game.elapsedMs, now);
    dither_rect(0, 0, SCREEN_W, BOTTOM_Y, 0, 8);
    fill_rect(px0, py0, 240, 116, 0);
    fill_rect(px0 + 2, py0 + 2, 236, 112, 4);
    fill_rect(px0 + 4, py0 + 4, 232, 108, 7);
    fill_rect(px0 + 6, py0 + 6, 228, 104, 4);
    draw_text_center(py0 + 10, "RESULT", 11, 0, 2);
    draw_text_center(py0 + 28, g_game.title, 15, 0, 1);
    draw_text_center(py0 + 40, g_game.failed ? "FAILED" : "CLEAR!",
                     g_game.failed ? 9 : 10, 0, 1);
    sprintf(buf, "PERFECT %d  GREAT %d", (int)g_game.perfect,
            (int)g_game.great);
    draw_text_center(py0 + 54, buf, 15, 0, 1);
    sprintf(buf, "GOOD %d  MISS %d", (int)g_game.good, (int)g_game.miss);
    draw_text_center(py0 + 66, buf, 15, 0, 1);
    sprintf(buf, "SCORE %05lu  MAX COMBO %d", (unsigned long)g_game.score,
            (int)g_game.maxCombo);
    draw_text_center(py0 + 80, buf, 11, 0, 1);
    if (g_game.libraryCount > 0) {
        draw_text_center(py0 + 96, "R: RETRY  ESC: SELECT", 7, 0, 1);
    } else {
        draw_text_center(py0 + 96, "R: RETRY   ESC: EXIT", 7, 0, 1);
    }
}

void render_frame(void) {
    DWORD now;
    if (g_canvas == NULL) {
        return;
    }
    now = timeGetTime();
    if (g_game.state == STATE_TITLE) {
        render_title(now);
    } else if (g_game.state == STATE_SELECT) {
        render_select(now);
    } else if (g_game.state == STATE_PLAY) {
        render_play(now);
    } else {
        render_result(now);
    }
}

void render_present(HDC hdc, int clientW, int clientH) {
    int scale;
    int destW, destH, ox, oy;
    RECT rc;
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
    if (ox != 0 || oy != 0 || destW != clientW || destH != clientH) {
        rc.left = 0;
        rc.top = 0;
        rc.right = clientW;
        rc.bottom = clientH;
        FillRect(hdc, &rc, GetStockObject(BLACK_BRUSH));
    }
    SetStretchBltMode(hdc, COLORONCOLOR);
    StretchDIBits(hdc, ox, oy, destW, destH, 0, 0, SCREEN_W, SCREEN_H,
                  (const void FAR *)g_canvas, (LPBITMAPINFO)&g_dib,
                  DIB_RGB_COLORS, SRCCOPY);
}
