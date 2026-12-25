// Receiving files and text dragged from other applications.
#include <atomic>
#include <new>

#include "platform/win32/win32_common.h"

#include <ole2.h>
#include <shellapi.h>

namespace tgf::win32 {
namespace {

FORMATETC format_of(CLIPFORMAT format) noexcept {
    return {format, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
}

class DropTarget final : public IDropTarget {
public:
    explicit DropTarget(Window::Impl& impl) noexcept : impl_(&impl) {}

    // The window detaches before it dies; OLE may still hold a reference.
    void detach() noexcept { impl_ = nullptr; }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (IsEqualIID(id, IID_IUnknown) || IsEqualIID(id, IID_IDropTarget)) {
            *out = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = --references_;
        if (!left) delete this;
        return left;
    }

    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect) override {
        FORMATETC files = format_of(CF_HDROP), text = format_of(CF_UNICODETEXT);
        accept_ = data && (data->QueryGetData(&files) == S_OK || data->QueryGetData(&text) == S_OK);
        *effect = accept_ ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD* effect) override {
        *effect = accept_ ? DROPEFFECT_COPY : DROPEFFECT_NONE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override { return S_OK; }

    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL point,
                                   DWORD* effect) override {
        *effect = DROPEFFECT_NONE;
        if (!data || !impl_) return S_OK;

        Event event;
        POINT p{point.x, point.y};
        ScreenToClient(hwnd_, &p);
        event.x = p.x;
        event.y = p.y;

        AddRef(); // the handler may destroy the window and revoke this target
        STGMEDIUM medium{};
        FORMATETC files = format_of(CF_HDROP), text = format_of(CF_UNICODETEXT);
        if (SUCCEEDED(data->GetData(&files, &medium))) {
            const auto drop = static_cast<HDROP>(medium.hGlobal);
            const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < count && impl_; ++i) {
                std::wstring path(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
                const UINT length =
                    DragQueryFileW(drop, i, path.data(), static_cast<UINT>(path.size()));
                const std::string utf8 = to_utf8(path.c_str(), static_cast<int>(length));
                event.type = EventType::DropFile;
                event.text = utf8.c_str();
                emit(*impl_, event);
            }
            ReleaseStgMedium(&medium);
            *effect = DROPEFFECT_COPY;
        } else if (SUCCEEDED(data->GetData(&text, &medium))) {
            if (const auto* wide = static_cast<const wchar_t*>(GlobalLock(medium.hGlobal))) {
                const std::size_t capacity = GlobalSize(medium.hGlobal) / sizeof(wchar_t);
                std::size_t length = 0;
                while (length < capacity && wide[length]) ++length;
                const std::string utf8 = to_utf8(wide, static_cast<int>(length));
                GlobalUnlock(medium.hGlobal);
                event.type = EventType::DropText;
                event.text = utf8.c_str();
                emit(*impl_, event);
                *effect = DROPEFFECT_COPY;
            }
            ReleaseStgMedium(&medium);
        }
        Release();
        return S_OK;
    }

    HWND hwnd_ = nullptr;

private:
    Window::Impl* impl_;
    std::atomic<ULONG> references_{1};
    bool accept_ = false;
};

} // namespace

void* register_drop_target(HWND hwnd, Window::Impl& impl) noexcept {
    auto* target = new (std::nothrow) DropTarget(impl);
    if (!target) return nullptr;
    target->hwnd_ = hwnd;
    if (FAILED(RegisterDragDrop(hwnd, target))) {
        target->Release();
        return nullptr;
    }
    return target;
}

void revoke_drop_target(HWND hwnd, void* pointer) noexcept {
    if (!pointer) return;
    auto* target = static_cast<DropTarget*>(pointer);
    target->detach();
    RevokeDragDrop(hwnd);
    target->Release();
}

} // namespace tgf::win32
