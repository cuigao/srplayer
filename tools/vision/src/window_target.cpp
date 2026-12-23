#include "window_target.h"

#include <algorithm>
#include <cwctype>
#include <sstream>
#include <vector>

namespace srvision {
namespace {

std::wstring lowerWide(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(std::towlower(ch));
    });
    return value;
}

struct Candidate {
    HWND hwnd = nullptr;
    DWORD pid = 0;
    std::wstring title;
    RECT client{};
    int clientW = 0;
    int clientH = 0;
};

BOOL CALLBACK enumProc(HWND hwnd, LPARAM lParam) {
    auto* out = reinterpret_cast<std::vector<Candidate>*>(lParam);
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }
    const int titleLen = GetWindowTextLengthW(hwnd);
    if (titleLen <= 0) {
        return TRUE;
    }
    std::wstring title(static_cast<std::size_t>(titleLen) + 1, L'\0');
    const int copied = GetWindowTextW(hwnd, title.data(), titleLen + 1);
    title.resize(copied > 0 ? static_cast<std::size_t>(copied) : 0);

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    RECT client{};
    if (!GetClientRect(hwnd, &client)) {
        return TRUE;
    }
    Candidate candidate;
    candidate.hwnd = hwnd;
    candidate.pid = pid;
    candidate.title = std::move(title);
    candidate.client = client;
    candidate.clientW = client.right - client.left;
    candidate.clientH = client.bottom - client.top;
    out->push_back(std::move(candidate));
    return TRUE;
}

} // namespace

std::wstring wideFromUtf8(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
    return wide;
}

std::string utf8FromWide(const std::wstring& text) {
    if (text.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                         nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::string windowTitleUtf8(HWND hwnd) {
    const int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) {
        return {};
    }
    std::wstring title(static_cast<std::size_t>(len) + 1, L'\0');
    const int copied = GetWindowTextW(hwnd, title.data(), len + 1);
    title.resize(copied > 0 ? static_cast<std::size_t>(copied) : 0);
    return utf8FromWide(title);
}

bool getClientRectOnDesktop(HWND hwnd, RectI& out, std::string& error) {
    out = {};
    if (hwnd == nullptr || !IsWindow(hwnd)) {
        error = "invalid target window handle";
        return false;
    }
    RECT client{};
    if (!GetClientRect(hwnd, &client)) {
        error = "GetClientRect failed";
        return false;
    }
    POINT origin{0, 0};
    if (!ClientToScreen(hwnd, &origin)) {
        error = "ClientToScreen failed";
        return false;
    }
    out.x = origin.x;
    out.y = origin.y;
    out.w = client.right - client.left;
    out.h = client.bottom - client.top;
    if (out.w <= 0 || out.h <= 0) {
        error = "target window has an empty client area";
        return false;
    }
    return true;
}

bool isWindowForeground(HWND hwnd) {
    return hwnd != nullptr && GetForegroundWindow() == hwnd;
}

void focusWindow(HWND hwnd) {
    if (hwnd == nullptr) {
        return;
    }
    ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
    // Best-effort foreground activation. The orchestrator also sets topmost.
    const DWORD foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    const DWORD currentThread = GetCurrentThreadId();
    const bool attached = foregroundThread != 0 && foregroundThread != currentThread &&
        AttachThreadInput(currentThread, foregroundThread, TRUE) != FALSE;
    SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);
    SetFocus(hwnd);
    if (attached) {
        AttachThreadInput(currentThread, foregroundThread, FALSE);
    }
}

bool findTargetWindow(std::uint64_t hwndValue, DWORD pid, const std::wstring& titleFilter,
                      TargetWindow& out, std::string& error) {
    out = {};
    if (hwndValue != 0) {
        HWND hwnd = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(hwndValue));
        if (!IsWindow(hwnd)) {
            error = "HWND does not exist";
            return false;
        }
        DWORD windowPid = 0;
        GetWindowThreadProcessId(hwnd, &windowPid);
        RECT client{};
        GetClientRect(hwnd, &client);
        out.hwnd = hwnd;
        out.pid = windowPid;
        out.title = wideFromUtf8(windowTitleUtf8(hwnd));
        error.clear();
        std::string rectError;
        if (!getClientRectOnDesktop(hwnd, out.client, rectError)) {
            error = rectError;
            return false;
        }
        return true;
    }

    std::vector<Candidate> candidates;
    EnumWindows(enumProc, reinterpret_cast<LPARAM>(&candidates));

    const std::wstring loweredFilter = lowerWide(titleFilter);
    std::vector<Candidate> matched;
    for (const auto& candidate : candidates) {
        if (pid != 0 && candidate.pid != pid) {
            continue;
        }
        if (!loweredFilter.empty() && lowerWide(candidate.title).find(loweredFilter) == std::wstring::npos) {
            continue;
        }
        if (candidate.clientW <= 0 || candidate.clientH <= 0) {
            continue;
        }
        matched.push_back(candidate);
    }
    if (matched.empty()) {
        std::ostringstream ss;
        ss << "no visible window matched";
        if (pid != 0) {
            ss << " pid=" << pid;
        }
        if (!loweredFilter.empty()) {
            ss << " title~=" << utf8FromWide(loweredFilter);
        }
        ss << " (candidates:";
        for (const auto& candidate : candidates) {
            if (pid != 0 && candidate.pid != pid) {
                continue;
            }
            ss << " pid=" << candidate.pid << " hwnd=0x" << std::hex
               << reinterpret_cast<std::uintptr_t>(candidate.hwnd) << std::dec << " "
               << utf8FromWide(candidate.title) << " client=" << candidate.clientW << "x"
               << candidate.clientH << ";";
        }
        ss << ")";
        error = ss.str();
        return false;
    }

    // Prefer the largest client area; target games normally have one main window.
    std::sort(matched.begin(), matched.end(), [](const Candidate& a, const Candidate& b) {
        const long long areaA = static_cast<long long>(a.clientW) * a.clientH;
        const long long areaB = static_cast<long long>(b.clientW) * b.clientH;
        return areaA > areaB;
    });
    const Candidate& chosen = matched.front();
    out.hwnd = chosen.hwnd;
    out.pid = chosen.pid;
    out.title = chosen.title;
    if (!getClientRectOnDesktop(chosen.hwnd, out.client, error)) {
        return false;
    }
    error.clear();
    return true;
}

} // namespace srvision
