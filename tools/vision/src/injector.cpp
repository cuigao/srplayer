#include "injector.h"
#include "window_target.h"

#include <sstream>

namespace srvision {
namespace {

struct InterceptionKeyStroke {
    unsigned short code;
    unsigned short state;
    unsigned int information;
};

// Set 1 scan codes in the same order as KEYSET_FULL / KEYSET_EASY order used
// by srpn-cpp (index 0..29).
constexpr unsigned short kScanCodes[30] = {
    0x1E, 0x1F, 0x20, 0x21, 0x24, 0x25, 0x26, 0x27, 0x22, 0x23, // A S D F J K L ; G H
    0x10, 0x11, 0x12, 0x13, 0x16, 0x17, 0x18, 0x19, 0x14, 0x15, // Q W E R U I O P T Y
    0x2C, 0x2D, 0x2E, 0x2F, 0x32, 0x33, 0x34, 0x35, 0x30, 0x31, // Z X C V M , . / B N
};
constexpr char kKeyChars[30] = {
    'a', 's', 'd', 'f', 'j', 'k', 'l', ';', 'g', 'h',
    'q', 'w', 'e', 'r', 'u', 'i', 'o', 'p', 't', 'y',
    'z', 'x', 'c', 'v', 'm', ',', '.', '/', 'b', 'n',
};
constexpr unsigned short kStateDown = 0x00;
constexpr unsigned short kStateUp = 0x01;

using Context = void;
using CreateContextFn = Context* (*)();
using DestroyContextFn = void (*)(Context*);
using IsKeyboardFn = int (*)(int);
using SendFn = int (*)(Context*, int, const InterceptionKeyStroke*, unsigned int);

} // namespace

struct Injector::InterceptionApi {
    HMODULE module = nullptr;
    Context* context = nullptr;
    CreateContextFn create = nullptr;
    DestroyContextFn destroy = nullptr;
    IsKeyboardFn isKeyboard = nullptr;
    SendFn send = nullptr;
};

Injector::~Injector() {
    releaseAll();
    if (api_ != nullptr) {
        if (api_->context != nullptr && api_->destroy != nullptr) {
            api_->destroy(api_->context);
            api_->context = nullptr;
        }
        if (api_->module != nullptr) {
            FreeLibrary(api_->module);
            api_->module = nullptr;
        }
        delete api_;
        api_ = nullptr;
    }
}

char Injector::keyChar(int ikey) {
    return isKeyValid(ikey) ? kKeyChars[ikey] : '?';
}

bool Injector::isKeyDown(int ikey) const {
    return isKeyValid(ikey) && down_[static_cast<std::size_t>(ikey)];
}

bool Injector::init(const std::string& dllPath, int requestedDevice, bool dryRun, std::string& error) {
    dryRun_ = dryRun;
    dllPath_ = dllPath;
    device_ = 0;
    deviceName_.clear();
    lastError_.clear();
    error.clear();
    if (dryRun) {
        deviceName_ = "dry-run";
        return true;
    }
    if (dllPath.empty()) {
        error = "Interception DLL path is empty (use --interception-dll or INTERCEPTION_DLL)";
        return false;
    }
    api_ = new InterceptionApi();
    api_->module = LoadLibraryW(wideFromUtf8(dllPath).c_str());
    if (api_->module == nullptr) {
        error = "cannot load Interception DLL: " + dllPath;
        delete api_;
        api_ = nullptr;
        return false;
    }
    api_->create = reinterpret_cast<CreateContextFn>(GetProcAddress(api_->module, "interception_create_context"));
    api_->destroy = reinterpret_cast<DestroyContextFn>(GetProcAddress(api_->module, "interception_destroy_context"));
    api_->isKeyboard = reinterpret_cast<IsKeyboardFn>(GetProcAddress(api_->module, "interception_is_keyboard"));
    api_->send = reinterpret_cast<SendFn>(GetProcAddress(api_->module, "interception_send"));
    if (!api_->create || !api_->destroy || !api_->isKeyboard || !api_->send) {
        error = "Interception DLL is missing required entry points: " + dllPath;
        FreeLibrary(api_->module);
        delete api_;
        api_ = nullptr;
        return false;
    }
    api_->context = api_->create();
    if (api_->context == nullptr) {
        error = "interception_create_context failed (is the Interception driver installed?)";
        FreeLibrary(api_->module);
        delete api_;
        api_ = nullptr;
        return false;
    }
    if (requestedDevice > 0) {
        if (!api_->isKeyboard(requestedDevice)) {
            error = "Interception device " + std::to_string(requestedDevice) + " is not a keyboard";
            return false;
        }
        device_ = requestedDevice;
    } else {
        for (int candidate = 1; candidate <= 10; ++candidate) {
            if (api_->isKeyboard(candidate)) {
                device_ = candidate;
                break;
            }
        }
        if (device_ == 0) {
            error = "no Interception keyboard device found in 1..10";
            return false;
        }
    }
    deviceName_ = "interception:" + std::to_string(device_);
    return true;
}

bool Injector::sendStroke(int ikey, bool down, std::string& error) {
    if (!isKeyValid(ikey)) {
        error = "invalid key index " + std::to_string(ikey);
        return false;
    }
    if (dryRun_) {
        return true;
    }
    if (api_ == nullptr || api_->context == nullptr || api_->send == nullptr) {
        error = "injector is not initialized";
        return false;
    }
    InterceptionKeyStroke stroke{};
    stroke.code = kScanCodes[static_cast<std::size_t>(ikey)];
    stroke.state = down ? kStateDown : kStateUp;
    stroke.information = 0;
    const int sent = api_->send(api_->context, device_, &stroke, 1);
    if (sent != 1) {
        error = std::string("interception_send(") + (down ? "down" : "up") + ") returned " +
            std::to_string(sent) + " for key " + keyChar(ikey);
        lastError_ = error;
        return false;
    }
    return true;
}

bool Injector::press(int ikey, std::string& error) {
    error.clear();
    if (!isKeyValid(ikey)) {
        error = "invalid key index " + std::to_string(ikey);
        return false;
    }
    if (down_[static_cast<std::size_t>(ikey)]) {
        return true;
    }
    if (!sendStroke(ikey, true, error)) {
        return false;
    }
    down_[static_cast<std::size_t>(ikey)] = true;
    return true;
}

bool Injector::release(int ikey, std::string& error) {
    error.clear();
    if (!isKeyValid(ikey)) {
        error = "invalid key index " + std::to_string(ikey);
        return false;
    }
    if (!down_[static_cast<std::size_t>(ikey)]) {
        return true;
    }
    if (!sendStroke(ikey, false, error)) {
        return false;
    }
    down_[static_cast<std::size_t>(ikey)] = false;
    return true;
}

void Injector::releaseAll() {
    for (int i = 0; i < kKeyCount; ++i) {
        if (down_[static_cast<std::size_t>(i)]) {
            std::string ignored;
            (void)release(i, ignored);
        }
    }
}

} // namespace srvision
