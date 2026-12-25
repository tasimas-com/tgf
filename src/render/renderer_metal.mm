#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <new>

#include "render/renderer.h"

namespace tgf::detail {
namespace {

class MetalRenderer final : public Renderer {
public:
    MetalRenderer(NSView* view, id<MTLDevice> device, id<MTLCommandQueue> queue) noexcept
        : view_(view), queue_(queue), layer_([CAMetalLayer layer]) {
        layer_.device = device;
        layer_.pixelFormat = MTLPixelFormatBGRA8Unorm;
        layer_.framebufferOnly = YES;
        view_.wantsLayer = NO;
        view_.layer = layer_;
        view_.wantsLayer = YES;
    }

    bool resize(int width, int height) noexcept override {
        if (width <= 0 || height <= 0) return false;
        layer_.contentsScale = view_.window ? view_.window.backingScaleFactor : 1.0;
        layer_.drawableSize = CGSizeMake(width, height);
        return true;
    }

    bool clear_and_present(Color color) noexcept override {
        @autoreleasepool {
            id<CAMetalDrawable> drawable = [layer_ nextDrawable];
            if (!drawable) { // normal for a window nobody can see
                NSWindow* window = view_.window;
                return !window || !window.visible ||
                       !(window.occlusionState & NSWindowOcclusionStateVisible);
            }
            MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];
            pass.colorAttachments[0].texture = drawable.texture;
            pass.colorAttachments[0].loadAction = MTLLoadActionClear;
            pass.colorAttachments[0].storeAction = MTLStoreActionStore;
            pass.colorAttachments[0].clearColor = MTLClearColorMake(
                color.r / 255.0, color.g / 255.0, color.b / 255.0, color.a / 255.0);
            id<MTLCommandBuffer> commands = [queue_ commandBuffer];
            id<MTLRenderCommandEncoder> encoder =
                [commands renderCommandEncoderWithDescriptor:pass];
            if (!encoder) return false;
            [encoder endEncoding];
            [commands presentDrawable:drawable];
            [commands commit];
            return true;
        }
    }

    Backend backend() const noexcept override { return Backend::Metal; }
    const char* name() const noexcept override { return "metal"; }

private:
    NSView* view_;
    id<MTLCommandQueue> queue_;
    CAMetalLayer* layer_;
};

} // namespace

Renderer* create_gpu_renderer(void* target) noexcept {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (!device) return nullptr;
    id<MTLCommandQueue> queue = [device newCommandQueue];
    if (!queue) return nullptr;
    return new (std::nothrow) MetalRenderer((__bridge NSView*)target, device, queue);
}

} // namespace tgf::detail
