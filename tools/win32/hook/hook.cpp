// Dev-only hook DLL for SR.exe (32-bit).
//
// Hooks the imported D3D9 / GDI / GDI+ / MSIMG32 / DirectSound / WinMM
// functions and writes a JSONL trace. It never ships with the runtime and it
// contains no game data.
//
// Enabled by srhook_launcher.exe, which sets SRHOOK_LOG and SRHOOK_VERBOSE.

#define DIRECTSOUND_VERSION 0x0800
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <mmsystem.h>
#include <d3d9.h>
#include <dsound.h>
#include <dinput.h>
#include <intrin.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// Logging
// ---------------------------------------------------------------------------

FILE* g_log = nullptr;
CRITICAL_SECTION g_lock;
bool g_lockReady = false;
bool g_verbose = false;
bool g_maskWatch = false;
bool g_layerWatch = false;
bool g_judgeWatch = false;
bool g_judgeArmNow = false;
bool g_clockWatch = false;
bool g_tickWatch = false;
bool g_flowWatch = false;
bool g_flowPoll = false;
bool g_flowDetour = false;
bool g_dsoundGetPos = false;  // opt-in: patch GetCurrentPosition for dsound.pos
bool g_dsoundHook = true;
int g_autoFreeForce = -1;  // -1 leave as-is, 0 off, 1 Auto, 2 Demo
int g_wordModeForce = -1;  // -1 leave as-is, 0 WordOFF, 1 WordNormal, 2 WordHQ
int g_fpsModeForce = -1;   // -1 leave as-is, 0=15FPS, 1=30FPS, 2=FULL, 3=NOSYNC
int g_fpsModeLogFrame = -1000;
int g_escHoldMs = 0;
ULONGLONG g_escStartMs = 0;
bool g_escInjected = false;
DWORD g_lastFlowResult = 0xFFFFFFFF;

// Deterministic fixture replay: drive the retail update's audio cursor, delta
// and buffered key events from a recorded CSV instead of the real hardware.
struct FixtureFrame {
    std::uint32_t audio = 0;  // stream position in words
    int delta = 0;
    int state = 3;            // recorded retail state (3=Play, 4=Track3, ...)
};
struct FixtureInput {
    std::uint32_t update = 0;
    std::uint16_t dik = 0;
    std::uint16_t value = 0;  // 0x80 down, 0 up
};
bool g_fixture = false;
bool g_fixtureActive = false;
std::vector<FixtureFrame> g_fixtureFrames;
std::vector<FixtureInput> g_fixtureInputs;
std::size_t g_fixtureIndex = 0;
std::uint32_t g_fixtureAudio = 0;
int g_fixtureDelta = 0;
std::uint32_t g_fixtureSequence = 0;
bool g_fixtureInputServed = false;
std::array<unsigned char, 256> g_fixtureKeys{};
void* g_fixtureKeyboardDevice = nullptr;
void* g_fixtureStreamVtable = nullptr;
int g_fixtureFps = 0;
bool g_fixtureRenderTrace = false;
bool g_fixtureNoPresent = false;
HANDLE g_flowPollThread = nullptr;
int g_frame = 0;
void SampleClockAtPresent();

struct TickTarget {
    DWORD rva;
    const char* tag;
};
TickTarget g_tickTargets[4]{};
int g_tickTargetCount = 0;
bool g_tickArmed = false;
int g_tickLogs = 0;

std::string CallerTag(void* returnAddress);
ULONGLONG g_start = 0;
uintptr_t g_moduleBase = 0;
char g_appName[64] = "app";

double NowSeconds() {
    LARGE_INTEGER freq{};
    LARGE_INTEGER now{};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    if (g_start == 0) {
        g_start = static_cast<ULONGLONG>(now.QuadPart);
    }
    return static_cast<double>(now.QuadPart - static_cast<LONGLONG>(g_start)) /
           static_cast<double>(freq.QuadPart);
}

void OpenLogLocked() {
    if (g_log != nullptr) {
        return;
    }
    wchar_t path[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"SRHOOK_LOG", path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        wcscpy_s(path, L"srhook.log");
    }
    g_log = _wfopen(path, L"wb");
    if (g_log != nullptr) {
        setvbuf(g_log, nullptr, _IOFBF, 1 << 16);
        std::fprintf(g_log, "{\"op\":\"session\",\"app\":\"%s\",\"verbose\":%d}\n",
                     g_appName, g_verbose ? 1 : 0);
        std::fflush(g_log);
    }
}

void LogRaw(const char* fmt, ...) {
    if (!g_lockReady) {
        return;
    }
    EnterCriticalSection(&g_lock);
    if (g_log == nullptr) {
        OpenLogLocked();
    }
    if (g_log != nullptr) {
        va_list args;
        va_start(args, fmt);
        std::vfprintf(g_log, fmt, args);
        va_end(args);
        std::fputc('\n', g_log);
    }
    LeaveCriticalSection(&g_lock);
}

std::string Utf8(const wchar_t* text, int length);

void FlushLog() {
    if (!g_lockReady) {
        return;
    }
    EnterCriticalSection(&g_lock);
    if (g_log != nullptr) {
        std::fflush(g_log);
    }
    LeaveCriticalSection(&g_lock);
}

using PFN_NtSetContextThread = LONG(NTAPI*)(HANDLE, PCONTEXT);
PFN_NtSetContextThread g_ntSetContextThread = nullptr;
bool g_watchArmed = false;
bool g_watchReadMode = false;
bool g_watchExecMode = false;
bool g_judgeArmed = false;
void* g_watchSceneBits = nullptr;
int g_watchScenePitch = 0;
uintptr_t g_layerTop = 0;
bool g_layerPresentDone = false;
bool g_f10WasDown = false;
bool g_f9WasDown = false;
int g_watchFramesLeft = 0;
int g_watchHits = 0;
constexpr int kWatchEipCap = 512;
DWORD g_watchEipList[kWatchEipCap]{};
int g_watchEipCount = 0;
constexpr int kBlendEipCap = 64;
DWORD g_blendEipList[kBlendEipCap]{};
int g_blendEipCounts[kBlendEipCap]{};
int g_blendEipCount = 0;
uintptr_t g_guardPages[4]{};
DWORD g_guardOld[4]{};
bool g_guardArmed = false;
bool g_blitTrace = false;
bool g_f11WasDown = false;
int g_blitCount = 0;
int g_blitFramesLeft = 0;
int g_lyricDumps = 0;
void* g_lyricMaskBits = nullptr;
int g_lyricMaskDumps = 0;
void* g_lyricColorBits = nullptr;
int g_lyricColorDumps = 0;
std::vector<uint8_t> g_prevPanel;
bool g_panelDumpRequest = false;
int g_panelDumps = 0;
bool g_lyricFbDumpRequest = false;
int g_lyricFbDumps = 0;
int g_hitLampDumps = 0;
int g_clefLogs = 0;
int g_judgeLogs = 0;
DWORD g_musicUnit = 0;
int g_traceGrade[32];
int g_traceNote[32];
int g_traceLogs = 0;

struct BlitRecord {
    int frame = 0;
    double t = 0.0;
    void* caller = nullptr;
    void* self = nullptr;
    int a[8]{};
    unsigned idx = 0;
    unsigned special = 0;
    void* dest = nullptr;
    unsigned pitch = 0;
    unsigned kind = 0;  // 0 other, 1 cursor, 2 note, 3 background, 4 text
};

std::deque<BlitRecord> g_blitRing;
bool g_blitDumpRequest = false;
const char* g_blitDumpReason = "manual";
int g_blitAutoDumps = 0;
int g_blitLastAutoFrame = -1000;

void FillWatchContext(CONTEXT& context, bool enable, uintptr_t a0, uintptr_t a1,
                      uintptr_t a2, uintptr_t a3) {
    context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (enable) {
        context.Dr0 = a0;
        context.Dr1 = a1;
        context.Dr2 = a2;
        context.Dr3 = a3;
        context.Dr6 = 0;
        // L0..L3 enabled. RW/LEN per slot:
        //   write mode    RW=write(01), LEN=4(11) -> 0xD
        //   read/write    RW=read|write(11), LEN=4(11) -> 0xF
        //   execute       Dr0 only, RW=00, LEN=00 -> Dr7 = 0x1
        if (g_watchExecMode) {
            // Execute breakpoints: enable only the slots that carry an address.
            // L0..L3 enable bits are 0,2,4,6; RW/LEN stay 00.
            context.Dr7 = 0;
            if (a0 != 0) {
                context.Dr7 |= 0x1;
            }
            if (a1 != 0) {
                context.Dr7 |= 0x4;
            }
            if (a2 != 0) {
                context.Dr7 |= 0x10;
            }
            if (a3 != 0) {
                context.Dr7 |= 0x40;
            }
        } else {
            context.Dr7 = g_watchReadMode ? 0xFFFF000F : 0xDDDD000F;
        }
    } else {
        context.Dr0 = 0;
        context.Dr1 = 0;
        context.Dr2 = 0;
        context.Dr3 = 0;
        context.Dr6 = 0;
        context.Dr7 = 0;
    }
}

void SetWatchRegisters(bool enable, uintptr_t a0 = 0, uintptr_t a1 = 0,
                       uintptr_t a2 = 0, uintptr_t a3 = 0) {
    if (g_ntSetContextThread == nullptr) {
        return;
    }
    CONTEXT current{};
    FillWatchContext(current, enable, a0, a1, a2, a3);
    g_ntSetContextThread(GetCurrentThread(), &current);

    // Hardware breakpoints are per-thread. Cover every thread in the process so
    // the software compositor is watched even if Present runs elsewhere.
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return;
    }
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    const DWORD pid = GetCurrentProcessId();
    const DWORD self = GetCurrentThreadId();
    if (Thread32First(snapshot, &entry)) {
        do {
            if (entry.th32OwnerProcessID != pid || entry.th32ThreadID == self) {
                continue;
            }
            HANDLE thread = OpenThread(
                THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE,
                entry.th32ThreadID);
            if (thread == nullptr) {
                continue;
            }
            if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
                CONTEXT context{};
                context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
                if (GetThreadContext(thread, &context)) {
                    FillWatchContext(context, enable, a0, a1, a2, a3);
                    SetThreadContext(thread, &context);
                }
                ResumeThread(thread);
            }
            CloseHandle(thread);
        } while (Thread32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);
}

void RearmTickWatch() {
    if (!g_tickWatch || g_tickTargetCount == 0) {
        return;
    }
    const uintptr_t addresses[4] = {
        g_moduleBase + g_tickTargets[0].rva,
        g_tickTargetCount > 1 ? g_moduleBase + g_tickTargets[1].rva : 0,
        g_tickTargetCount > 2 ? g_moduleBase + g_tickTargets[2].rva : 0,
        g_tickTargetCount > 3 ? g_moduleBase + g_tickTargets[3].rva : 0,
    };
    g_watchExecMode = true;
    SetWatchRegisters(true, addresses[0], addresses[1], addresses[2], addresses[3]);
}

void ArmTickWatch() {
    if (!g_tickWatch || g_tickArmed || g_tickTargetCount == 0) {
        return;
    }
    RearmTickWatch();
    g_tickArmed = true;
    const uintptr_t addresses[4] = {
        g_moduleBase + g_tickTargets[0].rva,
        g_tickTargetCount > 1 ? g_moduleBase + g_tickTargets[1].rva : 0,
        g_tickTargetCount > 2 ? g_moduleBase + g_tickTargets[2].rva : 0,
        g_tickTargetCount > 3 ? g_moduleBase + g_tickTargets[3].rva : 0,
    };
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"tick.arm\",\"n\":%d,"
           "\"a0\":\"%p\",\"a1\":\"%p\",\"a2\":\"%p\",\"a3\":\"%p\"}",
           g_frame, NowSeconds(), g_tickTargetCount,
           reinterpret_cast<void*>(addresses[0]), reinterpret_cast<void*>(addresses[1]),
           reinterpret_cast<void*>(addresses[2]), reinterpret_cast<void*>(addresses[3]));
}

void FormatStackFrames(char* out, size_t size) {
    void* frames[16]{};
    const USHORT count = CaptureStackBackTrace(1, 16, frames, nullptr);
    size_t used = 0;
    for (USHORT i = 0; i < count && used + 40 < size; ++i) {
        HMODULE module = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(frames[i]), &module);
        wchar_t path[MAX_PATH]{};
        if (module != nullptr) {
            GetModuleFileNameW(module, path, MAX_PATH);
        }
        const wchar_t* base = wcsrchr(path, L'\\');
        base = base != nullptr ? base + 1 : path;
        const unsigned long long rva =
            module != nullptr
                ? static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(frames[i]) -
                                                  reinterpret_cast<uintptr_t>(module))
                : static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(frames[i]));
        const int written = std::snprintf(out + used, size - used, "%s+0x%llX ",
                                          Utf8(base, -1).c_str(), rva);
        if (written > 0) {
            used += static_cast<size_t>(written);
        }
    }
}

bool g_blendDumpDone = false;

bool RangeCommitted(const void* p, size_t bytes) {
    const uintptr_t start = reinterpret_cast<uintptr_t>(p);
    const uintptr_t end = start + bytes;
    uintptr_t cursor = start;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<void*>(cursor), &mbi, sizeof(mbi)) == 0) {
            return false;
        }
        if (mbi.State != MEM_COMMIT) {
            return false;
        }
        const uintptr_t regionEnd =
            reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (regionEnd <= cursor) {
            return false;
        }
        cursor = regionEnd;
    }
    return true;
}

void DumpBlendSurface(const void* p, int rows, int pitch, const char* tag, int slot) {
    if (g_blendDumpDone || p == nullptr || rows <= 0 || pitch <= 0) {
        return;
    }
    const size_t bytes = static_cast<size_t>(rows) * static_cast<size_t>(pitch);
    if (!RangeCommitted(p, bytes)) {
        return;
    }
    FILE* file = std::fopen("blend_dst.raw", "wb");
    if (file == nullptr) {
        return;
    }
    std::fwrite(p, 1, bytes, file);
    std::fclose(file);
    g_blendDumpDone = true;
    LogRaw("{\"frame\":%d,\"op\":\"blend.dump\",\"tag\":\"%s\",\"slot\":%d,"
           "\"base\":\"%p\",\"rows\":%d,\"pitch\":%d}",
           g_frame, tag, slot, p, rows, pitch);
}

bool SafeDword(uintptr_t address, DWORD& out) {
    if (!RangeCommitted(reinterpret_cast<const void*>(address), sizeof(DWORD))) {
        return false;
    }
    out = *reinterpret_cast<const DWORD*>(address);
    return true;
}

// The music update's second argument is the input unit. Its DIK state array
// is at +0x18, so [input+0x19] is Esc. Set that bit just before the original
// runs to exercise the long-press abort path without synthetic DInput events.
void MaybeInjectEsc(void* self, void* input) {
    if (g_escHoldMs <= 0 || input == nullptr) {
        return;
    }
    DWORD state = 0;
    if (!SafeDword(reinterpret_cast<uintptr_t>(self) + 0x138, state) ||
        state != 3) {
        return;
    }
    auto* keys = static_cast<unsigned char*>(input);
    if (g_escInjected) {
        keys[0x19] &= ~0x80;
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (g_escStartMs == 0) {
        g_escStartMs = now;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"esc.inject\","
               "\"phase\":\"start\",\"ms\":%d}",
               g_frame, NowSeconds(), g_escHoldMs);
    }
    if (now - g_escStartMs < static_cast<ULONGLONG>(g_escHoldMs)) {
        keys[0x19] |= 0x80;
    } else {
        keys[0x19] &= ~0x80;
        g_escInjected = true;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"esc.inject\",\"phase\":\"stop\"}",
               g_frame, NowSeconds());
    }
}

// Poll the music unit from our own thread. The execute-breakpoint trace at
// 0x44E730 only fires on threads that carry the debug registers; after the
// song stream ends the remaining state 4/5/6 ticks can run on a thread that
// was created later and therefore never saw a breakpoint. Sampling the unit
// pointer keeps the whole Free Play flow visible regardless of thread layout.
DWORD WINAPI FlowPollThread(LPVOID) {
    DWORD lastState = 0;
    DWORD lastSub = 0;
    DWORD lastCount = 0;
    DWORD lastGauge = 0;
    DWORD lastScore = 0;
    DWORD lastResult = 0;
    bool haveRow = false;
    bool seenResult = false;
    ULONGLONG lastMusicTick = 0;
    while (true) {
        Sleep(4);
        if (g_moduleBase == 0) {
            continue;
        }
        DWORD music = 0;
        if (!SafeDword(g_moduleBase + 0x2D0458, music)) {
            music = 0;
        }
        DWORD app = 0;
        DWORD result = 0;
        DWORD done = 0;
        if (SafeDword(g_moduleBase + 0x2D0440, app) && app != 0) {
            SafeDword(app + 0x1C, result);
            SafeDword(app + 0x20, done);
        }

        DWORD state = 0;
        bool active = music != 0 && SafeDword(music + 0x138, state) &&
                      state >= 1 && state <= 7;
        if (active) {
            lastMusicTick = GetTickCount64();
            DWORD sub = 0;
            DWORD count = 0;
            DWORD gauge = 0;
            DWORD score = 0;
            DWORD skip = 0;
            SafeDword(music + 0x13C, sub);
            SafeDword(music + 0x140, count);
            SafeDword(music + 0x2D58, gauge);
            SafeDword(music + 0x2D5C, score);
            SafeDword(music + 0x2D64, skip);
            if (!haveRow || state != lastState || sub != lastSub ||
                count != lastCount || gauge != lastGauge || score != lastScore) {
                LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,\"op\":\"flow.trace\","
                       "\"src\":\"poll\",\"state\":%lu,\"sub\":%lu,\"count\":%lu,"
                       "\"gauge\":%ld,\"score\":%ld,\"skip\":%lu,"
                       "\"result\":%ld,\"done\":%lu}",
                       g_frame, NowSeconds(),
                       static_cast<unsigned long long>(GetTickCount64()),
                       static_cast<unsigned long>(state),
                       static_cast<unsigned long>(sub),
                       static_cast<unsigned long>(count),
                       static_cast<long>(static_cast<int32_t>(gauge)),
                       static_cast<long>(static_cast<int32_t>(score)),
                       static_cast<unsigned long>(skip & 0xFFu),
                       static_cast<long>(static_cast<int32_t>(result)),
                       static_cast<unsigned long>(done));
                lastState = state;
                lastSub = sub;
                lastCount = count;
                lastGauge = gauge;
                lastScore = score;
                haveRow = true;
            }
        } else {
            haveRow = false;
        }

        const bool nearMusic =
            lastMusicTick != 0 && GetTickCount64() - lastMusicTick < 60000;
        if (!seenResult) {
            seenResult = true;
            lastResult = result;
        } else if (result != lastResult) {
            if (nearMusic) {
                LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,\"op\":\"flow.result\","
                       "\"src\":\"poll\",\"result\":%ld,\"done\":%lu,\"state\":%lu}",
                       g_frame, NowSeconds(),
                       static_cast<unsigned long long>(GetTickCount64()),
                       static_cast<long>(static_cast<int32_t>(result)),
                       static_cast<unsigned long>(done),
                       static_cast<unsigned long>(state));
            }
            lastResult = result;
        }
    }
    return 0;
}

void StartFlowPoll() {
    if (!g_flowPoll || g_flowPollThread != nullptr) {
        return;
    }
    g_flowPollThread = CreateThread(nullptr, 0, FlowPollThread, nullptr, 0, nullptr);
    if (g_flowPollThread != nullptr) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"flow.poll\",\"on\":1}", g_frame,
               NowSeconds());
    }
}

// The music dispatcher at RVA 0x4E730 is normally traced with a hardware
// execute breakpoint. Hardware breakpoints are per-thread and the flow can
// continue on a thread that never received them, so states 4/5/6 sometimes
// disappear from the trace. A 5-byte code detour is global and survives thread
// changes; the trampoline re-runs the copied prologue and jumps back.
using PFN_MusicUpdate = int(__fastcall*)(void* self, void* edx, int delta, void* device);
PFN_MusicUpdate g_realMusicUpdate = nullptr;

int __fastcall FixtureStreamPosition(void* self, void* edx) {
    (void)self;
    (void)edx;
    return static_cast<int>(g_fixtureAudio * 2u);
}

void InstallFixtureStreamHook(void* stream) {
    if (stream == nullptr || g_fixtureStreamVtable != nullptr) {
        return;
    }
    void** vtable = *reinterpret_cast<void***>(stream);
    if (vtable == nullptr) {
        return;
    }
    DWORD oldProtect = 0;
    if (!VirtualProtect(&vtable[6], sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        LogRaw("{\"frame\":%d,\"op\":\"fixture.stream_fail\"}", g_frame);
        return;
    }
    vtable[6] = reinterpret_cast<void*>(&FixtureStreamPosition);
    VirtualProtect(&vtable[6], sizeof(void*), oldProtect, &oldProtect);
    g_fixtureStreamVtable = vtable;
    LogRaw("{\"frame\":%d,\"op\":\"fixture.stream\",\"vtable\":\"%p\"}", g_frame,
           reinterpret_cast<void*>(vtable));
}

int __fastcall HookedMusicUpdate(void* self, void* edx, int delta, void* device) {
    MaybeInjectEsc(self, device);
    int effectiveDelta = delta;
    bool fixtureThisUpdate = false;
    if (g_fixture && self != nullptr) {
        DWORD fixtureState = 0;
        if (SafeDword(reinterpret_cast<uintptr_t>(self) + 0x138, fixtureState)) {
            if (fixtureState == 3 && !g_fixtureActive) {
                g_fixtureActive = true;
                g_fixtureIndex = 0;
                g_fixtureKeys.fill(0);
            }
            if (g_fixtureActive && fixtureState >= 3 && fixtureState <= 7) {
                if (g_fixtureIndex < g_fixtureFrames.size()) {
                    const auto& frame = g_fixtureFrames[g_fixtureIndex];
                    g_fixtureAudio = frame.audio;
                    g_fixtureDelta = frame.delta;
                    effectiveDelta = frame.delta;
                    g_fixtureInputServed = false;
                    // Virtualize the retail state-3 stream-end test
                    // (0x44EAAF checks stream wrapper +4 == 0). The fixture
                    // state column tells us exactly which Play update ends
                    // the song; real audio duration must not decide it.
                    if (fixtureState == 3) {
                        DWORD stream = 0;
                        if (SafeDword(reinterpret_cast<uintptr_t>(self) + 0x1B2C,
                                      stream) &&
                            stream != 0) {
                            // The state column records the retail state before
                            // each update: the update before the first state-4
                            // row is the one whose stream-end check transitions
                            // Play -> Track3. Look ahead one frame instead of
                            // waiting for the next row.
                            const bool nextIsTrack3 =
                                frame.state == 3 &&
                                g_fixtureIndex + 1 < g_fixtureFrames.size() &&
                                g_fixtureFrames[g_fixtureIndex + 1].state == 4;
                            if (nextIsTrack3) {
                                auto* flag = reinterpret_cast<unsigned char*>(stream + 4);
                                DWORD oldProtect = 0;
                                if (VirtualProtect(flag, 1, PAGE_READWRITE, &oldProtect)) {
                                    *flag = 0;
                                    VirtualProtect(flag, 1, oldProtect, &oldProtect);
                                }
                            } else {
                                // Keep Play alive (also after a fixture retry
                                // where the state column still repeats 6).
                                auto* flag = reinterpret_cast<unsigned char*>(stream + 4);
                                DWORD oldProtect = 0;
                                if (VirtualProtect(flag, 1, PAGE_READWRITE, &oldProtect)) {
                                    *flag = 1;
                                    VirtualProtect(flag, 1, oldProtect, &oldProtect);
                                }
                            }
                        }
                    }
                    for (const auto& input : g_fixtureInputs) {
                        if (input.update != g_fixtureIndex) {
                            continue;
                        }
                        g_fixtureKeys[input.dik & 0xFFu] =
                            (input.value & 0x80u) != 0 ? 0x80 : 0;
                    }
                    fixtureThisUpdate = true;
                    LogRaw("{\"frame\":%d,\"op\":\"fixture.frame\",\"index\":%lu,"
                           "\"audio\":%lu,\"delta\":%d,\"rawDelta\":%d,"
                           "\"state\":%lu}",
                           g_frame, static_cast<unsigned long>(g_fixtureIndex),
                           static_cast<unsigned long>(g_fixtureAudio), effectiveDelta,
                           delta,
                           static_cast<unsigned long>(fixtureState));
                }
                DWORD stream = 0;
                if (SafeDword(reinterpret_cast<uintptr_t>(self) + 0x1B2C, stream) &&
                    stream != 0) {
                    InstallFixtureStreamHook(reinterpret_cast<void*>(stream));
                }
            } else if (fixtureState < 3 || fixtureState > 7) {
                g_fixtureActive = false;
            }
        }
    }
    if (g_fixture && g_fixtureActive && device != nullptr) {
        auto* keys = static_cast<unsigned char*>(device);
        keys[0x19] = (g_fixtureKeys[0x01] & 0x80u) != 0 ? 0x80 : 0;
    }
    if (g_flowDetour && self != nullptr) {
        DWORD state = 0;
        if (SafeDword(reinterpret_cast<uintptr_t>(self) + 0x138, state) &&
            state >= 1 && state <= 7) {
            DWORD sub = 0;
            DWORD count = 0;
            DWORD gauge = 0;
            DWORD score = 0;
            DWORD skip = 0;
            DWORD app = 0;
            DWORD result = 0;
            DWORD done = 0;
            DWORD now = 0;
            DWORD lo = 0;
            SafeDword(reinterpret_cast<uintptr_t>(self) + 0x13C, sub);
            SafeDword(reinterpret_cast<uintptr_t>(self) + 0x140, count);
            SafeDword(reinterpret_cast<uintptr_t>(self) + 0x2D58, gauge);
            SafeDword(reinterpret_cast<uintptr_t>(self) + 0x2D5C, score);
            SafeDword(reinterpret_cast<uintptr_t>(self) + 0x2D64, skip);
            SafeDword(reinterpret_cast<uintptr_t>(self) + 0x1B30, now);
            SafeDword(reinterpret_cast<uintptr_t>(self) + 0x1B38, lo);
            if (SafeDword(g_moduleBase + 0x2D0440, app) && app != 0) {
                SafeDword(app + 0x1C, result);
                SafeDword(app + 0x20, done);
            }
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,\"op\":\"flow.trace\","
                   "\"src\":\"detour\",\"state\":%lu,\"sub\":%lu,\"count\":%lu,"
                   "\"gauge\":%ld,\"score\":%ld,\"skip\":%lu,"
                   "\"result\":%ld,\"done\":%lu,\"now\":%lu,\"lo\":%lu,"
                   "\"delta\":%d,\"rawDelta\":%d}",
                   g_frame, NowSeconds(),
                   static_cast<unsigned long long>(GetTickCount64()),
                   static_cast<unsigned long>(state),
                   static_cast<unsigned long>(sub),
                   static_cast<unsigned long>(count),
                   static_cast<long>(static_cast<int32_t>(gauge)),
                   static_cast<long>(static_cast<int32_t>(score)),
                   static_cast<unsigned long>(skip & 0xFFu),
                   static_cast<long>(static_cast<int32_t>(result)),
                   static_cast<unsigned long>(done),
                   static_cast<unsigned long>(now),
                   static_cast<unsigned long>(lo), effectiveDelta, delta);
        }
    }
    if (g_realMusicUpdate != nullptr) {
        const int ret = g_realMusicUpdate(self, edx, effectiveDelta, device);
        if (fixtureThisUpdate) {
            ++g_fixtureIndex;
        }
        if (g_flowDetour) {
            DWORD app = 0;
            DWORD result = 0;
            DWORD done = 0;
            if (SafeDword(g_moduleBase + 0x2D0440, app) && app != 0 &&
                SafeDword(app + 0x1C, result)) {
                if (g_lastFlowResult == 0xFFFFFFFF) {
                    g_lastFlowResult = result;
                } else if (result != g_lastFlowResult) {
                    SafeDword(app + 0x20, done);
                    LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,"
                           "\"op\":\"flow.result\",\"src\":\"detour\","
                           "\"result\":%ld,\"done\":%lu}",
                           g_frame, NowSeconds(),
                           static_cast<unsigned long long>(GetTickCount64()),
                           static_cast<long>(static_cast<int32_t>(result)),
                           static_cast<unsigned long>(done));
                    g_lastFlowResult = result;
                }
            }
        }
        return ret;
    }
    return 0;
}

void InstallFlowDetour() {
    if (!g_flowDetour || g_moduleBase == 0) {
        return;
    }
    const uintptr_t target = g_moduleBase + 0x4E730;
    const auto* bytes = reinterpret_cast<const uint8_t*>(target);
    if (bytes[0] != 0x55 || bytes[1] != 0x8B || bytes[2] != 0xEC) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"flow.detour_missing\","
               "\"bytes\":\"%02X %02X %02X %02X %02X\"}",
               bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);
        return;
    }
    auto* trampoline = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline == nullptr) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"flow.detour_alloc_fail\"}");
        return;
    }
    std::memcpy(trampoline, bytes, 5);
    trampoline[5] = 0xE9;
    const auto back = static_cast<int32_t>(
        target + 5 - (reinterpret_cast<uintptr_t>(trampoline) + 10));
    std::memcpy(trampoline + 6, &back, sizeof(back));

    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(target), 5, PAGE_EXECUTE_READWRITE,
                        &oldProtect)) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"flow.detour_protect_fail\"}");
        return;
    }
    uint8_t patch[5]{};
    patch[0] = 0xE9;
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&HookedMusicUpdate) -
                                          (target + 5));
    std::memcpy(patch + 1, &rel, sizeof(rel));
    std::memcpy(reinterpret_cast<void*>(target), patch, sizeof(patch));
    VirtualProtect(reinterpret_cast<void*>(target), 5, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(target), 5);
    g_realMusicUpdate = reinterpret_cast<PFN_MusicUpdate>(trampoline);
    LogRaw("{\"frame\":0,\"t\":0,\"op\":\"flow.detour\",\"target\":\"%p\","
           "\"trampoline\":\"%p\"}",
           reinterpret_cast<void*>(target), trampoline);
}

bool WatchEipSeen(DWORD eip) {
    const int n = g_watchEipCount;
    for (int i = 0; i < n && i < kWatchEipCap; ++i) {
        if (g_watchEipList[i] == eip) {
            return true;
        }
    }
    return false;
}

void WatchEipAdd(DWORD eip) {
    if (g_watchEipCount < kWatchEipCap) {
        g_watchEipList[g_watchEipCount++] = eip;
    }
}

int* WatchBlendCount(DWORD eip) {
    const int n = g_blendEipCount;
    for (int i = 0; i < n && i < kBlendEipCap; ++i) {
        if (g_blendEipList[i] == eip) {
            return &g_blendEipCounts[i];
        }
    }
    if (g_blendEipCount < kBlendEipCap) {
        const int i = g_blendEipCount++;
        g_blendEipList[i] = eip;
        g_blendEipCounts[i] = 0;
        return &g_blendEipCounts[i];
    }
    return nullptr;
}

void WatchReset() {
    g_watchEipCount = 0;
    g_blendEipCount = 0;
}

void HandleTickHit(PEXCEPTION_POINTERS info) {
    CONTEXT* ctx = info->ContextRecord;
    if (ctx == nullptr) {
        return;
    }
    const DWORD rva = ctx->Eip - static_cast<DWORD>(g_moduleBase);
    const TickTarget* target = nullptr;
    for (int i = 0; i < g_tickTargetCount; ++i) {
        if (g_tickTargets[i].rva == rva) {
            target = &g_tickTargets[i];
            break;
        }
    }
    if (target != nullptr && g_tickLogs < 60000) {
        ++g_tickLogs;
        DWORD ret = 0;
        SafeDword(ctx->Esp, ret);
        DWORD self = 0;
        DWORD probe = 0;
        const DWORD candidates[3] = {ctx->Esi, ctx->Ecx, ctx->Edi};
        for (DWORD candidate : candidates) {
            if (candidate != 0 &&
                SafeDword(static_cast<uintptr_t>(candidate) + 0x1B30, probe)) {
                self = candidate;
                break;
            }
        }
        DWORD now = 0;
        DWORD lo = 0;
        if (self != 0) {
            SafeDword(static_cast<uintptr_t>(self) + 0x1B30, now);
            SafeDword(static_cast<uintptr_t>(self) + 0x1B38, lo);
            if (g_musicUnit == 0 && (rva == 0x51870 || rva == 0x4EAA1)) {
                g_musicUnit = self;
                LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"judge.unit\","
                       "\"self\":\"%p\",\"src\":\"tick\"}",
                       g_frame, NowSeconds(),
                       reinterpret_cast<void*>(static_cast<uintptr_t>(self)));
            }
        }
        const std::string retTag =
            CallerTag(reinterpret_cast<void*>(static_cast<uintptr_t>(ret)));
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,\"op\":\"clock.tick\","
               "\"fn\":\"%s\",\"rva\":\"0x%lX\",\"ret\":\"%s\",\"retRaw\":\"0x%lX\","
               "\"self\":\"%p\",\"now\":%ld,\"lo\":%ld,"
               "\"ecx\":\"0x%lX\",\"esi\":\"0x%lX\",\"edi\":\"0x%lX\"}",
               g_frame, NowSeconds(), static_cast<unsigned long long>(GetTickCount64()),
               target->tag, static_cast<unsigned long>(rva), retTag.c_str(),
               static_cast<unsigned long>(ret),
               reinterpret_cast<void*>(static_cast<uintptr_t>(self)),
               static_cast<long>(now), static_cast<long>(lo),
               static_cast<unsigned long>(ctx->Ecx),
               static_cast<unsigned long>(ctx->Esi),
               static_cast<unsigned long>(ctx->Edi));

        if (g_flowWatch) {
            DWORD result = 0xFFFFFFFFu;
            DWORD done = 0xFFFFFFFFu;
            DWORD app = 0;
            if (SafeDword(static_cast<uintptr_t>(g_moduleBase) + 0x2D0440, app) &&
                app != 0) {
                SafeDword(static_cast<uintptr_t>(app) + 0x1C, result);
                SafeDword(static_cast<uintptr_t>(app) + 0x20, done);
            }
            if (rva == 0x4E730 && !g_flowPoll && !g_flowDetour) {
                const DWORD music = ctx->Ecx;
                DWORD state = 0;
                DWORD sub = 0;
                DWORD count = 0;
                DWORD gauge = 0;
                DWORD score = 0;
                DWORD skip = 0;
                DWORD frame318 = 0;
                DWORD frame31C = 0;
                if (music != 0) {
                    SafeDword(static_cast<uintptr_t>(music) + 0x138, state);
                    SafeDword(static_cast<uintptr_t>(music) + 0x13C, sub);
                    SafeDword(static_cast<uintptr_t>(music) + 0x140, count);
                    SafeDword(static_cast<uintptr_t>(music) + 0x2D58, gauge);
                    SafeDword(static_cast<uintptr_t>(music) + 0x2D5C, score);
                    SafeDword(static_cast<uintptr_t>(music) + 0x2D64, skip);
                    SafeDword(static_cast<uintptr_t>(music) + 0x318, frame318);
                    SafeDword(static_cast<uintptr_t>(music) + 0x31C, frame31C);
                }
                LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,\"op\":\"flow.trace\","
                       "\"state\":%lu,\"sub\":%lu,\"count\":%lu,\"gauge\":%ld,"
                       "\"score\":%ld,\"skip\":%lu,\"f318\":%lu,\"f31c\":%lu,"
                       "\"result\":%ld,\"done\":%lu,\"now\":%ld,\"lo\":%ld}",
                       g_frame, NowSeconds(),
                       static_cast<unsigned long long>(GetTickCount64()),
                       static_cast<unsigned long>(state),
                       static_cast<unsigned long>(sub),
                       static_cast<unsigned long>(count),
                       static_cast<long>(static_cast<int32_t>(gauge)),
                       static_cast<long>(static_cast<int32_t>(score)),
                       static_cast<unsigned long>(skip & 0xFFu),
                       static_cast<unsigned long>(frame318),
                       static_cast<unsigned long>(frame31C),
                       static_cast<long>(static_cast<int32_t>(result)),
                       static_cast<unsigned long>(done),
                       static_cast<long>(now), static_cast<long>(lo));
            } else if (rva == 0x44ECDD || rva == 0x44E83C) {
                DWORD state = 0;
                if (g_musicUnit != 0) {
                    SafeDword(static_cast<uintptr_t>(g_musicUnit) + 0x138, state);
                }
                LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,\"op\":\"flow.result\","
                       "\"result\":%ld,\"done\":%lu,\"state\":%lu}",
                       g_frame, NowSeconds(),
                       static_cast<unsigned long long>(GetTickCount64()),
                       static_cast<long>(static_cast<int32_t>(result)),
                       static_cast<unsigned long>(done),
                       static_cast<unsigned long>(state));
            }
        }
    }
    ctx->Dr6 = 0;
    ctx->EFlags |= 0x10000;  // RF: don't re-trigger the same exec breakpoint
}

LONG CALLBACK VectoredHandler(PEXCEPTION_POINTERS info) {
    if (info == nullptr || info->ExceptionRecord == nullptr) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_GUARD_PAGE) {
        if (g_guardArmed && info->ContextRecord != nullptr) {
            const uintptr_t fault = static_cast<uintptr_t>(
                info->ExceptionRecord->ExceptionInformation[1]);
            for (int i = 0; i < 4; ++i) {
                if (g_guardPages[i] != 0 && (fault & ~static_cast<uintptr_t>(0xFFF)) ==
                                                  g_guardPages[i]) {
                    const DWORD eip = info->ContextRecord->Eip;
                    if (g_watchHits < 400 && !WatchEipSeen(eip)) {
                        WatchEipAdd(eip);
                        ++g_watchHits;
                        char stack[768]{};
                        FormatStackFrames(stack, sizeof(stack));
                        const auto* frame =
                            reinterpret_cast<const uint32_t*>(info->ContextRecord->Ebp);
                        const unsigned long ret = frame != nullptr ? frame[1] : 0;
                        const unsigned long dst = frame != nullptr ? frame[2] : 0;
                        const unsigned long src = frame != nullptr ? frame[3] : 0;
                        const unsigned long len = frame != nullptr ? frame[4] : 0;
                        LogRaw("{\"frame\":%d,\"tms\":%llu,\"op\":\"watch.hit\","
                               "\"page\":%d,\"eip\":\"0x%lX\",\"fault\":\"0x%lX\","
                               "\"ret\":\"0x%lX\",\"dst\":\"0x%lX\",\"src\":\"0x%lX\","
                               "\"len\":%lu,\"stack\":\"%s\"}",
                               g_frame, static_cast<unsigned long long>(GetTickCount64()),
                               i, eip,
                               static_cast<unsigned long>(fault), ret, dst, src, len,
                               stack);
                    }
                    DWORD oldProtect = 0;
                    (void)oldProtect;
                    return EXCEPTION_CONTINUE_EXECUTION;
                }
            }
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (code == EXCEPTION_SINGLE_STEP) {
        if (g_tickArmed && info->ContextRecord != nullptr &&
            (info->ContextRecord->Dr6 & 0xF) != 0) {
            HandleTickHit(info);
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        if (g_watchExecMode && g_watchArmed && info->ContextRecord != nullptr &&
            (info->ContextRecord->Dr6 & 0xF) != 0) {
            const DWORD eip = info->ContextRecord->Eip;
            const DWORD judgeAddr = static_cast<DWORD>(g_moduleBase) + 0x52000;
            if (eip == judgeAddr && g_judgeLogs < 600) {
                const DWORD self = info->ContextRecord->Ecx;
                DWORD lane = 0;
                if (self != 0 &&
                    SafeDword(info->ContextRecord->Esp + 4, lane) && lane < 32) {
                    DWORD grade = 0xFFFFFFFFu;
                    DWORD noteIdx = 0xFFFFFFFFu;
                    DWORD now = 0;
                    DWORD nowLo = 0;
                    DWORD noteArray = 0;
                    SafeDword(self + lane * 4 + 0x2BD0, grade);
                    SafeDword(self + lane * 4 + 0x2B58, noteIdx);
                    SafeDword(self + 0x1B30, now);
                    SafeDword(self + 0x1B38, nowLo);
                    SafeDword(self + 0x1B20, noteArray);
                    DWORD noteTime = 0;
                    DWORD noteLane = 0;
                    DWORD noteAuto = 0;
                    if (noteArray != 0 && noteIdx < 100000) {
                        const uintptr_t np = noteArray + static_cast<uintptr_t>(noteIdx) * 0x1C;
                        SafeDword(np, noteTime);
                        SafeDword(np + 0xC, noteLane);
                        SafeDword(np + 0x14, noteAuto);
                    }
                    DWORD probe = 0;
                    if (g_musicUnit == 0 && self != 0 &&
                        SafeDword(static_cast<uintptr_t>(self) + 0x1B30, probe)) {
                        g_musicUnit = self;
                        LogRaw("{\"frame\":%d,\"op\":\"judge.unit\",\"self\":\"%p\","
                               "\"lane\":%lu,\"grade\":%ld,\"noteIdx\":%ld}",
                               g_frame,
                               reinterpret_cast<void*>(static_cast<uintptr_t>(self)),
                               static_cast<unsigned long>(lane),
                               static_cast<long>(grade), static_cast<long>(noteIdx));
                    }
                    static DWORD lastSelf = 0;
                    static DWORD lastLane = 0xFFFFFFFFu;
                    static DWORD lastGrade = 0xFFFFFFFFu;
                    static DWORD lastNote = 0xFFFFFFFFu;
                    static DWORD lastNow = 0xFFFFFFFFu;
                    const bool same = self == lastSelf && lane == lastLane &&
                                      grade == lastGrade && noteIdx == lastNote &&
                                      now == lastNow;
                    if (!same) {
                        lastSelf = self;
                        lastLane = lane;
                        lastGrade = grade;
                        lastNote = noteIdx;
                        lastNow = now;
                        ++g_judgeLogs;
                        LogRaw("{\"frame\":%d,\"tms\":%llu,\"op\":\"judge.hit\","
                               "\"self\":\"%p\",\"lane\":%lu,\"grade\":%ld,"
                               "\"noteIdx\":%ld,\"now\":%ld,\"nowLo\":%ld,"
                               "\"noteTime\":%ld,\"delta\":%lld,"
                               "\"deltaLo\":%lld,\"dist\":%lld,"
                               "\"noteLane\":%lu,\"auto\":%lu}",
                               g_frame, static_cast<unsigned long long>(GetTickCount64()),
                               reinterpret_cast<void*>(static_cast<uintptr_t>(self)),
                               static_cast<unsigned long>(lane),
                               static_cast<long>(grade), static_cast<long>(noteIdx),
                               static_cast<long>(now), static_cast<long>(nowLo),
                               static_cast<long>(noteTime),
                               static_cast<long long>(static_cast<long>(noteTime)) -
                                   static_cast<long long>(static_cast<long>(now)),
                               static_cast<long long>(static_cast<long>(noteTime)) -
                                   static_cast<long long>(static_cast<long>(nowLo)),
                               static_cast<long long>(noteTime) < static_cast<long long>(nowLo)
                                   ? static_cast<long long>(nowLo) - static_cast<long long>(noteTime) + 1
                                   : (static_cast<long long>(noteTime) > static_cast<long long>(now)
                                          ? static_cast<long long>(noteTime) - static_cast<long long>(now)
                                          : 0),
                               static_cast<unsigned long>(noteLane),
                               static_cast<unsigned long>(noteAuto));
                    }
                }
            }
            info->ContextRecord->Dr6 = 0;
            info->ContextRecord->EFlags |= 0x10000;  // RF: don't re-trigger exec bp
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        if (info->ContextRecord != nullptr && (info->ContextRecord->Dr6 & 0xF) != 0 &&
            g_watchArmed) {
            const DWORD eip = info->ContextRecord->Eip;
            const DWORD rva = eip - static_cast<DWORD>(g_moduleBase);
            const bool blend = (rva >= 0x9C510 && rva < 0x9C590) ||
                               (rva >= 0x9C890 && rva < 0x9C910);
            bool shouldLog = false;
            if (blend) {
                int* count = WatchBlendCount(eip);
                if (count != nullptr && *count < 40) {
                    ++*count;
                    shouldLog = true;
                }
            } else if (!WatchEipSeen(eip)) {
                WatchEipAdd(eip);
                shouldLog = true;
            }
            if (g_watchHits < 400 && shouldLog) {
                ++g_watchHits;
                char stack[768]{};
                FormatStackFrames(stack, sizeof(stack));
                const DWORD dr6 = info->ContextRecord->Dr6;
                int slot = -1;
                for (int b = 0; b < 4; ++b) {
                    if ((dr6 & (1u << b)) != 0) {
                        slot = b;
                        break;
                    }
                }
                const auto* frame =
                    reinterpret_cast<const uint32_t*>(info->ContextRecord->Ebp);
                const unsigned long a1 = frame != nullptr ? frame[2] : 0;
                const unsigned long a2 = frame != nullptr ? frame[3] : 0;
                const unsigned long a3 = frame != nullptr ? frame[4] : 0;
                const unsigned long a4 = frame != nullptr ? frame[5] : 0;
                if (rva >= 0x9C890 && rva < 0x9C910) {
                    const uintptr_t dst = static_cast<uintptr_t>(a1);
                    const uintptr_t top = dst;
                    if (top != 0) {
                        if (g_layerTop == 0) {
                            g_layerTop = top;
                        }
                        DumpBlendSurface(reinterpret_cast<const void*>(top), 24, 5120,
                                         "sub", slot);
                    }
                }
                const uintptr_t sceneBase =
                    reinterpret_cast<uintptr_t>(g_watchSceneBits);
                const uintptr_t dstp = static_cast<uintptr_t>(a1);
                int inScene = 0;
                if (g_watchSceneBits != nullptr && g_watchScenePitch > 0 &&
                    dstp >= sceneBase &&
                    dstp < sceneBase + static_cast<size_t>(g_watchScenePitch) * 720) {
                    inScene = 1;
                }
                MEMORY_BASIC_INFORMATION mbi{};
                const SIZE_T q =
                    VirtualQuery(reinterpret_cast<void*>(dstp), &mbi, sizeof(mbi));
                LogRaw("{\"frame\":%d,\"tms\":%llu,\"op\":\"watch.hit\","
                       "\"eip\":\"0x%lX\",\"rva\":\"0x%lX\",\"blend\":%d,"
                       "\"dr6\":\"0x%lX\",\"slot\":%d,\"inScene\":%d,"
                       "\"qbase\":\"%p\",\"qtype\":\"0x%lX\","
                       "\"ebp\":\"0x%lX\",\"a1\":\"0x%lX\",\"a2\":\"0x%lX\","
                       "\"a3\":\"0x%lX\",\"a4\":\"0x%lX\",\"stack\":\"%s\"}",
                       g_frame, static_cast<unsigned long long>(GetTickCount64()),
                       eip, rva, blend ? 1 : 0, dr6, slot, inScene,
                       q != 0 ? mbi.AllocationBase : nullptr,
                       q != 0 ? static_cast<unsigned long>(mbi.Type) : 0ul,
                       static_cast<unsigned long>(info->ContextRecord->Ebp),
                       a1, a2, a3, a4, stack);
            }
            info->ContextRecord->Dr6 = 0;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_STACK_OVERFLOW &&
        code != EXCEPTION_ILLEGAL_INSTRUCTION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    void* ip = info->ExceptionRecord->ExceptionAddress;
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(ip), &module);
    wchar_t path[MAX_PATH]{};
    if (module != nullptr) {
        GetModuleFileNameW(module, path, MAX_PATH);
    }
    const wchar_t* base = wcsrchr(path, L'\\');
    base = base != nullptr ? base + 1 : path;
    const uintptr_t rva = module != nullptr
                              ? reinterpret_cast<uintptr_t>(ip) -
                                    reinterpret_cast<uintptr_t>(module)
                              : 0;
    const auto* access = code == EXCEPTION_ACCESS_VIOLATION
                             ? info->ExceptionRecord->ExceptionInformation
                             : nullptr;
    void* frames[16]{};
    const USHORT frameCount = CaptureStackBackTrace(1, 16, frames, nullptr);
    char stack[768]{};
    size_t used = 0;
    for (USHORT i = 0; i < frameCount && used + 40 < sizeof(stack); ++i) {
        HMODULE frameModule = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(frames[i]), &frameModule);
        wchar_t framePath[MAX_PATH]{};
        if (frameModule != nullptr) {
            GetModuleFileNameW(frameModule, framePath, MAX_PATH);
        }
        const wchar_t* frameBase = wcsrchr(framePath, L'\\');
        frameBase = frameBase != nullptr ? frameBase + 1 : framePath;
        const unsigned long long frameRva =
            frameModule != nullptr
                ? static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(frames[i]) -
                                                  reinterpret_cast<uintptr_t>(frameModule))
                : static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(frames[i]));
        const int written = std::snprintf(stack + used, sizeof(stack) - used, "%s+0x%llX ",
                                          Utf8(frameBase, -1).c_str(), frameRva);
        if (written > 0) {
            used += static_cast<size_t>(written);
        }
    }
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"crash\",\"code\":\"0x%08lX\","
           "\"module\":\"%s\",\"rva\":\"0x%llX\",\"access\":\"0x%llX\","
           "\"eip\":\"0x%lX\",\"esp\":\"0x%lX\",\"stack\":\"%s\"}",
           g_frame, NowSeconds(), code, Utf8(base, -1).c_str(),
           static_cast<unsigned long long>(rva),
           access != nullptr ? static_cast<unsigned long long>(access[1]) : 0ull,
           info->ContextRecord != nullptr ? info->ContextRecord->Eip : 0ul,
           info->ContextRecord != nullptr ? info->ContextRecord->Esp : 0ul, stack);
    FlushLog();
    return EXCEPTION_CONTINUE_SEARCH;
}

unsigned long long CallerRva() {
    const auto ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    return g_moduleBase != 0 && ret > g_moduleBase
               ? static_cast<unsigned long long>(ret - g_moduleBase)
               : 0ull;
}

std::string Utf8(const wchar_t* text, int length) {
    if (text == nullptr) {
        return {};
    }
    if (length < 0) {
        length = static_cast<int>(wcslen(text));
    }
    if (length == 0) {
        return {};
    }
    const int bytes =
        WideCharToMultiByte(CP_UTF8, 0, text, length, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, length, out.data(), bytes, nullptr, nullptr);
    return out;
}

std::string Utf8(const char* text) {
    return text != nullptr ? std::string(text) : std::string();
}

std::string ModuleTag(void* address) {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(address), &module);
    wchar_t path[MAX_PATH]{};
    if (module != nullptr) {
        GetModuleFileNameW(module, path, MAX_PATH);
    }
    const wchar_t* base = wcsrchr(path, L'\\');
    base = base != nullptr ? base + 1 : path;
    const unsigned long long rva =
        module != nullptr
            ? static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(address) -
                                              reinterpret_cast<uintptr_t>(module))
            : static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(address));
    char tag[192]{};
    std::snprintf(tag, sizeof(tag), "%s+0x%llX", Utf8(base, -1).c_str(), rva);
    return tag;
}

std::string CallerTag(void* returnAddress) {
    return ModuleTag(returnAddress);
}

void DumpBlitRing(const char* reason) {
    const int from = g_frame - 4;
    int count = 0;
    for (const auto& record : g_blitRing) {
        if (record.frame < from) {
            continue;
        }
        if (count >= 3000) {
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"blit.ring.truncated\","
                   "\"reason\":\"%s\"}",
                   g_frame, NowSeconds(), reason);
            break;
        }
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"blit.ring\",\"reason\":\"%s\","
               "\"kind\":%u,\"caller\":\"%s\",\"self\":\"%p\","
               "\"a\":[%d,%d,%d,%d,%d,%d,%d,%d],\"idx\":%u,\"special\":%u,"
               "\"dest\":\"%p\",\"pitch\":%u}",
               record.frame, record.t, reason, record.kind,
               ModuleTag(record.caller).c_str(), record.self, record.a[0], record.a[1],
               record.a[2], record.a[3], record.a[4], record.a[5], record.a[6],
               record.a[7], record.idx, record.special, record.dest, record.pitch);
        ++count;
    }
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"blit.ring.done\",\"reason\":\"%s\","
           "\"count\":%d}",
           g_frame, NowSeconds(), reason, count);
}

#define SR_CALLER CallerTag(_ReturnAddress()).c_str()

void JsonEscape(const std::string& in, char* out, size_t outSize) {
    size_t j = 0;
    for (unsigned char c : in) {
        if (j + 7 >= outSize) {
            break;
        }
        switch (c) {
        case '"': out[j++] = '\\'; out[j++] = '"'; break;
        case '\\': out[j++] = '\\'; out[j++] = '\\'; break;
        case '\n': out[j++] = '\\'; out[j++] = 'n'; break;
        case '\r': out[j++] = '\\'; out[j++] = 'r'; break;
        case '\t': out[j++] = '\\'; out[j++] = 't'; break;
        default:
            if (c < 0x20) {
                std::snprintf(out + j, outSize - j, "\\u%04x", c);
                j += 6;
            } else {
                out[j++] = static_cast<char>(c);
            }
        }
    }
    out[j] = '\0';
}

const char* HexColor(DWORD color) {
    static thread_local char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "#%06lX", color & 0x00FFFFFFu);
    return buffer;
}

const char* InterpModeName(int mode) {
    switch (mode) {
    case 0: return "Default";
    case 1: return "LowQuality";
    case 2: return "HighQuality";
    case 3: return "Bilinear";
    case 4: return "Bicubic";
    case 5: return "NearestNeighbor";
    case 6: return "HighQualityBilinear";
    case 7: return "HighQualityBicubic";
    default: return "Unknown";
    }
}

// ---------------------------------------------------------------------------
// Counters
// ---------------------------------------------------------------------------

struct Counters {
    unsigned dib = 0;
    unsigned blit = 0;
    unsigned stretch = 0;
    unsigned alpha = 0;
    unsigned transparent = 0;
    unsigned text = 0;
    unsigned font = 0;
    unsigned gdipDraw = 0;
    unsigned draw = 0;
    unsigned tex = 0;
    unsigned update = 0;
    unsigned clear = 0;
    unsigned present = 0;
    unsigned texLock = 0;
    unsigned texUnlock = 0;
};

Counters g_counts;
unsigned g_textureHash = 0;

// ---------------------------------------------------------------------------
// IAT hooking
// ---------------------------------------------------------------------------

struct IatHook {
    const char* dll;
    const char* name;  // nullptr for ordinal imports
    int ordinal;
    void* hook;
    void** real;
    bool installed;
};

bool HookIatEntry(const char* dll, const char* name, int ordinal, void* hook,
                  void** realOut) {
    HMODULE module = GetModuleHandleW(nullptr);
    if (module == nullptr) {
        return false;
    }
    auto* base = reinterpret_cast<BYTE*>(module);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& dir =
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (dir.VirtualAddress == 0) {
        return false;
    }
    auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
    for (; desc->Name != 0; ++desc) {
        const char* moduleName = reinterpret_cast<const char*>(base + desc->Name);
        if (_stricmp(moduleName, dll) != 0) {
            continue;
        }
        auto* orig = reinterpret_cast<IMAGE_THUNK_DATA*>(
            base + (desc->OriginalFirstThunk != 0 ? desc->OriginalFirstThunk
                                                  : desc->FirstThunk));
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA*>(base + desc->FirstThunk);
        for (; orig->u1.AddressOfData != 0; ++orig, ++iat) {
            const char* funcName = nullptr;
            int funcOrdinal = 0;
            if (IMAGE_SNAP_BY_ORDINAL(orig->u1.Ordinal)) {
                funcOrdinal = static_cast<int>(IMAGE_ORDINAL(orig->u1.Ordinal));
            } else {
                auto* import =
                    reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + orig->u1.AddressOfData);
                funcName = reinterpret_cast<const char*>(import->Name);
            }
            const bool match =
                name != nullptr ? (funcName != nullptr && std::strcmp(funcName, name) == 0)
                                : (funcOrdinal == ordinal);
            if (!match) {
                continue;
            }
            void* real = reinterpret_cast<void*>(iat->u1.Function);
            DWORD oldProtect = 0;
            if (!VirtualProtect(&iat->u1.Function, sizeof(void*), PAGE_READWRITE,
                                &oldProtect)) {
                return false;
            }
            iat->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
            VirtualProtect(&iat->u1.Function, sizeof(void*), oldProtect, &oldProtect);
            *realOut = real;
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// D3D9
// ---------------------------------------------------------------------------

using PFN_D3DCreate9 = IDirect3D9*(WINAPI*)(UINT);
using PFN_D3DCreate9Ex = HRESULT(WINAPI*)(UINT, IDirect3D9Ex**);
using PFN_CreateDevice = HRESULT(STDMETHODCALLTYPE*)(IDirect3D9*, UINT, D3DDEVTYPE, HWND,
                                                    DWORD, D3DPRESENT_PARAMETERS*,
                                                    IDirect3DDevice9**);
using PFN_CreateDeviceEx = HRESULT(STDMETHODCALLTYPE*)(IDirect3D9Ex*, UINT, D3DDEVTYPE,
                                                      HWND, DWORD, D3DPRESENT_PARAMETERS*,
                                                      D3DDISPLAYMODEEX*,
                                                      IDirect3DDevice9Ex**);
using PFN_Present = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const RECT*, const RECT*,
                                                HWND, const RGNDATA*);
using PFN_Reset = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
                                              D3DPRESENT_PARAMETERS*);
using PFN_CreateTexture = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, UINT, UINT, UINT,
                                                      DWORD, D3DFORMAT, D3DPOOL,
                                                      IDirect3DTexture9**, HANDLE*);
using PFN_UpdateSurface = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*,
                                                      const RECT*, IDirect3DSurface9*,
                                                      const POINT*);
using PFN_UpdateTexture = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
                                                      IDirect3DBaseTexture9*,
                                                      IDirect3DBaseTexture9*);
using PFN_StretchRect = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*,
                                                    const RECT*, IDirect3DSurface9*,
                                                    const RECT*, D3DTEXTUREFILTERTYPE);
using PFN_SetTexture = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD,
                                                   IDirect3DBaseTexture9*);
using PFN_SetSamplerState = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD,
                                                        D3DSAMPLERSTATETYPE, DWORD);
using PFN_SetRenderState = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
                                                       D3DRENDERSTATETYPE, DWORD);
using PFN_SetScissorRect = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const RECT*);
using PFN_SetViewport = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const D3DVIEWPORT9*);
using PFN_Clear = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, const D3DRECT*,
                                              DWORD, D3DCOLOR, float, DWORD);
using PFN_DrawPrimitive = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE,
                                                      UINT, UINT);
using PFN_DrawIndexedPrimitive = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
                                                             D3DPRIMITIVETYPE, INT, UINT,
                                                             UINT, UINT, UINT);
using PFN_DrawPrimitiveUP = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
                                                        D3DPRIMITIVETYPE, UINT, const void*,
                                                        UINT);
using PFN_DrawIndexedPrimitiveUP = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
                                                               D3DPRIMITIVETYPE, UINT, UINT,
                                                               UINT, const void*, D3DFORMAT,
                                                               const void*, UINT);

PFN_D3DCreate9 g_realCreate9 = nullptr;
PFN_D3DCreate9Ex g_realCreate9Ex = nullptr;
PFN_CreateDevice g_realCreateDevice = nullptr;
PFN_CreateDeviceEx g_realCreateDeviceEx = nullptr;
PFN_Present g_realPresent = nullptr;
PFN_Reset g_realReset = nullptr;
PFN_CreateTexture g_realCreateTexture = nullptr;
PFN_UpdateSurface g_realUpdateSurface = nullptr;
PFN_UpdateTexture g_realUpdateTexture = nullptr;
PFN_StretchRect g_realStretchRect = nullptr;
PFN_SetTexture g_realSetTexture = nullptr;
PFN_SetSamplerState g_realSetSamplerState = nullptr;
PFN_SetRenderState g_realSetRenderState = nullptr;
PFN_SetScissorRect g_realSetScissorRect = nullptr;
PFN_SetViewport g_realSetViewport = nullptr;
PFN_Clear g_realClear = nullptr;
PFN_DrawPrimitive g_realDrawPrimitive = nullptr;
PFN_DrawIndexedPrimitive g_realDrawIndexedPrimitive = nullptr;
PFN_DrawPrimitiveUP g_realDrawPrimitiveUP = nullptr;
PFN_DrawIndexedPrimitiveUP g_realDrawIndexedPrimitiveUP = nullptr;

IDirect3DDevice9* g_device = nullptr;
IDirect3DBaseTexture9* g_texture0 = nullptr;
int g_nextTextureId = 1;

struct TextureInfo {
    int id = 0;
    UINT width = 0;
    UINT height = 0;
    UINT levels = 0;
    DWORD usage = 0;
    D3DFORMAT format = D3DFMT_UNKNOWN;
    D3DPOOL pool = D3DPOOL_DEFAULT;
};

std::map<IDirect3DBaseTexture9*, TextureInfo> g_textures;

std::string TextureLabel(IDirect3DBaseTexture9* texture);

using PFN_TextureLockRect = HRESULT(STDMETHODCALLTYPE*)(IDirect3DTexture9*, UINT,
                                                        D3DLOCKED_RECT*, const RECT*,
                                                        DWORD);
using PFN_TextureUnlockRect = HRESULT(STDMETHODCALLTYPE*)(IDirect3DTexture9*, UINT);
PFN_TextureLockRect g_realTextureLockRect = nullptr;
PFN_TextureUnlockRect g_realTextureUnlockRect = nullptr;

struct SceneLock {
    IDirect3DTexture9* texture = nullptr;
    void* bits = nullptr;
    int pitch = 0;
    UINT height = 0;
    bool locked = false;
};

SceneLock g_scene;
char g_fbDumpDir[MAX_PATH]{};
int g_fbEvery = 60;
int g_fbDumpCount = 0;
bool g_fbFixtureOnly = false;
int g_fbIndices[512]{};
int g_fbIndexCount = 0;
int g_lastFbFixture = -1;
bool g_fbDumpedAny = false;
int g_fbMaxDumps = 32;

bool ParseFbIndices(const char* text) {
    int count = 0;
    const char* p = text;
    while (*p != '\0' && count < 512) {
        while (*p == ' ' || *p == ',' || *p == ';') {
            ++p;
        }
        if (*p == '\0') {
            break;
        }
        char* end = nullptr;
        const long value = std::strtol(p, &end, 10);
        if (end == p) {
            break;
        }
        g_fbIndices[count++] = static_cast<int>(value);
        p = end;
    }
    g_fbIndexCount = count;
    return count > 0;
}

bool FbIndexSelected(int fixtureIndex) {
    for (int i = 0; i < g_fbIndexCount; ++i) {
        if (g_fbIndices[i] == fixtureIndex) {
            return true;
        }
    }
    return false;
}

unsigned HashBytes(const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    unsigned hash = 2166136261u;
    for (size_t i = 0; i < size; i += 64) {
        hash ^= bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

void DumpSceneFrame() {
    if (!g_scene.locked || g_scene.bits == nullptr || g_scene.pitch <= 0 ||
        g_fbDumpDir[0] == '\0') {
        return;
    }
    const bool fixtureFrame = g_fixture && g_fixtureActive && g_fixtureIndex > 0;
    const int presentedFixture = fixtureFrame ? static_cast<int>(g_fixtureIndex - 1) : -1;
    if (g_fbFixtureOnly && !fixtureFrame) {
        return;
    }
    if (g_fbIndexCount > 0) {
        if (!fixtureFrame || !FbIndexSelected(presentedFixture)) {
            return;
        }
        if (fixtureFrame && presentedFixture == g_lastFbFixture) {
            return;
        }
    } else if (g_fbEvery <= 0 || (g_frame % g_fbEvery) != 0) {
        return;
    }
    if (g_fbDumpCount >= g_fbMaxDumps) {
        return;
    }
    char path[MAX_PATH]{};
    std::snprintf(path, sizeof(path), "%s\\fb_%06d.raw", g_fbDumpDir, g_frame);
    FILE* file = std::fopen(path, "wb");
    if (file == nullptr) {
        return;
    }
    const size_t bytes = static_cast<size_t>(g_scene.pitch) * g_scene.height;
    std::fwrite(g_scene.bits, 1, bytes, file);
    std::fclose(file);
    ++g_fbDumpCount;
    if (fixtureFrame) {
        g_lastFbFixture = presentedFixture;
    }
    g_fbDumpedAny = true;
    char jsonPath[MAX_PATH * 2 + 1]{};
    std::size_t jsonLen = 0;
    for (const char* p = path; *p != '\0' && jsonLen + 2 < sizeof(jsonPath); ++p) {
        if (*p == '\\' || *p == '"') {
            jsonPath[jsonLen++] = '\\';
        }
        jsonPath[jsonLen++] = *p;
    }
    jsonPath[jsonLen] = '\0';
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"fb_dump\",\"path\":\"%s\","
           "\"w\":1280,\"h\":%u,\"pitch\":%d,\"fixture\":%d}",
           g_frame, NowSeconds(), jsonPath, g_scene.height, g_scene.pitch,
           presentedFixture);
}

void ArmWatch() {
    if (g_watchArmed || !g_scene.locked || g_scene.bits == nullptr) {
        return;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(g_scene.bits);
    const uintptr_t addrs[4] = {
        base + 100 * 5120 + 400 * 4,
        base + 300 * 5120 + 600 * 4,
        base + 600 * 5120 + 800 * 4,
        base + 700 * 5120 + 500 * 4,
    };
    for (int i = 0; i < 4; ++i) {
        g_guardPages[i] = addrs[i] & ~static_cast<uintptr_t>(0xFFF);
        DWORD oldProtect = 0;
        if (VirtualProtect(reinterpret_cast<void*>(g_guardPages[i]), 0x1000,
                           PAGE_READWRITE | PAGE_GUARD, &oldProtect)) {
            g_guardOld[i] = oldProtect;
        } else {
            g_guardPages[i] = 0;
        }
    }
    g_guardArmed = true;
    g_watchArmed = true;
    g_watchFramesLeft = 4;
    g_watchHits = 0;
    WatchReset();
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"watch.arm\",\"p0\":\"%p\","
           "\"p1\":\"%p\",\"p2\":\"%p\",\"p3\":\"%p\"}",
           g_frame, NowSeconds(), g_guardPages[0], g_guardPages[1], g_guardPages[2],
           g_guardPages[3]);
}

void DisarmWatch() {
    if (!g_watchArmed) {
        return;
    }
    SetWatchRegisters(false);
    g_watchReadMode = false;
    g_watchExecMode = false;
    g_judgeArmed = false;
    for (int i = 0; i < 4; ++i) {
        if (g_guardPages[i] != 0) {
            DWORD oldProtect = 0;
            VirtualProtect(reinterpret_cast<void*>(g_guardPages[i]), 0x1000, g_guardOld[i],
                           &oldProtect);
            g_guardPages[i] = 0;
        }
    }
    g_guardArmed = false;
    g_watchArmed = false;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"watch.disarm\",\"hits\":%d,"
           "\"unique\":%d}",
           g_frame, NowSeconds(), g_watchHits, g_watchEipCount);
}

void RearmGuards() {
    for (int i = 0; i < 4; ++i) {
        if (g_guardPages[i] != 0) {
            DWORD oldProtect = 0;
            VirtualProtect(reinterpret_cast<void*>(g_guardPages[i]), 0x1000,
                           g_guardOld[i] | PAGE_GUARD, &oldProtect);
        }
    }
}

[[maybe_unused]] void ArmTextGuard() {
    if (g_guardArmed || !g_scene.locked || g_scene.bits == nullptr) {
        return;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(g_scene.bits);
    const uintptr_t address = base + 400 * 5120 + 640 * 4;
    const uintptr_t page = address & ~static_cast<uintptr_t>(0xFFF);
    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(page), 0x1000,
                        PAGE_READWRITE | PAGE_GUARD, &oldProtect)) {
        return;
    }
    g_guardPages[0] = page;
    g_guardOld[0] = oldProtect;
    g_guardPages[1] = 0;
    g_guardPages[2] = 0;
    g_guardPages[3] = 0;
    g_guardArmed = true;
    g_watchArmed = true;
    // Keep the panel page guarded long enough to cover the next lyric line.
    g_watchFramesLeft = 1800;
    g_watchHits = 0;
    WatchReset();
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"watch.arm.text\",\"page\":\"%p\"}",
           g_frame, NowSeconds(), page);
}

void ArmColorGuard() {
    if (g_tickWatch) {
        return;
    }
    if (g_guardArmed || g_lyricColorBits == nullptr) {
        return;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(g_lyricColorBits);
    // CreateDIBSection memory is MEM_MAPPED and rejects PAGE_GUARD
    // (VirtualProtect -> ERROR_INVALID_PARAMETER), so watch four dwords of the
    // strip with hardware read/write breakpoints instead. The 1152-wide strip is
    // horizontally centered, so x=576 always lands on glyph ink; rows 12/18/24/30
    // stay inside the 1x ink band (raw bottom-up rows 6..33).
    const uintptr_t addresses[4] = {
        base + 12 * 4608 + 576 * 4,
        base + 18 * 4608 + 576 * 4,
        base + 24 * 4608 + 576 * 4,
        base + 30 * 4608 + 576 * 4,
    };
    for (int i = 0; i < 4; ++i) {
        g_guardPages[i] = 0;
        g_guardOld[i] = 0;
    }
    g_watchExecMode = false;
    g_watchReadMode = true;
    SetWatchRegisters(true, addresses[0], addresses[1], addresses[2], addresses[3]);
    g_guardArmed = true;
    g_watchArmed = true;
    g_watchFramesLeft = 1800;
    g_watchHits = 0;
    WatchReset();
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"watch.arm.color\","
           "\"base\":\"%p\",\"a0\":\"%p\",\"a1\":\"%p\",\"a2\":\"%p\",\"a3\":\"%p\"}",
           g_frame, NowSeconds(), reinterpret_cast<void*>(base),
           reinterpret_cast<void*>(addresses[0]), reinterpret_cast<void*>(addresses[1]),
           reinterpret_cast<void*>(addresses[2]), reinterpret_cast<void*>(addresses[3]));
}

void ArmMaskGuard() {
    if (g_tickWatch) {
        return;
    }
    if (g_guardArmed || g_lyricMaskBits == nullptr) {
        return;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(g_lyricMaskBits);
    // 2304x76 8bpp mask. x=1152 is the horizontal center; rows 24/36/48/60 sit
    // inside the 2x ink band (2x of 1x rows 6..33).
    const uintptr_t addresses[4] = {
        base + 24 * 2304 + 1152,
        base + 36 * 2304 + 1152,
        base + 48 * 2304 + 1152,
        base + 60 * 2304 + 1152,
    };
    for (int i = 0; i < 4; ++i) {
        g_guardPages[i] = 0;
        g_guardOld[i] = 0;
    }
    g_watchExecMode = false;
    g_watchReadMode = true;
    SetWatchRegisters(true, addresses[0], addresses[1], addresses[2], addresses[3]);
    g_guardArmed = true;
    g_watchArmed = true;
    g_watchFramesLeft = 1800;
    g_watchHits = 0;
    WatchReset();
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"watch.arm.mask\","
           "\"base\":\"%p\",\"a0\":\"%p\",\"a1\":\"%p\",\"a2\":\"%p\",\"a3\":\"%p\"}",
           g_frame, NowSeconds(), reinterpret_cast<void*>(base),
           reinterpret_cast<void*>(addresses[0]), reinterpret_cast<void*>(addresses[1]),
           reinterpret_cast<void*>(addresses[2]), reinterpret_cast<void*>(addresses[3]));
}

void ArmJudgeWatch() {
    if (g_judgeArmed) {
        return;
    }
    const uintptr_t address = g_moduleBase + 0x52000;
    g_watchExecMode = true;
    SetWatchRegisters(true, address, 0, 0, 0);
    g_guardArmed = true;
    g_watchArmed = true;
    g_watchFramesLeft = 1000000;
    g_watchHits = 0;
    WatchReset();
    g_judgeArmed = true;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"judge.arm\",\"addr\":\"%p\"}",
           g_frame, NowSeconds(), reinterpret_cast<void*>(address));
}

HRESULT STDMETHODCALLTYPE HookedTextureLockRect(IDirect3DTexture9* self, UINT level,
                                                 D3DLOCKED_RECT* locked, const RECT* rect,
                                                 DWORD flags) {
    const HRESULT hr = g_realTextureLockRect != nullptr
                           ? g_realTextureLockRect(self, level, locked, rect, flags)
                           : E_FAIL;
    ++g_counts.texLock;
    if (SUCCEEDED(hr)) {
        const auto it = g_textures.find(self);
        const UINT height =
            it != g_textures.end() ? (it->second.height >> level) : 720;
        if (it != g_textures.end() && it->second.width == 1280 &&
            it->second.height == 720 && level == 0 && locked != nullptr) {
            g_scene.texture = self;
            g_scene.bits = locked->pBits;
            g_scene.pitch = locked->Pitch;
            g_scene.height = height;
            g_scene.locked = true;
            g_watchSceneBits = g_scene.bits;
            g_watchScenePitch = g_scene.pitch;
        }
        if (g_verbose || g_counts.texLock <= 4) {
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.texture_lock\","
                   "\"tex\":\"%s\",\"level\":%u,\"pitch\":%d,\"rect\":%d,"
                   "\"flags\":%lu,\"bits\":\"%p\"}",
                   g_frame, NowSeconds(), TextureLabel(self).c_str(), level,
                   locked != nullptr ? locked->Pitch : 0, rect != nullptr ? 1 : 0, flags,
                   locked != nullptr ? locked->pBits : nullptr);
        }
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookedTextureUnlockRect(IDirect3DTexture9* self, UINT level) {
    if (self == g_scene.texture && g_scene.locked && g_scene.bits != nullptr &&
        g_scene.pitch > 0) {
        const size_t size =
            std::min<size_t>(static_cast<size_t>(g_scene.pitch) * g_scene.height, 8u << 20);
        g_textureHash = HashBytes(g_scene.bits, size);
        if (g_verbose) {
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.texture_unlock\","
                   "\"tex\":\"%s\",\"level\":%u,\"hash\":\"%08X\",\"bytes\":%zu}",
                   g_frame, NowSeconds(), TextureLabel(self).c_str(), level,
                   g_textureHash, size);
        }
    }
    const HRESULT hr = g_realTextureUnlockRect != nullptr
                           ? g_realTextureUnlockRect(self, level)
                           : E_FAIL;
    ++g_counts.texUnlock;
    if (self == g_scene.texture) {
        // Keep bits/pitch for the write watch. The engine unlocks once and then
        // keeps writing through the pointer; the texture memory stays alive.
    }
    return hr;
}

void PatchTexture(IDirect3DTexture9* texture) {
    if (texture == nullptr) {
        return;
    }
    void** vt = *reinterpret_cast<void***>(texture);
    if (vt[19] == reinterpret_cast<void*>(&HookedTextureLockRect)) {
        return;
    }
    DWORD oldProtect = 0;
    if (!VirtualProtect(vt, sizeof(void*) * 24, PAGE_READWRITE, &oldProtect)) {
        return;
    }
    g_realTextureLockRect = reinterpret_cast<PFN_TextureLockRect>(vt[19]);
    g_realTextureUnlockRect = reinterpret_cast<PFN_TextureUnlockRect>(vt[20]);
    vt[19] = reinterpret_cast<void*>(&HookedTextureLockRect);
    vt[20] = reinterpret_cast<void*>(&HookedTextureUnlockRect);
    VirtualProtect(vt, sizeof(void*) * 24, oldProtect, &oldProtect);
}

std::string TextureLabel(IDirect3DBaseTexture9* texture) {
    if (texture == nullptr) {
        return "0";
    }
    const auto it = g_textures.find(texture);
    if (it == g_textures.end()) {
        return "?";
    }
    char buffer[96];
    std::snprintf(buffer, sizeof(buffer), "tex%d(%ux%u,fmt%d)", it->second.id,
                  it->second.width, it->second.height, static_cast<int>(it->second.format));
    return buffer;
}

void LogResetDisplay(const char* op, HRESULT hr, const D3DPRESENT_PARAMETERS* pp,
                     IDirect3DDevice9* device) {
    const int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    const int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    UINT adapterWidth = 0;
    UINT adapterHeight = 0;
    D3DDISPLAYMODE mode{};
    if (device != nullptr && SUCCEEDED(device->GetDisplayMode(0, &mode))) {
        adapterWidth = mode.Width;
        adapterHeight = mode.Height;
    }
    const HWND hwnd = pp != nullptr ? pp->hDeviceWindow : nullptr;
    RECT wr{};
    RECT cr{};
    LONG style = 0;
    LONG exStyle = 0;
    if (hwnd != nullptr) {
        GetWindowRect(hwnd, &wr);
        GetClientRect(hwnd, &cr);
        style = GetWindowLongW(hwnd, GWL_STYLE);
        exStyle = GetWindowLongW(hwnd, GWL_EXSTYLE);
    }
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"%s\",\"hr\":0x%08lX,"
           "\"bb\":\"%ux%u\",\"fmt\":%d,\"windowed\":%d,\"swap\":%d,"
           "\"refresh\":%u,\"interval\":%u,\"flags\":0x%lX,"
           "\"screen\":\"%dx%d\",\"adapter_mode\":\"%ux%u\",\"hwnd\":\"%p\","
           "\"style\":\"0x%lX\",\"exstyle\":\"0x%lX\","
           "\"winrect\":\"%ld,%ld,%ld,%ld\",\"client\":\"%ld,%ld\"}",
           g_frame, NowSeconds(), op, static_cast<unsigned long>(hr),
           pp ? pp->BackBufferWidth : 0, pp ? pp->BackBufferHeight : 0,
           pp ? static_cast<int>(pp->BackBufferFormat) : 0,
           pp ? static_cast<int>(pp->Windowed) : 0,
           pp ? static_cast<int>(pp->SwapEffect) : 0,
           pp ? pp->FullScreen_RefreshRateInHz : 0,
           pp ? pp->PresentationInterval : 0,
           pp ? static_cast<unsigned long>(pp->Flags) : 0,
           screenWidth, screenHeight, adapterWidth, adapterHeight, hwnd, style,
           exStyle, wr.left, wr.top, wr.right, wr.bottom, cr.right, cr.bottom);
}

HRESULT STDMETHODCALLTYPE HookedReset(IDirect3DDevice9* self,
                                      D3DPRESENT_PARAMETERS* pp) {
    LogResetDisplay("d3d9.reset.before", S_OK, pp, self);
    HRESULT hr = g_realReset != nullptr ? g_realReset(self, pp) : E_FAIL;
    LogResetDisplay("d3d9.reset.after", hr, pp, self);
    return hr;
}

HRESULT STDMETHODCALLTYPE HookedPresent(IDirect3DDevice9* self, const RECT* src,
                                        const RECT* dst, HWND window,
                                        const RGNDATA* dirty) {
    if (g_fixture && g_fixtureFps > 0) {
        static LONGLONG next = 0;
        LARGE_INTEGER freq{};
        LARGE_INTEGER now{};
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&now);
        if (next == 0) {
            next = now.QuadPart;
        }
        next += freq.QuadPart / g_fixtureFps;
        while (now.QuadPart < next) {
            const LONGLONG remain = next - now.QuadPart;
            if (remain > freq.QuadPart / 2000) {
                Sleep(1);
            }
            QueryPerformanceCounter(&now);
        }
    }
    ++g_frame;
    ++g_counts.present;
    if (g_autoFreeForce >= 0 && g_moduleBase != 0) {
        *reinterpret_cast<DWORD*>(g_moduleBase + 0x2C3D00) = g_autoFreeForce;
        if (g_frame % 300 == 0) {
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"flow.autofree\","
                   "\"on\":%d}",
                   g_frame, NowSeconds(), g_autoFreeForce);
        }
    }
    if (g_fpsModeForce >= 0 && g_moduleBase != 0) {
        DWORD form = 0;
        if (SafeDword(g_moduleBase + 0x2D0430, form) && form != 0) {
            DWORD oldMode = 0;
            if (SafeDword(form + 0x9C, oldMode)) {
                DWORD globalMode = 0;
                SafeDword(g_moduleBase + 0x2C2190, globalMode);
                if (oldMode != static_cast<DWORD>(g_fpsModeForce)) {
                    *reinterpret_cast<DWORD*>(form + 0x9C) =
                        static_cast<DWORD>(g_fpsModeForce);
                    g_fpsModeLogFrame = g_frame;
                    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"fpsmode.patch\","
                           "\"form\":%lu,\"old\":%lu,\"new\":%d,"
                           "\"global_6c2190\":%lu}",
                           g_frame, NowSeconds(),
                           static_cast<unsigned long>(form),
                           static_cast<unsigned long>(oldMode),
                           g_fpsModeForce,
                           static_cast<unsigned long>(globalMode));
                } else if (g_frame - g_fpsModeLogFrame >= 300) {
                    g_fpsModeLogFrame = g_frame;
                    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"fpsmode.hold\","
                           "\"mode\":%lu,\"global_6c2190\":%lu}",
                           g_frame, NowSeconds(),
                           static_cast<unsigned long>(oldMode),
                           static_cast<unsigned long>(globalMode));
                }
            }
        }
    }
    if (g_wordModeForce >= 0 && g_moduleBase != 0) {
        *reinterpret_cast<DWORD*>(g_moduleBase + 0x2C3D04) = g_wordModeForce;
        if (g_frame % 300 == 0) {
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"flow.wordmode\","
                   "\"mode\":%d}",
                   g_frame, NowSeconds(), g_wordModeForce);
        }
    }
    if (g_judgeArmNow && !g_judgeArmed && g_moduleBase != 0) {
        DWORD music = 0;
        DWORD state = 0;
        if (SafeDword(g_moduleBase + 0x2D0458, music) && music != 0 &&
            SafeDword(music + 0x138, state) && state >= 1 && state <= 3) {
            ArmJudgeWatch();
        }
    }
    if (g_tickWatch && !g_tickArmed) {
        ArmTickWatch();
    }
    if (g_flowPoll && g_flowPollThread == nullptr) {
        StartFlowPoll();
    }
    if (g_tickWatch && g_tickArmed && (g_frame % 120) == 0) {
        RearmTickWatch();
    }
    if (g_blitTrace) {
        if (--g_blitFramesLeft <= 0) {
            g_blitTrace = false;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"blit.trace\",\"on\":0,"
                   "\"count\":%d}",
                   g_frame, NowSeconds(), g_blitCount);
        }
    }
    if (g_scene.locked && g_scene.bits != nullptr && g_scene.pitch > 0) {
        const size_t size =
            std::min<size_t>(static_cast<size_t>(g_scene.pitch) * g_scene.height, 8u << 20);
        g_textureHash = HashBytes(g_scene.bits, size);
        DumpSceneFrame();
    }
    if (g_lyricFbDumpRequest && g_lyricFbDumps < 8 && g_scene.locked &&
        g_scene.bits != nullptr && g_scene.pitch > 0) {
        char path[MAX_PATH]{};
        if (g_fbDumpDir[0] != '\0') {
            std::snprintf(path, sizeof(path), "%s\\fb_lyric_%06d.raw", g_fbDumpDir,
                          g_frame);
        } else {
            std::snprintf(path, sizeof(path), "fb_lyric_%06d.raw", g_frame);
        }
        FILE* file = std::fopen(path, "wb");
        if (file != nullptr) {
            std::fwrite(g_scene.bits, 1,
                        static_cast<size_t>(g_scene.pitch) * g_scene.height, file);
            std::fclose(file);
            ++g_lyricFbDumps;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"fb_lyric.dump\",\"path\":\"%s\"}",
                   g_frame, NowSeconds(), path);
        }
        g_lyricFbDumpRequest = false;
    }
    if (g_layerWatch && g_layerTop != 0 && !g_layerPresentDone &&
        RangeCommitted(reinterpret_cast<const void*>(g_layerTop), 24u * 5120u)) {
        char path[MAX_PATH]{};
        if (g_fbDumpDir[0] != '\0') {
            std::snprintf(path, sizeof(path), "%s\\layer_present.raw", g_fbDumpDir);
        } else {
            std::snprintf(path, sizeof(path), "layer_present.raw");
        }
        FILE* file = std::fopen(path, "wb");
        if (file != nullptr) {
            std::fwrite(reinterpret_cast<const void*>(g_layerTop), 1, 24u * 5120u, file);
            std::fclose(file);
            g_layerPresentDone = true;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"layer.present.dump\","
                   "\"path\":\"%s\",\"base\":\"%p\"}",
                   g_frame, NowSeconds(), path,
                   reinterpret_cast<void*>(g_layerTop));
        }
    }
    constexpr int kPanelX = 64;
    constexpr int kPanelY = 370;
    constexpr int kPanelW = 1152;
    constexpr int kPanelH = 70;
    constexpr size_t kPanelRow = static_cast<size_t>(kPanelW) * 4;
    constexpr size_t kPanelBytes = kPanelRow * kPanelH;
    if (g_scene.locked && g_scene.bits != nullptr && g_scene.pitch > 0) {
        const auto* sceneBytes = static_cast<const uint8_t*>(g_scene.bits);
        if (g_prevPanel.size() != kPanelBytes) {
            g_prevPanel.assign(kPanelBytes, 0);
        }
        if (g_panelDumpRequest && g_panelDumps < 8) {
            char prevPath[MAX_PATH]{};
            char curPath[MAX_PATH]{};
            if (g_fbDumpDir[0] != '\0') {
                std::snprintf(prevPath, sizeof(prevPath), "%s\\panel_prev_%06d.raw",
                              g_fbDumpDir, g_frame);
                std::snprintf(curPath, sizeof(curPath), "%s\\panel_cur_%06d.raw",
                              g_fbDumpDir, g_frame);
            } else {
                std::snprintf(prevPath, sizeof(prevPath), "panel_prev_%06d.raw", g_frame);
                std::snprintf(curPath, sizeof(curPath), "panel_cur_%06d.raw", g_frame);
            }
            FILE* prevFile = std::fopen(prevPath, "wb");
            if (prevFile != nullptr) {
                std::fwrite(g_prevPanel.data(), 1, kPanelBytes, prevFile);
                std::fclose(prevFile);
            }
            FILE* curFile = std::fopen(curPath, "wb");
            if (curFile != nullptr) {
                for (int y = 0; y < kPanelH; ++y) {
                    std::fwrite(sceneBytes + static_cast<size_t>(kPanelY + y) *
                                                    g_scene.pitch +
                                    static_cast<size_t>(kPanelX) * 4,
                                1, kPanelRow, curFile);
                }
                std::fclose(curFile);
            }
            ++g_panelDumps;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"panel.dump\","
                   "\"prev\":\"%s\",\"cur\":\"%s\"}",
                   g_frame, NowSeconds(), prevPath, curPath);
            g_panelDumpRequest = false;
        }
        for (int y = 0; y < kPanelH; ++y) {
            std::memcpy(g_prevPanel.data() + static_cast<size_t>(y) * kPanelRow,
                        sceneBytes + static_cast<size_t>(kPanelY + y) * g_scene.pitch +
                            static_cast<size_t>(kPanelX) * 4,
                        kPanelRow);
        }
    }
    const bool f9 = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    if (f9 && !g_f9WasDown) {
        if (g_guardArmed) {
            DisarmWatch();
        }
        ArmColorGuard();
    }
    g_f9WasDown = f9;
    const bool f10 = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    const bool f10Pressed = f10 && !g_f10WasDown;
    g_f10WasDown = f10;
    const bool f11 = (GetAsyncKeyState(VK_F11) & 0x8000) != 0;
    if (f11 && !g_f11WasDown) {
        g_blitTrace = !g_blitTrace;
        g_blitCount = 0;
        g_blitFramesLeft = g_blitTrace ? 1 : 0;
        g_blitDumpRequest = true;
        g_blitDumpReason = "manual";
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"blit.trace\",\"on\":%d,"
               "\"scene\":\"%p\"}",
               g_frame, NowSeconds(), g_blitTrace ? 1 : 0, g_scene.bits);
    }
    g_f11WasDown = f11;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"frame\","
           "\"gdi\":{\"dib\":%u,\"blit\":%u,\"stretch\":%u,\"alpha\":%u,"
           "\"transparent\":%u,\"text\":%u,\"font\":%u,\"gdipDraw\":%u},"
           "\"d3d\":{\"draw\":%u,\"tex\":%u,\"update\":%u,\"clear\":%u,"
           "\"texLock\":%u,\"texUnlock\":%u,\"texHash\":\"%08X\"}}",
           g_frame, NowSeconds(), g_counts.dib, g_counts.blit, g_counts.stretch,
           g_counts.alpha, g_counts.transparent, g_counts.text, g_counts.font,
           g_counts.gdipDraw, g_counts.draw, g_counts.tex, g_counts.update,
           g_counts.clear, g_counts.texLock, g_counts.texUnlock, g_textureHash);
    g_counts = Counters{};
    g_textureHash = 0;
    if (g_judgeWatch && g_musicUnit != 0) {
        for (int lane = 0; lane < 30; ++lane) {
            DWORD grade = 0xFFFFFFFFu;
            DWORD noteIdx = 0xFFFFFFFFu;
            if (!SafeDword(g_musicUnit + lane * 4 + 0x2BD0, grade)) {
                continue;
            }
            if (!SafeDword(g_musicUnit + lane * 4 + 0x2B58, noteIdx)) {
                continue;
            }
            if (grade < 4 && noteIdx != 0xFFFFFFFFu) {
                if (static_cast<int>(grade) != g_traceGrade[lane] ||
                    static_cast<int>(noteIdx) != g_traceNote[lane]) {
                    g_traceGrade[lane] = static_cast<int>(grade);
                    g_traceNote[lane] = static_cast<int>(noteIdx);
                    DWORD now = 0;
                    DWORD lo = 0;
                    DWORD noteArray = 0;
                    DWORD noteTime = 0;
                    SafeDword(g_musicUnit + 0x1B30, now);
                    SafeDword(g_musicUnit + 0x1B38, lo);
                    SafeDword(g_musicUnit + 0x1B20, noteArray);
                    if (noteArray != 0) {
                        SafeDword(noteArray + noteIdx * 0x1C, noteTime);
                    }
                    if (g_traceLogs < 3000) {
                        ++g_traceLogs;
                        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"judge.trace\","
                               "\"lane\":%d,\"grade\":%lu,\"noteIdx\":%ld,"
                               "\"now\":%ld,\"lo\":%ld,\"noteTime\":%ld,"
                               "\"distLo\":%lld,\"distHi\":%lld}",
                               g_frame, NowSeconds(), lane,
                               static_cast<unsigned long>(grade),
                               static_cast<long>(noteIdx), static_cast<long>(now),
                               static_cast<long>(lo), static_cast<long>(noteTime),
                               static_cast<long long>(static_cast<long>(lo)) -
                                   static_cast<long long>(static_cast<long>(noteTime)),
                               static_cast<long long>(static_cast<long>(noteTime)) -
                                   static_cast<long long>(static_cast<long>(now)));
                    }
                }
            } else {
                g_traceGrade[lane] = -1;
                g_traceNote[lane] = -1;
            }
        }
    }
    SampleClockAtPresent();
    HRESULT hr = E_FAIL;
    if (g_fixture && g_fixtureNoPresent) {
        hr = D3D_OK;
    } else {
        hr = g_realPresent != nullptr
                 ? g_realPresent(self, src, dst, window, dirty)
                 : E_FAIL;
    }
    // Arm/disarm after Present so the D3D9 driver's own access to the locked
    // texture is not mistaken for the software compositor.
    if (f10Pressed) {
        if (g_watchArmed) {
            DisarmWatch();
        } else {
            ArmWatch();
        }
    }
    if (g_watchArmed) {
        if (--g_watchFramesLeft <= 0) {
            DisarmWatch();
        } else {
            RearmGuards();
        }
    }
    if (g_blitDumpRequest) {
        DumpBlitRing(g_blitDumpReason);
        g_blitDumpRequest = false;
    }
    FlushLog();
    return hr;
}

HRESULT STDMETHODCALLTYPE HookedCreateTexture(IDirect3DDevice9* self, UINT width,
                                               UINT height, UINT levels, DWORD usage,
                                               D3DFORMAT format, D3DPOOL pool,
                                               IDirect3DTexture9** texture, HANDLE* shared) {
    const HRESULT hr =
        g_realCreateTexture != nullptr
            ? g_realCreateTexture(self, width, height, levels, usage, format, pool, texture,
                                  shared)
            : E_FAIL;
    if (SUCCEEDED(hr) && texture != nullptr && *texture != nullptr) {
        TextureInfo info;
        info.id = g_nextTextureId++;
        info.width = width;
        info.height = height;
        info.levels = levels;
        info.usage = usage;
        info.format = format;
        info.pool = pool;
        g_textures[*texture] = info;
        PatchTexture(*texture);
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"d3d9.create_texture\",\"tex\":\"tex%d\",\"w\":%u,\"h\":%u,"
               "\"levels\":%u,\"usage\":%lu,\"format\":%d,\"pool\":%d}",
               g_frame, NowSeconds(), SR_CALLER, info.id, width, height,
               levels, usage, static_cast<int>(format), static_cast<int>(pool));
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookedUpdateSurface(IDirect3DDevice9* self,
                                               IDirect3DSurface9* src,
                                               const RECT* srcRect,
                                               IDirect3DSurface9* dst,
                                               const POINT* dstPoint) {
    ++g_counts.update;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.update_surface\",\"src\":\"%p\",\"dst\":\"%p\"}",
           g_frame, NowSeconds(), SR_CALLER, src, dst);
    return g_realUpdateSurface != nullptr
               ? g_realUpdateSurface(self, src, srcRect, dst, dstPoint)
               : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedUpdateTexture(IDirect3DDevice9* self,
                                               IDirect3DBaseTexture9* src,
                                               IDirect3DBaseTexture9* dst) {
    ++g_counts.update;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.update_texture\",\"src\":\"%s\",\"dst\":\"%s\"}",
           g_frame, NowSeconds(), SR_CALLER, TextureLabel(src).c_str(),
           TextureLabel(dst).c_str());
    return g_realUpdateTexture != nullptr ? g_realUpdateTexture(self, src, dst) : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedStretchRect(IDirect3DDevice9* self,
                                             IDirect3DSurface9* src, const RECT* srcRect,
                                             IDirect3DSurface9* dst, const RECT* dstRect,
                                             D3DTEXTUREFILTERTYPE filter) {
    ++g_counts.update;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.stretch_rect\",\"src\":\"%p\",\"dst\":\"%p\",\"filter\":%d}",
           g_frame, NowSeconds(), SR_CALLER, src, dst,
           static_cast<int>(filter));
    return g_realStretchRect != nullptr
               ? g_realStretchRect(self, src, srcRect, dst, dstRect, filter)
               : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedClear(IDirect3DDevice9* self, DWORD rectCount,
                                       const D3DRECT* rects, DWORD flags, D3DCOLOR color,
                                       float z, DWORD stencil) {
    ++g_counts.clear;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.clear\",\"flags\":%lu,"
           "\"color\":\"%s\",\"real\":\"%p\",\"count\":%lu,\"rects\":\"%p\","
           "\"z\":%.3f,\"stencil\":%lu}",
           g_frame, NowSeconds(), flags, HexColor(color),
           reinterpret_cast<void*>(g_realClear), rectCount, rects, z, stencil);
    return g_realClear != nullptr ? g_realClear(self, rectCount, rects, flags, color, z,
                                                stencil)
                                  : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedSetViewport(IDirect3DDevice9* self,
                                             const D3DVIEWPORT9* viewport) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.viewport\","
           "\"x\":%lu,\"y\":%lu,\"w\":%lu,\"h\":%lu,\"minz\":%.3f,\"maxz\":%.3f}",
           g_frame, NowSeconds(), viewport ? viewport->X : 0, viewport ? viewport->Y : 0,
           viewport ? viewport->Width : 0, viewport ? viewport->Height : 0,
           viewport ? viewport->MinZ : 0.0f, viewport ? viewport->MaxZ : 0.0f);
    return g_realSetViewport != nullptr ? g_realSetViewport(self, viewport) : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedSetRenderState(IDirect3DDevice9* self,
                                                 D3DRENDERSTATETYPE state, DWORD value) {
    if (g_verbose) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.render_state\","
               "\"state\":%d,\"value\":%lu}",
               g_frame, NowSeconds(), static_cast<int>(state), value);
    }
    return g_realSetRenderState != nullptr ? g_realSetRenderState(self, state, value)
                                           : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedSetTexture(IDirect3DDevice9* self, DWORD stage,
                                            IDirect3DBaseTexture9* texture) {
    ++g_counts.tex;
    if (stage == 0) {
        g_texture0 = texture;
    }
    if (g_verbose || stage == 0) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"d3d9.set_texture\",\"stage\":%lu,\"tex\":\"%s\"}",
               g_frame, NowSeconds(), SR_CALLER, stage,
               TextureLabel(texture).c_str());
    }
    return g_realSetTexture != nullptr ? g_realSetTexture(self, stage, texture) : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedSetSamplerState(IDirect3DDevice9* self, DWORD stage,
                                                 D3DSAMPLERSTATETYPE type, DWORD value) {
    if (g_verbose) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.sampler_state\","
               "\"stage\":%lu,\"type\":%d,\"value\":%lu}",
               g_frame, NowSeconds(), stage, static_cast<int>(type), value);
    }
    return g_realSetSamplerState != nullptr
               ? g_realSetSamplerState(self, stage, type, value)
               : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedSetScissorRect(IDirect3DDevice9* self,
                                                 const RECT* rect) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.scissor\","
           "\"l\":%ld,\"t\":%ld,\"r\":%ld,\"b\":%ld}",
           g_frame, NowSeconds(), rect ? rect->left : 0, rect ? rect->top : 0,
           rect ? rect->right : 0, rect ? rect->bottom : 0);
    return g_realSetScissorRect != nullptr ? g_realSetScissorRect(self, rect) : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedDrawPrimitive(IDirect3DDevice9* self,
                                                D3DPRIMITIVETYPE type, UINT start,
                                                UINT count) {
    ++g_counts.draw;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.draw\",\"type\":%d,\"start\":%u,\"count\":%u,"
           "\"tex\":\"%s\"}",
           g_frame, NowSeconds(), SR_CALLER, static_cast<int>(type), start,
           count, TextureLabel(g_texture0).c_str());
    return g_realDrawPrimitive != nullptr
               ? g_realDrawPrimitive(self, type, start, count)
               : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedDrawIndexedPrimitive(IDirect3DDevice9* self,
                                                      D3DPRIMITIVETYPE type,
                                                      INT baseVertex, UINT minIndex,
                                                      UINT vertices, UINT start,
                                                      UINT count) {
    ++g_counts.draw;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.draw_indexed\",\"type\":%d,\"base\":%d,\"minIndex\":%u,"
           "\"vertices\":%u,\"start\":%u,\"count\":%u,\"tex\":\"%s\"}",
           g_frame, NowSeconds(), SR_CALLER, static_cast<int>(type),
           baseVertex, minIndex, vertices, start, count,
           TextureLabel(g_texture0).c_str());
    return g_realDrawIndexedPrimitive != nullptr
               ? g_realDrawIndexedPrimitive(self, type, baseVertex, minIndex, vertices,
                                            start, count)
               : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedDrawPrimitiveUP(IDirect3DDevice9* self,
                                                 D3DPRIMITIVETYPE type, UINT count,
                                                 const void* vertices, UINT stride) {
    ++g_counts.draw;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.draw_up\",\"type\":%d,\"count\":%u,\"stride\":%u,"
           "\"tex\":\"%s\"}",
           g_frame, NowSeconds(), SR_CALLER, static_cast<int>(type), count,
           stride, TextureLabel(g_texture0).c_str());
    return g_realDrawPrimitiveUP != nullptr
               ? g_realDrawPrimitiveUP(self, type, count, vertices, stride)
               : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedDrawIndexedPrimitiveUP(
    IDirect3DDevice9* self, D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices,
    UINT count, const void* indices, D3DFORMAT indexFormat, const void* vertexStream,
    UINT stride) {
    ++g_counts.draw;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.draw_indexed_up\","
           "\"type\":%d,\"minIndex\":%u,\"vertices\":%u,\"count\":%u}",
           g_frame, NowSeconds(), static_cast<int>(type), minIndex, vertices, count);
    return g_realDrawIndexedPrimitiveUP != nullptr
               ? g_realDrawIndexedPrimitiveUP(self, type, minIndex, vertices, count,
                                              indices, indexFormat, vertexStream, stride)
               : E_FAIL;
}

void HookDevice(IDirect3DDevice9* device) {
    if (device == nullptr) {
        return;
    }
    // Patch the original vtable in place. Replacing the object's vtable pointer
    // broke D3D9's internal Clear path, so keep the object layout untouched.
    void** vt = *reinterpret_cast<void***>(device);
    if (vt[17] == reinterpret_cast<void*>(&HookedPresent)) {
        return;
    }
    DWORD oldProtect = 0;
    if (!VirtualProtect(vt, sizeof(void*) * 96, PAGE_READWRITE, &oldProtect)) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.vtable_fail\",\"vtable\":\"%p\"}",
               g_frame, NowSeconds(), vt);
        return;
    }

    g_realPresent = reinterpret_cast<PFN_Present>(vt[17]);
    g_realReset = reinterpret_cast<PFN_Reset>(vt[16]);
    g_realCreateTexture = reinterpret_cast<PFN_CreateTexture>(vt[23]);
    g_realUpdateSurface = reinterpret_cast<PFN_UpdateSurface>(vt[30]);
    g_realUpdateTexture = reinterpret_cast<PFN_UpdateTexture>(vt[31]);
    g_realStretchRect = reinterpret_cast<PFN_StretchRect>(vt[34]);
    g_realClear = reinterpret_cast<PFN_Clear>(vt[43]);
    g_realSetViewport = reinterpret_cast<PFN_SetViewport>(vt[47]);
    g_realSetRenderState = reinterpret_cast<PFN_SetRenderState>(vt[57]);
    g_realSetTexture = reinterpret_cast<PFN_SetTexture>(vt[65]);
    g_realSetSamplerState = reinterpret_cast<PFN_SetSamplerState>(vt[69]);
    g_realSetScissorRect = reinterpret_cast<PFN_SetScissorRect>(vt[75]);
    g_realDrawPrimitive = reinterpret_cast<PFN_DrawPrimitive>(vt[81]);
    g_realDrawIndexedPrimitive = reinterpret_cast<PFN_DrawIndexedPrimitive>(vt[82]);
    g_realDrawPrimitiveUP = reinterpret_cast<PFN_DrawPrimitiveUP>(vt[83]);
    g_realDrawIndexedPrimitiveUP =
        reinterpret_cast<PFN_DrawIndexedPrimitiveUP>(vt[84]);

    vt[17] = reinterpret_cast<void*>(&HookedPresent);
    vt[16] = reinterpret_cast<void*>(&HookedReset);
    vt[23] = reinterpret_cast<void*>(&HookedCreateTexture);
    vt[30] = reinterpret_cast<void*>(&HookedUpdateSurface);
    vt[31] = reinterpret_cast<void*>(&HookedUpdateTexture);
    vt[34] = reinterpret_cast<void*>(&HookedStretchRect);
    // vt[43] = reinterpret_cast<void*>(&HookedClear);
    vt[47] = reinterpret_cast<void*>(&HookedSetViewport);
    vt[57] = reinterpret_cast<void*>(&HookedSetRenderState);
    vt[65] = reinterpret_cast<void*>(&HookedSetTexture);
    vt[69] = reinterpret_cast<void*>(&HookedSetSamplerState);
    vt[75] = reinterpret_cast<void*>(&HookedSetScissorRect);
    vt[81] = reinterpret_cast<void*>(&HookedDrawPrimitive);
    vt[82] = reinterpret_cast<void*>(&HookedDrawIndexedPrimitive);
    vt[83] = reinterpret_cast<void*>(&HookedDrawPrimitiveUP);
    vt[84] = reinterpret_cast<void*>(&HookedDrawIndexedPrimitiveUP);

    VirtualProtect(vt, sizeof(void*) * 96, oldProtect, &oldProtect);
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.vtable\",\"vtable\":\"%p\","
           "\"present\":\"%p\",\"clear\":\"%p\",\"draw\":\"%p\"}",
           g_frame, NowSeconds(), vt, reinterpret_cast<void*>(g_realPresent),
           reinterpret_cast<void*>(g_realClear),
           reinterpret_cast<void*>(g_realDrawPrimitive));
    g_device = device;

    D3DDEVICE_CREATION_PARAMETERS params{};
    if (SUCCEEDED(device->GetCreationParameters(&params))) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.device\","
               "\"adapter\":%u,\"type\":%d,\"flags\":0x%lX}",
               g_frame, NowSeconds(), params.AdapterOrdinal,
               static_cast<int>(params.DeviceType), params.BehaviorFlags);
    }
}

HRESULT STDMETHODCALLTYPE HookedCreateDevice(IDirect3D9* self, UINT adapter,
                                             D3DDEVTYPE type, HWND window, DWORD flags,
                                             D3DPRESENT_PARAMETERS* pp,
                                             IDirect3DDevice9** out) {
    if (g_fixture && pp != nullptr) {
        pp->PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    }
    const HRESULT hr =
        g_realCreateDevice != nullptr
            ? g_realCreateDevice(self, adapter, type, window, flags, pp, out)
            : E_FAIL;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.create_device\",\"hr\":0x%08lX,\"adapter\":%u,\"type\":%d,"
           "\"flags\":0x%lX,\"bb\":\"%ux%u\",\"fmt\":%d,\"windowed\":%d,\"swap\":%d,"
           "\"interval\":%u}",
           g_frame, NowSeconds(), SR_CALLER, static_cast<unsigned long>(hr),
           adapter, static_cast<int>(type), flags, pp ? pp->BackBufferWidth : 0,
           pp ? pp->BackBufferHeight : 0,
           pp ? static_cast<int>(pp->BackBufferFormat) : 0, pp ? pp->Windowed : 0,
           pp ? static_cast<int>(pp->SwapEffect) : 0,
           pp ? pp->PresentationInterval : 0);
    if (SUCCEEDED(hr) && out != nullptr && *out != nullptr) {
        HookDevice(*out);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookedCreateDeviceEx(IDirect3D9Ex* self, UINT adapter,
                                               D3DDEVTYPE type, HWND window, DWORD flags,
                                               D3DPRESENT_PARAMETERS* pp,
                                               D3DDISPLAYMODEEX* mode,
                                               IDirect3DDevice9Ex** out) {
    if (g_fixture && pp != nullptr) {
        pp->PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    }
    const HRESULT hr =
        g_realCreateDeviceEx != nullptr
            ? g_realCreateDeviceEx(self, adapter, type, window, flags, pp, mode, out)
            : E_FAIL;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.create_device_ex\",\"hr\":0x%08lX,\"bb\":\"%ux%u\","
           "\"fmt\":%d,\"windowed\":%d}",
           g_frame, NowSeconds(), SR_CALLER, static_cast<unsigned long>(hr),
           pp ? pp->BackBufferWidth : 0, pp ? pp->BackBufferHeight : 0,
           pp ? static_cast<int>(pp->BackBufferFormat) : 0, pp ? pp->Windowed : 0);
    if (SUCCEEDED(hr) && out != nullptr && *out != nullptr) {
        HookDevice(reinterpret_cast<IDirect3DDevice9*>(*out));
    }
    return hr;
}

void HookD3D9Object(IUnknown* object, bool extended) {
    if (object == nullptr) {
        return;
    }
    void** original = *reinterpret_cast<void***>(object);
    // Direct3DCreate9 can hand out an object whose vtable is the IDirect3D9Ex
    // layout, so always copy the Ex-sized table and hook both CreateDevice and
    // CreateDeviceEx. A shorter copy made the game call past the array.
    constexpr int kSlots = 32;
    auto* copy = new void*[kSlots];
    std::memcpy(copy, original, sizeof(void*) * kSlots);
    g_realCreateDevice = reinterpret_cast<PFN_CreateDevice>(copy[16]);
    g_realCreateDeviceEx = reinterpret_cast<PFN_CreateDeviceEx>(copy[20]);
    copy[16] = reinterpret_cast<void*>(&HookedCreateDevice);
    copy[20] = reinterpret_cast<void*>(&HookedCreateDeviceEx);
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"d3d9.object\",\"extended\":%d,"
           "\"ptr\":\"%p\",\"vtable\":\"%p\",\"slot16\":\"%p\",\"slot17\":\"%p\","
           "\"slot20\":\"%p\"}",
           g_frame, NowSeconds(), extended ? 1 : 0, object, original, original[16],
           original[17], original[20]);
    *reinterpret_cast<void***>(object) = copy;
}

IDirect3D9* WINAPI HookedDirect3DCreate9(UINT sdk) {
    IDirect3D9* result = g_realCreate9 != nullptr ? g_realCreate9(sdk) : nullptr;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.create9\",\"sdk\":%u,\"ok\":%d}",
           g_frame, NowSeconds(), SR_CALLER, sdk, result != nullptr ? 1 : 0);
    if (result != nullptr) {
        HookD3D9Object(result, false);
    }
    return result;
}

HRESULT WINAPI HookedDirect3DCreate9Ex(UINT sdk, IDirect3D9Ex** out) {
    const HRESULT hr =
        g_realCreate9Ex != nullptr ? g_realCreate9Ex(sdk, out) : E_FAIL;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"d3d9.create9ex\",\"sdk\":%u,\"hr\":0x%08lX}",
           g_frame, NowSeconds(), SR_CALLER, sdk,
           static_cast<unsigned long>(hr));
    if (SUCCEEDED(hr) && out != nullptr && *out != nullptr) {
        HookD3D9Object(*out, true);
    }
    return hr;
}

// ---------------------------------------------------------------------------
// GDI / MSIMG32
// ---------------------------------------------------------------------------

using PFN_CreateDIBSection = HBITMAP(WINAPI*)(HDC, const BITMAPINFO*, UINT, void**, HANDLE,
                                             DWORD);
using PFN_BitBlt = BOOL(WINAPI*)(HDC, int, int, int, int, HDC, int, int, DWORD);
using PFN_StretchBlt = BOOL(WINAPI*)(HDC, int, int, int, int, HDC, int, int, int, int, DWORD);
using PFN_AlphaBlend = BOOL(WINAPI*)(HDC, int, int, int, int, HDC, int, int, int, int,
                                     BLENDFUNCTION);
using PFN_TransparentBlt = BOOL(WINAPI*)(HDC, int, int, int, int, HDC, int, int, int, int,
                                         UINT);
using PFN_ExtTextOutW = BOOL(WINAPI*)(HDC, int, int, UINT, const RECT*, LPCWSTR, UINT,
                                      const INT*);
using PFN_CreateFontIndirectW = HFONT(WINAPI*)(const LOGFONTW*);
using PFN_CreateFontIndirectA = HFONT(WINAPI*)(const LOGFONTA*);
using PFN_GetGlyphOutlineW = DWORD(WINAPI*)(HDC, UINT, UINT, LPGLYPHMETRICS, DWORD,
                                            LPVOID, const MAT2*);
using PFN_TextOutW = BOOL(WINAPI*)(HDC, int, int, LPCWSTR, int);
using PFN_TextOutA = BOOL(WINAPI*)(HDC, int, int, LPCSTR, int);
using PFN_CreateCompatibleBitmap = HBITMAP(WINAPI*)(HDC, int, int);
using PFN_CreateBitmap = HBITMAP(WINAPI*)(int, int, UINT, UINT, const void*);
using PFN_CreateCompatibleDC = HDC(WINAPI*)(HDC);
using PFN_CreateDCW = HDC(WINAPI*)(LPCWSTR, LPCWSTR, LPCWSTR, const DEVMODEW*);
using PFN_GetDC = HDC(WINAPI*)(HWND);

PFN_CreateDIBSection g_realCreateDIBSection = nullptr;
PFN_BitBlt g_realBitBlt = nullptr;
PFN_StretchBlt g_realStretchBlt = nullptr;
PFN_AlphaBlend g_realAlphaBlend = nullptr;
PFN_TransparentBlt g_realTransparentBlt = nullptr;
PFN_ExtTextOutW g_realExtTextOutW = nullptr;
PFN_CreateFontIndirectW g_realCreateFontIndirectW = nullptr;
PFN_CreateFontIndirectA g_realCreateFontIndirectA = nullptr;
PFN_GetGlyphOutlineW g_realGetGlyphOutlineW = nullptr;
PFN_TextOutW g_realTextOutW = nullptr;
PFN_TextOutA g_realTextOutA = nullptr;
PFN_CreateCompatibleBitmap g_realCreateCompatibleBitmap = nullptr;
int g_compatBitmapLogs = 0;
PFN_CreateBitmap g_realCreateBitmap = nullptr;
PFN_CreateCompatibleDC g_realCreateCompatibleDC = nullptr;
PFN_CreateDCW g_realCreateDCW = nullptr;
PFN_GetDC g_realGetDC = nullptr;
int g_scratchLogs = 0;
int g_glyphLogs = 0;
int g_textOutLogs = 0;

HBITMAP WINAPI HookedCreateDIBSection(HDC hdc, const BITMAPINFO* info, UINT usage,
                                      void** bits, HANDLE section, DWORD offset) {
    HBITMAP result =
        g_realCreateDIBSection != nullptr
            ? g_realCreateDIBSection(hdc, info, usage, bits, section, offset)
            : nullptr;
    ++g_counts.dib;
    if (info != nullptr) {
        const BITMAPINFOHEADER& header = info->bmiHeader;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.dib\",\"w\":%ld,\"h\":%ld,\"bpp\":%u,\"compression\":%lu,"
               "\"usage\":%u,\"bits\":\"%p\"}",
               g_frame, NowSeconds(), SR_CALLER, header.biWidth,
               header.biHeight, header.biBitCount, header.biCompression, usage, bits);
        if (bits != nullptr && *bits != nullptr && header.biWidth == 2304 &&
            header.biHeight == 76 && header.biBitCount == 8) {
            g_lyricMaskBits = *bits;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"lyric.mask.created\","
                   "\"bits\":\"%p\",\"w\":2304,\"h\":76}",
                   g_frame, NowSeconds(), g_lyricMaskBits);
            if (g_maskWatch) {
                if (g_guardArmed) {
                    DisarmWatch();
                }
                ArmMaskGuard();
            }
        }
        if (bits != nullptr && *bits != nullptr && header.biWidth == 1152 &&
            header.biHeight == 38 && header.biBitCount == 32) {
            g_lyricColorBits = *bits;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"lyric.color.created\","
                   "\"bits\":\"%p\",\"w\":1152,\"h\":38}",
                   g_frame, NowSeconds(), g_lyricColorBits);
            // The strip DIB is short-lived; arm the read/watch here while the
            // pointer is guaranteed valid.
            if (!g_maskWatch) {
                if (g_guardArmed) {
                    DisarmWatch();
                }
                ArmColorGuard();
            }
        }
    }
    return result;
}

HBITMAP WINAPI HookedCreateCompatibleBitmap(HDC hdc, int cx, int cy) {
    const HBITMAP result =
        g_realCreateCompatibleBitmap != nullptr
            ? g_realCreateCompatibleBitmap(hdc, cx, cy)
            : nullptr;
    if (g_compatBitmapLogs < 20) {
        ++g_compatBitmapLogs;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.compat_bitmap\",\"w\":%d,\"h\":%d,\"ok\":%d}",
               g_frame, NowSeconds(), SR_CALLER, cx, cy, result != nullptr ? 1 : 0);
    }
    return result;
}

HBITMAP WINAPI HookedCreateBitmap(int width, int height, UINT planes, UINT bits,
                                   const void* data) {
    const HBITMAP result =
        g_realCreateBitmap != nullptr
            ? g_realCreateBitmap(width, height, planes, bits, data)
            : nullptr;
    if (g_scratchLogs < 60) {
        ++g_scratchLogs;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.create_bitmap\",\"w\":%d,\"h\":%d,\"planes\":%u,"
               "\"bpp\":%u,\"ok\":%d}",
               g_frame, NowSeconds(), SR_CALLER, width, height, planes, bits,
               result != nullptr ? 1 : 0);
    }
    return result;
}

HDC WINAPI HookedCreateCompatibleDC(HDC source) {
    const HDC result =
        g_realCreateCompatibleDC != nullptr ? g_realCreateCompatibleDC(source) : nullptr;
    if (g_scratchLogs < 60) {
        ++g_scratchLogs;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.compat_dc\",\"in\":\"%p\",\"out\":\"%p\","
               "\"dc\":\"%dx%d\"}",
               g_frame, NowSeconds(), SR_CALLER, source, result,
               result != nullptr ? GetDeviceCaps(result, HORZRES) : 0,
               result != nullptr ? GetDeviceCaps(result, VERTRES) : 0);
    }
    return result;
}

HDC WINAPI HookedCreateDCW(LPCWSTR driver, LPCWSTR device, LPCWSTR port,
                            const DEVMODEW* mode) {
    const HDC result =
        g_realCreateDCW != nullptr ? g_realCreateDCW(driver, device, port, mode) : nullptr;
    if (g_scratchLogs < 60) {
        ++g_scratchLogs;
        char deviceName[128]{};
        JsonEscape(Utf8(device, -1), deviceName, sizeof(deviceName));
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.create_dc\",\"device\":\"%s\",\"out\":\"%p\","
               "\"dc\":\"%dx%d\"}",
               g_frame, NowSeconds(), SR_CALLER, deviceName, result,
               result != nullptr ? GetDeviceCaps(result, HORZRES) : 0,
               result != nullptr ? GetDeviceCaps(result, VERTRES) : 0);
    }
    return result;
}

HDC WINAPI HookedGetDC(HWND window) {
    const HDC result = g_realGetDC != nullptr ? g_realGetDC(window) : nullptr;
    if (g_scratchLogs < 60) {
        ++g_scratchLogs;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.get_dc\",\"hwnd\":\"%p\",\"out\":\"%p\","
               "\"dc\":\"%dx%d\"}",
               g_frame, NowSeconds(), SR_CALLER, window, result,
               result != nullptr ? GetDeviceCaps(result, HORZRES) : 0,
               result != nullptr ? GetDeviceCaps(result, VERTRES) : 0);
    }
    return result;
}

BOOL WINAPI HookedBitBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy,
                         DWORD rop) {
    ++g_counts.blit;
    if (g_counts.blit <= 12 || g_verbose) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"gdi.bitblt\",\"x\":%d,\"y\":%d,"
               "\"w\":%d,\"h\":%d,\"sx\":%d,\"sy\":%d,\"rop\":0x%lX}",
               g_frame, NowSeconds(), x, y, w, h, sx, sy, rop);
    }
    return g_realBitBlt != nullptr ? g_realBitBlt(dst, x, y, w, h, src, sx, sy, rop)
                                   : FALSE;
}

BOOL WINAPI HookedStretchBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy,
                             int sw, int sh, DWORD rop) {
    ++g_counts.stretch;
    if (g_counts.stretch <= 12 || g_verbose) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"gdi.stretchblt\",\"x\":%d,\"y\":%d,"
               "\"w\":%d,\"h\":%d,\"sx\":%d,\"sy\":%d,\"sw\":%d,\"sh\":%d,\"rop\":0x%lX}",
               g_frame, NowSeconds(), x, y, w, h, sx, sy, sw, sh, rop);
    }
    return g_realStretchBlt != nullptr
               ? g_realStretchBlt(dst, x, y, w, h, src, sx, sy, sw, sh, rop)
               : FALSE;
}

BOOL WINAPI HookedAlphaBlend(HDC dst, int x, int y, int w, int h, HDC src, int sx, int sy,
                             int sw, int sh, BLENDFUNCTION blend) {
    ++g_counts.alpha;
    if (g_counts.alpha <= 20 || g_verbose) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.alpha_blend\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,"
               "\"sx\":%d,\"sy\":%d,\"sw\":%d,\"sh\":%d,\"blendOp\":%u,"
               "\"flags\":%u,\"alpha\":%u,\"format\":%u}",
               g_frame, NowSeconds(), SR_CALLER, x, y, w, h, sx, sy, sw, sh,
               blend.BlendOp, blend.BlendFlags, blend.SourceConstantAlpha,
               blend.AlphaFormat);
    }
    return g_realAlphaBlend != nullptr
               ? g_realAlphaBlend(dst, x, y, w, h, src, sx, sy, sw, sh, blend)
               : FALSE;
}

BOOL WINAPI HookedTransparentBlt(HDC dst, int x, int y, int w, int h, HDC src, int sx,
                                 int sy, int sw, int sh, UINT transparent) {
    ++g_counts.transparent;
    if (g_counts.transparent <= 20 || g_verbose) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.transparent_blt\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,"
               "\"sx\":%d,\"sy\":%d,\"sw\":%d,\"sh\":%d,\"key\":\"%s\"}",
               g_frame, NowSeconds(), SR_CALLER, x, y, w, h, sx, sy, sw, sh,
               HexColor(transparent));
    }
    return g_realTransparentBlt != nullptr
               ? g_realTransparentBlt(dst, x, y, w, h, src, sx, sy, sw, sh, transparent)
               : FALSE;
}

BOOL WINAPI HookedExtTextOutW(HDC hdc, int x, int y, UINT options, const RECT* rect,
                              LPCWSTR text, UINT count, const INT* dx) {
    ++g_counts.text;
    if (g_counts.text <= 40 || g_verbose) {
        LOGFONTW font{};
        HFONT handle = static_cast<HFONT>(GetCurrentObject(hdc, OBJ_FONT));
        if (handle != nullptr) {
            GetObjectW(handle, sizeof(font), &font);
        }
        char face[64]{};
        JsonEscape(Utf8(font.lfFaceName, -1), face, sizeof(face));
        char escaped[512]{};
        JsonEscape(Utf8(text, static_cast<int>(count)), escaped, sizeof(escaped));
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.text\",\"font\":\"%s\",\"height\":%ld,\"weight\":%ld,"
               "\"charset\":%u,\"quality\":%u,\"color\":\"%s\",\"x\":%d,\"y\":%d,"
               "\"options\":%u,\"rect\":%d,\"text\":\"%s\"}",
               g_frame, NowSeconds(), SR_CALLER, face, font.lfHeight,
               font.lfWeight, font.lfCharSet, font.lfQuality, HexColor(GetTextColor(hdc)),
               x, y, options, rect != nullptr ? 1 : 0, escaped);
    }
    return g_realExtTextOutW != nullptr
               ? g_realExtTextOutW(hdc, x, y, options, rect, text, count, dx)
               : FALSE;
}

HFONT WINAPI HookedCreateFontIndirectW(const LOGFONTW* font) {
    ++g_counts.font;
    if (font != nullptr) {
        char face[64]{};
        JsonEscape(Utf8(font->lfFaceName, -1), face, sizeof(face));
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdi.create_font\",\"font\":\"%s\",\"height\":%ld,"
               "\"width\":%ld,\"weight\":%ld,\"italic\":%u,\"charset\":%u,"
               "\"outPrecision\":%u,\"quality\":%u,\"pitch\":%u}",
               g_frame, NowSeconds(), SR_CALLER, face, font->lfHeight,
               font->lfWidth, font->lfWeight, font->lfItalic, font->lfCharSet,
               font->lfOutPrecision, font->lfQuality, font->lfPitchAndFamily);
    }
    return g_realCreateFontIndirectW != nullptr ? g_realCreateFontIndirectW(font)
                                                : nullptr;
}

HFONT WINAPI HookedCreateFontIndirectA(const LOGFONTA* font) {
    ++g_counts.font;
    if (font != nullptr) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"gdi.create_font_a\","
               "\"face\":\"%s\",\"height\":%ld,\"weight\":%ld,\"charset\":%u,"
               "\"quality\":%u}",
               g_frame, NowSeconds(), font->lfFaceName, font->lfHeight, font->lfWeight,
               font->lfCharSet, font->lfQuality);
    }
    return g_realCreateFontIndirectA != nullptr ? g_realCreateFontIndirectA(font)
                                                : nullptr;
}

DWORD WINAPI HookedGetGlyphOutlineW(HDC hdc, UINT character, UINT format,
                                     LPGLYPHMETRICS metrics, DWORD bufferSize,
                                     LPVOID buffer, const MAT2* transform) {
    const DWORD result =
        g_realGetGlyphOutlineW != nullptr
            ? g_realGetGlyphOutlineW(hdc, character, format, metrics, bufferSize, buffer,
                                     transform)
            : GDI_ERROR;
    if (g_glyphLogs < 300) {
        ++g_glyphLogs;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\",\"op\":\"gdi.glyph\","
               "\"ch\":\"U+%04X\",\"format\":%u,\"buf\":%lu,\"ret\":%lu,"
               "\"bb\":\"%ux%u\",\"origin\":\"%d,%d\",\"inc\":\"%d,%d\"}",
               g_frame, NowSeconds(), SR_CALLER, character, format, bufferSize,
               static_cast<unsigned long>(result),
               metrics != nullptr ? metrics->gmBlackBoxX : 0,
               metrics != nullptr ? metrics->gmBlackBoxY : 0,
               metrics != nullptr ? metrics->gmptGlyphOrigin.x : 0,
               metrics != nullptr ? metrics->gmptGlyphOrigin.y : 0,
               metrics != nullptr ? metrics->gmCellIncX : 0,
               metrics != nullptr ? metrics->gmCellIncY : 0);
    }
    return result;
}

BOOL WINAPI HookedTextOutW(HDC hdc, int x, int y, LPCWSTR text, int count) {
    const BOOL result =
        g_realTextOutW != nullptr ? g_realTextOutW(hdc, x, y, text, count) : FALSE;
    if (g_textOutLogs < 300) {
        ++g_textOutLogs;
        LOGFONTW font{};
        HFONT handle = static_cast<HFONT>(GetCurrentObject(hdc, OBJ_FONT));
        if (handle != nullptr) {
            GetObjectW(handle, sizeof(font), &font);
        }
        char face[64]{};
        JsonEscape(Utf8(font.lfFaceName, -1), face, sizeof(face));
        char escaped[512]{};
        JsonEscape(Utf8(text, count < 0 ? -1 : count), escaped, sizeof(escaped));
        SIZE windowExtent{};
        SIZE viewportExtent{};
        GetWindowExtEx(hdc, &windowExtent);
        GetViewportExtEx(hdc, &viewportExtent);
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\",\"op\":\"gdi.textout\","
               "\"font\":\"%s\",\"height\":%ld,\"weight\":%ld,\"charset\":%u,"
               "\"quality\":%u,\"color\":\"%s\",\"x\":%d,\"y\":%d,\"text\":\"%s\","
               "\"dc\":\"%dx%d\",\"map\":%d,\"win\":\"%ldx%ld\",\"view\":\"%ldx%ld\","
               "\"bk\":%d,\"align\":%u}",
               g_frame, NowSeconds(), SR_CALLER, face, font.lfHeight, font.lfWeight,
               font.lfCharSet, font.lfQuality, HexColor(GetTextColor(hdc)), x, y,
               escaped, GetDeviceCaps(hdc, HORZRES), GetDeviceCaps(hdc, VERTRES),
               GetMapMode(hdc), windowExtent.cx, windowExtent.cy, viewportExtent.cx,
               viewportExtent.cy, GetBkMode(hdc), GetTextAlign(hdc));
    }
    return result;
}

BOOL WINAPI HookedTextOutA(HDC hdc, int x, int y, LPCSTR text, int count) {
    const BOOL result =
        g_realTextOutA != nullptr ? g_realTextOutA(hdc, x, y, text, count) : FALSE;
    if (g_textOutLogs < 300) {
        ++g_textOutLogs;
        LOGFONTA font{};
        HFONT handle = static_cast<HFONT>(GetCurrentObject(hdc, OBJ_FONT));
        if (handle != nullptr) {
            GetObjectA(handle, sizeof(font), &font);
        }
        char face[64]{};
        JsonEscape(font.lfFaceName, face, sizeof(face));
        char escaped[512]{};
        const std::string raw =
            text != nullptr ? std::string(text, count < 0 ? std::strlen(text)
                                                          : static_cast<size_t>(count))
                            : std::string();
        JsonEscape(raw, escaped, sizeof(escaped));
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\",\"op\":\"gdi.textout_a\","
               "\"font\":\"%s\",\"height\":%ld,\"weight\":%ld,\"charset\":%u,"
               "\"quality\":%u,\"color\":\"%s\",\"x\":%d,\"y\":%d,\"text\":\"%s\"}",
               g_frame, NowSeconds(), SR_CALLER, face, font.lfHeight, font.lfWeight,
               font.lfCharSet, font.lfQuality, HexColor(GetTextColor(hdc)), x, y,
               escaped);
    }
    return result;
}

// ---------------------------------------------------------------------------
// GDI+ flat API (no gdiplus headers; calling convention is __stdcall on x86)
// ---------------------------------------------------------------------------

using PFN_GdipCreateBitmapFromStream = int(WINAPI*)(void*, void**);
using PFN_GdipCreateBitmapFromScan0 = int(WINAPI*)(int, int, int, int, BYTE*, void**);
using PFN_GdipCreateBitmapFromHBITMAP = int(WINAPI*)(HBITMAP, HPALETTE, void**);
using PFN_GdipCreateFromHDC = int(WINAPI*)(HDC, void**);
using PFN_GdipDrawImageRectI = int(WINAPI*)(void*, void*, int, int, int, int);
using PFN_GdipSetInterpolationMode = int(WINAPI*)(void*, int);

PFN_GdipCreateBitmapFromStream g_realGdipCreateBitmapFromStream = nullptr;
PFN_GdipCreateBitmapFromScan0 g_realGdipCreateBitmapFromScan0 = nullptr;
PFN_GdipCreateBitmapFromHBITMAP g_realGdipCreateBitmapFromHBITMAP = nullptr;
PFN_GdipCreateFromHDC g_realGdipCreateFromHDC = nullptr;
PFN_GdipDrawImageRectI g_realGdipDrawImageRectI = nullptr;
PFN_GdipSetInterpolationMode g_realGdipSetInterpolationMode = nullptr;

using PFN_GdipGetImageDimension = int(WINAPI*)(void*, UINT*, UINT*);
PFN_GdipGetImageDimension g_gdipGetImageDimension = nullptr;

struct ImageInfo {
    UINT width = 0;
    UINT height = 0;
};

std::map<void*, ImageInfo> g_images;
int g_nextImageId = 1;

void RememberImage(void* image) {
    if (image == nullptr) {
        return;
    }
    ImageInfo info;
    if (g_gdipGetImageDimension != nullptr) {
        g_gdipGetImageDimension(image, &info.width, &info.height);
    }
    g_images[image] = info;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"gdiplus.image\",\"id\":%d,\"w\":%u,\"h\":%u}",
           g_frame, NowSeconds(), SR_CALLER, g_nextImageId++, info.width,
           info.height);
}

int WINAPI HookedGdipCreateBitmapFromStream(void* stream, void** image) {
    const int status = g_realGdipCreateBitmapFromStream != nullptr
                           ? g_realGdipCreateBitmapFromStream(stream, image)
                           : -1;
    if (status == 0 && image != nullptr) {
        RememberImage(*image);
    }
    return status;
}

int WINAPI HookedGdipCreateBitmapFromScan0(int w, int h, int stride, int format,
                                           BYTE* scan0, void** image) {
    const int status = g_realGdipCreateBitmapFromScan0 != nullptr
                           ? g_realGdipCreateBitmapFromScan0(w, h, stride, format, scan0,
                                                             image)
                           : -1;
    if (status == 0 && image != nullptr) {
        RememberImage(*image);
    }
    return status;
}

int WINAPI HookedGdipCreateBitmapFromHBITMAP(HBITMAP bitmap, HPALETTE palette, void** image) {
    const int status = g_realGdipCreateBitmapFromHBITMAP != nullptr
                           ? g_realGdipCreateBitmapFromHBITMAP(bitmap, palette, image)
                           : -1;
    if (status == 0 && image != nullptr) {
        RememberImage(*image);
    }
    return status;
}

int WINAPI HookedGdipCreateFromHDC(HDC hdc, void** graphics) {
    return g_realGdipCreateFromHDC != nullptr ? g_realGdipCreateFromHDC(hdc, graphics)
                                              : -1;
}

int WINAPI HookedGdipDrawImageRectI(void* graphics, void* image, int x, int y, int w,
                                    int h) {
    ++g_counts.gdipDraw;
    if (g_counts.gdipDraw <= 24 || g_verbose) {
        const auto it = g_images.find(image);
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"gdiplus.draw\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,"
               "\"imgW\":%u,\"imgH\":%u}",
               g_frame, NowSeconds(), SR_CALLER, x, y, w, h,
               it != g_images.end() ? it->second.width : 0,
               it != g_images.end() ? it->second.height : 0);
    }
    return g_realGdipDrawImageRectI != nullptr
               ? g_realGdipDrawImageRectI(graphics, image, x, y, w, h)
               : -1;
}

int WINAPI HookedGdipSetInterpolationMode(void* graphics, int mode) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"gdiplus.interp\",\"mode\":%d,\"name\":\"%s\"}",
           g_frame, NowSeconds(), SR_CALLER, mode, InterpModeName(mode));
    return g_realGdipSetInterpolationMode != nullptr
               ? g_realGdipSetInterpolationMode(graphics, mode)
               : -1;
}

// ---------------------------------------------------------------------------
// DirectSound
// ---------------------------------------------------------------------------

using PFN_DirectSoundCreate8 = HRESULT(WINAPI*)(const GUID*, IDirectSound8**, IUnknown*);
using PFN_CreateSoundBuffer = HRESULT(STDMETHODCALLTYPE*)(IDirectSound8*,
                                                          const DSBUFFERDESC*,
                                                          IDirectSoundBuffer**, IUnknown*);
using PFN_BufferGetCurrentPosition = HRESULT(STDMETHODCALLTYPE*)(IDirectSoundBuffer*, DWORD*,
                                                                 DWORD*);
using PFN_BufferPlay = HRESULT(STDMETHODCALLTYPE*)(IDirectSoundBuffer*, DWORD, DWORD, DWORD);
using PFN_BufferStop = HRESULT(STDMETHODCALLTYPE*)(IDirectSoundBuffer*);
using PFN_BufferSetFrequency = HRESULT(STDMETHODCALLTYPE*)(IDirectSoundBuffer*, DWORD);
using PFN_BufferSetPosition = HRESULT(STDMETHODCALLTYPE*)(IDirectSoundBuffer*, DWORD);
using PFN_BufferRelease = ULONG(STDMETHODCALLTYPE*)(IDirectSoundBuffer*);

PFN_DirectSoundCreate8 g_realDirectSoundCreate8 = nullptr;
PFN_CreateSoundBuffer g_realCreateSoundBuffer = nullptr;
PFN_BufferGetCurrentPosition g_realBufferGetCurrentPosition = nullptr;
PFN_BufferPlay g_realBufferPlay = nullptr;
PFN_BufferStop g_realBufferStop = nullptr;
PFN_BufferSetFrequency g_realBufferSetFrequency = nullptr;
PFN_BufferSetPosition g_realBufferSetPosition = nullptr;
PFN_BufferRelease g_realBufferRelease = nullptr;

struct BufferInfo {
    int id = 0;
    IDirectSoundBuffer* buffer = nullptr;
    DWORD bytes = 0;
    WAVEFORMATEX format{};
    bool primary = false;
    PFN_BufferGetCurrentPosition realGetPos = nullptr;
};

std::vector<BufferInfo> g_buffers;
int g_nextBufferId = 1;
int g_dsoundPosLogs = 0;

HRESULT STDMETHODCALLTYPE HookedBufferGetCurrentPosition(IDirectSoundBuffer* self,
                                                         DWORD* play, DWORD* write) {
    BufferInfo* hit = nullptr;
    for (auto& info : g_buffers) {
        if (info.buffer == self) {
            hit = &info;
            break;
        }
    }
    const PFN_BufferGetCurrentPosition real =
        hit != nullptr && hit->realGetPos != nullptr
            ? hit->realGetPos
            : g_realBufferGetCurrentPosition;
    const HRESULT hr =
        real != nullptr ? real(self, play, write) : E_FAIL;
    if (SUCCEEDED(hr) && g_clockWatch && g_dsoundPosLogs < 4000) {
        ++g_dsoundPosLogs;
        const int id = hit != nullptr ? hit->id : -1;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,\"caller\":\"%s\","
               "\"op\":\"dsound.pos\",\"id\":%d,\"play\":%lu,\"write\":%lu}",
               g_frame, NowSeconds(),
               static_cast<unsigned long long>(GetTickCount64()), SR_CALLER, id,
               play != nullptr ? *play : 0, write != nullptr ? *write : 0);
    }
    return hr;
}

ULONG STDMETHODCALLTYPE HookedBufferRelease(IDirectSoundBuffer* self) {
    for (auto it = g_buffers.begin(); it != g_buffers.end(); ++it) {
        if (it->buffer == self) {
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"dsound.release\",\"id\":%d}",
                   g_frame, NowSeconds(), it->id);
            g_buffers.erase(it);
            break;
        }
    }
    return g_realBufferRelease != nullptr ? g_realBufferRelease(self) : 0;
}

HRESULT STDMETHODCALLTYPE HookedBufferPlay(IDirectSoundBuffer* self, DWORD priority,
                                            DWORD flags, DWORD event) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"dsound.play\",\"flags\":%lu}", g_frame,
           NowSeconds(), flags);
    if (g_tickWatch) {
        g_tickArmed = true;
        RearmTickWatch();
    }
    return g_realBufferPlay != nullptr ? g_realBufferPlay(self, priority, flags, event)
                                       : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedBufferSetCurrentPosition(IDirectSoundBuffer* self,
                                                          DWORD position) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"dsound.seek\",\"pos\":%lu}", g_frame,
           NowSeconds(), position);
    return g_realBufferSetPosition != nullptr ? g_realBufferSetPosition(self, position)
                                              : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedBufferSetFrequency(IDirectSoundBuffer* self,
                                                    DWORD frequency) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"dsound.frequency\",\"hz\":%lu}", g_frame,
           NowSeconds(), frequency);
    return g_realBufferSetFrequency != nullptr ? g_realBufferSetFrequency(self, frequency)
                                               : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedBufferStop(IDirectSoundBuffer* self) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"dsound.stop\"}", g_frame, NowSeconds());
    return g_realBufferStop != nullptr ? g_realBufferStop(self) : E_FAIL;
}

void PatchBuffer(IDirectSoundBuffer* buffer, BufferInfo& info) {
    if (buffer == nullptr) {
        return;
    }
    void** original = *reinterpret_cast<void***>(buffer);
    constexpr int kSlots = 24;
    auto* copy = new void*[kSlots];
    std::memcpy(copy, original, sizeof(void*) * kSlots);
    if (g_realBufferRelease == nullptr) {
        g_realBufferRelease = reinterpret_cast<PFN_BufferRelease>(copy[2]);
    }
    if (g_dsoundGetPos) {
        info.realGetPos =
            reinterpret_cast<PFN_BufferGetCurrentPosition>(copy[4]);
        if (g_realBufferGetCurrentPosition == nullptr) {
            g_realBufferGetCurrentPosition = info.realGetPos;
        }
        copy[4] = reinterpret_cast<void*>(&HookedBufferGetCurrentPosition);
    }
    g_realBufferPlay = reinterpret_cast<PFN_BufferPlay>(copy[12]);
    g_realBufferSetPosition = reinterpret_cast<PFN_BufferSetPosition>(copy[13]);
    g_realBufferSetFrequency = reinterpret_cast<PFN_BufferSetFrequency>(copy[17]);
    g_realBufferStop = reinterpret_cast<PFN_BufferStop>(copy[18]);

    copy[2] = reinterpret_cast<void*>(&HookedBufferRelease);
    copy[12] = reinterpret_cast<void*>(&HookedBufferPlay);
    copy[13] = reinterpret_cast<void*>(&HookedBufferSetCurrentPosition);
    copy[17] = reinterpret_cast<void*>(&HookedBufferSetFrequency);
    copy[18] = reinterpret_cast<void*>(&HookedBufferStop);
    *reinterpret_cast<void***>(buffer) = copy;
}

HRESULT STDMETHODCALLTYPE HookedCreateSoundBuffer(IDirectSound8* self,
                                                  const DSBUFFERDESC* desc,
                                                  IDirectSoundBuffer** out,
                                                  IUnknown* outer) {
    const HRESULT hr = g_realCreateSoundBuffer != nullptr
                           ? g_realCreateSoundBuffer(self, desc, out, outer)
                           : E_FAIL;
    if (SUCCEEDED(hr) && out != nullptr && *out != nullptr) {
        BufferInfo info;
        info.id = g_nextBufferId++;
        info.buffer = *out;
        info.bytes = desc != nullptr ? desc->dwBufferBytes : 0;
        if (desc != nullptr && desc->lpwfxFormat != nullptr) {
            info.format = *desc->lpwfxFormat;
        } else {
            info.primary = true;
        }
        g_buffers.push_back(info);
        PatchBuffer(*out, g_buffers.back());
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"dsound.buffer\",\"id\":%d,\"bytes\":%lu,\"primary\":%d,"
               "\"channels\":%u,\"rate\":%lu,\"bits\":%u,\"block\":%u}",
               g_frame, NowSeconds(), SR_CALLER, info.id, info.bytes,
               info.primary ? 1 : 0, info.format.nChannels, info.format.nSamplesPerSec,
               info.format.wBitsPerSample, info.format.nBlockAlign);
    }
    return hr;
}

void PatchDirectSound(IDirectSound8* dsound) {
    if (dsound == nullptr) {
        return;
    }
    void** original = *reinterpret_cast<void***>(dsound);
    constexpr int kSlots = 16;
    auto* copy = new void*[kSlots];
    std::memcpy(copy, original, sizeof(void*) * kSlots);
    g_realCreateSoundBuffer = reinterpret_cast<PFN_CreateSoundBuffer>(copy[3]);
    copy[3] = reinterpret_cast<void*>(&HookedCreateSoundBuffer);
    *reinterpret_cast<void***>(dsound) = copy;
}

HRESULT WINAPI HookedDirectSoundCreate8(const GUID* device, IDirectSound8** out,
                                        IUnknown* outer) {
    const HRESULT hr =
        g_realDirectSoundCreate8 != nullptr
            ? g_realDirectSoundCreate8(device, out, outer)
            : E_FAIL;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"dsound.create\",\"hr\":0x%08lX}",
           g_frame, NowSeconds(), SR_CALLER,
           static_cast<unsigned long>(hr));
    if (SUCCEEDED(hr) && out != nullptr && *out != nullptr && g_dsoundHook) {
        PatchDirectSound(*out);
    }
    return hr;
}

void SampleClockAtPresent() {
    if (!g_clockWatch) {
        return;
    }
    static int clockLogs = 0;
    if (clockLogs >= 40000) {
        return;
    }

    DWORD now = 0;
    DWORD lo = 0;
    DWORD stream = 0;
    DWORD streamPos = 0xFFFFFFFFu;
    if (g_musicUnit != 0) {
        SafeDword(g_musicUnit + 0x1B30, now);
        SafeDword(g_musicUnit + 0x1B38, lo);
        // SR.exe 0x4518A7: [TMusicUnit+0x1B2C] is the audio stream object and
        // vtable slot 6 (byte offset 0x18) returns its position in bytes.
        if (SafeDword(g_musicUnit + 0x1B2C, stream) && stream != 0) {
            DWORD vtbl = 0;
            if (SafeDword(stream, vtbl) && vtbl != 0) {
                DWORD fn = 0;
                if (SafeDword(vtbl + 0x18, fn) && fn != 0) {
                    streamPos = reinterpret_cast<DWORD(__thiscall*)(void*)>(fn)(
                        reinterpret_cast<void*>(stream));
                }
            }
        }
    }

    DWORD play = 0;
    DWORD write = 0;
    int playId = -1;
    for (const auto& info : g_buffers) {
        if (info.primary || info.bytes < 100000) {
            continue;
        }
        const bool candidate = info.bytes == 192000 || info.bytes >= 600000;
        if (!candidate || g_realBufferGetCurrentPosition == nullptr) {
            continue;
        }
        if (SUCCEEDED(g_realBufferGetCurrentPosition(info.buffer, &play, &write))) {
            playId = info.id;
            break;
        }
    }

    ++clockLogs;
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,\"op\":\"clock.sample\","
           "\"mu\":%lu,\"now\":%ld,\"lo\":%ld,\"stream\":%lu,\"streamPos\":%ld,"
           "\"id\":%d,\"play\":%lu,\"write\":%lu}",
           g_frame, NowSeconds(), static_cast<unsigned long long>(GetTickCount64()),
           static_cast<unsigned long>(g_musicUnit), static_cast<long>(now),
           static_cast<long>(lo), static_cast<unsigned long>(stream),
           static_cast<long>(streamPos), playId, play, write);
}

// ---------------------------------------------------------------------------
// WinMM
// ---------------------------------------------------------------------------

using PFN_TimeSetEvent = UINT(WINAPI*)(UINT, UINT, void*, DWORD_PTR, UINT);
using PFN_TimeBeginPeriod = UINT(WINAPI*)(UINT);

PFN_TimeSetEvent g_realTimeSetEvent = nullptr;
PFN_TimeBeginPeriod g_realTimeBeginPeriod = nullptr;

UINT WINAPI HookedTimeSetEvent(UINT delay, UINT resolution, void* callback,
                                   DWORD_PTR user, UINT event) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
           "\"op\":\"winmm.timer\",\"delay\":%u,\"resolution\":%u,\"event\":0x%X,"
           "\"callback\":\"%p\",\"cbRva\":\"0x%lX\"}",
           g_frame, NowSeconds(), SR_CALLER, delay, resolution, event, callback,
           callback != nullptr && g_moduleBase != 0
               ? static_cast<unsigned long>(
                     reinterpret_cast<uintptr_t>(callback) - g_moduleBase)
               : 0ul);
    return g_realTimeSetEvent != nullptr
               ? g_realTimeSetEvent(delay, resolution, callback, user, event)
               : 0;
}

UINT WINAPI HookedTimeBeginPeriod(UINT period) {
    LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"winmm.period\",\"ms\":%u}", g_frame,
           NowSeconds(), period);
    return g_realTimeBeginPeriod != nullptr ? g_realTimeBeginPeriod(period) : 0;
}

using PFN_TimeGetTime = DWORD(WINAPI*)();
PFN_TimeGetTime g_realTimeGetTime = nullptr;
int g_timeGetTimeLogs = 0;

DWORD WINAPI HookedTimeGetTime() {
    const DWORD value = g_realTimeGetTime != nullptr ? g_realTimeGetTime() : 0;
    if (g_clockWatch && g_timeGetTimeLogs < 4000) {
        ++g_timeGetTimeLogs;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\","
               "\"op\":\"winmm.timegettime\",\"value\":%lu}",
               g_frame, NowSeconds(), SR_CALLER, value);
    }
    return value;
}

// ---------------------------------------------------------------------------
// DirectInput8 (input event timing)
// ---------------------------------------------------------------------------

using PFN_DirectInput8Create = HRESULT(WINAPI*)(HINSTANCE, DWORD, const GUID&, void**,
                                               IUnknown*);
using PFN_DICreateDevice = HRESULT(STDMETHODCALLTYPE*)(void*, const GUID&, void**,
                                                      IUnknown*);
using PFN_DIGetDeviceState = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*);
using PFN_DIGetDeviceData = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, DIDEVICEOBJECTDATA*,
                                                       DWORD*, DWORD);
using PFN_DIPoll = HRESULT(STDMETHODCALLTYPE*)(void*);

PFN_DirectInput8Create g_realDirectInput8Create = nullptr;
PFN_DICreateDevice g_realDICreateDevice = nullptr;
PFN_DIGetDeviceState g_realDIGetDeviceState = nullptr;
PFN_DIGetDeviceData g_realDIGetDeviceData = nullptr;
PFN_DIPoll g_realDIPoll = nullptr;
bool g_dinputTrace = false;

std::set<void*> g_diDetouredTargets;
std::map<void*, std::array<unsigned char, 256>> g_lastKeyState;
int g_dinputEventLogs = 0;

// The MSVC x86 entry sequence for these DirectInput methods is the hotpatch
// prologue 8B FF 55 8B EC (mov edi,edi; push ebp; mov ebp,esp), exactly five
// bytes. Replacing the object vtable is not safe: CreateDevice then returns
// E_INVALIDARG. Patch the function entry instead and keep the object intact.
void* InstallFiveByteDetour(void* target, void* hook, const char* tag) {
    if (target == nullptr || hook == nullptr || g_diDetouredTargets.count(target) != 0) {
        return nullptr;
    }
    const auto* bytes = static_cast<const uint8_t*>(target);
    if (bytes[0] != 0x8B || bytes[1] != 0xFF || bytes[2] != 0x55 ||
        bytes[3] != 0x8B || bytes[4] != 0xEC) {
        LogRaw("{\"frame\":%d,\"op\":\"dinput.detour_skip\",\"target\":\"%p\","
               "\"tag\":\"%s\",\"bytes\":\"%02X %02X %02X %02X %02X\"}",
               g_frame, target, tag, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);
        return nullptr;
    }
    auto* trampoline = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline == nullptr) {
        LogRaw("{\"frame\":%d,\"op\":\"dinput.detour_alloc_fail\",\"tag\":\"%s\"}",
               g_frame, tag);
        return nullptr;
    }
    std::memcpy(trampoline, bytes, 5);
    trampoline[5] = 0xE9;
    const auto back = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(target) + 5 -
        (reinterpret_cast<uintptr_t>(trampoline) + 10));
    std::memcpy(trampoline + 6, &back, sizeof(back));

    DWORD oldProtect = 0;
    if (!VirtualProtect(target, 5, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        LogRaw("{\"frame\":%d,\"op\":\"dinput.detour_protect_fail\",\"tag\":\"%s\"}",
               g_frame, tag);
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return nullptr;
    }
    uint8_t patch[5]{};
    patch[0] = 0xE9;
    const auto rel = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(hook) - (reinterpret_cast<uintptr_t>(target) + 5));
    std::memcpy(patch + 1, &rel, sizeof(rel));
    std::memcpy(target, patch, sizeof(patch));
    VirtualProtect(target, 5, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), target, 5);
    g_diDetouredTargets.insert(target);
    LogRaw("{\"frame\":%d,\"op\":\"dinput.detour\",\"target\":\"%p\","
           "\"trampoline\":\"%p\",\"tag\":\"%s\"}",
           g_frame, target, trampoline, tag);
    return trampoline;
}

HRESULT STDMETHODCALLTYPE HookedDIGetDeviceState(void* self, DWORD size, void* data) {
    if (g_fixture && g_fixtureActive && self == g_fixtureKeyboardDevice &&
        data != nullptr) {
        std::memset(data, 0, size);
        const DWORD n = size < 256 ? size : 256;
        std::memcpy(data, g_fixtureKeys.data(), n);
        return DI_OK;
    }
    const HRESULT hr = g_realDIGetDeviceState != nullptr
                           ? g_realDIGetDeviceState(self, size, data)
                           : E_FAIL;
    if (SUCCEEDED(hr) && g_dinputTrace && data != nullptr && size >= 256 &&
        g_dinputEventLogs < 20000) {
        auto& last = g_lastKeyState[self];
        const auto* keys = static_cast<const unsigned char*>(data);
        int first = -1;
        int count = 0;
        for (int i = 0; i < 256; ++i) {
            if ((keys[i] & 0x80) != 0 && (last[i] & 0x80) == 0) {
                if (first < 0) {
                    first = i;
                }
                ++count;
            }
        }
        std::memcpy(last.data(), keys, 256);
        if (count > 0) {
            ++g_dinputEventLogs;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,"
                   "\"op\":\"dinput.state\",\"code\":%d,\"count\":%d}",
                   g_frame, NowSeconds(),
                   static_cast<unsigned long long>(GetTickCount64()), first, count);
        }
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookedDIGetDeviceData(void* self, DWORD size,
                                                DIDEVICEOBJECTDATA* data, DWORD* count,
                                                DWORD flags) {
    if (g_fixture && g_fixtureActive && self == g_fixtureKeyboardDevice &&
        data != nullptr && count != nullptr) {
        const DWORD capacity = *count;
        if (capacity == 0) {
            *count = 0;
            return DI_OK;
        }
        if (g_fixtureInputServed) {
            *count = 0;
            return DI_OK;
        }
        DWORD filled = 0;
        for (const auto& input : g_fixtureInputs) {
            if (input.update != g_fixtureIndex) {
                continue;
            }
            if (filled >= capacity) {
                break;
            }
            data[filled].dwOfs = input.dik;
            data[filled].dwData = input.value;
            data[filled].dwTimeStamp = static_cast<DWORD>(g_fixtureIndex * 16u);
            data[filled].dwSequence = ++g_fixtureSequence;
            ++filled;
        }
        *count = filled;
        g_fixtureInputServed = true;
        if (filled > 0) {
            LogRaw("{\"frame\":%d,\"op\":\"fixture.input\",\"index\":%lu,\"count\":%lu}",
                   g_frame, static_cast<unsigned long>(g_fixtureIndex),
                   static_cast<unsigned long>(filled));
        }
        return DI_OK;
    }
    const HRESULT hr = g_realDIGetDeviceData != nullptr
                           ? g_realDIGetDeviceData(self, size, data, count, flags)
                           : E_FAIL;
    if (SUCCEEDED(hr) && g_dinputTrace && data != nullptr && count != nullptr) {
        const DWORD n = (std::min)(*count, static_cast<DWORD>(64));
        for (DWORD i = 0; i < n && g_dinputEventLogs < 20000; ++i) {
            ++g_dinputEventLogs;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"tms\":%llu,"
                   "\"op\":\"dinput.event\",\"ofs\":%lu,\"value\":%lu,"
                   "\"stamp\":%lu,\"seq\":%lu}",
                   g_frame, NowSeconds(),
                   static_cast<unsigned long long>(GetTickCount64()), data[i].dwOfs,
                   data[i].dwData, data[i].dwTimeStamp, data[i].dwSequence);
        }
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookedDIPoll(void* self) {
    return g_realDIPoll != nullptr ? g_realDIPoll(self) : E_FAIL;
}

HRESULT STDMETHODCALLTYPE HookedDICreateDevice(void* self, const GUID& rguid,
                                               void** out, IUnknown* outer) {
    const HRESULT hr = g_realDICreateDevice != nullptr
                           ? g_realDICreateDevice(self, rguid, out, outer)
                           : E_FAIL;
    if (SUCCEEDED(hr) && out != nullptr && *out != nullptr &&
        (g_dinputTrace || g_fixture)) {
        if (g_fixture && rguid.Data1 == 0x6F1D2B61u) {
            g_fixtureKeyboardDevice = *out;
        }
        void** deviceVtable = *reinterpret_cast<void***>(*out);
        if (g_realDIGetDeviceState == nullptr) {
            g_realDIGetDeviceState = reinterpret_cast<PFN_DIGetDeviceState>(
                InstallFiveByteDetour(deviceVtable[9],
                                      reinterpret_cast<void*>(&HookedDIGetDeviceState),
                                      "GetDeviceState"));
        }
        if (g_realDIGetDeviceData == nullptr) {
            g_realDIGetDeviceData = reinterpret_cast<PFN_DIGetDeviceData>(
                InstallFiveByteDetour(deviceVtable[10],
                                      reinterpret_cast<void*>(&HookedDIGetDeviceData),
                                      "GetDeviceData"));
        }
        if (g_realDIPoll == nullptr) {
            g_realDIPoll = reinterpret_cast<PFN_DIPoll>(
                InstallFiveByteDetour(deviceVtable[25],
                                      reinterpret_cast<void*>(&HookedDIPoll), "Poll"));
        }
        LogRaw("{\"frame\":%d,\"op\":\"dinput.device\",\"hr\":\"0x%08lX\","
               "\"guid1\":\"%08lX\",\"dev\":\"%p\"}",
               g_frame, static_cast<unsigned long>(hr),
               static_cast<unsigned long>(rguid.Data1),
               reinterpret_cast<void*>(*out));
    }
    return hr;
}

HRESULT WINAPI HookedDirectInput8Create(HINSTANCE hinst, DWORD version, const GUID& iid,
                                        void** out, IUnknown* outer) {
    const HRESULT hr = g_realDirectInput8Create != nullptr
                           ? g_realDirectInput8Create(hinst, version, iid, out, outer)
                           : E_FAIL;
    if (SUCCEEDED(hr) && out != nullptr && *out != nullptr &&
        (g_dinputTrace || g_fixture) &&
        g_realDICreateDevice == nullptr) {
        void** vtable = *reinterpret_cast<void***>(*out);
        g_realDICreateDevice = reinterpret_cast<PFN_DICreateDevice>(
            InstallFiveByteDetour(vtable[3], reinterpret_cast<void*>(&HookedDICreateDevice),
                                  "CreateDevice"));
        LogRaw("{\"frame\":%d,\"op\":\"dinput.trace\",\"version\":\"0x%08lX\","
               "\"obj\":\"%p\",\"create\":\"%p\"}",
               g_frame, static_cast<unsigned long>(version),
               reinterpret_cast<void*>(*out),
               reinterpret_cast<void*>(g_realDICreateDevice));
    }
    return hr;
}

// ---------------------------------------------------------------------------
// Hook table / startup
// ---------------------------------------------------------------------------

IatHook g_hooks[] = {
    {"d3d9.dll", "Direct3DCreate9", 0, reinterpret_cast<void*>(&HookedDirect3DCreate9),
     reinterpret_cast<void**>(&g_realCreate9), false},
    {"d3d9.dll", "Direct3DCreate9Ex", 0,
     reinterpret_cast<void*>(&HookedDirect3DCreate9Ex),
     reinterpret_cast<void**>(&g_realCreate9Ex), false},
    {"gdi32.dll", "CreateDIBSection", 0,
     reinterpret_cast<void*>(&HookedCreateDIBSection),
     reinterpret_cast<void**>(&g_realCreateDIBSection), false},
    {"gdi32.dll", "CreateCompatibleBitmap", 0,
     reinterpret_cast<void*>(&HookedCreateCompatibleBitmap),
     reinterpret_cast<void**>(&g_realCreateCompatibleBitmap), false},
    {"gdi32.dll", "CreateBitmap", 0,
     reinterpret_cast<void*>(&HookedCreateBitmap),
     reinterpret_cast<void**>(&g_realCreateBitmap), false},
    {"gdi32.dll", "CreateCompatibleDC", 0,
     reinterpret_cast<void*>(&HookedCreateCompatibleDC),
     reinterpret_cast<void**>(&g_realCreateCompatibleDC), false},
    {"gdi32.dll", "CreateDCW", 0, reinterpret_cast<void*>(&HookedCreateDCW),
     reinterpret_cast<void**>(&g_realCreateDCW), false},
    {"user32.dll", "GetDC", 0, reinterpret_cast<void*>(&HookedGetDC),
     reinterpret_cast<void**>(&g_realGetDC), false},
    {"gdi32.dll", "BitBlt", 0, reinterpret_cast<void*>(&HookedBitBlt),
     reinterpret_cast<void**>(&g_realBitBlt), false},
    {"gdi32.dll", "StretchBlt", 0, reinterpret_cast<void*>(&HookedStretchBlt),
     reinterpret_cast<void**>(&g_realStretchBlt), false},
    {"gdi32.dll", "ExtTextOutW", 0, reinterpret_cast<void*>(&HookedExtTextOutW),
     reinterpret_cast<void**>(&g_realExtTextOutW), false},
    {"gdi32.dll", "CreateFontIndirectW", 0,
     reinterpret_cast<void*>(&HookedCreateFontIndirectW),
     reinterpret_cast<void**>(&g_realCreateFontIndirectW), false},
    {"gdi32.dll", "CreateFontIndirectA", 0,
     reinterpret_cast<void*>(&HookedCreateFontIndirectA),
     reinterpret_cast<void**>(&g_realCreateFontIndirectA), false},
    {"gdi32.dll", "GetGlyphOutlineW", 0,
     reinterpret_cast<void*>(&HookedGetGlyphOutlineW),
     reinterpret_cast<void**>(&g_realGetGlyphOutlineW), false},
    {"gdi32.dll", "TextOutW", 0, reinterpret_cast<void*>(&HookedTextOutW),
     reinterpret_cast<void**>(&g_realTextOutW), false},
    {"gdi32.dll", "TextOutA", 0, reinterpret_cast<void*>(&HookedTextOutA),
     reinterpret_cast<void**>(&g_realTextOutA), false},
    {"msimg32.dll", "AlphaBlend", 0, reinterpret_cast<void*>(&HookedAlphaBlend),
     reinterpret_cast<void**>(&g_realAlphaBlend), false},
    {"msimg32.dll", "TransparentBlt", 0,
     reinterpret_cast<void*>(&HookedTransparentBlt),
     reinterpret_cast<void**>(&g_realTransparentBlt), false},
    {"gdiplus.dll", "GdipCreateBitmapFromStream", 0,
     reinterpret_cast<void*>(&HookedGdipCreateBitmapFromStream),
     reinterpret_cast<void**>(&g_realGdipCreateBitmapFromStream), false},
    {"gdiplus.dll", "GdipCreateBitmapFromScan0", 0,
     reinterpret_cast<void*>(&HookedGdipCreateBitmapFromScan0),
     reinterpret_cast<void**>(&g_realGdipCreateBitmapFromScan0), false},
    {"gdiplus.dll", "GdipCreateBitmapFromHBITMAP", 0,
     reinterpret_cast<void*>(&HookedGdipCreateBitmapFromHBITMAP),
     reinterpret_cast<void**>(&g_realGdipCreateBitmapFromHBITMAP), false},
    {"gdiplus.dll", "GdipCreateFromHDC", 0,
     reinterpret_cast<void*>(&HookedGdipCreateFromHDC),
     reinterpret_cast<void**>(&g_realGdipCreateFromHDC), false},
    {"gdiplus.dll", "GdipDrawImageRectI", 0,
     reinterpret_cast<void*>(&HookedGdipDrawImageRectI),
     reinterpret_cast<void**>(&g_realGdipDrawImageRectI), false},
    {"gdiplus.dll", "GdipSetInterpolationMode", 0,
     reinterpret_cast<void*>(&HookedGdipSetInterpolationMode),
     reinterpret_cast<void**>(&g_realGdipSetInterpolationMode), false},
    {"dsound.dll", nullptr, 11, reinterpret_cast<void*>(&HookedDirectSoundCreate8),
     reinterpret_cast<void**>(&g_realDirectSoundCreate8), false},
    {"winmm.dll", "timeSetEvent", 0, reinterpret_cast<void*>(&HookedTimeSetEvent),
     reinterpret_cast<void**>(&g_realTimeSetEvent), false},
    {"winmm.dll", "timeBeginPeriod", 0,
     reinterpret_cast<void*>(&HookedTimeBeginPeriod),
     reinterpret_cast<void**>(&g_realTimeBeginPeriod), false},
    {"winmm.dll", "timeGetTime", 0, reinterpret_cast<void*>(&HookedTimeGetTime),
     reinterpret_cast<void**>(&g_realTimeGetTime), false},
    {"dinput8.dll", "DirectInput8Create", 0,
     reinterpret_cast<void*>(&HookedDirectInput8Create),
     reinterpret_cast<void**>(&g_realDirectInput8Create), false},
};

using PFN_Blit = void(__fastcall*)(void*, void*, int, int, int, int, int, int, int, int);
PFN_Blit g_realBlit = nullptr;

void __fastcall HookedBlit(void* self, void* /*edx*/, int a1, int a2, int a3, int a4,
                           int a5, int a6, int a7, int a8) {
    const auto* words = static_cast<const uint32_t*>(self);
    const uint32_t idx = words != nullptr ? words[8] : 0;       // +0x20
    const uint32_t special = words != nullptr ? words[10] : 0;  // +0x28
    void* dest =
        words != nullptr ? reinterpret_cast<void*>(words[12]) : nullptr;  // +0x30
    const uint32_t pitch = words != nullptr ? words[13] : 0;    // +0x34

    BlitRecord record;
    record.frame = g_frame;
    record.t = NowSeconds();
    record.caller = _ReturnAddress();
    record.self = self;
    record.a[0] = a1;
    record.a[1] = a2;
    record.a[2] = a3;
    record.a[3] = a4;
    record.a[4] = a5;
    record.a[5] = a6;
    record.a[6] = a7;
    record.a[7] = a8;
    record.idx = idx;
    record.special = special;
    record.dest = dest;
    record.pitch = pitch;

    const int width = a3;
    const int height = a4;
    const int dstY = a2;
    unsigned kind = 0;
    if (width == 32 && height == 32 && dest == g_scene.bits) {
        kind = 1;  // cursor
    } else if (height == 99 && width >= 18 && width <= 50 && dstY >= 450) {
        kind = 2;  // note
    } else if (width >= 320 && height >= 240 && !(width == 1280 && height == 720)) {
        kind = 3;  // background / character / scene setup (not the full-screen present)
    } else if (width >= 1000 && dstY >= 350 && dstY < 435 && height <= 60) {
        kind = 4;  // full-width lyrics strip (y=408, 1280x42)
    }
    record.kind = kind;
    if (g_fixture && g_fixtureActive && g_fixtureRenderTrace) {
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"render.blit\",\"fixture\":%lu,"
               "\"kind\":%u,\"caller\":\"%s\",\"self\":\"%p\","
               "\"a\":[%d,%d,%d,%d,%d,%d,%d,%d],\"idx\":%u,\"special\":%u,"
               "\"dest\":\"%p\",\"pitch\":%u}",
               g_frame, record.t, static_cast<unsigned long>(g_fixtureIndex), kind,
               ModuleTag(record.caller).c_str(), record.self,
               record.a[0], record.a[1], record.a[2], record.a[3],
               record.a[4], record.a[5], record.a[6], record.a[7],
               record.idx, record.special, record.dest, record.pitch);
    }
    g_blitRing.push_back(record);
    while (g_blitRing.size() > 14000) {
        g_blitRing.pop_front();
    }

    if (g_judgeWatch && !g_judgeArmed && kind == 2) {
        ArmJudgeWatch();
    }

    if (!g_blitTrace && (kind == 3 || kind == 4) && g_blitAutoDumps < 40 &&
        g_frame - g_blitLastAutoFrame > 30) {
        g_blitDumpRequest = true;
        g_blitDumpReason = kind == 3 ? "bg" : "text";
        ++g_blitAutoDumps;
        g_blitLastAutoFrame = g_frame;
    }

    if (width == 39 && height == 45 && a1 == 392 && dstY == 450 && a5 != 0 && a6 > 0 &&
        g_hitLampDumps < 4) {
        char path[MAX_PATH]{};
        if (g_fbDumpDir[0] != '\0') {
            std::snprintf(path, sizeof(path), "%s\\hitlamp_src_%06d_%d.raw",
                          g_fbDumpDir, g_frame, g_hitLampDumps);
        } else {
            std::snprintf(path, sizeof(path), "hitlamp_src_%06d_%d.raw", g_frame,
                          g_hitLampDumps);
        }
        FILE* file = std::fopen(path, "wb");
        if (file != nullptr) {
            std::fwrite(reinterpret_cast<const void*>(static_cast<uintptr_t>(a5)), 1,
                        static_cast<size_t>(a6) * static_cast<size_t>(a4), file);
            std::fclose(file);
            ++g_hitLampDumps;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"hitlamp.dump\",\"path\":\"%s\","
                   "\"w\":%d,\"h\":%d,\"pitch\":%d,\"src\":\"%p\",\"idx\":%u,"
                   "\"special\":%u,\"caller\":\"%s\"}",
                   g_frame, NowSeconds(), path, width, height, a6,
                   reinterpret_cast<void*>(static_cast<uintptr_t>(a5)), idx, special,
                   ModuleTag(reinterpret_cast<void*>(_ReturnAddress())).c_str());
        }
    }

    if (width == 126 && a1 == 261 && dstY >= 412 && dstY < 760 && g_clefLogs < 400) {
        ++g_clefLogs;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"clef.blit\","
               "\"a\":[%d,%d,%d,%d,%d,%d,%d,%d],\"idx\":%u,\"special\":%u,"
               "\"dest\":\"%p\",\"pitch\":%u,\"caller\":\"%s\"}",
               g_frame, NowSeconds(), a1, a2, a3, a4, a5, a6, a7, a8, idx, special,
               dest, pitch, ModuleTag(reinterpret_cast<void*>(_ReturnAddress())).c_str());
    }

    if (kind == 4 && width >= 1000 && dstY >= 350 && dstY < 435) {
        g_lyricFbDumpRequest = true;
    }
    if (kind == 4 && width >= 1000 && g_lyricMaskBits != nullptr &&
        g_lyricMaskDumps < 8) {
        char path[MAX_PATH]{};
        if (g_fbDumpDir[0] != '\0') {
            std::snprintf(path, sizeof(path), "%s\\lyric_mask_%06d.raw", g_fbDumpDir,
                          g_frame);
        } else {
            std::snprintf(path, sizeof(path), "lyric_mask_%06d.raw", g_frame);
        }
        FILE* file = std::fopen(path, "wb");
        if (file != nullptr) {
            std::fwrite(g_lyricMaskBits, 1, 2304u * 76u, file);
            std::fclose(file);
            ++g_lyricMaskDumps;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"lyric.mask.dump\","
                   "\"path\":\"%s\"}",
                   g_frame, NowSeconds(), path);
        }
    }
    if (kind == 4 && width >= 1000 && g_lyricColorBits != nullptr) {
        g_panelDumpRequest = true;
        if (!g_guardArmed) {
            ArmColorGuard();
        }
    }
    if (kind == 4 && width >= 1000 && g_lyricColorBits != nullptr &&
        g_lyricColorDumps < 8) {
        char path[MAX_PATH]{};
        if (g_fbDumpDir[0] != '\0') {
            std::snprintf(path, sizeof(path), "%s\\lyric_color_%06d.raw", g_fbDumpDir,
                          g_frame);
        } else {
            std::snprintf(path, sizeof(path), "lyric_color_%06d.raw", g_frame);
        }
        FILE* file = std::fopen(path, "wb");
        if (file != nullptr) {
            std::fwrite(g_lyricColorBits, 1, 1152u * 38u * 4u, file);
            std::fclose(file);
            ++g_lyricColorDumps;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"lyric.color.dump\","
                   "\"path\":\"%s\"}",
                   g_frame, NowSeconds(), path);
        }
    }

    if (kind == 4 && width >= 1000 && g_lyricDumps < 8 && a5 != 0 && a6 > 0 &&
        a4 > 0 && dest != g_scene.bits) {
        char path[MAX_PATH]{};
        if (g_fbDumpDir[0] != '\0') {
            std::snprintf(path, sizeof(path), "%s\\lyric_%06d.raw", g_fbDumpDir, g_frame);
        } else {
            std::snprintf(path, sizeof(path), "lyric_%06d.raw", g_frame);
        }
        FILE* file = std::fopen(path, "wb");
        if (file != nullptr) {
            std::fwrite(reinterpret_cast<const void*>(static_cast<uintptr_t>(a5)), 1,
                        static_cast<size_t>(a6) * static_cast<size_t>(a4), file);
            std::fclose(file);
            ++g_lyricDumps;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"lyric.dump\",\"path\":\"%s\","
                   "\"w\":%d,\"h\":%d,\"pitch\":%d,\"src\":\"%p\"}",
                   g_frame, NowSeconds(), path, width, height, a6,
                   reinterpret_cast<const void*>(static_cast<uintptr_t>(a5)));
        }
    }

    if (g_blitTrace && g_blitCount < 4000) {
        ++g_blitCount;
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\",\"op\":\"blit\","
               "\"self\":\"%p\",\"a\":[%d,%d,%d,%d,%d,%d,%d,%d],\"idx\":%u,"
               "\"special\":%u,\"dest\":\"%p\",\"pitch\":%u,\"kind\":%u,"
               "\"w1\":%u,\"w2\":%u,\"w3\":%u,\"w4\":%u,\"w5\":%u,\"w6\":%u,"
               "\"w7\":%u,\"w9\":%u,\"w11\":%u}",
               g_frame, NowSeconds(), SR_CALLER, self, a1, a2, a3, a4, a5, a6, a7, a8,
               idx, special, dest, pitch, kind,
               words != nullptr ? words[1] : 0, words != nullptr ? words[2] : 0,
               words != nullptr ? words[3] : 0, words != nullptr ? words[4] : 0,
               words != nullptr ? words[5] : 0, words != nullptr ? words[6] : 0,
               words != nullptr ? words[7] : 0, words != nullptr ? words[9] : 0,
               words != nullptr ? words[11] : 0);
    }
    if (g_realBlit != nullptr) {
        g_realBlit(self, nullptr, a1, a2, a3, a4, a5, a6, a7, a8);
    }
}

void InstallBlitDetour() {
    const uintptr_t original = g_moduleBase + 0x90A00;
    const auto* bytes = reinterpret_cast<const uint8_t*>(original);
    if (bytes[0] != 0x55 || bytes[1] != 0x8B || bytes[2] != 0xEC || bytes[3] != 0x6A ||
        bytes[4] != 0xFF) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"blit.detour_missing\","
               "\"addr\":\"%p\",\"bytes\":\"%02X %02X %02X %02X %02X\"}",
               original, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);
        return;
    }
    auto* trampoline = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline == nullptr) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"blit.detour_alloc_fail\"}");
        return;
    }
    trampoline[0] = 0x55;  // push ebp
    trampoline[1] = 0x8B;  // mov ebp, esp
    trampoline[2] = 0xEC;
    trampoline[3] = 0x6A;  // push -1
    trampoline[4] = 0xFF;
    trampoline[5] = 0xE9;  // jmp original+5
    const auto back = static_cast<int32_t>(original + 5 -
                                           (reinterpret_cast<uintptr_t>(trampoline) + 10));
    std::memcpy(trampoline + 6, &back, sizeof(back));

    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(original), 5, PAGE_EXECUTE_READWRITE,
                        &oldProtect)) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"blit.detour_protect_fail\"}");
        return;
    }
    uint8_t patch[5]{};
    patch[0] = 0xE9;
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&HookedBlit) -
                                          (original + 5));
    std::memcpy(patch + 1, &rel, sizeof(rel));
    std::memcpy(reinterpret_cast<void*>(original), patch, sizeof(patch));
    VirtualProtect(reinterpret_cast<void*>(original), 5, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(original), 5);
    g_realBlit = reinterpret_cast<PFN_Blit>(trampoline);
    LogRaw("{\"frame\":0,\"t\":0,\"op\":\"blit.detour\",\"original\":\"%p\","
           "\"trampoline\":\"%p\"}",
           original, trampoline);
}

PFN_Blit g_realBlit2 = nullptr;
int g_alphaDirectLogs = 0;

void __fastcall HookedAlphaBlit(void* self, void* /*edx*/, int a1, int a2, int a3,
                                int a4, int a5, int a6, int a7, int a8) {
    const auto caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    if (caller != g_moduleBase + 0x90A49 && g_alphaDirectLogs < 400) {
        ++g_alphaDirectLogs;
        const auto* words = static_cast<const uint32_t*>(self);
        LogRaw("{\"frame\":%d,\"t\":%.3f,\"caller\":\"%s\",\"op\":\"ablit.direct\","
               "\"self\":\"%p\",\"a\":[%d,%d,%d,%d,%d,%d,%d,%d],\"idx\":%u,"
               "\"special\":%u,\"dest\":\"%p\",\"pitch\":%u}",
               g_frame, NowSeconds(), ModuleTag(reinterpret_cast<void*>(caller)).c_str(),
               self, a1, a2, a3, a4, a5, a6, a7, a8,
               words != nullptr ? words[8] : 0, words != nullptr ? words[10] : 0,
               words != nullptr ? reinterpret_cast<void*>(words[12]) : nullptr,
               words != nullptr ? words[13] : 0);
    }
    if (g_realBlit2 != nullptr) {
        g_realBlit2(self, nullptr, a1, a2, a3, a4, a5, a6, a7, a8);
    }
}

using PFN_Memcpy = void*(__cdecl*)(void*, const void*, size_t);
PFN_Memcpy g_realMemcpy = nullptr;
int g_memcpyLogs = 0;

void* __cdecl HookedMemcpy(void* dst, const void* src, size_t len) {
    if (g_scene.locked && g_scene.bits != nullptr && g_memcpyLogs < 200) {
        const auto base = reinterpret_cast<uintptr_t>(g_scene.bits);
        const auto address = reinterpret_cast<uintptr_t>(dst);
        if (address >= base + static_cast<uintptr_t>(370) * g_scene.pitch &&
            address < base + static_cast<uintptr_t>(445) * g_scene.pitch) {
            ++g_memcpyLogs;
            LogRaw("{\"frame\":%d,\"t\":%.3f,\"op\":\"memcpy.text\","
                   "\"caller\":\"%s\",\"dst\":\"%p\",\"src\":\"%p\",\"len\":%zu,"
                   "\"colorSrc\":%d}",
                   g_frame, NowSeconds(),
                   ModuleTag(reinterpret_cast<void*>(_ReturnAddress())).c_str(), dst, src,
                   len, src == g_lyricColorBits ? 1 : 0);
        }
    }
    return g_realMemcpy != nullptr ? g_realMemcpy(dst, src, len) : dst;
}

void InstallMemcpyDetour() {
    const uintptr_t original = g_moduleBase + 0x82310;
    const auto* bytes = reinterpret_cast<const uint8_t*>(original);
    if (bytes[0] != 0x55 || bytes[1] != 0x8B || bytes[2] != 0xEC || bytes[3] != 0x51 ||
        bytes[4] != 0x53) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"memcpy.detour_missing\","
               "\"addr\":\"%p\",\"bytes\":\"%02X %02X %02X %02X %02X\"}",
               original, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);
        return;
    }
    auto* trampoline = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline == nullptr) {
        return;
    }
    trampoline[0] = 0x55;
    trampoline[1] = 0x8B;
    trampoline[2] = 0xEC;
    trampoline[3] = 0x51;
    trampoline[4] = 0x53;
    trampoline[5] = 0xE9;
    const auto back = static_cast<int32_t>(original + 5 -
                                           (reinterpret_cast<uintptr_t>(trampoline) + 10));
    std::memcpy(trampoline + 6, &back, sizeof(back));
    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(original), 5, PAGE_EXECUTE_READWRITE,
                        &oldProtect)) {
        return;
    }
    uint8_t patch[5]{};
    patch[0] = 0xE9;
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&HookedMemcpy) -
                                          (original + 5));
    std::memcpy(patch + 1, &rel, sizeof(rel));
    std::memcpy(reinterpret_cast<void*>(original), patch, sizeof(patch));
    VirtualProtect(reinterpret_cast<void*>(original), 5, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(original), 5);
    g_realMemcpy = reinterpret_cast<PFN_Memcpy>(trampoline);
    LogRaw("{\"frame\":0,\"t\":0,\"op\":\"memcpy.detour\",\"original\":\"%p\","
           "\"trampoline\":\"%p\"}",
           original, trampoline);
}

void InstallAlphaDetour() {
    const uintptr_t original = g_moduleBase + 0x90C60;    const auto* bytes = reinterpret_cast<const uint8_t*>(original);
    if (bytes[0] != 0x55 || bytes[1] != 0x8B || bytes[2] != 0xEC || bytes[3] != 0x6A ||
        bytes[4] != 0xFF) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"ablit.detour_missing\","
               "\"addr\":\"%p\",\"bytes\":\"%02X %02X %02X %02X %02X\"}",
               original, bytes[0], bytes[1], bytes[2], bytes[3], bytes[4]);
        return;
    }
    auto* trampoline = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline == nullptr) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"ablit.detour_alloc_fail\"}");
        return;
    }
    trampoline[0] = 0x55;
    trampoline[1] = 0x8B;
    trampoline[2] = 0xEC;
    trampoline[3] = 0x6A;
    trampoline[4] = 0xFF;
    trampoline[5] = 0xE9;
    const auto back = static_cast<int32_t>(original + 5 -
                                           (reinterpret_cast<uintptr_t>(trampoline) + 10));
    std::memcpy(trampoline + 6, &back, sizeof(back));

    DWORD oldProtect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(original), 5, PAGE_EXECUTE_READWRITE,
                        &oldProtect)) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"ablit.detour_protect_fail\"}");
        return;
    }
    uint8_t patch[5]{};
    patch[0] = 0xE9;
    const auto rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&HookedAlphaBlit) -
                                          (original + 5));
    std::memcpy(patch + 1, &rel, sizeof(rel));
    std::memcpy(reinterpret_cast<void*>(original), patch, sizeof(patch));
    VirtualProtect(reinterpret_cast<void*>(original), 5, oldProtect, &oldProtect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(original), 5);
    g_realBlit2 = reinterpret_cast<PFN_Blit>(trampoline);
    LogRaw("{\"frame\":0,\"t\":0,\"op\":\"ablit.detour\",\"original\":\"%p\","
           "\"trampoline\":\"%p\"}",
           original, trampoline);
}

void LoadFixtureFrames(const char* path) {
    std::FILE* file = nullptr;
    if (fopen_s(&file, path, "rb") != 0 || file == nullptr) {
        LogRaw("{\"frame\":0,\"op\":\"fixture.frames_missing\",\"path\":\"%s\"}", path);
        return;
    }
    char line[256]{};
    while (std::fgets(line, sizeof(line), file) != nullptr) {
        unsigned index = 0;
        unsigned audio = 0;
        int delta = 0;
        unsigned state = 3;
        const int fields = std::sscanf(line, "%u,%u,%d,%u", &index, &audio, &delta, &state);
        if (fields < 3) {
            continue;
        }
        (void)index;
        g_fixtureFrames.push_back(FixtureFrame{
            audio, delta, fields >= 4 ? static_cast<int>(state) : 3});
    }
    std::fclose(file);
}

void LoadFixtureInputs(const char* path) {
    std::FILE* file = nullptr;
    if (fopen_s(&file, path, "rb") != 0 || file == nullptr) {
        LogRaw("{\"frame\":0,\"op\":\"fixture.inputs_missing\",\"path\":\"%s\"}", path);
        return;
    }
    char line[256]{};
    while (std::fgets(line, sizeof(line), file) != nullptr) {
        unsigned update = 0;
        unsigned dik = 0;
        unsigned value = 0;
        if (std::sscanf(line, "%u,%u,%u", &update, &dik, &value) != 3) {
            continue;
        }
        g_fixtureInputs.push_back(FixtureInput{
            update, static_cast<std::uint16_t>(dik), static_cast<std::uint16_t>(value)});
    }
    std::fclose(file);
    std::sort(g_fixtureInputs.begin(), g_fixtureInputs.end(),
              [](const FixtureInput& a, const FixtureInput& b) {
                  return a.update < b.update;
              });
}

void InstallHooks() {
    HMODULE main = GetModuleHandleW(nullptr);
    g_moduleBase = reinterpret_cast<uintptr_t>(main);
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(main, path, MAX_PATH);
    const wchar_t* base = wcsrchr(path, L'\\');
    base = base != nullptr ? base + 1 : path;
    strncpy_s(g_appName, Utf8(base, -1).c_str(), _TRUNCATE);
    // Strip .exe for a compact caller tag.
    if (char* dot = std::strrchr(g_appName, '.'); dot != nullptr) {
        *dot = '\0';
    }

    char verbose[8]{};
    GetEnvironmentVariableA("SRHOOK_VERBOSE", verbose, sizeof(verbose));
    g_verbose = verbose[0] == '1';

    char maskWatch[8]{};
    GetEnvironmentVariableA("SRHOOK_MASK_WATCH", maskWatch, sizeof(maskWatch));
    g_maskWatch = maskWatch[0] == '1';

    char layerWatch[8]{};
    GetEnvironmentVariableA("SRHOOK_LAYER_WATCH", layerWatch, sizeof(layerWatch));
    g_layerWatch = layerWatch[0] == '1';

    char judgeWatch[8]{};
    GetEnvironmentVariableA("SRHOOK_JUDGE_WATCH", judgeWatch, sizeof(judgeWatch));
    g_judgeWatch = judgeWatch[0] == '1';
    char judgeArm[8]{};
    GetEnvironmentVariableA("SRHOOK_JUDGE_ARM", judgeArm, sizeof(judgeArm));
    g_judgeArmNow = judgeArm[0] == '1';

    char clockWatch[8]{};
    GetEnvironmentVariableA("SRHOOK_CLOCK_WATCH", clockWatch, sizeof(clockWatch));
    g_clockWatch = clockWatch[0] == '1';

    char dinputTrace[8]{};
    GetEnvironmentVariableA("SRHOOK_DINPUT_TRACE", dinputTrace, sizeof(dinputTrace));
    g_dinputTrace = dinputTrace[0] == '1';

    char fixtureFrames[MAX_PATH]{};
    char fixtureInputs[MAX_PATH]{};
    GetEnvironmentVariableA("SRHOOK_FIXTURE_FRAMES", fixtureFrames, sizeof(fixtureFrames));
    GetEnvironmentVariableA("SRHOOK_FIXTURE_INPUTS", fixtureInputs, sizeof(fixtureInputs));
    if (fixtureFrames[0] != '\0') {
        g_fixture = true;
        LoadFixtureFrames(fixtureFrames);
        if (fixtureInputs[0] != '\0') {
            LoadFixtureInputs(fixtureInputs);
        }
        if (g_fixtureFrames.empty()) {
            g_fixture = false;
        }
        if (g_fixture) {
            // The fixture replay uses the same safe function-entry detours as
            // the DInput trace; enable them so the injected event queue is
            // installed. The fixture branch bypasses the event logging.
            g_dinputTrace = true;
        }
        LogRaw("{\"frame\":0,\"op\":\"fixture.load\",\"frames\":%lu,\"inputs\":%lu,"
               "\"on\":%d}",
               static_cast<unsigned long>(g_fixtureFrames.size()),
               static_cast<unsigned long>(g_fixtureInputs.size()), g_fixture ? 1 : 0);
    }
    char fixtureFps[8]{};
    GetEnvironmentVariableA("SRHOOK_FIXTURE_FPS", fixtureFps, sizeof(fixtureFps));
    if (fixtureFps[0] != '\0') {
        g_fixtureFps = std::clamp(std::atoi(fixtureFps), 0, 240);
        LogRaw("{\"frame\":0,\"op\":\"fixture.fps\",\"fps\":%d}", g_fixtureFps);
    }
    char fixtureRender[8]{};
    GetEnvironmentVariableA("SRHOOK_FIXTURE_RENDER", fixtureRender, sizeof(fixtureRender));
    g_fixtureRenderTrace = fixtureRender[0] == '1';
    if (g_fixtureRenderTrace) {
        LogRaw("{\"frame\":0,\"op\":\"fixture.render\",\"on\":1}");
    }
    char fixtureNoPresent[8]{};
    GetEnvironmentVariableA("SRHOOK_FIXTURE_NOPRESENT", fixtureNoPresent,
                            sizeof(fixtureNoPresent));
    g_fixtureNoPresent = fixtureNoPresent[0] == '1';
    if (g_fixtureNoPresent) {
        LogRaw("{\"frame\":0,\"op\":\"fixture.nopresent\",\"on\":1}");
    }

    char tickWatch[8]{};
    GetEnvironmentVariableA("SRHOOK_TICK_WATCH", tickWatch, sizeof(tickWatch));
    g_tickWatch = tickWatch[0] == '1';

    char flowWatch[8]{};
    GetEnvironmentVariableA("SRHOOK_FLOW_WATCH", flowWatch, sizeof(flowWatch));
    g_flowWatch = flowWatch[0] == '1';

    char flowPoll[8]{};
    GetEnvironmentVariableA("SRHOOK_FLOW_POLL", flowPoll, sizeof(flowPoll));
    g_flowPoll = flowPoll[0] == '1';

    char flowDetour[8]{};
    GetEnvironmentVariableA("SRHOOK_FLOW_DETOUR", flowDetour, sizeof(flowDetour));
    g_flowDetour = flowDetour[0] == '1';

    char dsoundHook[8]{};
    GetEnvironmentVariableA("SRHOOK_DSOUND_HOOK", dsoundHook, sizeof(dsoundHook));
    if (dsoundHook[0] != '\0') {
        g_dsoundHook = dsoundHook[0] != '0';
    }
    char dsoundPos[8]{};
    GetEnvironmentVariableA("SRHOOK_DSOUND_POS", dsoundPos, sizeof(dsoundPos));
    if (dsoundPos[0] != '\0') {
        g_dsoundGetPos = dsoundPos[0] != '0';
    }
    char escHold[16]{};
    GetEnvironmentVariableA("SRHOOK_ESC_HOLD_MS", escHold, sizeof(escHold));
    if (escHold[0] != '\0') {
        g_escHoldMs = std::max(0, std::atoi(escHold));
    }
    char autoFree[8]{};
    GetEnvironmentVariableA("SRHOOK_AUTOFREE", autoFree, sizeof(autoFree));
    if (autoFree[0] == '0') {
        g_autoFreeForce = 0;
    } else if (autoFree[0] == '1') {
        g_autoFreeForce = 1;
    } else if (autoFree[0] == '2') {
        g_autoFreeForce = 2;
    }
    char wordMode[8]{};
    GetEnvironmentVariableA("SRHOOK_WORD_MODE", wordMode, sizeof(wordMode));
    if (wordMode[0] == '0') {
        g_wordModeForce = 0;
    } else if (wordMode[0] == '1') {
        g_wordModeForce = 1;
    } else if (wordMode[0] == '2') {
        g_wordModeForce = 2;
    }
    char fpsMode[16]{};
    GetEnvironmentVariableA("SRHOOK_FPSMODE", fpsMode, sizeof(fpsMode));
    if (fpsMode[0] != '\0') {
        if (_stricmp(fpsMode, "15") == 0 || _stricmp(fpsMode, "15fps") == 0 ||
            std::strcmp(fpsMode, "0") == 0) {
            g_fpsModeForce = 0;
        } else if (_stricmp(fpsMode, "30") == 0 || _stricmp(fpsMode, "30fps") == 0 ||
                   std::strcmp(fpsMode, "1") == 0) {
            g_fpsModeForce = 1;
        } else if (_stricmp(fpsMode, "full") == 0 || std::strcmp(fpsMode, "2") == 0) {
            g_fpsModeForce = 2;
        } else if (_stricmp(fpsMode, "nosync") == 0 || std::strcmp(fpsMode, "3") == 0) {
            g_fpsModeForce = 3;
        } else {
            LogRaw("{\"frame\":0,\"op\":\"fpsmode.invalid\",\"value\":\"%s\"}", fpsMode);
        }
        if (g_fpsModeForce >= 0) {
            LogRaw("{\"frame\":0,\"op\":\"fpsmode.force\",\"new\":%d}", g_fpsModeForce);
        }
    }
    if (g_tickWatch) {
        char tickSet[8]{};
        GetEnvironmentVariableA("SRHOOK_TICK_SET", tickSet, sizeof(tickSet));
        const int set = tickSet[0] != '\0' ? std::atoi(tickSet) : 1;
        static const TickTarget set1[4] = {
            {0x51870, "update"}, {0x4EAA1, "clefcall"},
            {0x51CEB, "input"}, {0x51F64, "lamp"}};
        static const TickTarget set2[4] = {
            {0x51A27, "automiss"}, {0x519E2, "scan"},
            {0x52000, "judge"}, {0x4F250, "clefdec"}};
        static const TickTarget set3[4] = {
            {0x51D05, "event"}, {0x51D7F, "judgeret"},
            {0x51BD4, "grade"}, {0x51670, "panel"}};
        static const TickTarget set4[4] = {
            {0x1E970, "mainloop"}, {0x51870, "update"},
            {0x51670, "panel"}, {0x4F250, "clefdec"}};
        static const TickTarget set5[4] = {
            {0x1E3D0, "heartbeat"}, {0x1E970, "mainloop"},
            {0x1E550, "step"}, {0x4E730, "update"}};
        static const TickTarget set6[4] = {
            {0x1E3D0, "heartbeat"}, {0x4E730, "update"},
            {0x44ECDD, "result"}, {0x44E83C, "abort"}};
        const TickTarget* chosen =
            set == 2 ? set2 : set == 3 ? set3 : set == 4 ? set4
                     : set == 5 ? set5 : set == 6 ? set6 : set1;
        for (int i = 0; i < 4; ++i) {
            g_tickTargets[i] = chosen[i];
        }
        g_tickTargetCount = 4;
    }

    for (int i = 0; i < 32; ++i) {
        g_traceGrade[i] = -1;
        g_traceNote[i] = -1;
    }

    GetEnvironmentVariableA("SRHOOK_FB_DUMP", g_fbDumpDir, MAX_PATH);
    char dumpEvery[16]{};
    GetEnvironmentVariableA("SRHOOK_FB_EVERY", dumpEvery, sizeof(dumpEvery));
    if (dumpEvery[0] != '\0') {
        g_fbEvery = std::max(1, std::atoi(dumpEvery));
    }
    char dumpFixtureOnly[8]{};
    GetEnvironmentVariableA("SRHOOK_FB_FIXTURE_ONLY", dumpFixtureOnly,
                            sizeof(dumpFixtureOnly));
    g_fbFixtureOnly = dumpFixtureOnly[0] == '1';
    char dumpIndices[2048]{};
    GetEnvironmentVariableA("SRHOOK_FB_INDICES", dumpIndices, sizeof(dumpIndices));
    if (dumpIndices[0] != '\0') {
        ParseFbIndices(dumpIndices);
    }
    char dumpMax[16]{};
    GetEnvironmentVariableA("SRHOOK_FB_MAX", dumpMax, sizeof(dumpMax));
    if (dumpMax[0] != '\0') {
        g_fbMaxDumps = std::max(1, std::atoi(dumpMax));
    } else if (g_fbIndexCount > 0) {
        g_fbMaxDumps = g_fbIndexCount;
    } else if (g_fbFixtureOnly) {
        g_fbMaxDumps = 4096;
    }
    if (g_fbDumpDir[0] != '\0') {
        CreateDirectoryA(g_fbDumpDir, nullptr);
        LogRaw("{\"frame\":0,\"op\":\"fb.config\",\"every\":%d,\"fixture_only\":%d,"
               "\"indices\":%d,\"max\":%d}",
               g_fbEvery, g_fbFixtureOnly ? 1 : 0, g_fbIndexCount, g_fbMaxDumps);
    }

    for (auto& hook : g_hooks) {
        hook.installed =
            HookIatEntry(hook.dll, hook.name, hook.ordinal, hook.hook, hook.real);
        if (!hook.installed) {
            LogRaw("{\"frame\":0,\"t\":0,\"op\":\"hook.missing\",\"dll\":\"%s\","
                   "\"name\":\"%s\",\"ordinal\":%d}",
                   hook.dll, hook.name != nullptr ? hook.name : "", hook.ordinal);
        }
    }

    HMODULE gdiplus = GetModuleHandleW(L"gdiplus.dll");
    if (gdiplus != nullptr) {
        g_gdipGetImageDimension = reinterpret_cast<PFN_GdipGetImageDimension>(
            GetProcAddress(gdiplus, "GdipGetImageDimension"));
    }
    g_ntSetContextThread = reinterpret_cast<PFN_NtSetContextThread>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtSetContextThread"));
    if (g_ntSetContextThread == nullptr) {
        LogRaw("{\"frame\":0,\"t\":0,\"op\":\"watch.unavailable\"}");
    }

    HMODULE modules[256]{};
    DWORD needed = 0;
    if (EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &needed)) {
        const DWORD count = std::min<DWORD>(needed / sizeof(HMODULE), 256);
        for (DWORD i = 0; i < count; ++i) {
            wchar_t modulePath[MAX_PATH]{};
            GetModuleFileNameW(modules[i], modulePath, MAX_PATH);
            const wchar_t* moduleBase = wcsrchr(modulePath, L'\\');
            moduleBase = moduleBase != nullptr ? moduleBase + 1 : modulePath;
            MODULEINFO info{};
            GetModuleInformation(GetCurrentProcess(), modules[i], &info, sizeof(info));
            LogRaw("{\"frame\":0,\"t\":0,\"op\":\"module\",\"base\":\"%p\","
                   "\"size\":%lu,\"name\":\"%s\"}",
                   info.lpBaseOfDll, info.SizeOfImage, Utf8(moduleBase, -1).c_str());
        }
    }
    InstallBlitDetour();
    InstallAlphaDetour();
    InstallMemcpyDetour();
    InstallFlowDetour();
    LogRaw("{\"frame\":0,\"t\":0,\"op\":\"hooks.ready\",\"app\":\"%s\"}", g_appName);
}

} // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        InitializeCriticalSection(&g_lock);
        g_lockReady = true;
        AddVectoredExceptionHandler(1, VectoredHandler);
        g_start = 0;
        NowSeconds();
        InstallHooks();
    } else if (reason == DLL_PROCESS_DETACH) {
        FlushLog();
        if (g_log != nullptr) {
            std::fclose(g_log);
            g_log = nullptr;
        }
        if (g_lockReady) {
            DeleteCriticalSection(&g_lock);
            g_lockReady = false;
        }
    }
    return TRUE;
}
