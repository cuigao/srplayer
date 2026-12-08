// Dev-only launcher: starts SR.exe suspended, injects srhook.dll, resumes.
// 32-bit only, because SR.exe is 32-bit.

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

std::wstring ExeDirectory() {
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring result(path, n);
    const auto slash = result.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : result.substr(0, slash);
}

std::wstring AbsolutePath(const std::wstring& path) {
    wchar_t full[MAX_PATH]{};
    const DWORD n = GetFullPathNameW(path.c_str(), MAX_PATH, full, nullptr);
    return n == 0 ? path : std::wstring(full, n);
}

std::wstring QuoteArg(const std::wstring& arg) {
    if (arg.find_first_of(L" \t\"") == std::wstring::npos) {
        return arg;
    }
    std::wstring out = L"\"";
    for (wchar_t c : arg) {
        if (c == L'"') {
            out += L'\\';
        }
        out += c;
    }
    out += L'"';
    return out;
}

void PrintLastError(const wchar_t* what) {
    wchar_t message[512]{};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                   GetLastError(), 0, message, 512, nullptr);
    std::fwprintf(stderr, L"%ls: %ls\n", what, message);
}

bool InjectDll(HANDLE process, const std::wstring& dllPath) {
    const SIZE_T bytes = (dllPath.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE,
                                  PAGE_READWRITE);
    if (remote == nullptr) {
        PrintLastError(L"VirtualAllocEx");
        return false;
    }
    if (!WriteProcessMemory(process, remote, dllPath.c_str(), bytes, nullptr)) {
        PrintLastError(L"WriteProcessMemory");
        return false;
    }

    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    auto loadLibrary =
        reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(kernel32, "LoadLibraryW"));
    if (loadLibrary == nullptr) {
        std::fwprintf(stderr, L"GetProcAddress(LoadLibraryW) failed\n");
        return false;
    }

    HANDLE thread = CreateRemoteThread(process, nullptr, 0, loadLibrary, remote, 0, nullptr);
    if (thread == nullptr) {
        PrintLastError(L"CreateRemoteThread");
        return false;
    }
    WaitForSingleObject(thread, 10000);
    DWORD module = 0;
    GetExitCodeThread(thread, &module);
    CloseHandle(thread);
    if (module == 0) {
        std::fwprintf(stderr, L"LoadLibraryW failed in the target process\n");
        return false;
    }
    return true;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring exe;
    std::wstring cwd;
    std::wstring logPath;
    int seconds = 0;
    bool verbose = false;

    std::vector<std::wstring> gameArgs;
    bool afterSeparator = false;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (!afterSeparator && arg == L"--") {
            afterSeparator = true;
        } else if (!afterSeparator && arg == L"--seconds" && i + 1 < argc) {
            seconds = std::max(0, _wtoi(argv[++i]));
        } else if (!afterSeparator && arg == L"--log" && i + 1 < argc) {
            logPath = argv[++i];
        } else if (!afterSeparator && arg == L"--cwd" && i + 1 < argc) {
            cwd = argv[++i];
        } else if (!afterSeparator && arg == L"--verbose") {
            verbose = true;
        } else if (exe.empty()) {
            exe = arg;
        } else {
            gameArgs.push_back(arg);
        }
    }

    if (exe.empty()) {
        std::fwprintf(stderr,
                      L"usage: srhook_launcher [--seconds N] [--log PATH] [--cwd DIR] "
                      L"[--verbose] <SR.exe> [args...]\n");
        return 2;
    }

    const std::wstring exeAbs = AbsolutePath(exe);
    if (cwd.empty()) {
        const auto slash = exeAbs.find_last_of(L"\\/");
        cwd = slash == std::wstring::npos ? L"." : exeAbs.substr(0, slash);
    }
    cwd = AbsolutePath(cwd);

    const std::wstring dllPath = ExeDirectory() + L"\\srhook.dll";
    if (GetFileAttributesW(dllPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        std::fwprintf(stderr, L"srhook.dll not found: %ls\n", dllPath.c_str());
        return 2;
    }

    if (logPath.empty()) {
        logPath = cwd + L"\\srhook.log";
    }
    logPath = AbsolutePath(logPath);
    SetEnvironmentVariableW(L"SRHOOK_LOG", logPath.c_str());
    SetEnvironmentVariableW(L"SRHOOK_VERBOSE", verbose ? L"1" : L"0");

    std::wstring commandLine = QuoteArg(exeAbs);
    for (const auto& arg : gameArgs) {
        commandLine += L' ';
        commandLine += QuoteArg(arg);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exeAbs.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                        CREATE_SUSPENDED, nullptr, cwd.c_str(), &si, &pi)) {
        PrintLastError(L"CreateProcessW");
        return 1;
    }

    std::wprintf(L"pid=%lu\n", pi.dwProcessId);
    std::wprintf(L"log=%ls\n", logPath.c_str());

    if (!InjectDll(pi.hProcess, dllPath)) {
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return 1;
    }

    if (ResumeThread(pi.hThread) == static_cast<DWORD>(-1)) {
        PrintLastError(L"ResumeThread");
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return 1;
    }

    const DWORD timeout = seconds > 0 ? static_cast<DWORD>(seconds) * 1000 : INFINITE;
    const DWORD wait = WaitForSingleObject(pi.hProcess, timeout);
    if (wait == WAIT_TIMEOUT) {
        std::wprintf(L"timeout, terminating\n");
        TerminateProcess(pi.hProcess, 0);
        WaitForSingleObject(pi.hProcess, 5000);
    }
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    std::wprintf(L"exit=%lu\n", exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
