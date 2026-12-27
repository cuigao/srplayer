#include "sr.h"
#include <mmsystem.h>

#define TIMER_ID 1
#define WINDOW_W 640
#define WINDOW_H 480

void sr_log(const char *text) {
    FILE *f = fopen("SR.LOG", "a");
    if (f != NULL) {
        fputs(text, f);
        fputc('\n', f);
        fclose(f);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT rc;
        HDC hdc = BeginPaint(hwnd, &ps);
        GetClientRect(hwnd, &rc);
        render_present(hdc, (int)(rc.right - rc.left), (int)(rc.bottom - rc.top));
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        if (wParam == TIMER_ID) {
            DWORD now = timeGetTime();
            game_update(now);
            audio_update();
            render_frame();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_KEYDOWN:
        if ((lParam & (1L << 30)) == 0) {
            WORD vk = (WORD)wParam;
            if (vk == VK_ESCAPE) {
                if (g_game.state == STATE_PLAY) {
                    audio_stop();
                    g_game.state = STATE_TITLE;
                    render_frame();
                    InvalidateRect(hwnd, NULL, FALSE);
                } else {
                    DestroyWindow(hwnd);
                }
            } else {
                game_key_down(vk, timeGetTime());
                render_frame();
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ID);
        game_shutdown();
        render_shutdown();
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int PASCAL WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow) {
    WNDCLASS wc;
    HWND hwnd;
    MSG msg;
    RECT rc;
    int x, y;
    (void)hPrevInstance;
    (void)lpCmdLine;

    if (!game_init()) {
        MessageBox(NULL, "Missing PACK.INI or CHART.TXT in current directory.",
                   "SR Win31", MB_OK | MB_ICONSTOP);
        return 1;
    }
    if (!render_init()) {
        MessageBox(NULL, "Failed to allocate display buffers.", "SR Win31",
                   MB_OK | MB_ICONSTOP);
        return 1;
    }
    sr_log("win31: startup");

    memset(&wc, 0, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = "SRWIN31";
    if (!RegisterClass(&wc)) {
        return 1;
    }

    rc.left = 0;
    rc.top = 0;
    rc.right = WINDOW_W;
    rc.bottom = WINDOW_H;
    x = (GetSystemMetrics(SM_CXSCREEN) - WINDOW_W) / 2;
    y = (GetSystemMetrics(SM_CYSCREEN) - WINDOW_H) / 2;
    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    hwnd = CreateWindow("SRWIN31", "SR Win31 - Fun Port",
                        WS_POPUP | WS_VISIBLE,
                        x, y, WINDOW_W, WINDOW_H,
                        NULL, NULL, hInstance, NULL);
    if (hwnd == NULL) {
        return 1;
    }
    render_frame();
    {
        char b[96];
        sprintf(b, "win31: cmdshow=%d", (int)nCmdShow);
        sr_log(b);
    }
    ShowWindow(hwnd, SW_SHOWNORMAL);
    BringWindowToTop(hwnd);
    SetActiveWindow(hwnd);
    SetFocus(hwnd);
    UpdateWindow(hwnd);
    SetTimer(hwnd, TIMER_ID, 10, NULL);

    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
