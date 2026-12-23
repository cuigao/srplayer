#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace srvision {

struct RectI {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool contains(int px, int py) const {
        return px >= x && py >= y && px < x + w && py < y + h;
    }
};

struct TargetWindow {
    HWND hwnd = nullptr;
    DWORD pid = 0;
    std::wstring title;
    RectI client;  // client origin in virtual desktop coordinates + size
};

std::wstring wideFromUtf8(const std::string& text);
std::string utf8FromWide(const std::wstring& text);
std::string windowTitleUtf8(HWND hwnd);

bool findTargetWindow(std::uint64_t hwndValue, DWORD pid, const std::wstring& titleFilter,
                      TargetWindow& out, std::string& error);
bool getClientRectOnDesktop(HWND hwnd, RectI& out, std::string& error);
bool isWindowForeground(HWND hwnd);
void focusWindow(HWND hwnd);

} // namespace srvision
