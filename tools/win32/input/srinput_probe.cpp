// Minimal SDL2 / DirectInput keyboard latency and behavior probe.
//
// Injects keyboard strokes at the driver level through the Interception
// library (upstream 8-byte InterceptionKeyStroke), records QueryPerformanceCounter
// timestamps around injection and at the API read point, and writes one CSV
// row per expected keydown. This is a local test tool, not part of srplayer.

#define SDL_MAIN_HANDLED

#include <SDL.h>
#include <SDL_syswm.h>

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

struct InterceptionKeyStroke {
    unsigned short code;
    unsigned short state;
    unsigned int information;
};

using InterceptionContext = void;
using CreateContextFn = InterceptionContext* (*)();
using DestroyContextFn = void (*)(InterceptionContext*);
using IsKeyboardFn = int (*)(int);
using SendFn = int (*)(InterceptionContext*, int, const InterceptionKeyStroke*, unsigned int);

struct InterceptionApi {
    HMODULE module = nullptr;
    CreateContextFn create = nullptr;
    DestroyContextFn destroy = nullptr;
    IsKeyboardFn isKeyboard = nullptr;
    SendFn send = nullptr;
    InterceptionContext* context = nullptr;

    ~InterceptionApi() {
        if (context != nullptr && destroy != nullptr) {
            destroy(context);
        }
        if (module != nullptr) {
            FreeLibrary(module);
        }
    }
};

struct KeyDef {
    const char* name;
    unsigned short set1;
    SDL_Scancode sdl;
};

const KeyDef kKeys[] = {
    {"a", 0x1E, SDL_SCANCODE_A}, {"s", 0x1F, SDL_SCANCODE_S},
    {"d", 0x20, SDL_SCANCODE_D}, {"f", 0x21, SDL_SCANCODE_F},
    {"g", 0x22, SDL_SCANCODE_G}, {"h", 0x23, SDL_SCANCODE_H},
    {"j", 0x24, SDL_SCANCODE_J}, {"k", 0x25, SDL_SCANCODE_K},
    {"l", 0x26, SDL_SCANCODE_L}, {"semicolon", 0x27, SDL_SCANCODE_SEMICOLON},
    {"q", 0x10, SDL_SCANCODE_Q}, {"w", 0x11, SDL_SCANCODE_W},
    {"e", 0x12, SDL_SCANCODE_E}, {"r", 0x13, SDL_SCANCODE_R},
    {"t", 0x14, SDL_SCANCODE_T}, {"y", 0x15, SDL_SCANCODE_Y},
    {"u", 0x16, SDL_SCANCODE_U}, {"i", 0x17, SDL_SCANCODE_I},
    {"o", 0x18, SDL_SCANCODE_O}, {"p", 0x19, SDL_SCANCODE_P},
    {"z", 0x2C, SDL_SCANCODE_Z}, {"x", 0x2D, SDL_SCANCODE_X},
    {"c", 0x2E, SDL_SCANCODE_C}, {"v", 0x2F, SDL_SCANCODE_V},
    {"b", 0x30, SDL_SCANCODE_B}, {"n", 0x31, SDL_SCANCODE_N},
    {"m", 0x32, SDL_SCANCODE_M}, {"comma", 0x33, SDL_SCANCODE_COMMA},
    {"period", 0x34, SDL_SCANCODE_PERIOD}, {"slash", 0x35, SDL_SCANCODE_SLASH},
};

const KeyDef* findKey(const std::string& name) {
    for (const auto& key : kKeys) {
        if (name == key.name) {
            return &key;
        }
    }
    return nullptr;
}

LARGE_INTEGER gFreq{};
LARGE_INTEGER gStart{};

std::int64_t nowUs() {
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return (counter.QuadPart - gStart.QuadPart) * 1000000LL / gFreq.QuadPart;
}

void forceForeground(HWND hwnd) {
    if (hwnd == nullptr) {
        return;
    }
    ShowWindow(hwnd, SW_SHOW);
    ShowWindow(hwnd, SW_RESTORE);
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    keybd_event(VK_MENU, 0, 0, 0);
    Sleep(60);
    SetForegroundWindow(hwnd);
    BringWindowToTop(hwnd);
    SetFocus(hwnd);
    keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
    SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    Sleep(150);
}

struct Options {
    std::string mode = "sdl";  // sdl | dinput
    std::string poll = "spin"; // spin | 30 | 60 | 144
    std::string key = "a";
    std::vector<std::string> keys;
    std::vector<std::string> chordKeys; // --keys a,s
    bool sweep = false;
    int trials = 20;
    int device = 1;
    int timeoutMs = 500;
    int holdMs = 10;
    int gapMs = 30;
    std::string dll = "interception.dll";
    std::string csv;
};

int pollHz(const Options& options) {
    if (options.poll == "spin") {
        return 0;
    }
    return std::max(1, std::atoi(options.poll.c_str()));
}

struct PendingKey {
    const KeyDef* def = nullptr;
    std::int64_t sendBeforeUs = 0;
    std::int64_t sendAfterUs = 0;
};

struct Received {
    std::int64_t recvUs = 0;
    unsigned int code = 0;
    unsigned int apiCode = 0;
    unsigned int apiTimestamp = 0;
    unsigned int sequence = 0;
    int repeat = 0;
    int keyIndex = -1;
};

struct SdlState {
    SDL_Window* window = nullptr;
    bool initialized = false;
};

struct DInputState {
    HWND hwnd = nullptr;
    IDirectInput8W* directInput = nullptr;
    IDirectInputDevice8W* keyboard = nullptr;
    bool initialized = false;
    bool acquired = false;
};

LRESULT CALLBACK probeWindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

HWND createNativeWindow(const wchar_t* title) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = probeWindowProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"SRInputProbeWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, title, WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 360, 220, nullptr, nullptr, wc.hInstance, nullptr);
    if (hwnd != nullptr) {
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
    }
    return hwnd;
}

bool initSdl(SdlState& state, HWND* hwndOut) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return false;
    }
    state.initialized = true;
    state.window = SDL_CreateWindow("srinput_probe sdl", SDL_WINDOWPOS_CENTERED,
                                    SDL_WINDOWPOS_CENTERED, 360, 220,
                                    SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (state.window == nullptr) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        return false;
    }
    SDL_RaiseWindow(state.window);
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    (void)user32;
    // SDL_syswm.h in some builds needs SDL_GetWindowWMInfo; call through
    // function pointer only if the symbol is linked (SDL2.lib provides it).
    if (SDL_GetWindowWMInfo(state.window, &info)) {
        if (info.subsystem == SDL_SYSWM_WINDOWS) {
            *hwndOut = info.info.win.window;
        }
    }
    if (*hwndOut != nullptr) {
        forceForeground(*hwndOut);
    }
    SDL_PumpEvents();
    SDL_Event ev{};
    while (SDL_PollEvent(&ev) != 0) {
    }
    return true;
}

bool initDInput(DInputState& state, HWND* hwndOut) {
    state.hwnd = createNativeWindow(L"srinput_probe dinput");
    if (state.hwnd == nullptr) {
        std::cerr << "CreateWindow failed\n";
        return false;
    }
    *hwndOut = state.hwnd;
    forceForeground(state.hwnd);
    if (FAILED(DirectInput8Create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION,
                                  IID_IDirectInput8W,
                                  reinterpret_cast<void**>(&state.directInput),
                                  nullptr))) {
        std::cerr << "DirectInput8Create failed\n";
        return false;
    }
    if (FAILED(state.directInput->CreateDevice(GUID_SysKeyboard, &state.keyboard, nullptr))) {
        std::cerr << "CreateDevice failed\n";
        return false;
    }
    if (FAILED(state.keyboard->SetDataFormat(&c_dfDIKeyboard))) {
        std::cerr << "SetDataFormat failed\n";
        return false;
    }
    if (FAILED(state.keyboard->SetCooperativeLevel(
            state.hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE))) {
        std::cerr << "SetCooperativeLevel failed\n";
        return false;
    }
    DIPROPDWORD property{};
    property.diph.dwSize = sizeof(DIPROPDWORD);
    property.diph.dwHeaderSize = sizeof(DIPROPHEADER);
    property.diph.dwObj = 0;
    property.diph.dwHow = DIPH_DEVICE;
    property.dwData = 256;
    state.keyboard->SetProperty(DIPROP_BUFFERSIZE, &property.diph);
    state.keyboard->Acquire();
    state.acquired = true;
    // Drain any startup state.
    DIDEVICEOBJECTDATA data[64]{};
    DWORD count = 64;
    state.keyboard->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), data, &count, 0);
    state.initialized = true;
    return true;
}

void pollSdl(SdlState& state, std::vector<Received>* out,
             const std::vector<PendingKey>& pending) {
    if (!state.initialized || state.window == nullptr) {
        return;
    }
    SDL_Event event{};
    while (SDL_PollEvent(&event) != 0) {
        if (event.type != SDL_KEYDOWN) {
            continue;
        }
        Received rec;
        rec.recvUs = nowUs();
        rec.apiCode = static_cast<unsigned int>(event.key.keysym.scancode);
        rec.code = rec.apiCode;
        rec.apiTimestamp = event.key.timestamp;
        rec.repeat = event.key.repeat ? 1 : 0;
        rec.sequence = 0;
        for (std::size_t i = 0; i < pending.size(); ++i) {
            if (pending[i].def != nullptr &&
                static_cast<unsigned int>(pending[i].def->sdl) == rec.apiCode) {
                rec.keyIndex = static_cast<int>(i);
                break;
            }
        }
        out->push_back(rec);
    }
}

void pollDInput(DInputState& state, std::vector<Received>* out,
                const std::vector<PendingKey>& pending) {
    if (!state.initialized || state.keyboard == nullptr) {
        return;
    }
    for (;;) {
        DIDEVICEOBJECTDATA data[32]{};
        DWORD count = 32;
        HRESULT hr = state.keyboard->GetDeviceData(sizeof(DIDEVICEOBJECTDATA), data,
                                                   &count, 0);
        if (hr == DIERR_INPUTLOST || hr == DIERR_NOTACQUIRED) {
            state.keyboard->Acquire();
            continue;
        }
        if (FAILED(hr) || count == 0) {
            break;
        }
        const std::int64_t readUs = nowUs();
        for (DWORD i = 0; i < count; ++i) {
            if ((data[i].dwData & 0x80) == 0) {
                continue;
            }
            Received rec;
            rec.recvUs = readUs;
            rec.apiCode = static_cast<unsigned int>(data[i].dwOfs);
            rec.code = rec.apiCode;
            rec.apiTimestamp = static_cast<unsigned int>(data[i].dwTimeStamp);
            rec.sequence = static_cast<unsigned int>(data[i].dwSequence);
            for (std::size_t j = 0; j < pending.size(); ++j) {
                if (pending[j].def != nullptr &&
                    static_cast<unsigned int>(pending[j].def->set1) == rec.apiCode) {
                    rec.keyIndex = static_cast<int>(j);
                    break;
                }
            }
            out->push_back(rec);
        }
        if (count < 32) {
            break;
        }
    }
}

void pollOnce(const Options& options, SdlState& sdl, DInputState& dinput,
              std::vector<Received>* out, const std::vector<PendingKey>& pending) {
    if (options.mode == "sdl") {
        pollSdl(sdl, out, pending);
    } else {
        pollDInput(dinput, out, pending);
    }
}

void waitCadence(std::int64_t targetUs) {
    while (nowUs() < targetUs) {
        YieldProcessor();
    }
}

int sendStroke(InterceptionApi& api, int device, unsigned short code, bool down,
               std::int64_t* beforeUs, std::int64_t* afterUs) {
    InterceptionKeyStroke stroke{};
    stroke.code = code;
    stroke.state = down ? 0 : 0x01;
    *beforeUs = nowUs();
    const int rc = api.send(api.context, device, &stroke, 1);
    *afterUs = nowUs();
    return rc;
}

int drainAndSendUps(const Options& options, InterceptionApi& api, SdlState& sdl,
                    DInputState& dinput, const std::vector<PendingKey>& pending) {
    for (const auto& item : pending) {
        std::int64_t before = 0;
        std::int64_t after = 0;
        sendStroke(api, options.device, item.def->set1, false, &before, &after);
    }
    Sleep(static_cast<DWORD>(std::max(1, options.gapMs)));
    std::vector<Received> discard;
    pollOnce(options, sdl, dinput, &discard, pending);
    // Flush any SDL queued events / DInput buffered events.
    for (int i = 0; i < 4; ++i) {
        pollOnce(options, sdl, dinput, &discard, pending);
    }
    return static_cast<int>(discard.size());
}

void printCsvHeader(std::ostream& out) {
    out << "mode,poll,trial,key,expected_code,expected_sdl,observed_code,"
           "api_scancode,send_before_us,send_after_us,recv_us,latency_us,"
           "api_timestamp,repeat,sequence,matched,timeout\n";
}

void emitRow(std::ostream& out, const Options& options, int trial,
             const std::string& keyName, const PendingKey& key,
             const Received* received) {
    const unsigned int expectedSdl =
        key.def != nullptr ? static_cast<unsigned int>(key.def->sdl) : 0;
    out << options.mode << ',' << options.poll << ',' << trial << ',' << keyName
        << ',' << (key.def != nullptr ? key.def->set1 : 0) << ',' << expectedSdl;
    if (received != nullptr) {
        const unsigned int expectedObserved =
            options.mode == "sdl" ? expectedSdl : key.def->set1;
        out << ',' << received->code << ',' << received->apiCode << ','
            << key.sendBeforeUs << ',' << key.sendAfterUs << ',' << received->recvUs
            << ',' << (received->recvUs - key.sendBeforeUs) << ','
            << received->apiTimestamp << ',' << received->repeat << ','
            << received->sequence << ','
            << (received->code == expectedObserved ? 1 : 0) << ",0\n";
    } else {
        out << ",,,,,,,,," << ",0,1\n";
    }
}

} // namespace

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto value = [&](const char* name) -> std::string {
            if (i + 1 >= argc) {
                throw std::runtime_error(std::string("missing value for ") + name);
            }
            return argv[++i];
        };
        if (arg == "--mode") {
            options.mode = value("--mode");
        } else if (arg == "--poll") {
            options.poll = value("--poll");
        } else if (arg == "--key") {
            options.key = value("--key");
        } else if (arg == "--keys") {
            std::string text = value("--keys");
            std::stringstream ss(text);
            std::string item;
            while (std::getline(ss, item, ',')) {
                if (!item.empty()) {
                    options.chordKeys.push_back(item);
                }
            }
        } else if (arg == "--sweep") {
            options.sweep = true;
        } else if (arg == "--trials") {
            options.trials = std::atoi(value("--trials").c_str());
        } else if (arg == "--device") {
            options.device = std::atoi(value("--device").c_str());
        } else if (arg == "--timeout-ms") {
            options.timeoutMs = std::atoi(value("--timeout-ms").c_str());
        } else if (arg == "--hold-ms") {
            options.holdMs = std::atoi(value("--hold-ms").c_str());
        } else if (arg == "--gap-ms") {
            options.gapMs = std::atoi(value("--gap-ms").c_str());
        } else if (arg == "--dll") {
            options.dll = value("--dll");
        } else if (arg == "--csv") {
            options.csv = value("--csv");
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "srinput_probe --mode sdl|dinput --poll spin|30|60|144 "
                         "--key <name>|--keys a,s|--sweep --trials N "
                         "--dll <interception.dll> [--device 1] [--csv file]\n";
            return 0;
        } else {
            std::cerr << "unknown argument: " << arg << "\n";
            return 1;
        }
    }
    if (options.mode != "sdl" && options.mode != "dinput") {
        std::cerr << "invalid --mode (expected sdl or dinput)\n";
        return 1;
    }
    if (options.poll != "spin" && options.poll != "30" &&
        options.poll != "60" && options.poll != "144") {
        std::cerr << "invalid --poll (expected spin, 30, 60 or 144)\n";
        return 1;
    }

    QueryPerformanceFrequency(&gFreq);
    QueryPerformanceCounter(&gStart);
    timeBeginPeriod(1);

    InterceptionApi api;
    api.module = LoadLibraryA(options.dll.c_str());
    if (api.module == nullptr) {
        std::cerr << "cannot load " << options.dll << "\n";
        timeEndPeriod(1);
        return 2;
    }
    api.create = reinterpret_cast<CreateContextFn>(
        reinterpret_cast<void*>(GetProcAddress(api.module, "interception_create_context")));
    api.destroy = reinterpret_cast<DestroyContextFn>(
        reinterpret_cast<void*>(GetProcAddress(api.module, "interception_destroy_context")));
    api.isKeyboard = reinterpret_cast<IsKeyboardFn>(
        reinterpret_cast<void*>(GetProcAddress(api.module, "interception_is_keyboard")));
    api.send = reinterpret_cast<SendFn>(
        reinterpret_cast<void*>(GetProcAddress(api.module, "interception_send")));
    if (api.create == nullptr || api.destroy == nullptr ||
        api.isKeyboard == nullptr || api.send == nullptr) {
        std::cerr << "interception exports missing\n";
        timeEndPeriod(1);
        return 2;
    }
    api.context = api.create();
    if (api.context == nullptr || !api.isKeyboard(options.device)) {
        std::cerr << "interception device " << options.device << " is not a keyboard\n";
        timeEndPeriod(1);
        return 2;
    }

    SdlState sdl;
    DInputState dinput;
    HWND hwnd = nullptr;
    if (options.mode == "sdl") {
        if (!initSdl(sdl, &hwnd)) {
            timeEndPeriod(1);
            return 3;
        }
    } else {
        if (!initDInput(dinput, &hwnd)) {
            timeEndPeriod(1);
            return 3;
        }
    }
    if (hwnd != nullptr && GetForegroundWindow() != hwnd) {
        std::cerr << "warning: probe window is not foreground\n";
    }

    std::ofstream file;
    std::ostream* out = &std::cout;
    if (!options.csv.empty()) {
        file.open(options.csv, std::ios::binary | std::ios::trunc);
        if (!file) {
            std::cerr << "cannot open csv: " << options.csv << "\n";
            timeEndPeriod(1);
            return 4;
        }
        out = &file;
    }
    printCsvHeader(*out);

    std::vector<std::vector<std::string>> trials;
    if (options.sweep) {
        for (const auto& key : kKeys) {
            trials.push_back({std::string(key.name)});
        }
    } else {
        std::vector<std::string> names = options.chordKeys;
        if (names.empty()) {
            names.push_back(options.key);
        }
        for (int t = 0; t < std::max(1, options.trials); ++t) {
            trials.push_back(names);
        }
    }

    const int hz = pollHz(options);
    const std::int64_t frameUs = hz > 0 ? (1000000LL / hz) : 0;
    for (int trial = 0; trial < static_cast<int>(trials.size()); ++trial) {
        std::vector<PendingKey> pending;
        bool valid = true;
        for (const auto& name : trials[static_cast<std::size_t>(trial)]) {
            const KeyDef* def = findKey(name);
            if (def == nullptr) {
                std::cerr << "unknown key: " << name << "\n";
                valid = false;
                break;
            }
            PendingKey item;
            item.def = def;
            pending.push_back(item);
        }
        if (!valid) {
            timeEndPeriod(1);
            return 5;
        }
        std::int64_t phaseWaitUs = 0;
        if (hz > 0) {
            // Sample a deterministic pseudo-random phase in the polling frame
            // so the measured latency covers the full poll interval offset.
            phaseWaitUs = (static_cast<std::int64_t>(trial + 1) * 7919LL) % frameUs;
            waitCadence(nowUs() + phaseWaitUs);
        }
        const std::int64_t downStartUs = nowUs();
        for (auto& item : pending) {
            sendStroke(api, options.device, item.def->set1, true,
                       &item.sendBeforeUs, &item.sendAfterUs);
        }
        std::vector<Received> got;
        std::vector<int> matched(pending.size(), -1);
        int matchedCount = 0;
        int pollIndex = 0;
        const std::int64_t deadlineUs = downStartUs + static_cast<std::int64_t>(options.timeoutMs) * 1000LL;
        while (matchedCount < static_cast<int>(pending.size()) && nowUs() < deadlineUs) {
            if (hz > 0) {
                waitCadence(downStartUs + (frameUs - phaseWaitUs) + frameUs * pollIndex);
            } else if (pollIndex > 0) {
                YieldProcessor();
            }
            const std::size_t before = got.size();
            pollOnce(options, sdl, dinput, &got, pending);
            for (std::size_t i = before; i < got.size(); ++i) {
                const Received& rec = got[i];
                const int keyIndex = rec.keyIndex;
                if (keyIndex < 0 || keyIndex >= static_cast<int>(pending.size())) {
                    continue;
                }
                if (matched[static_cast<std::size_t>(keyIndex)] < 0) {
                    matched[static_cast<std::size_t>(keyIndex)] =
                        static_cast<int>(i);
                    ++matchedCount;
                }
            }
            ++pollIndex;
        }
        // Keep the key down for hold-ms before releasing (not measured).
        if (options.holdMs > 0) {
            Sleep(static_cast<DWORD>(options.holdMs));
        }
        for (int i = 0; i < static_cast<int>(pending.size()); ++i) {
            const Received* rec = nullptr;
            if (matched[static_cast<std::size_t>(i)] >= 0) {
                rec = &got[static_cast<std::size_t>(matched[static_cast<std::size_t>(i)])];
            }
            emitRow(*out, options, trial, pending[static_cast<std::size_t>(i)].def->name,
                    pending[static_cast<std::size_t>(i)], rec);
        }
        drainAndSendUps(options, api, sdl, dinput, pending);
        if (!options.sweep && ((trial + 1) % 25 == 0)) {
            std::cerr << "trial " << (trial + 1) << "/" << trials.size() << "\n";
        }
    }

    if (dinput.keyboard != nullptr) {
        dinput.keyboard->Unacquire();
        dinput.keyboard->Release();
    }
    if (dinput.directInput != nullptr) {
        dinput.directInput->Release();
    }
    if (dinput.hwnd != nullptr) {
        DestroyWindow(dinput.hwnd);
    }
    if (sdl.window != nullptr) {
        SDL_DestroyWindow(sdl.window);
    }
    if (sdl.initialized) {
        SDL_Quit();
    }
    timeEndPeriod(1);
    return 0;
}
