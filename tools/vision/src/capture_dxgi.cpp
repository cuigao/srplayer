#include "capture_dxgi.h"

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <future>
#include <sstream>

using Microsoft::WRL::ComPtr;

namespace srvision {
namespace {

long long queryQpc() {
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return counter.QuadPart;
}

template <typename T>
void releaseCom(T*& ptr) {
    if (ptr != nullptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

} // namespace

DxgiCapture::~DxgiCapture() {
    stop();
}

void DxgiCapture::setError(const std::string& error) {
    std::lock_guard<std::mutex> lock(errorMutex_);
    error_ = error;
}

std::string DxgiCapture::error() const {
    std::lock_guard<std::mutex> lock(errorMutex_);
    return error_;
}

bool DxgiCapture::start(const RectI& absRoi, Callback callback, std::string& error) {
    if (running_.load()) {
        error = "capture already running";
        return false;
    }
    callback_ = std::move(callback);
    {
        std::lock_guard<std::mutex> lock(errorMutex_);
        error_.clear();
    }
    running_.store(true);
    auto init = std::make_shared<std::promise<InitResult>>();
    auto future = init->get_future();
    const int centerX = absRoi.x + absRoi.w / 2;
    const int centerY = absRoi.y + absRoi.h / 2;
    thread_ = std::thread(&DxgiCapture::run, this, init, centerX, centerY);
    InitResult result = future.get();
    if (!result.ok) {
        running_.store(false);
        if (thread_.joinable()) {
            thread_.join();
        }
        error = result.error;
        return false;
    }
    error.clear();
    return true;
}

void DxgiCapture::stop() {
    running_.store(false);
    if (thread_.joinable()) {
        thread_.join();
    }
}

void DxgiCapture::run(std::shared_ptr<std::promise<InitResult>> init, int absCenterX, int absCenterY) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    auto finishInit = [&](bool ok, const std::string& error) {
        InitResult result;
        result.ok = ok;
        result.error = error;
        try {
            init->set_value(std::move(result));
        } catch (...) {
        }
    };

    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool coInitialized = SUCCEEDED(coHr);
    if (FAILED(coHr) && coHr != RPC_E_CHANGED_MODE) {
        finishInit(false, "CoInitializeEx failed: 0x" + std::to_string(static_cast<unsigned long>(coHr)));
        return;
    }

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> staging;
    int originX = 0;
    int originY = 0;
    int width = 0;
    int height = 0;

    auto cleanupCom = [&]() {
        staging.Reset();
        duplication.Reset();
        context.Reset();
        device.Reset();
        if (coInitialized) {
            CoUninitialize();
        }
    };

    // Locate the output containing the requested desktop point.
    ComPtr<IDXGIFactory1> factory;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(factory.GetAddressOf()));
    if (FAILED(hr)) {
        finishInit(false, "CreateDXGIFactory1 failed");
        cleanupCom();
        return;
    }

    ComPtr<IDXGIAdapter1> selectedAdapter;
    ComPtr<IDXGIOutput> selectedOutput;
    DXGI_OUTPUT_DESC selectedDesc{};
    for (UINT adapterIndex = 0;; ++adapterIndex) {
        ComPtr<IDXGIAdapter1> adapter;
        hr = factory->EnumAdapters1(adapterIndex, adapter.GetAddressOf());
        if (hr == DXGI_ERROR_NOT_FOUND) {
            break;
        }
        if (FAILED(hr)) {
            continue;
        }
        for (UINT outputIndex = 0;; ++outputIndex) {
            ComPtr<IDXGIOutput> output;
            hr = adapter->EnumOutputs(outputIndex, output.GetAddressOf());
            if (hr == DXGI_ERROR_NOT_FOUND) {
                break;
            }
            if (FAILED(hr)) {
                continue;
            }
            DXGI_OUTPUT_DESC desc{};
            if (FAILED(output->GetDesc(&desc)) || !desc.AttachedToDesktop) {
                continue;
            }
            const RECT& r = desc.DesktopCoordinates;
            if (absCenterX >= r.left && absCenterX < r.right && absCenterY >= r.top && absCenterY < r.bottom) {
                selectedAdapter = adapter;
                selectedOutput = output;
                selectedDesc = desc;
                break;
            }
        }
        if (selectedOutput != nullptr) {
            break;
        }
    }
    if (selectedOutput == nullptr) {
        finishInit(false, "no desktop-attached DXGI output contains the target window");
        cleanupCom();
        return;
    }

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL obtained{};
    hr = D3D11CreateDevice(selectedAdapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                           D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 1, D3D11_SDK_VERSION,
                           device.GetAddressOf(), &obtained, context.GetAddressOf());
    if (FAILED(hr)) {
        finishInit(false, "D3D11CreateDevice failed: 0x" + std::to_string(static_cast<unsigned long>(hr)));
        cleanupCom();
        return;
    }

    ComPtr<IDXGIOutput1> output1;
    hr = selectedOutput.As(&output1);
    if (FAILED(hr)) {
        finishInit(false, "QueryInterface(IDXGIOutput1) failed");
        cleanupCom();
        return;
    }
    hr = output1->DuplicateOutput(device.Get(), duplication.GetAddressOf());
    if (FAILED(hr)) {
        finishInit(false, "DuplicateOutput failed: 0x" + std::to_string(static_cast<unsigned long>(hr)));
        cleanupCom();
        return;
    }

    DXGI_OUTDUPL_DESC dupDesc{};
    duplication->GetDesc(&dupDesc);
    width = static_cast<int>(dupDesc.ModeDesc.Width);
    height = static_cast<int>(dupDesc.ModeDesc.Height);
    originX = selectedDesc.DesktopCoordinates.left;
    originY = selectedDesc.DesktopCoordinates.top;

    D3D11_TEXTURE2D_DESC textureDesc{};
    textureDesc.Width = static_cast<UINT>(width);
    textureDesc.Height = static_cast<UINT>(height);
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = dupDesc.ModeDesc.Format;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Usage = D3D11_USAGE_STAGING;
    textureDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    hr = device->CreateTexture2D(&textureDesc, nullptr, staging.GetAddressOf());
    if (FAILED(hr)) {
        finishInit(false, "CreateTexture2D(staging) failed: 0x" + std::to_string(static_cast<unsigned long>(hr)));
        cleanupCom();
        return;
    }

    finishInit(true, {});

    std::string failure;
    while (running_.load()) {
        DXGI_OUTDUPL_FRAME_INFO frameInfo{};
        ComPtr<IDXGIResource> desktopResource;
        hr = duplication->AcquireNextFrame(100, &frameInfo, desktopResource.GetAddressOf());
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) {
            continue;
        }
        if (FAILED(hr)) {
            if (hr == DXGI_ERROR_ACCESS_LOST) {
                failure = "DXGI_ERROR_ACCESS_LOST (desktop switched or display mode changed)";
            } else {
                failure = "AcquireNextFrame failed: 0x" + std::to_string(static_cast<unsigned long>(hr));
            }
            break;
        }
        const long long qpc = queryQpc();
        ComPtr<ID3D11Texture2D> desktopTexture;
        hr = desktopResource.As(&desktopTexture);
        if (FAILED(hr)) {
            duplication->ReleaseFrame();
            failure = "IDXGIResource is not an ID3D11Texture2D";
            break;
        }
        context->CopyResource(staging.Get(), desktopTexture.Get());
        desktopTexture.Reset();
        desktopResource.Reset();
        duplication->ReleaseFrame();

        D3D11_MAPPED_SUBRESOURCE mapped{};
        hr = context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
        if (FAILED(hr)) {
            failure = "Map(staging) failed: 0x" + std::to_string(static_cast<unsigned long>(hr));
            break;
        }
        FrameView frame;
        frame.bgra = static_cast<const std::uint8_t*>(mapped.pData);
        frame.pitch = static_cast<int>(mapped.RowPitch);
        frame.width = width;
        frame.height = height;
        frame.originX = originX;
        frame.originY = originY;
        frame.qpc = qpc;
        frame.presentQpc = frameInfo.LastPresentTime.QuadPart;
        try {
            if (callback_) {
                callback_(frame);
            }
        } catch (const std::exception& e) {
            failure = std::string("frame callback failed: ") + e.what();
            context->Unmap(staging.Get(), 0);
            break;
        } catch (...) {
            failure = "frame callback failed with unknown exception";
            context->Unmap(staging.Get(), 0);
            break;
        }
        context->Unmap(staging.Get(), 0);
    }

    if (!failure.empty()) {
        setError(failure);
    }
    running_.store(false);
    cleanupCom();
}

} // namespace srvision
