// kf::gpu on the Mac: a batch drawn by Metal (stage 5, layer 3, decision 0196).
// docs/framework/gpu.md.

#include "Gpu.h"

#import <Metal/Metal.h>

#include <algorithm>
#include <cstdio>
#include <unordered_map>

namespace kf::gpu
{
namespace
{
// The shapes' edges smoothed by how much of each pixel the shape covers:
// exactly for rectangles (as Core Graphics' area), from the distance to the
// edge for the rest.
const char* const shaders = R"(
#include <metal_stdlib>
using namespace metal;

struct Shape { float4 quad; float4 shape; float4 colour; float corner; float thickness; uint kind; uint picture; };
struct Out { float4 position [[position]]; uint index [[flat]]; };

vertex Out shapeVertex (uint v [[vertex_id]], uint i [[instance_id]], constant Shape* shapes [[buffer (0)]], constant float2& size [[buffer (1)]])
{
    const Shape s = shapes[i];
    const float2 corners[6] = { s.quad.xy, s.quad.zy, s.quad.xw, s.quad.zy, s.quad.zw, s.quad.xw };
    const float2 p = corners[v];
    Out o;
    o.position = float4 (p.x / size.x * 2.0 - 1.0, 1.0 - p.y / size.y * 2.0, 0.0, 1.0);
    o.index = i;
    return o;
}

// How much of a pixel (a unit square round p) a band from a to b covers, along one line.
static float span (float p, float a, float b) { return clamp (min (p + 0.5, b) - max (p - 0.5, a), 0.0, 1.0); }

static float roundedBox (float2 p, float4 box, float r)
{
    const float2 c = (box.xy + box.zw) * 0.5, h = (box.zw - box.xy) * 0.5;
    const float2 q = abs (p - c) - (h - r);
    return length (max (q, 0.0)) + min (max (q.x, q.y), 0.0) - r;
}

static float ellipse (float2 p, float4 box)
{
    const float2 c = (box.xy + box.zw) * 0.5, r = max ((box.zw - box.xy) * 0.5, float2 (1.0e-4));
    const float2 q = (p - c) / r;
    const float k0 = length (q), k1 = length (q / r);
    return k1 > 0.0 ? k0 * (k0 - 1.0) / k1 : -min (r.x, r.y);
}

fragment float4 shapeFragment (Out in [[stage_in]], constant Shape* shapes [[buffer (0)]],
                               texture2d<float> picture [[texture (0)]])
{
    const Shape s = shapes[in.index];
    const float2 p = in.position.xy;
    float cover = 0.0;
    switch (s.kind)
    {
        case 0: cover = span (p.x, s.shape.x, s.shape.z) * span (p.y, s.shape.y, s.shape.w); break;
        case 1: cover = clamp (0.5 - roundedBox (p, s.shape, s.corner), 0.0, 1.0); break;
        case 2: { const float d = roundedBox (p, s.shape, s.corner); cover = span (d, -s.thickness * 0.5, s.thickness * 0.5); break; }
        case 3: cover = clamp (0.5 - ellipse (p, s.shape), 0.0, 1.0); break;
        case 4: { const float d = ellipse (p, s.shape); cover = span (d, -s.thickness * 0.5, s.thickness * 0.5); break; }
        case 5:
        {
            const float2 a = s.shape.xy, b = s.shape.zw;
            const float len = max (length (b - a), 1.0e-4);
            const float2 along = (b - a) / len, across = float2 (-along.y, along.x);
            const float u = dot (p - a, along), w = dot (p - a, across);
            cover = span (u, 0.0, len) * span (w, -s.thickness * 0.5, s.thickness * 0.5);
            break;
        }
        case 6:
        {
            constexpr sampler nearest (coord::pixel, filter::nearest, address::clamp_to_zero);
            return picture.sample (nearest, p - s.quad.xy);
        }
    }
    return s.colour * cover;
}

struct Cover { float4 rect; float4 colour; };

vertex float4 pathVertex (uint v [[vertex_id]], constant float2* points [[buffer (0)]], constant float2& size [[buffer (1)]])
{
    const float2 p = points[v];
    return float4 (p.x / size.x * 2.0 - 1.0, 1.0 - p.y / size.y * 2.0, 0.0, 1.0);
}

vertex float4 coverVertex (uint v [[vertex_id]], constant Cover& c [[buffer (0)]], constant float2& size [[buffer (1)]])
{
    const float2 corners[6] = { c.rect.xy, c.rect.zy, c.rect.xw, c.rect.zy, c.rect.zw, c.rect.xw };
    const float2 p = corners[v];
    return float4 (p.x / size.x * 2.0 - 1.0, 1.0 - p.y / size.y * 2.0, 0.0, 1.0);
}

fragment float4 coverFragment (constant Cover& c [[buffer (0)]]) { return c.colour; }
fragment float4 countFragment() { return float4 (0.0); }
)";

constexpr NSUInteger samples = 4;

class MetalRenderer : public Renderer
{
public:
    bool start()
    {
        device = MTLCreateSystemDefaultDevice();
        if (device == nil) return false;
        queue = [device newCommandQueue];
        NSError* error = nil;
        id<MTLLibrary> library = [device newLibraryWithSource: [NSString stringWithUTF8String: shaders] options: nil error: &error];
        if (library == nil)
        {
            // Said, not silent (Build 906: a line put in the shaders by mistake left no Metal).
            std::fprintf (stderr, "kf: Metal's shaders didn't compile: %s\n", error != nil ? error.localizedDescription.UTF8String : "no reason given");
            return false;
        }

        auto blended = [] (MTLRenderPipelineColorAttachmentDescriptor* a)
        {
            a.pixelFormat = MTLPixelFormatBGRA8Unorm;
            a.blendingEnabled = YES;
            a.sourceRGBBlendFactor = a.sourceAlphaBlendFactor = MTLBlendFactorOne;
            a.destinationRGBBlendFactor = a.destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        };
        auto pipeline = [&] (NSString* vertexName, NSString* fragmentName, bool writes) -> id<MTLRenderPipelineState>
        {
            auto* d = [MTLRenderPipelineDescriptor new];
            d.vertexFunction = [library newFunctionWithName: vertexName];
            d.fragmentFunction = fragmentName != nil ? [library newFunctionWithName: fragmentName] : nil;
            blended (d.colorAttachments[0]);
            if (! writes) d.colorAttachments[0].writeMask = MTLColorWriteMaskNone;
            d.stencilAttachmentPixelFormat = MTLPixelFormatStencil8;
            d.rasterSampleCount = samples;
            NSError* e = nil;
            return [device newRenderPipelineStateWithDescriptor: d error: &e];
        };
        shapePipeline = pipeline (@"shapeVertex", @"shapeFragment", true);
        stencilPipeline = pipeline (@"pathVertex", @"countFragment", false);
        coverPipeline = pipeline (@"coverVertex", @"coverFragment", true);
        if (shapePipeline == nil || stencilPipeline == nil || coverPipeline == nil) return false;
        // Bound where a step has no picture, so the shader always has one.
        auto* t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat: MTLPixelFormatBGRA8Unorm width: 1 height: 1 mipmapped: NO];
        t.usage = MTLTextureUsageShaderRead;
        blank = [device newTextureWithDescriptor: t];
        const uint32_t clear = 0;
        [blank replaceRegion: MTLRegionMake2D (0, 0, 1, 1) mipmapLevel: 0 withBytes: &clear bytesPerRow: 4];

        auto* none = [MTLDepthStencilDescriptor new];
        noStencil = [device newDepthStencilStateWithDescriptor: none];
        // Each piece's triangles count the turns round a pixel: up one way, down the other.
        auto* count = [MTLDepthStencilDescriptor new];
        auto* front = [MTLStencilDescriptor new];
        front.stencilCompareFunction = MTLCompareFunctionAlways;
        front.depthStencilPassOperation = MTLStencilOperationIncrementWrap;
        auto* back = [MTLStencilDescriptor new];
        back.stencilCompareFunction = MTLCompareFunctionAlways;
        back.depthStencilPassOperation = MTLStencilOperationDecrementWrap;
        count.frontFaceStencil = front;
        count.backFaceStencil = back;
        countStencil = [device newDepthStencilStateWithDescriptor: count];
        // Covered where the count isn't zero, and the count set back to zero.
        auto* cover = [MTLDepthStencilDescriptor new];
        auto* coverOp = [MTLStencilDescriptor new];
        coverOp.stencilCompareFunction = MTLCompareFunctionNotEqual;
        coverOp.depthStencilPassOperation = MTLStencilOperationZero;
        coverOp.stencilFailureOperation = MTLStencilOperationZero;
        cover.frontFaceStencil = cover.backFaceStencil = coverOp;
        coverStencil = [device newDepthStencilStateWithDescriptor: cover];
        return true;
    }

    const char* name() const override { return "Metal"; }

    bool render (const Batch& b, Pixels& out) override
    {
        @autoreleasepool
        {
            const int w = b.width, h = b.height;
            if (w <= 0 || h <= 0) return false;
            if (! targetsFor (w, h)) return false;

            auto* pass = [MTLRenderPassDescriptor renderPassDescriptor];
            pass.colorAttachments[0].texture = multi;
            pass.colorAttachments[0].resolveTexture = resolved;
            pass.colorAttachments[0].loadAction = MTLLoadActionClear;
            pass.colorAttachments[0].clearColor = MTLClearColorMake (0, 0, 0, 0);
            pass.colorAttachments[0].storeAction = MTLStoreActionMultisampleResolve;
            pass.stencilAttachment.texture = stencil;
            pass.stencilAttachment.loadAction = MTLLoadActionClear;
            pass.stencilAttachment.clearStencil = 0;
            pass.stencilAttachment.storeAction = MTLStoreActionDontCare;

            id<MTLCommandBuffer> commands = [queue commandBuffer];
            id<MTLRenderCommandEncoder> e = [commands renderCommandEncoderWithDescriptor: pass];
            const float size[2] = { (float) w, (float) h };
            id<MTLBuffer> shapes = b.shapes.empty() ? nil
                : [device newBufferWithBytes: b.shapes.data() length: b.shapes.size() * sizeof (Shape) options: MTLResourceStorageModeShared];
            id<MTLBuffer> points = b.pathPoints.empty() ? nil
                : [device newBufferWithBytes: b.pathPoints.data() length: b.pathPoints.size() * sizeof (float) options: MTLResourceStorageModeShared];
            ++frame;
            for (auto& step : b.steps)
            {
                MTLScissorRect sc;
                sc.x = (NSUInteger) std::clamp (step.scissor[0], 0, w);
                sc.y = (NSUInteger) std::clamp (step.scissor[1], 0, h);
                sc.width = (NSUInteger) std::clamp (step.scissor[0] + step.scissor[2], 0, w) - sc.x;
                sc.height = (NSUInteger) std::clamp (step.scissor[1] + step.scissor[3], 0, h) - sc.y;
                if (sc.width == 0 || sc.height == 0 || step.count == 0) continue;
                [e setScissorRect: sc];
                if (step.kind == Step::Shapes)
                {
                    [e setRenderPipelineState: shapePipeline];
                    [e setDepthStencilState: noStencil];
                    [e setVertexBuffer: shapes offset: step.first * sizeof (Shape) atIndex: 0];
                    [e setFragmentBuffer: shapes offset: step.first * sizeof (Shape) atIndex: 0];
                    [e setVertexBytes: size length: sizeof size atIndex: 1];
                    [e setFragmentTexture: step.picture > 0 ? textureFor (*b.pictures[step.picture - 1]) : blank atIndex: 0];
                    [e drawPrimitives: MTLPrimitiveTypeTriangle vertexStart: 0 vertexCount: 6 instanceCount: step.count];
                }
                else
                {
                    [e setRenderPipelineState: stencilPipeline];
                    [e setDepthStencilState: countStencil];
                    [e setStencilReferenceValue: 0];
                    [e setCullMode: MTLCullModeNone];
                    [e setVertexBuffer: points offset: 0 atIndex: 0];
                    [e setVertexBytes: size length: sizeof size atIndex: 1];
                    [e drawPrimitives: MTLPrimitiveTypeTriangle vertexStart: step.first vertexCount: step.count];
                    struct { float rect[4]; float colour[4]; } cover;
                    std::copy (step.cover, step.cover + 4, cover.rect);
                    std::copy (step.colour, step.colour + 4, cover.colour);
                    [e setRenderPipelineState: coverPipeline];
                    [e setDepthStencilState: coverStencil];
                    [e setVertexBytes: &cover length: sizeof cover atIndex: 0];
                    [e setVertexBytes: size length: sizeof size atIndex: 1];
                    [e setFragmentBytes: &cover length: sizeof cover atIndex: 0];
                    [e drawPrimitives: MTLPrimitiveTypeTriangle vertexStart: 0 vertexCount: 6];
                }
            }
            [e endEncoding];
            [commands commit];
            [commands waitUntilCompleted];
            if (commands.status != MTLCommandBufferStatusCompleted) return false;

            out.width = w;
            out.height = h;
            out.data.resize ((size_t) w * (size_t) h);
            [resolved getBytes: out.data.data() bytesPerRow: (NSUInteger) w * 4 fromRegion: MTLRegionMake2D (0, 0, (NSUInteger) w, (NSUInteger) h) mipmapLevel: 0];
            forgetPictures();
            return true;
        }
    }

private:
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> queue = nil;
    id<MTLRenderPipelineState> shapePipeline = nil, stencilPipeline = nil, coverPipeline = nil;
    id<MTLDepthStencilState> noStencil = nil, countStencil = nil, coverStencil = nil;
    id<MTLTexture> multi = nil, resolved = nil, stencil = nil, blank = nil;
    struct KeptTexture { id<MTLTexture> texture; uint64_t lastFrame; };
    std::unordered_map<uint64_t, KeptTexture> textures;
    uint64_t frame = 0;

    bool targetsFor (int w, int h)
    {
        if (multi != nil && (int) multi.width == w && (int) multi.height == h) return true;
        auto* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat: MTLPixelFormatBGRA8Unorm width: (NSUInteger) w height: (NSUInteger) h mipmapped: NO];
        d.textureType = MTLTextureType2DMultisample;
        d.sampleCount = samples;
        d.usage = MTLTextureUsageRenderTarget;
        d.storageMode = MTLStorageModePrivate;
        multi = [device newTextureWithDescriptor: d];
        d.pixelFormat = MTLPixelFormatStencil8;
        stencil = [device newTextureWithDescriptor: d];
        auto* r = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat: MTLPixelFormatBGRA8Unorm width: (NSUInteger) w height: (NSUInteger) h mipmapped: NO];
        r.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        r.storageMode = MTLStorageModeShared;   // Kalibre's Macs are Apple silicon: the card's memory is the computer's
        resolved = [device newTextureWithDescriptor: r];
        return multi != nil && stencil != nil && resolved != nil;
    }

    id<MTLTexture> textureFor (const Pixels& p)
    {
        if (auto it = textures.find (p.id); it != textures.end() && p.id != 0)
        {
            it->second.lastFrame = frame;
            return it->second.texture;
        }
        auto* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat: MTLPixelFormatBGRA8Unorm width: (NSUInteger) p.width height: (NSUInteger) p.height mipmapped: NO];
        d.usage = MTLTextureUsageShaderRead;
        id<MTLTexture> t = [device newTextureWithDescriptor: d];
        [t replaceRegion: MTLRegionMake2D (0, 0, (NSUInteger) p.width, (NSUInteger) p.height) mipmapLevel: 0
               withBytes: p.data.data() bytesPerRow: (NSUInteger) p.width * 4];
        if (p.id != 0) textures[p.id] = { t, frame };
        return t;
    }

    void forgetPictures()
    {
        for (auto i = textures.begin(); i != textures.end();)
            i = frame - i->second.lastFrame > 240 ? textures.erase (i) : std::next (i);
    }
};
}

std::unique_ptr<Renderer> makeRenderer()
{
    auto r = std::make_unique<MetalRenderer>();
    if (! r->start()) return nullptr;
    return r;
}
}
