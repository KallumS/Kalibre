// kf::gpu on Linux: a batch drawn by OpenGL 3.3 (stage 5, layer 5, decision 0196).
// docs/framework/gpu.md. The same shaders as the Mac's and Windows' (GpuMetal.mm,
// GpuD3D11.cpp), in GLSL, and the same steps. OpenGL is reached without its
// headers or a link to it: EGL is opened when the renderer starts (an X11 or
// Wayland desktop, or none: Mesa's "surfaceless"), and every function looked up.
// The Mac builds it too, through CGL, so its tests run where Kalibre is made.

#include "Gpu.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include <dlfcn.h>

#if defined (__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/OpenGL.h>
#endif

namespace kf::gpu
{
namespace
{
// The little of OpenGL 3.3 this needs, by its numbers (from the OpenGL registry).
namespace gl
{
using Enum = unsigned int;
using Uint = unsigned int;
using Int = int;
using Sizei = int;
using Bitfield = unsigned int;
using Boolean = unsigned char;
using Sizeiptr = std::ptrdiff_t;
using Intptr = std::ptrdiff_t;

constexpr Enum TRIANGLES = 0x0004, ARRAY_BUFFER = 0x8892, STREAM_DRAW = 0x88E0, FLOAT = 0x1406, UNSIGNED_INT = 0x1405,
               UNSIGNED_BYTE = 0x1401, TEXTURE_2D = 0x0DE1, RGBA8 = 0x8058, BGRA = 0x80E1, TEXTURE_MIN_FILTER = 0x2801,
               TEXTURE_MAG_FILTER = 0x2800, NEAREST = 0x2600, TEXTURE0 = 0x84C0, FRAMEBUFFER = 0x8D40,
               READ_FRAMEBUFFER = 0x8CA8, DRAW_FRAMEBUFFER = 0x8CA9, RENDERBUFFER = 0x8D41, COLOR_ATTACHMENT0 = 0x8CE0,
               DEPTH_STENCIL_ATTACHMENT = 0x821A, DEPTH24_STENCIL8 = 0x88F0, FRAMEBUFFER_COMPLETE = 0x8CD5,
               SCISSOR_TEST = 0x0C11, STENCIL_TEST = 0x0B90, BLEND = 0x0BE2, DEPTH_TEST = 0x0B71, CULL_FACE = 0x0B44,
               ONE = 1, ONE_MINUS_SRC_ALPHA = 0x0303, FRONT = 0x0404, BACK = 0x0405, KEEP = 0x1E00, ZERO = 0,
               INCR_WRAP = 0x8507, DECR_WRAP = 0x8508, ALWAYS = 0x0207, NOTEQUAL = 0x0205, VERTEX_SHADER = 0x8B31,
               FRAGMENT_SHADER = 0x8B30, COMPILE_STATUS = 0x8B81, LINK_STATUS = 0x8B82, PACK_ALIGNMENT = 0x0D05,
               UNPACK_ALIGNMENT = 0x0CF5, MAX_SAMPLES = 0x8D57, RENDERER = 0x1F01, FRAMEBUFFER_SRGB = 0x8DB9;
constexpr Bitfield COLOR_BUFFER_BIT = 0x4000, STENCIL_BUFFER_BIT = 0x0400;

#define KF_GL_FUNCTIONS(X) \
    X (Enum, GetError, ()) \
    X (void, GetIntegerv, (Enum, Int*)) \
    X (const unsigned char*, GetString, (Enum)) \
    X (void, Enable, (Enum)) \
    X (void, Disable, (Enum)) \
    X (void, Viewport, (Int, Int, Sizei, Sizei)) \
    X (void, Scissor, (Int, Int, Sizei, Sizei)) \
    X (void, ClearColor, (float, float, float, float)) \
    X (void, ClearStencil, (Int)) \
    X (void, Clear, (Bitfield)) \
    X (void, ColorMask, (Boolean, Boolean, Boolean, Boolean)) \
    X (void, BlendFunc, (Enum, Enum)) \
    X (void, StencilFunc, (Enum, Int, Uint)) \
    X (void, StencilOp, (Enum, Enum, Enum)) \
    X (void, StencilOpSeparate, (Enum, Enum, Enum, Enum)) \
    X (void, StencilMask, (Uint)) \
    X (Uint, CreateShader, (Enum)) \
    X (void, ShaderSource, (Uint, Sizei, const char* const*, const Int*)) \
    X (void, CompileShader, (Uint)) \
    X (void, GetShaderiv, (Uint, Enum, Int*)) \
    X (void, GetShaderInfoLog, (Uint, Sizei, Sizei*, char*)) \
    X (Uint, CreateProgram, ()) \
    X (void, AttachShader, (Uint, Uint)) \
    X (void, LinkProgram, (Uint)) \
    X (void, GetProgramiv, (Uint, Enum, Int*)) \
    X (void, DeleteShader, (Uint)) \
    X (void, UseProgram, (Uint)) \
    X (Int, GetUniformLocation, (Uint, const char*)) \
    X (void, Uniform2f, (Int, float, float)) \
    X (void, Uniform4f, (Int, float, float, float, float)) \
    X (void, Uniform1i, (Int, Int)) \
    X (void, GenVertexArrays, (Sizei, Uint*)) \
    X (void, BindVertexArray, (Uint)) \
    X (void, GenBuffers, (Sizei, Uint*)) \
    X (void, BindBuffer, (Enum, Uint)) \
    X (void, BufferData, (Enum, Sizeiptr, const void*, Enum)) \
    X (void, EnableVertexAttribArray, (Uint)) \
    X (void, VertexAttribPointer, (Uint, Int, Enum, Boolean, Sizei, const void*)) \
    X (void, VertexAttribIPointer, (Uint, Int, Enum, Sizei, const void*)) \
    X (void, VertexAttribDivisor, (Uint, Uint)) \
    X (void, DrawArrays, (Enum, Int, Sizei)) \
    X (void, DrawArraysInstanced, (Enum, Int, Sizei, Sizei)) \
    X (void, GenTextures, (Sizei, Uint*)) \
    X (void, BindTexture, (Enum, Uint)) \
    X (void, TexImage2D, (Enum, Int, Int, Sizei, Sizei, Int, Enum, Enum, const void*)) \
    X (void, TexParameteri, (Enum, Enum, Int)) \
    X (void, DeleteTextures, (Sizei, const Uint*)) \
    X (void, ActiveTexture, (Enum)) \
    X (void, GenFramebuffers, (Sizei, Uint*)) \
    X (void, BindFramebuffer, (Enum, Uint)) \
    X (void, FramebufferRenderbuffer, (Enum, Enum, Enum, Uint)) \
    X (Enum, CheckFramebufferStatus, (Enum)) \
    X (void, DeleteFramebuffers, (Sizei, const Uint*)) \
    X (void, GenRenderbuffers, (Sizei, Uint*)) \
    X (void, BindRenderbuffer, (Enum, Uint)) \
    X (void, RenderbufferStorage, (Enum, Enum, Sizei, Sizei)) \
    X (void, RenderbufferStorageMultisample, (Enum, Sizei, Enum, Sizei, Sizei)) \
    X (void, DeleteRenderbuffers, (Sizei, const Uint*)) \
    X (void, BlitFramebuffer, (Int, Int, Int, Int, Int, Int, Int, Int, Bitfield, Enum)) \
    X (void, ReadPixels, (Int, Int, Sizei, Sizei, Enum, Enum, void*)) \
    X (void, PixelStorei, (Enum, Int))

struct Functions
{
#define KF_GL_MEMBER(ret, name, args) ret (*name) args = nullptr;
    KF_GL_FUNCTIONS (KF_GL_MEMBER)
#undef KF_GL_MEMBER

    template <typename Find> bool load (Find&& find)
    {
        bool all = true;
#define KF_GL_LOAD(ret, name, args) name = reinterpret_cast<ret (*) args> (find ("gl" #name)); all = all && name != nullptr;
        KF_GL_FUNCTIONS (KF_GL_LOAD)
#undef KF_GL_LOAD
        return all;
    }
};
}

const char* const shapeVertexSource = R"(#version 330 core
layout (location = 0) in vec4 quad;
layout (location = 1) in vec4 shape;
layout (location = 2) in vec4 colour;
layout (location = 3) in vec2 cornerThickness;
layout (location = 4) in uvec2 kindPicture;
uniform vec2 size;
flat out vec4 vQuad;
flat out vec4 vShape;
flat out vec4 vColour;
flat out vec2 vCornerThickness;
flat out uint vKind;

// The quad's six corners, two triangles: xy, zy, xw, then zy, zw, xw.
vec2 corner (vec4 r, int v)
{
    return vec2 ((v == 1 || v == 3 || v == 4) ? r.z : r.x, (v == 2 || v == 4 || v == 5) ? r.w : r.y);
}

void main()
{
    vec2 p = corner (quad, gl_VertexID);
    gl_Position = vec4 (p.x / size.x * 2.0 - 1.0, 1.0 - p.y / size.y * 2.0, 0.0, 1.0);
    vQuad = quad;
    vShape = shape;
    vColour = colour;
    vCornerThickness = cornerThickness;
    vKind = kindPicture.x;
}
)";

const char* const shapeFragmentSource = R"(#version 330 core
uniform vec2 size;
uniform vec4 clip;   // x0, y0, x1, y1 from the top: the scissor's, kept exactly here too
uniform sampler2D picture;
flat in vec4 vQuad;
flat in vec4 vShape;
flat in vec4 vColour;
flat in vec2 vCornerThickness;
flat in uint vKind;
layout (location = 0) out vec4 result;

// How much of a pixel (a unit square round p) a band from a to b covers, along one line.
float span (float p, float a, float b) { return clamp (min (p + 0.5, b) - max (p - 0.5, a), 0.0, 1.0); }

float roundedBox (vec2 p, vec4 box, float r)
{
    vec2 c = (box.xy + box.zw) * 0.5, h = (box.zw - box.xy) * 0.5;
    vec2 q = abs (p - c) - (h - r);
    return length (max (q, 0.0)) + min (max (q.x, q.y), 0.0) - r;
}

float ellipse (vec2 p, vec4 box)
{
    vec2 c = (box.xy + box.zw) * 0.5, r = max ((box.zw - box.xy) * 0.5, vec2 (1.0e-4));
    vec2 q = (p - c) / r;
    float k0 = length (q), k1 = length (q / r);
    return k1 > 0.0 ? k0 * (k0 - 1.0) / k1 : -min (r.x, r.y);
}

void main()
{
    // OpenGL counts rows from the bottom; the shapes are from the top.
    vec2 p = vec2 (gl_FragCoord.x, size.y - gl_FragCoord.y);
    // Mesa's software OpenGL let a scissored shape into the pixel left of the
    // scissor (half of its samples, CI's Linux): cut here too, exactly.
    if (p.x < clip.x || p.y < clip.y || p.x > clip.z || p.y > clip.w) discard;
    float corner = vCornerThickness.x, thickness = vCornerThickness.y;
    float cover = 0.0;
    if (vKind == 0u) cover = span (p.x, vShape.x, vShape.z) * span (p.y, vShape.y, vShape.w);
    else if (vKind == 1u) cover = clamp (0.5 - roundedBox (p, vShape, corner), 0.0, 1.0);
    else if (vKind == 2u) cover = span (roundedBox (p, vShape, corner), -thickness * 0.5, thickness * 0.5);
    else if (vKind == 3u) cover = clamp (0.5 - ellipse (p, vShape), 0.0, 1.0);
    else if (vKind == 4u) cover = span (ellipse (p, vShape), -thickness * 0.5, thickness * 0.5);
    else if (vKind == 5u)
    {
        vec2 a = vShape.xy, b = vShape.zw;
        float len = max (length (b - a), 1.0e-4);
        vec2 along = (b - a) / len, across = vec2 (-along.y, along.x);
        float u = dot (p - a, along), w = dot (p - a, across);
        cover = span (u, 0.0, len) * span (w, -thickness * 0.5, thickness * 0.5);
    }
    else if (vKind == 6u)
    {
        // The picture's own pixels, one for one, nothing outside it.
        ivec2 t = ivec2 (floor (p - vQuad.xy)), n = textureSize (picture, 0);
        result = (t.x < 0 || t.y < 0 || t.x >= n.x || t.y >= n.y) ? vec4 (0.0) : texelFetch (picture, t, 0);
        return;
    }
    result = vColour * cover;
}
)";

const char* const pathVertexSource = R"(#version 330 core
layout (location = 0) in vec2 point;
uniform vec2 size;
void main() { gl_Position = vec4 (point.x / size.x * 2.0 - 1.0, 1.0 - point.y / size.y * 2.0, 0.0, 1.0); }
)";

// The paths' counting pass: no colour written, every fragment kept (the stencil counts it).
const char* const countFragmentSource = R"(#version 330 core
layout (location = 0) out vec4 result;
void main() { result = vec4 (0.0); }
)";

const char* const coverVertexSource = R"(#version 330 core
uniform vec2 size;
uniform vec4 rect;
void main()
{
    int v = gl_VertexID;
    vec2 p = vec2 ((v == 1 || v == 3 || v == 4) ? rect.z : rect.x, (v == 2 || v == 4 || v == 5) ? rect.w : rect.y);
    gl_Position = vec4 (p.x / size.x * 2.0 - 1.0, 1.0 - p.y / size.y * 2.0, 0.0, 1.0);
}
)";

const char* const coverFragmentSource = R"(#version 330 core
uniform vec2 size;
uniform vec4 colour;
uniform vec4 clip;
layout (location = 0) out vec4 result;
void main()
{
    vec2 p = vec2 (gl_FragCoord.x, size.y - gl_FragCoord.y);
    if (p.x < clip.x || p.y < clip.y || p.x > clip.z || p.y > clip.w) discard;
    result = colour;
}
)";

constexpr gl::Sizei samples = 4;

// Where the drawing happens: a context of OpenGL's own, made current only while drawing.
class Context
{
public:
    virtual ~Context() = default;
    virtual bool makeCurrent() = 0;   // keeps what was current
    virtual void restore() = 0;       // puts it back
    virtual void* find (const char* name) = 0;
};

#if defined (__APPLE__)
class CglContext : public Context
{
public:
    ~CglContext() override { if (context != nullptr) CGLDestroyContext (context); }
    bool start()
    {
        const CGLPixelFormatAttribute attributes[] = { kCGLPFAOpenGLProfile, (CGLPixelFormatAttribute) kCGLOGLPVersion_3_2_Core,
                                                       kCGLPFAAccelerated, (CGLPixelFormatAttribute) 0 };
        CGLPixelFormatObj format = nullptr;
        GLint count = 0;
        if (CGLChoosePixelFormat (attributes, &format, &count) != kCGLNoError || format == nullptr) return false;
        const auto made = CGLCreateContext (format, nullptr, &context);
        CGLDestroyPixelFormat (format);
        return made == kCGLNoError && context != nullptr;
    }
    bool makeCurrent() override
    {
        previous = CGLGetCurrentContext();
        return CGLSetCurrentContext (context) == kCGLNoError;
    }
    void restore() override { CGLSetCurrentContext (previous); }
    void* find (const char* name) override { return dlsym (RTLD_DEFAULT, name); }

private:
    CGLContextObj context = nullptr, previous = nullptr;
};
#else
// EGL, opened when needed (libEGL.so.1, there wherever there's OpenGL on Linux).
class EglContext : public Context
{
public:
    using Display = void*; using Config = void*; using EglContextHandle = void*; using Surface = void*;
    using EglInt = int32_t; using EglBoolean = unsigned int; using Enum = unsigned int;
    static constexpr EglInt NONE = 0x3038, SURFACE_TYPE = 0x3033, PBUFFER_BIT = 0x0001, RENDERABLE_TYPE = 0x3040,
                            OPENGL_BIT = 0x0008, CONTEXT_MAJOR_VERSION = 0x3098, CONTEXT_MINOR_VERSION = 0x30FB,
                            CONTEXT_OPENGL_PROFILE_MASK = 0x30FD, CONTEXT_OPENGL_CORE_PROFILE_BIT = 0x0001,
                            WIDTH = 0x3057, HEIGHT = 0x3056, EXTENSIONS = 0x3055, RED_SIZE = 0x3024, GREEN_SIZE = 0x3023,
                            BLUE_SIZE = 0x3022, ALPHA_SIZE = 0x3021;
    static constexpr Enum OPENGL_API = 0x30A2, PLATFORM_SURFACELESS_MESA = 0x31DD, DRAW = 0x3059, READ = 0x305A;

    ~EglContext() override
    {
        if (display != nullptr)
        {
            if (context != nullptr) DestroyContext (display, context);
            if (surface != nullptr) DestroySurface (display, surface);
            // The display is left initialised: others in the process may share it (EGL counts no references).
        }
        if (library != nullptr) dlclose (library);
    }

    bool start()
    {
        library = dlopen ("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
        if (library == nullptr) return false;
        auto sym = [this] (const char* n) { return dlsym (library, n); };
        GetProcAddress = (void* (*) (const char*)) sym ("eglGetProcAddress");
        GetDisplay = (Display (*) (void*)) sym ("eglGetDisplay");
        Initialize = (EglBoolean (*) (Display, EglInt*, EglInt*)) sym ("eglInitialize");
        BindAPI = (EglBoolean (*) (Enum)) sym ("eglBindAPI");
        ChooseConfig = (EglBoolean (*) (Display, const EglInt*, Config*, EglInt, EglInt*)) sym ("eglChooseConfig");
        CreateContext = (EglContextHandle (*) (Display, Config, EglContextHandle, const EglInt*)) sym ("eglCreateContext");
        CreatePbufferSurface = (Surface (*) (Display, Config, const EglInt*)) sym ("eglCreatePbufferSurface");
        DestroyContext = (EglBoolean (*) (Display, EglContextHandle)) sym ("eglDestroyContext");
        DestroySurface = (EglBoolean (*) (Display, Surface)) sym ("eglDestroySurface");
        MakeCurrent = (EglBoolean (*) (Display, Surface, Surface, EglContextHandle)) sym ("eglMakeCurrent");
        GetCurrentContext = (EglContextHandle (*)()) sym ("eglGetCurrentContext");
        GetCurrentDisplay = (Display (*)()) sym ("eglGetCurrentDisplay");
        GetCurrentSurface = (Surface (*) (EglInt)) sym ("eglGetCurrentSurface");
        QueryString = (const char* (*) (Display, EglInt)) sym ("eglQueryString");
        if (! GetProcAddress || ! GetDisplay || ! Initialize || ! BindAPI || ! ChooseConfig || ! CreateContext
            || ! CreatePbufferSurface || ! DestroyContext || ! DestroySurface || ! MakeCurrent || ! GetCurrentContext
            || ! GetCurrentDisplay || ! GetCurrentSurface || ! QueryString)
            return false;

        // Without a desktop (CI, a terminal), Mesa's surfaceless display: the card through
        // its render node, or Mesa's software OpenGL where there's none.
        auto tryDisplay = [this] (Display d) { EglInt major = 0, minor = 0; return d != nullptr && Initialize (d, &major, &minor) != 0 ? d : nullptr; };
        const char* clientExtensions = QueryString (nullptr, EXTENSIONS);
        auto getPlatformDisplay = (Display (*) (Enum, void*, const EglInt*)) GetProcAddress ("eglGetPlatformDisplayEXT");
        const bool surfaceless = clientExtensions != nullptr && std::strstr (clientExtensions, "EGL_MESA_platform_surfaceless") != nullptr;
        const bool desktop = std::getenv ("DISPLAY") != nullptr || std::getenv ("WAYLAND_DISPLAY") != nullptr;
        if (desktop) display = tryDisplay (GetDisplay (nullptr));
        if (display == nullptr && surfaceless && getPlatformDisplay != nullptr)
            display = tryDisplay (getPlatformDisplay (PLATFORM_SURFACELESS_MESA, nullptr, nullptr));
        if (display == nullptr && ! desktop) display = tryDisplay (GetDisplay (nullptr));
        if (display == nullptr) return false;

        if (BindAPI (OPENGL_API) == 0) return false;
        const EglInt configAttributes[] = { SURFACE_TYPE, PBUFFER_BIT, RENDERABLE_TYPE, OPENGL_BIT,
                                            RED_SIZE, 8, GREEN_SIZE, 8, BLUE_SIZE, 8, ALPHA_SIZE, 8, NONE };
        Config config = nullptr;
        EglInt found = 0;
        if (ChooseConfig (display, configAttributes, &config, 1, &found) == 0 || found == 0)
        {
            const EglInt any[] = { RENDERABLE_TYPE, OPENGL_BIT, NONE };   // surfaceless displays may offer no pbuffers
            if (ChooseConfig (display, any, &config, 1, &found) == 0 || found == 0) return false;
        }
        const EglInt contextAttributes[] = { CONTEXT_MAJOR_VERSION, 3, CONTEXT_MINOR_VERSION, 3,
                                             CONTEXT_OPENGL_PROFILE_MASK, CONTEXT_OPENGL_CORE_PROFILE_BIT, NONE };
        context = CreateContext (display, config, nullptr, contextAttributes);
        if (context == nullptr) return false;
        // A tiny surface to be current with, where contexts can't be current without one.
        const char* extensions = QueryString (display, EXTENSIONS);
        if (extensions == nullptr || std::strstr (extensions, "EGL_KHR_surfaceless_context") == nullptr)
        {
            const EglInt size[] = { WIDTH, 1, HEIGHT, 1, NONE };
            surface = CreatePbufferSurface (display, config, size);
            if (surface == nullptr) return false;
        }
        return true;
    }

    bool makeCurrent() override
    {
        previousDisplay = GetCurrentDisplay();
        previousContext = GetCurrentContext();
        previousDraw = GetCurrentSurface (DRAW);
        previousRead = GetCurrentSurface (READ);
        return MakeCurrent (display, surface, surface, context) != 0;
    }

    void restore() override
    {
        if (previousDisplay != nullptr) MakeCurrent (previousDisplay, previousDraw, previousRead, previousContext);
        else MakeCurrent (display, nullptr, nullptr, nullptr);
    }

    void* find (const char* name) override
    {
        if (auto* f = GetProcAddress (name)) return f;
        // Older EGLs find only extensions: the core functions are in libOpenGL or libGL.
        for (const char* lib : { "libOpenGL.so.0", "libGL.so.1" })
            if (auto* l = dlopen (lib, RTLD_NOW | RTLD_LOCAL))
                if (auto* f = dlsym (l, name)) return f;   // kept open: its functions are in use
        return nullptr;
    }

private:
    void* library = nullptr;
    Display display = nullptr, previousDisplay = nullptr;
    EglContextHandle context = nullptr, previousContext = nullptr;
    Surface surface = nullptr, previousDraw = nullptr, previousRead = nullptr;
    void* (*GetProcAddress) (const char*) = nullptr;
    Display (*GetDisplay) (void*) = nullptr;
    EglBoolean (*Initialize) (Display, EglInt*, EglInt*) = nullptr;
    EglBoolean (*BindAPI) (Enum) = nullptr;
    EglBoolean (*ChooseConfig) (Display, const EglInt*, Config*, EglInt, EglInt*) = nullptr;
    EglContextHandle (*CreateContext) (Display, Config, EglContextHandle, const EglInt*) = nullptr;
    Surface (*CreatePbufferSurface) (Display, Config, const EglInt*) = nullptr;
    EglBoolean (*DestroyContext) (Display, EglContextHandle) = nullptr;
    EglBoolean (*DestroySurface) (Display, Surface) = nullptr;
    EglBoolean (*MakeCurrent) (Display, Surface, Surface, EglContextHandle) = nullptr;
    EglContextHandle (*GetCurrentContext)() = nullptr;
    Display (*GetCurrentDisplay)() = nullptr;
    Surface (*GetCurrentSurface) (EglInt) = nullptr;
    const char* (*QueryString) (Display, EglInt) = nullptr;
};
#endif

class OpenGLRenderer : public Renderer
{
public:
    explicit OpenGLRenderer (std::unique_ptr<Context> c) : context (std::move (c)) {}

    bool start()
    {
        if (! context->makeCurrent()) return false;
        const bool ok = setUp();
        context->restore();
        return ok;
    }

    const char* name() const override { return description.c_str(); }
    bool onCard() const override { return hardware; }

    bool render (const Batch& b, Pixels& out) override
    {
        const int w = b.width, h = b.height;
        if (w <= 0 || h <= 0) return false;
        if (! context->makeCurrent()) return false;
        const bool ok = draw (b, out);
        context->restore();
        return ok;
    }

private:
    std::unique_ptr<Context> context;
    gl::Functions f;
    std::string description = "OpenGL";
    bool hardware = true;
    gl::Uint shapeProgram = 0, pathProgram = 0, coverProgram = 0;
    gl::Int shapeSize = -1, shapePicture = -1, shapeClip = -1, pathSize = -1, coverSize = -1, coverRect = -1, coverColour = -1, coverClip = -1;
    gl::Uint shapeArray = 0, pathArray = 0, emptyArray = 0, shapeBuffer = 0, pointBuffer = 0, blank = 0;
    gl::Uint multiFramebuffer = 0, multiColour = 0, multiStencil = 0, resolvedFramebuffer = 0, resolvedColour = 0;
    int targetWidth = 0, targetHeight = 0;
    struct KeptTexture { gl::Uint texture; uint64_t lastFrame; };
    std::unordered_map<uint64_t, KeptTexture> textures;
    std::vector<gl::Uint> thisFrame;
    std::vector<uint32_t> rows;
    uint64_t frame = 0;

    gl::Uint program (const char* vertexSource, const char* fragmentSource)
    {
        auto shader = [this] (gl::Enum kind, const char* source) -> gl::Uint
        {
            const gl::Uint s = f.CreateShader (kind);
            f.ShaderSource (s, 1, &source, nullptr);
            f.CompileShader (s);
            gl::Int ok = 0;
            f.GetShaderiv (s, gl::COMPILE_STATUS, &ok);
            if (ok == 0)
            {
                char log[2048] {};
                f.GetShaderInfoLog (s, sizeof log - 1, nullptr, log);
                std::fprintf (stderr, "kf::gpu: an OpenGL shader didn't compile: %s\n", log);
                f.DeleteShader (s);
                return 0;
            }
            return s;
        };
        const gl::Uint v = shader (gl::VERTEX_SHADER, vertexSource), fr = shader (gl::FRAGMENT_SHADER, fragmentSource);
        if (v == 0 || fr == 0) return 0;
        const gl::Uint p = f.CreateProgram();
        f.AttachShader (p, v);
        f.AttachShader (p, fr);
        f.LinkProgram (p);
        f.DeleteShader (v);
        f.DeleteShader (fr);
        gl::Int ok = 0;
        f.GetProgramiv (p, gl::LINK_STATUS, &ok);
        return ok != 0 ? p : 0;
    }

    bool setUp()
    {
        if (! f.load ([this] (const char* n) { return context->find (n); })) return false;
        if (auto* r = f.GetString (gl::RENDERER))
        {
            const std::string renderer = (const char*) r;
            description = "OpenGL (" + renderer + ")";
            // Mesa's software drawing: right for the tests, slower than JUCE for the app.
            for (const char* software : { "llvmpipe", "softpipe", "SWR", "Software Rasterizer" })
                if (renderer.find (software) != std::string::npos) hardware = false;
        }
        gl::Int most = 0;
        f.GetIntegerv (gl::MAX_SAMPLES, &most);
        if (most < samples) return false;

        shapeProgram = program (shapeVertexSource, shapeFragmentSource);
        pathProgram = program (pathVertexSource, countFragmentSource);
        coverProgram = program (coverVertexSource, coverFragmentSource);
        if (shapeProgram == 0 || pathProgram == 0 || coverProgram == 0) return false;
        shapeSize = f.GetUniformLocation (shapeProgram, "size");
        shapePicture = f.GetUniformLocation (shapeProgram, "picture");
        shapeClip = f.GetUniformLocation (shapeProgram, "clip");
        coverClip = f.GetUniformLocation (coverProgram, "clip");
        pathSize = f.GetUniformLocation (pathProgram, "size");
        coverSize = f.GetUniformLocation (coverProgram, "size");
        coverRect = f.GetUniformLocation (coverProgram, "rect");
        coverColour = f.GetUniformLocation (coverProgram, "colour");

        f.GenVertexArrays (1, &shapeArray);
        f.GenVertexArrays (1, &pathArray);
        f.GenVertexArrays (1, &emptyArray);
        f.GenBuffers (1, &shapeBuffer);
        f.GenBuffers (1, &pointBuffer);
        f.BindVertexArray (shapeArray);
        f.BindBuffer (gl::ARRAY_BUFFER, shapeBuffer);
        for (gl::Uint i = 0; i < 5; ++i)
        {
            f.EnableVertexAttribArray (i);
            f.VertexAttribDivisor (i, 1);   // one shape an instance
        }
        f.BindVertexArray (pathArray);
        f.BindBuffer (gl::ARRAY_BUFFER, pointBuffer);
        f.EnableVertexAttribArray (0);
        f.VertexAttribPointer (0, 2, gl::FLOAT, 0, sizeof (float) * 2, nullptr);
        f.BindVertexArray (0);

        // Bound where a step has no picture, so the shader always has one.
        const uint32_t clear = 0;
        blank = makeTexture (1, 1, &clear);
        return f.GetError() == 0;
    }

    // Where the shape attributes start: OpenGL 3.3 has no "first instance", so the pointers move.
    void pointShapesAt (uint32_t first)
    {
        const auto base = (gl::Intptr) first * (gl::Intptr) sizeof (Shape);
        auto at = [base] (size_t offset) { return reinterpret_cast<const void*> (base + (gl::Intptr) offset); };
        const auto stride = (gl::Sizei) sizeof (Shape);
        f.VertexAttribPointer (0, 4, gl::FLOAT, 0, stride, at (offsetof (Shape, quad)));
        f.VertexAttribPointer (1, 4, gl::FLOAT, 0, stride, at (offsetof (Shape, shape)));
        f.VertexAttribPointer (2, 4, gl::FLOAT, 0, stride, at (offsetof (Shape, colour)));
        f.VertexAttribPointer (3, 2, gl::FLOAT, 0, stride, at (offsetof (Shape, corner)));
        f.VertexAttribIPointer (4, 2, gl::UNSIGNED_INT, stride, at (offsetof (Shape, kind)));
    }

    bool draw (const Batch& b, Pixels& out)
    {
        const int w = b.width, h = b.height;
        if (! targetsFor (w, h)) return false;
        ++frame;
        while (f.GetError() != 0) {}   // whatever was left by others before

        f.BindFramebuffer (gl::FRAMEBUFFER, multiFramebuffer);
        f.Viewport (0, 0, w, h);
        f.Disable (gl::SCISSOR_TEST);
        f.Disable (gl::DEPTH_TEST);
        f.Disable (gl::CULL_FACE);
        f.Disable (gl::FRAMEBUFFER_SRGB);
        f.ColorMask (1, 1, 1, 1);
        f.StencilMask (0xff);
        f.ClearColor (0, 0, 0, 0);
        f.ClearStencil (0);
        f.Clear (gl::COLOR_BUFFER_BIT | gl::STENCIL_BUFFER_BIT);
        f.Enable (gl::SCISSOR_TEST);
        f.Enable (gl::BLEND);
        f.BlendFunc (gl::ONE, gl::ONE_MINUS_SRC_ALPHA);   // premultiplied, as JUCE, Metal and Direct3D blend

        f.BindBuffer (gl::ARRAY_BUFFER, shapeBuffer);
        f.BufferData (gl::ARRAY_BUFFER, (gl::Sizeiptr) (b.shapes.size() * sizeof (Shape)), b.shapes.empty() ? nullptr : b.shapes.data(), gl::STREAM_DRAW);
        f.BindBuffer (gl::ARRAY_BUFFER, pointBuffer);
        f.BufferData (gl::ARRAY_BUFFER, (gl::Sizeiptr) (b.pathPoints.size() * sizeof (float)), b.pathPoints.empty() ? nullptr : b.pathPoints.data(), gl::STREAM_DRAW);
        f.ActiveTexture (gl::TEXTURE0);

        for (auto& step : b.steps)
        {
            const int x0 = std::clamp (step.scissor[0], 0, w), y0 = std::clamp (step.scissor[1], 0, h);
            const int x1 = std::clamp (step.scissor[0] + step.scissor[2], 0, w), y1 = std::clamp (step.scissor[1] + step.scissor[3], 0, h);
            if (x1 <= x0 || y1 <= y0 || step.count == 0) continue;
            f.Scissor (x0, h - y1, x1 - x0, y1 - y0);   // from the bottom
            if (step.kind == Step::Shapes)
            {
                f.Disable (gl::STENCIL_TEST);
                f.UseProgram (shapeProgram);
                f.Uniform2f (shapeSize, (float) w, (float) h);
                f.Uniform1i (shapePicture, 0);
                f.Uniform4f (shapeClip, (float) x0, (float) y0, (float) x1, (float) y1);
                f.BindTexture (gl::TEXTURE_2D, step.picture > 0 ? textureFor (*b.pictures[step.picture - 1]) : blank);
                f.BindVertexArray (shapeArray);
                f.BindBuffer (gl::ARRAY_BUFFER, shapeBuffer);
                pointShapesAt (step.first);
                f.DrawArraysInstanced (gl::TRIANGLES, 0, 6, (gl::Sizei) step.count);
            }
            else
            {
                // Each piece's triangles count the turns round a pixel: up one way, down the other.
                f.Enable (gl::STENCIL_TEST);
                f.ColorMask (0, 0, 0, 0);
                f.StencilFunc (gl::ALWAYS, 0, 0xff);
                f.StencilOpSeparate (gl::FRONT, gl::KEEP, gl::KEEP, gl::INCR_WRAP);
                f.StencilOpSeparate (gl::BACK, gl::KEEP, gl::KEEP, gl::DECR_WRAP);
                f.UseProgram (pathProgram);
                f.Uniform2f (pathSize, (float) w, (float) h);
                f.BindVertexArray (pathArray);
                f.DrawArrays (gl::TRIANGLES, (gl::Int) step.first, (gl::Sizei) step.count);
                // Covered where the count isn't zero, and the count set back to zero.
                f.ColorMask (1, 1, 1, 1);
                f.StencilFunc (gl::NOTEQUAL, 0, 0xff);
                f.StencilOp (gl::ZERO, gl::ZERO, gl::ZERO);
                f.UseProgram (coverProgram);
                f.Uniform2f (coverSize, (float) w, (float) h);
                f.Uniform4f (coverRect, step.cover[0], step.cover[1], step.cover[2], step.cover[3]);
                f.Uniform4f (coverColour, step.colour[0], step.colour[1], step.colour[2], step.colour[3]);
                f.Uniform4f (coverClip, (float) x0, (float) y0, (float) x1, (float) y1);
                f.BindVertexArray (emptyArray);
                f.DrawArrays (gl::TRIANGLES, 0, 6);
            }
        }
        f.BindVertexArray (0);
        f.Disable (gl::STENCIL_TEST);
        f.Disable (gl::SCISSOR_TEST);   // the scissor cuts blits too

        f.BindFramebuffer (gl::READ_FRAMEBUFFER, multiFramebuffer);
        f.BindFramebuffer (gl::DRAW_FRAMEBUFFER, resolvedFramebuffer);
        f.BlitFramebuffer (0, 0, w, h, 0, 0, w, h, gl::COLOR_BUFFER_BIT, gl::NEAREST);
        f.BindFramebuffer (gl::READ_FRAMEBUFFER, resolvedFramebuffer);
        f.PixelStorei (gl::PACK_ALIGNMENT, 4);
        rows.resize ((size_t) w * (size_t) h);
        f.ReadPixels (0, 0, w, h, gl::BGRA, gl::UNSIGNED_BYTE, rows.data());   // waits for the card
        f.BindFramebuffer (gl::FRAMEBUFFER, 0);
        forgetPictures();
        if (f.GetError() != 0) return false;

        // Turned the right way up: OpenGL's first row is the bottom.
        out.width = w;
        out.height = h;
        out.data.resize ((size_t) w * (size_t) h);
        for (int y = 0; y < h; ++y)
            std::memcpy (out.data.data() + (size_t) y * (size_t) w, rows.data() + (size_t) (h - 1 - y) * (size_t) w, (size_t) w * 4);
        return true;
    }

    bool targetsFor (int w, int h)
    {
        if (multiFramebuffer != 0 && targetWidth == w && targetHeight == h) return true;
        if (multiFramebuffer != 0)
        {
            f.DeleteFramebuffers (1, &multiFramebuffer);
            f.DeleteFramebuffers (1, &resolvedFramebuffer);
            const gl::Uint buffers[] = { multiColour, multiStencil, resolvedColour };
            f.DeleteRenderbuffers (3, buffers);
            multiFramebuffer = 0;
        }
        targetWidth = targetHeight = 0;
        f.GenRenderbuffers (1, &multiColour);
        f.BindRenderbuffer (gl::RENDERBUFFER, multiColour);
        f.RenderbufferStorageMultisample (gl::RENDERBUFFER, samples, gl::RGBA8, w, h);
        f.GenRenderbuffers (1, &multiStencil);
        f.BindRenderbuffer (gl::RENDERBUFFER, multiStencil);
        f.RenderbufferStorageMultisample (gl::RENDERBUFFER, samples, gl::DEPTH24_STENCIL8, w, h);
        f.GenRenderbuffers (1, &resolvedColour);
        f.BindRenderbuffer (gl::RENDERBUFFER, resolvedColour);
        f.RenderbufferStorage (gl::RENDERBUFFER, gl::RGBA8, w, h);
        f.GenFramebuffers (1, &multiFramebuffer);
        f.BindFramebuffer (gl::FRAMEBUFFER, multiFramebuffer);
        f.FramebufferRenderbuffer (gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::RENDERBUFFER, multiColour);
        f.FramebufferRenderbuffer (gl::FRAMEBUFFER, gl::DEPTH_STENCIL_ATTACHMENT, gl::RENDERBUFFER, multiStencil);
        const bool multiOk = f.CheckFramebufferStatus (gl::FRAMEBUFFER) == gl::FRAMEBUFFER_COMPLETE;
        f.GenFramebuffers (1, &resolvedFramebuffer);
        f.BindFramebuffer (gl::FRAMEBUFFER, resolvedFramebuffer);
        f.FramebufferRenderbuffer (gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::RENDERBUFFER, resolvedColour);
        const bool resolvedOk = f.CheckFramebufferStatus (gl::FRAMEBUFFER) == gl::FRAMEBUFFER_COMPLETE;
        f.BindFramebuffer (gl::FRAMEBUFFER, 0);
        if (! multiOk || ! resolvedOk) return false;
        targetWidth = w;
        targetHeight = h;
        return true;
    }

    gl::Uint makeTexture (int w, int h, const void* data)
    {
        gl::Uint t = 0;
        f.GenTextures (1, &t);
        f.BindTexture (gl::TEXTURE_2D, t);
        // Without mipmaps, a texture is complete only with a filter that doesn't use them.
        f.TexParameteri (gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, (gl::Int) gl::NEAREST);
        f.TexParameteri (gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, (gl::Int) gl::NEAREST);
        f.PixelStorei (gl::UNPACK_ALIGNMENT, 4);
        f.TexImage2D (gl::TEXTURE_2D, 0, (gl::Int) gl::RGBA8, w, h, 0, gl::BGRA, gl::UNSIGNED_BYTE, data);
        return t;
    }

    gl::Uint textureFor (const Pixels& p)
    {
        if (auto it = textures.find (p.id); it != textures.end() && p.id != 0)
        {
            it->second.lastFrame = frame;
            return it->second.texture;
        }
        if (p.empty()) return blank;
        const gl::Uint t = makeTexture (p.width, p.height, p.data.data());
        if (p.id != 0) textures[p.id] = { t, frame };
        else thisFrame.push_back (t);   // a picture without a number: for this frame only
        return t;
    }

    void forgetPictures()
    {
        if (! thisFrame.empty()) f.DeleteTextures ((gl::Sizei) thisFrame.size(), thisFrame.data());
        thisFrame.clear();
        for (auto i = textures.begin(); i != textures.end();)
        {
            if (frame - i->second.lastFrame > 240)
            {
                f.DeleteTextures (1, &i->second.texture);
                i = textures.erase (i);
            }
            else
                ++i;
        }
    }
};
}

std::unique_ptr<Renderer> makeOpenGLRenderer()
{
#if defined (__APPLE__)
    auto c = std::make_unique<CglContext>();
#else
    auto c = std::make_unique<EglContext>();
#endif
    if (! c->start()) return nullptr;
    auto r = std::make_unique<OpenGLRenderer> (std::move (c));
    if (! r->start()) return nullptr;
    return r;
}

#if ! defined (__APPLE__)
std::unique_ptr<Renderer> makeRenderer() { return makeOpenGLRenderer(); }
#endif
}
