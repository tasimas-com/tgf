#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include <new>

#include "render/renderer.h"
#include "tgf/framebuffer.h"

namespace tgf::detail {
namespace {

class CpuRenderer final : public Renderer {
public:
    explicit CpuRenderer(NSView* view) noexcept : view_(view), layer_([CALayer layer]) {
        view_.wantsLayer = NO;
        view_.layer = layer_; // a hosted layer: AppKit never draws over it
        view_.wantsLayer = YES;
    }
    ~CpuRenderer() override { CGColorSpaceRelease(space_); }

    bool resize(int width, int height) noexcept override {
        layer_.contentsScale = view_.window ? view_.window.backingScaleFactor : 1.0;
        return fb_.resize(width, height);
    }

    bool clear_and_present(Color color) noexcept override {
        if (!fb_.pixels() || !space_) return false;
        fb_.clear(color);
        const std::size_t row = static_cast<std::size_t>(fb_.width()) * 4;
        CFDataRef data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(fb_.pixels()),
                                      static_cast<CFIndex>(row * static_cast<std::size_t>(fb_.height())));
        if (!data) return false;
        CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
        CFRelease(data);
        if (!provider) return false;
        const CGBitmapInfo info = static_cast<CGBitmapInfo>(
            static_cast<std::uint32_t>(kCGBitmapByteOrder32Little) |
            static_cast<std::uint32_t>(kCGImageAlphaNoneSkipFirst));
        CGImageRef image = CGImageCreate(static_cast<std::size_t>(fb_.width()),
                                         static_cast<std::size_t>(fb_.height()), 8, 32, row,
                                         space_, info, provider, nullptr, false,
                                         kCGRenderingIntentDefault);
        CGDataProviderRelease(provider);
        if (!image) return false;
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        layer_.contents = (__bridge_transfer id)image;
        [CATransaction commit];
        return true;
    }

    Backend backend() const noexcept override { return Backend::Cpu; }
    const char* name() const noexcept override { return "cpu"; }

private:
    NSView* view_;
    CALayer* layer_;
    CGColorSpaceRef space_ = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    Framebuffer fb_;
};

} // namespace

Renderer* create_cpu_renderer(void* target) noexcept {
    return new (std::nothrow) CpuRenderer((__bridge NSView*)target);
}

} // namespace tgf::detail
