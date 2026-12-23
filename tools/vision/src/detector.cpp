#include "detector.h"

#include <windows.h>
#include <torch/script.h>
#include <torch/torch.h>
#include <torch/cuda.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace srvision {
namespace {

constexpr float kMean[3] = {0.485f, 0.456f, 0.406f};
constexpr float kStd[3] = {0.229f, 0.224f, 0.225f};

torch::Device parseDevice(const std::string& spec, std::string& name, std::string& error) {
    if (spec.empty() || spec == "cuda" || spec == "cuda:0") {
        name = "cuda:0";
        return torch::Device(torch::kCUDA, 0);
    }
    if (spec == "cpu") {
        name = "cpu";
        return torch::Device(torch::kCPU);
    }
    if (spec.rfind("cuda:", 0) == 0) {
        try {
            const int index = std::stoi(spec.substr(5));
            if (index < 0) {
                throw std::out_of_range("negative");
            }
            name = "cuda:" + std::to_string(index);
            return torch::Device(torch::kCUDA, static_cast<c10::DeviceIndex>(index));
        } catch (...) {
            error = "invalid CUDA device: " + spec;
            return torch::Device(torch::kCPU);
        }
    }
    error = "unsupported device (use cpu, cuda or cuda:N): " + spec;
    return torch::Device(torch::kCPU);
}

} // namespace

struct Detector::Impl {
    torch::jit::script::Module module;
    torch::Device device = torch::Device(torch::kCPU);
    ModelProfile profile;
    bool loaded = false;
    int inputW = 128;
    int inputH = 224;
};

Detector::Detector() : impl_(std::make_unique<Impl>()) {}
Detector::~Detector() = default;

bool Detector::load(const std::string& modelPath, const std::string& deviceSpec, const ModelProfile& profile,
                    std::string& error) {
    impl_->loaded = false;
    impl_->profile = profile;
    std::string deviceName;
    std::string deviceError;
    const torch::Device device = parseDevice(deviceSpec, deviceName, deviceError);
    if (!deviceError.empty()) {
        error = deviceError;
        return false;
    }
    if (device.is_cuda()) {
        // Make sure torch_cuda.dll is loaded and its static initializers have
        // registered the CUDA dispatch keys. MSVC drops unreferenced import
        // libraries, and TorchScript's aten::empty_strided otherwise fails with
        // "no CUDA kernel" even though LibTorch is a CUDA build.
        HMODULE cudaModule = LoadLibraryW(L"torch_cuda.dll");
        if (cudaModule == nullptr) {
            error = "cannot load torch_cuda.dll (add LibTorch lib/ to PATH): Win32 error " +
                std::to_string(GetLastError());
            return false;
        }
        if (!torch::cuda::is_available()) {
            error = "CUDA is not available (check LibTorch CUDA build/GPU driver)";
            return false;
        }
    }
    try {
        impl_->module = torch::jit::load(modelPath, device);
        // Traced modules are already in eval shape; srpn-cpp does not call
        // module.eval() either, so keep the exact legacy load path.
    } catch (const std::exception& e) {
        error = std::string("cannot load model '") + modelPath + "': " + e.what();
        return false;
    }
    impl_->device = device;
    impl_->loaded = true;
    modelPath_ = modelPath;
    deviceName_ = deviceName;
    error.clear();
    return true;
}

std::vector<Detection> Detector::detect(const std::uint8_t* cropBgra, int pitch, int w, int h) {
    if (!impl_->loaded) {
        throw std::runtime_error("detector is not loaded");
    }
    if (cropBgra == nullptr || w <= 0 || h <= 0 || pitch < w * 4) {
        throw std::runtime_error("invalid detector input buffer");
    }
    if (w != impl_->inputW || h != impl_->inputH) {
        throw std::runtime_error("detector input must be 128x224 (got " + std::to_string(w) + "x" +
                                 std::to_string(h) + ")");
    }

    const int plane = w * h;
    torch::Tensor input = torch::empty({1, 3, h, w}, torch::TensorOptions().dtype(torch::kFloat32));
    float* rPtr = input.data_ptr<float>() + 0 * plane;
    float* gPtr = input.data_ptr<float>() + 1 * plane;
    float* bPtr = input.data_ptr<float>() + 2 * plane;
    constexpr float inv255 = 1.0f / 255.0f;
    for (int y = 0; y < h; ++y) {
        const std::uint8_t* row = cropBgra + static_cast<std::size_t>(y) * pitch;
        const int rowOffset = y * w;
        for (int x = 0; x < w; ++x) {
            const std::uint8_t* px = row + x * 4;
            const int idx = rowOffset + x;
            rPtr[idx] = (static_cast<float>(px[2]) * inv255 - kMean[0]) / kStd[0];
            gPtr[idx] = (static_cast<float>(px[1]) * inv255 - kMean[1]) / kStd[1];
            bPtr[idx] = (static_cast<float>(px[0]) * inv255 - kMean[2]) / kStd[2];
        }
    }

    torch::NoGradGuard noGrad;
    torch::Tensor deviceInput = input.to(impl_->device);
    torch::IValue output = impl_->module.forward({deviceInput});
    if (!output.isTuple()) {
        throw std::runtime_error("detector output is not a tuple");
    }
    const auto tuple = output.toTuple();
    if (tuple->elements().size() < 2) {
        throw std::runtime_error("detector output tuple has fewer than 2 elements");
    }
    const torch::Tensor confLogits = tuple->elements()[0].toTensor();
    const torch::Tensor clsLogits = tuple->elements()[1].toTensor();
    if (confLogits.dim() != 2 || clsLogits.dim() != 3) {
        throw std::runtime_error("detector output shapes are not [B,W] and [B,C,W]");
    }
    const int64_t batch = confLogits.size(0);
    const int64_t width = confLogits.size(1);
    const int64_t classes = clsLogits.size(1);
    if (batch < 1 || clsLogits.size(0) != batch || clsLogits.size(2) != width) {
        throw std::runtime_error("detector output shape mismatch");
    }

    torch::Tensor confSig = torch::sigmoid(confLogits.to(torch::kCPU).to(torch::kFloat32)).contiguous();
    torch::Tensor clsSig = torch::sigmoid(clsLogits.to(torch::kCPU).to(torch::kFloat32)).contiguous();
    const float* conf = confSig.data_ptr<float>();
    const float* cls = clsSig.data_ptr<float>();

    const float confThresh = static_cast<float>(impl_->profile.confThresh);
    const float clsThresh = static_cast<float>(impl_->profile.clsThresh);
    const float minDistance = static_cast<float>(impl_->profile.minDistance);
    const int maxPosActive = impl_->profile.maxPosActive;

    std::vector<Detection> detections;
    for (int64_t i = 0; i < width; ++i) {
        const float confVal = conf[i];
        if (!(confVal > confThresh)) {
            continue;
        }
        for (int64_t c = 0; c < classes; ++c) {
            const float clsVal = cls[c * width + i];
            if (clsVal > clsThresh) {
                Detection det;
                det.x = static_cast<float>(i);
                det.cls = static_cast<int>(c);
                det.conf = confVal;
                det.prob = clsVal;
                det.score = confVal * clsVal;
                detections.push_back(det);
            }
        }
    }

    std::sort(detections.begin(), detections.end(), [](const Detection& a, const Detection& b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        if (a.x != b.x) {
            return a.x < b.x;
        }
        return a.cls < b.cls;
    });

    struct Used {
        float x;
        int cls;
    };
    std::vector<Detection> keep;
    std::vector<Used> used;
    for (const auto& det : detections) {
        bool tooClose = false;
        int posActiveCount = 0;
        for (const auto& u : used) {
            if (std::abs(det.x - u.x) < minDistance / 2.0f) {
                ++posActiveCount;
                if (posActiveCount >= maxPosActive) {
                    tooClose = true;
                    break;
                }
                if (u.cls == det.cls) {
                    tooClose = true;
                    break;
                }
            }
        }
        if (!tooClose) {
            keep.push_back(det);
            used.push_back({det.x, det.cls});
        }
    }
    std::sort(keep.begin(), keep.end(), [](const Detection& a, const Detection& b) {
        if (a.x != b.x) {
            return a.x < b.x;
        }
        return a.cls < b.cls;
    });
    return keep;
}

bool Detector::warmup(int frames, std::string& error) {
    try {
        std::vector<std::uint8_t> zeros(static_cast<std::size_t>(impl_->inputW) * impl_->inputH * 4, 0);
        for (int i = 0; i < frames; ++i) {
            (void)detect(zeros.data(), impl_->inputW * 4, impl_->inputW, impl_->inputH);
        }
    } catch (const std::exception& e) {
        error = std::string("detector warmup failed: ") + e.what();
        return false;
    }
    error.clear();
    return true;
}

} // namespace srvision
