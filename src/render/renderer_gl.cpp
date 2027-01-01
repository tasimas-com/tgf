// OpenGL through GLX. libGL is loaded at run time, so TGF also starts on
// computers without it (and then draws with the processor).
#include <dlfcn.h>

#include <cstring>
#include <new>

#include "platform/x11/x11_common.h"
#include "render/renderer.h"

namespace tgf::detail {
namespace {

struct Gl {
    using Context = void*;
    using Config = void*;
    Config* (*choose)(Display*, int, const int*, int*) = nullptr;
    int (*attribute)(Display*, Config, int, int*) = nullptr;
    Context (*create)(Display*, Config, int, Context, int) = nullptr;
    int (*make_current)(Display*, XID, Context) = nullptr;
    void (*swap)(Display*, XID) = nullptr;
    void (*destroy)(Display*, Context) = nullptr;
    const unsigned char* (*get_string)(unsigned) = nullptr;
    void (*clear_color)(float, float, float, float) = nullptr;
    void (*clear)(unsigned) = nullptr;
    void (*viewport)(int, int, int, int) = nullptr;
    bool ok = false;
};

const Gl& gl() noexcept {
    static const Gl api = [] {
        Gl g;
        void* library = dlopen("libGL.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!library) return g;
        const auto load = [library](auto& f, const char* name) {
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(dlsym(library, name));
            return f != nullptr;
        };
        g.ok = load(g.choose, "glXChooseFBConfig") & load(g.attribute, "glXGetFBConfigAttrib") &
               load(g.create, "glXCreateNewContext") & load(g.make_current, "glXMakeCurrent") &
               load(g.swap, "glXSwapBuffers") & load(g.destroy, "glXDestroyContext") &
               load(g.get_string, "glGetString") & load(g.clear_color, "glClearColor") &
               load(g.clear, "glClear") & load(g.viewport, "glViewport");
        return g;
    }();
    return api;
}

class GlRenderer final : public Renderer {
public:
    GlRenderer(const x11::NativeTarget& target, Gl::Context context, bool software) noexcept
        : t_(target), context_(context), software_(software) {}
    ~GlRenderer() override {
        gl().make_current(t_.dpy, 0, nullptr);
        gl().destroy(t_.dpy, context_);
    }

    bool resize(int width, int height) noexcept override {
        width_ = width;
        height_ = height;
        return width > 0 && height > 0;
    }

    bool clear_and_present(Color color) noexcept override {
        if (!gl().make_current(t_.dpy, t_.window, context_)) return false;
        gl().viewport(0, 0, width_, height_);
        gl().clear_color(color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f);
        gl().clear(0x4000 /* GL_COLOR_BUFFER_BIT */);
        gl().swap(t_.dpy, t_.window);
        return true;
    }

    Backend backend() const noexcept override { return Backend::OpenGL; }
    const char* name() const noexcept override {
        return software_ ? "opengl-software" : "opengl-hardware";
    }

private:
    x11::NativeTarget t_;
    Gl::Context context_;
    bool software_;
    int width_ = 0, height_ = 0;
};

} // namespace

Renderer* create_gpu_renderer(void* target_pointer) noexcept {
    const auto& target = *static_cast<x11::NativeTarget*>(target_pointer);
    const Gl& g = gl();
    if (!g.ok) return nullptr;
    // GLX constants: window drawable, RGBA, double buffered.
    const int wanted[] = {0x8010, 1, 0x8011, 1, 5, True, 0x8012, True, 0};
    int count = 0;
    Gl::Config* configs = g.choose(target.dpy, DefaultScreen(target.dpy), wanted, &count);
    if (!configs) return nullptr;
    Gl::Config match = nullptr;
    const auto visual = static_cast<int>(XVisualIDFromVisual(target.visual));
    for (int i = 0; i < count && !match; ++i) {
        int id = 0;
        if (g.attribute(target.dpy, configs[i], 0x800B /* GLX_VISUAL_ID */, &id) == 0 &&
            id == visual)
            match = configs[i];
    }
    XFree(configs);
    if (!match) return nullptr;
    Gl::Context context = g.create(target.dpy, match, 0x8014 /* RGBA */, nullptr, True);
    if (!context) return nullptr;
    if (!g.make_current(target.dpy, target.window, context)) {
        g.destroy(target.dpy, context);
        return nullptr;
    }
    const auto* name = reinterpret_cast<const char*>(g.get_string(0x1F01 /* GL_RENDERER */));
    const bool software = name && (std::strstr(name, "llvmpipe") || std::strstr(name, "softpipe") ||
                                   std::strstr(name, "Software") || std::strstr(name, "SWR"));
    auto* renderer = new (std::nothrow) GlRenderer(target, context, software);
    if (!renderer) g.destroy(target.dpy, context);
    return renderer;
}

} // namespace tgf::detail
