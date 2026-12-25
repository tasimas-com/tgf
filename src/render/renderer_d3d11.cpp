#include <new>

#include "platform/win32/win32_common.h"
#include "render/renderer.h"

#include <d3d11.h>
#include <dxgi1_2.h>

namespace tgf::detail {
namespace {

template <class T>
void release(T*& p) noexcept {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

class D3D11Renderer final : public Renderer {
public:
    explicit D3D11Renderer(HWND hwnd) noexcept : hwnd_(hwnd) {}
    ~D3D11Renderer() override { shutdown(); }

    bool init() noexcept {
        // Feature level 9.1 and up keeps very old GPUs usable.
        const D3D_FEATURE_LEVEL levels[] = {
            D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0,
            D3D_FEATURE_LEVEL_9_3,  D3D_FEATURE_LEVEL_9_1};
        const D3D_DRIVER_TYPE types[] = {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP};

        for (D3D_DRIVER_TYPE type : types) {
            if (SUCCEEDED(D3D11CreateDevice(nullptr, type, nullptr,
                                            D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                                            ARRAYSIZE(levels), D3D11_SDK_VERSION, &device_,
                                            nullptr, &context_))) {
                warp_ = type == D3D_DRIVER_TYPE_WARP;
                break;
            }
        }
        return device_ && create_swapchain() && create_target();
    }

    bool resize(int width, int height) noexcept override {
        if (width <= 0 || height <= 0) return false;
        if (!swapchain_) return false;
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        release(target_);
        if (FAILED(swapchain_->ResizeBuffers(0, static_cast<UINT>(width),
                                             static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, 0)))
            return false;
        return create_target();
    }

    bool clear_and_present(Color c) noexcept override {
        // A driver reset or update removes the device: rebuild and draw once more.
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (!target_ && !recover()) return false;
            const float rgba[4] = {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
            context_->OMSetRenderTargets(1, &target_, nullptr);
            context_->ClearRenderTargetView(target_, rgba);
            const HRESULT hr = swapchain_->Present(1, 0);
            if (hr != DXGI_ERROR_DEVICE_REMOVED && hr != DXGI_ERROR_DEVICE_RESET)
                return SUCCEEDED(hr);
            shutdown();
        }
        return false;
    }

    Backend backend() const noexcept override { return Backend::D3D11; }
    const char* name() const noexcept override { return warp_ ? "d3d11-warp" : "d3d11-hardware"; }

private:
    bool recover() noexcept {
        shutdown();
        if (init()) return true;
        shutdown();
        return false;
    }

    void shutdown() noexcept {
        if (context_) context_->ClearState();
        release(target_);
        release(swapchain_);
        release(context_);
        release(device_);
    }

    bool create_swapchain() noexcept {
        IDXGIDevice* dxgi_device = nullptr;
        IDXGIAdapter* adapter = nullptr;
        IDXGIFactory2* factory = nullptr;

        bool ok = SUCCEEDED(device_->QueryInterface(__uuidof(IDXGIDevice),
                                                    reinterpret_cast<void**>(&dxgi_device))) &&
                  SUCCEEDED(dxgi_device->GetAdapter(&adapter)) &&
                  SUCCEEDED(adapter->GetParent(__uuidof(IDXGIFactory2),
                                               reinterpret_cast<void**>(&factory)));
        if (ok) {
            DXGI_SWAP_CHAIN_DESC1 desc{};
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 2;
            desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
            ok = SUCCEEDED(factory->CreateSwapChainForHwnd(device_, hwnd_, &desc, nullptr,
                                                           nullptr, &swapchain_));
            if (!ok) { // older drivers without flip model
                desc.BufferCount = 1;
                desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
                ok = SUCCEEDED(factory->CreateSwapChainForHwnd(device_, hwnd_, &desc, nullptr,
                                                               nullptr, &swapchain_));
            }
        }
        release(factory);
        release(adapter);
        release(dxgi_device);
        return ok;
    }

    bool create_target() noexcept {
        ID3D11Texture2D* back = nullptr;
        if (FAILED(swapchain_->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                         reinterpret_cast<void**>(&back))))
            return false;
        const HRESULT hr = device_->CreateRenderTargetView(back, nullptr, &target_);
        back->Release();
        return SUCCEEDED(hr);
    }

    HWND hwnd_;
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain1* swapchain_ = nullptr;
    ID3D11RenderTargetView* target_ = nullptr;
    bool warp_ = false;
};

} // namespace

Renderer* create_gpu_renderer(void* target) noexcept {
    auto* r = new (std::nothrow) D3D11Renderer(static_cast<HWND>(target));
    if (r && !r->init()) {
        delete r;
        return nullptr;
    }
    return r;
}

} // namespace tgf::detail
