// kf::gpu on Windows: a batch drawn by Direct3D 11 (stage 5, layer 4, decision 0196).
// docs/framework/gpu.md. The same shaders as the Mac's (GpuMetal.mm), in HLSL, and
// the same steps: shapes as quads coloured by how much of each pixel they cover,
// paths cut out with the stencil and covered, 4x multisampling, read back.

#include "Gpu.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <unordered_map>

#pragma comment (lib, "d3d11.lib")
#pragma comment (lib, "d3dcompiler.lib")
#pragma comment (lib, "dxgi.lib")

namespace kf::gpu
{
namespace
{
using Microsoft::WRL::ComPtr;

const char* const shaders = R"(
struct Shape { float4 quad; float4 shape; float4 colour; float corner; float thickness; uint kind; uint picture; };
StructuredBuffer<Shape> shapes : register (t0);
Texture2D<float4> picture : register (t1);
cbuffer Frame : register (b0) { float2 size; uint first; uint unused; float4 coverRect; float4 coverColour; };

float4 place (float2 p) { return float4 (p.x / size.x * 2.0 - 1.0, 1.0 - p.y / size.y * 2.0, 0.0, 1.0); }
// The quad's six corners, two triangles: xy, zy, xw, then zy, zw, xw.
float2 corner (float4 r, uint v)
{
    return float2 ((v == 1 || v == 3 || v == 4) ? r.z : r.x, (v == 2 || v == 4 || v == 5) ? r.w : r.y);
}

struct Out { float4 position : SV_Position; nointerpolation uint index : INDEX; };

Out shapeVertex (uint v : SV_VertexID, uint i : SV_InstanceID)
{
    Out o;
    o.index = first + i;
    o.position = place (corner (shapes[o.index].quad, v));
    return o;
}

// How much of a pixel (a unit square round p) a band from a to b covers, along one line.
float span (float p, float a, float b) { return clamp (min (p + 0.5, b) - max (p - 0.5, a), 0.0, 1.0); }

float roundedBox (float2 p, float4 box, float r)
{
    const float2 c = (box.xy + box.zw) * 0.5, h = (box.zw - box.xy) * 0.5;
    const float2 q = abs (p - c) - (h - r);
    return length (max (q, 0.0)) + min (max (q.x, q.y), 0.0) - r;
}

float ellipse (float2 p, float4 box)
{
    const float2 c = (box.xy + box.zw) * 0.5, r = max ((box.zw - box.xy) * 0.5, float2 (1.0e-4, 1.0e-4));
    const float2 q = (p - c) / r;
    const float k0 = length (q), k1 = length (q / r);
    return k1 > 0.0 ? k0 * (k0 - 1.0) / k1 : -min (r.x, r.y);
}

float4 shapeFragment (Out input) : SV_Target
{
    const Shape s = shapes[input.index];
    const float2 p = input.position.xy;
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
            // The picture's own pixels, one for one, nothing outside it (as Metal's nearest, clamped to zero).
            uint tw, th;
            picture.GetDimensions (tw, th);
            const int2 t = int2 (floor (p - s.quad.xy));
            if (t.x < 0 || t.y < 0 || t.x >= (int) tw || t.y >= (int) th) return float4 (0.0, 0.0, 0.0, 0.0);
            return picture.Load (int3 (t, 0));
        }
    }
    return s.colour * cover;
}

float4 pathVertex (float2 p : POSITION) : SV_Position { return place (p); }
float4 coverVertex (uint v : SV_VertexID) : SV_Position { return place (corner (coverRect, v)); }
float4 coverFragment() : SV_Target { return coverColour; }
float4 countFragment() : SV_Target { return float4 (0.0, 0.0, 0.0, 0.0); }
)";

constexpr UINT samples = 4;
constexpr DXGI_FORMAT colourFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
constexpr DXGI_FORMAT stencilFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

struct Constants
{
    float size[2];
    uint32_t first = 0, unused = 0;
    float coverRect[4];
    float coverColour[4];
};
static_assert (sizeof (Constants) == 48);
static_assert (sizeof (Shape) == 64);

class D3D11Renderer : public Renderer
{
public:
    explicit D3D11Renderer (bool software) : warp (software) {}

    bool start()
    {
        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        const auto type = warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
        const UINT flags = D3D11_CREATE_DEVICE_SINGLETHREADED;   // made and used on the message thread only
        HRESULT hr = D3D11CreateDevice (nullptr, type, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &device, nullptr, &context);
        if (hr == E_INVALIDARG)   // Windows without Direct3D 11.1: ask for 11.0 alone
            hr = D3D11CreateDevice (nullptr, type, nullptr, flags, levels + 1, 1, D3D11_SDK_VERSION, &device, nullptr, &context);
        if (FAILED (hr)) return false;
        // The card's own name, for the tests' and logs' "drawn by".
        description = warp ? "Direct3D 11 (Windows' software drawing, WARP)" : "Direct3D 11";
        {
            ComPtr<IDXGIDevice> dxgi;
            ComPtr<IDXGIAdapter> adapter;
            DXGI_ADAPTER_DESC desc {};
            if (SUCCEEDED (device.As (&dxgi)) && SUCCEEDED (dxgi->GetAdapter (&adapter)) && SUCCEEDED (adapter->GetDesc (&desc)))
            {
                char name[256] {};
                WideCharToMultiByte (CP_UTF8, 0, desc.Description, -1, name, (int) sizeof name - 1, nullptr, nullptr);
                description += std::string (" (") + name + ")";
            }
        }

        UINT quality = 0;
        if (FAILED (device->CheckMultisampleQualityLevels (colourFormat, samples, &quality)) || quality == 0) return false;
        if (FAILED (device->CheckMultisampleQualityLevels (stencilFormat, samples, &quality)) || quality == 0) return false;

        auto compile = [] (const char* entry, const char* target) -> ComPtr<ID3DBlob>
        {
            ComPtr<ID3DBlob> code, errors;
            if (FAILED (D3DCompile (shaders, std::strlen (shaders), "kf::gpu", nullptr, nullptr, entry, target,
                                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)))
            {
                if (errors != nullptr) OutputDebugStringA ((const char*) errors->GetBufferPointer());
                return nullptr;
            }
            return code;
        };
        auto vs = [&] (const char* entry, ComPtr<ID3D11VertexShader>& out, ComPtr<ID3DBlob>* keep = nullptr)
        {
            auto code = compile (entry, "vs_5_0");
            if (code == nullptr || FAILED (device->CreateVertexShader (code->GetBufferPointer(), code->GetBufferSize(), nullptr, &out))) return false;
            if (keep != nullptr) *keep = code;
            return true;
        };
        auto ps = [&] (const char* entry, ComPtr<ID3D11PixelShader>& out)
        {
            auto code = compile (entry, "ps_5_0");
            return code != nullptr && SUCCEEDED (device->CreatePixelShader (code->GetBufferPointer(), code->GetBufferSize(), nullptr, &out));
        };
        ComPtr<ID3DBlob> pathCode;
        if (! vs ("shapeVertex", shapeVS) || ! vs ("pathVertex", pathVS, &pathCode) || ! vs ("coverVertex", coverVS)
            || ! ps ("shapeFragment", shapePS) || ! ps ("coverFragment", coverPS) || ! ps ("countFragment", countPS))
            return false;
        const D3D11_INPUT_ELEMENT_DESC point { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };
        if (FAILED (device->CreateInputLayout (&point, 1, pathCode->GetBufferPointer(), pathCode->GetBufferSize(), &pathLayout))) return false;

        // Premultiplied: what's drawn over what's there, as JUCE and Metal blend.
        D3D11_BLEND_DESC blend {};
        auto& a = blend.RenderTarget[0];
        a.BlendEnable = TRUE;
        a.SrcBlend = a.SrcBlendAlpha = D3D11_BLEND_ONE;
        a.DestBlend = a.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        a.BlendOp = a.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        a.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        for (auto& other : blend.RenderTarget) other = a;
        if (FAILED (device->CreateBlendState (&blend, &blended))) return false;
        for (auto& other : blend.RenderTarget) other.RenderTargetWriteMask = 0;
        if (FAILED (device->CreateBlendState (&blend, &noColour))) return false;

        D3D11_RASTERIZER_DESC raster {};
        raster.FillMode = D3D11_FILL_SOLID;
        raster.CullMode = D3D11_CULL_NONE;
        raster.DepthClipEnable = TRUE;
        raster.ScissorEnable = TRUE;
        raster.MultisampleEnable = TRUE;
        if (FAILED (device->CreateRasterizerState (&raster, &rasterizer))) return false;

        // Every field set, used or not: Direct3D checks them all.
        D3D11_DEPTH_STENCIL_DESC none {};
        none.DepthEnable = FALSE;
        none.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        none.DepthFunc = D3D11_COMPARISON_ALWAYS;
        none.StencilEnable = FALSE;
        none.StencilReadMask = none.StencilWriteMask = 0xff;
        none.FrontFace = none.BackFace = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS };
        if (FAILED (device->CreateDepthStencilState (&none, &noStencil))) return false;
        // Each piece's triangles count the turns round a pixel: up one way, down the other.
        D3D11_DEPTH_STENCIL_DESC count = none;
        count.StencilEnable = TRUE;
        count.StencilReadMask = count.StencilWriteMask = 0xff;
        count.FrontFace = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_INCR, D3D11_COMPARISON_ALWAYS };
        count.BackFace = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_DECR, D3D11_COMPARISON_ALWAYS };
        if (FAILED (device->CreateDepthStencilState (&count, &countStencil))) return false;
        // Covered where the count isn't zero, and the count set back to zero.
        D3D11_DEPTH_STENCIL_DESC cover = count;
        cover.FrontFace = cover.BackFace = { D3D11_STENCIL_OP_ZERO, D3D11_STENCIL_OP_ZERO, D3D11_STENCIL_OP_ZERO, D3D11_COMPARISON_NOT_EQUAL };
        if (FAILED (device->CreateDepthStencilState (&cover, &coverStencil))) return false;

        D3D11_BUFFER_DESC c {};
        c.ByteWidth = sizeof (Constants);
        c.Usage = D3D11_USAGE_DYNAMIC;
        c.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        c.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED (device->CreateBuffer (&c, nullptr, &constants))) return false;

        // Bound where a step has no picture, so the shader always has one.
        const uint32_t clear = 0;
        if (! makeTexture (1, 1, &clear, blank)) return false;
        return true;
    }

    const char* name() const override { return description.c_str(); }
    bool onCard() const override { return ! warp; }

    bool render (const Batch& b, Pixels& out) override
    {
        const int w = b.width, h = b.height;
        if (w <= 0 || h <= 0) return false;
        if (lost && ! again()) return false;
        if (! targetsFor (w, h)) return false;
        if (! upload (b)) return false;
        ++frame;

        const float clearColour[4] = { 0, 0, 0, 0 };
        context->ClearRenderTargetView (multiView.Get(), clearColour);
        context->ClearDepthStencilView (stencilView.Get(), D3D11_CLEAR_STENCIL, 1.0f, 0);
        context->OMSetRenderTargets (1, multiView.GetAddressOf(), stencilView.Get());
        D3D11_VIEWPORT viewport { 0, 0, (float) w, (float) h, 0, 1 };
        context->RSSetViewports (1, &viewport);
        context->RSSetState (rasterizer.Get());
        context->VSSetConstantBuffers (0, 1, constants.GetAddressOf());
        context->PSSetConstantBuffers (0, 1, constants.GetAddressOf());
        ID3D11ShaderResourceView* shapeView = shapesView.Get();
        context->VSSetShaderResources (0, 1, &shapeView);
        context->PSSetShaderResources (0, 1, &shapeView);
        const float factor[4] {};

        Constants k {};
        k.size[0] = (float) w;
        k.size[1] = (float) h;
        for (auto& step : b.steps)
        {
            const LONG x0 = std::clamp (step.scissor[0], 0, w), y0 = std::clamp (step.scissor[1], 0, h);
            const LONG x1 = std::clamp (step.scissor[0] + step.scissor[2], 0, w), y1 = std::clamp (step.scissor[1] + step.scissor[3], 0, h);
            if (x1 <= x0 || y1 <= y0 || step.count == 0) continue;
            const D3D11_RECT scissor { x0, y0, x1, y1 };
            context->RSSetScissorRects (1, &scissor);
            if (step.kind == Step::Shapes)
            {
                k.first = step.first;
                if (! setConstants (k)) return false;
                ID3D11ShaderResourceView* pic = step.picture > 0 ? textureFor (*b.pictures[step.picture - 1]) : blank.Get();
                if (pic == nullptr) return false;
                context->PSSetShaderResources (1, 1, &pic);
                context->IASetInputLayout (nullptr);
                context->IASetPrimitiveTopology (D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                context->VSSetShader (shapeVS.Get(), nullptr, 0);
                context->PSSetShader (shapePS.Get(), nullptr, 0);
                context->OMSetBlendState (blended.Get(), factor, 0xffffffff);
                context->OMSetDepthStencilState (noStencil.Get(), 0);
                context->DrawInstanced (6, step.count, 0, 0);
            }
            else
            {
                const UINT stride = sizeof (float) * 2, offset = 0;
                context->IASetInputLayout (pathLayout.Get());
                context->IASetVertexBuffers (0, 1, points.GetAddressOf(), &stride, &offset);
                context->IASetPrimitiveTopology (D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                context->VSSetShader (pathVS.Get(), nullptr, 0);
                context->PSSetShader (countPS.Get(), nullptr, 0);
                context->OMSetBlendState (noColour.Get(), factor, 0xffffffff);
                context->OMSetDepthStencilState (countStencil.Get(), 0);
                context->Draw (step.count, step.first);

                std::copy (step.cover, step.cover + 4, k.coverRect);
                std::copy (step.colour, step.colour + 4, k.coverColour);
                if (! setConstants (k)) return false;
                context->IASetInputLayout (nullptr);
                context->VSSetShader (coverVS.Get(), nullptr, 0);
                context->PSSetShader (coverPS.Get(), nullptr, 0);
                context->OMSetBlendState (blended.Get(), factor, 0xffffffff);
                context->OMSetDepthStencilState (coverStencil.Get(), 0);
                context->Draw (6, 0);
            }
        }
        ID3D11ShaderResourceView* nothing[2] {};
        context->PSSetShaderResources (0, 2, nothing);
        context->VSSetShaderResources (0, 1, nothing);

        context->ResolveSubresource (resolved.Get(), 0, multi.Get(), 0, colourFormat);
        context->CopyResource (readable.Get(), resolved.Get());
        D3D11_MAPPED_SUBRESOURCE m {};
        if (FAILED (context->Map (readable.Get(), 0, D3D11_MAP_READ, 0, &m)))   // waits for the card
        {
            lost = true;
            return false;
        }
        out.width = w;
        out.height = h;
        out.data.resize ((size_t) w * (size_t) h);
        for (int y = 0; y < h; ++y)
            std::memcpy (out.data.data() + (size_t) y * (size_t) w, (const uint8_t*) m.pData + (size_t) y * m.RowPitch, (size_t) w * 4);
        context->Unmap (readable.Get(), 0);
        forgetPictures();
        if (device->GetDeviceRemovedReason() != S_OK) { lost = true; return false; }
        return true;
    }

private:
    bool warp;
    bool lost = false;
    std::string description;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11VertexShader> shapeVS, pathVS, coverVS;
    ComPtr<ID3D11PixelShader> shapePS, coverPS, countPS;
    ComPtr<ID3D11InputLayout> pathLayout;
    ComPtr<ID3D11BlendState> blended, noColour;
    ComPtr<ID3D11RasterizerState> rasterizer;
    ComPtr<ID3D11DepthStencilState> noStencil, countStencil, coverStencil;
    ComPtr<ID3D11Buffer> constants, shapeBuffer, points;
    ComPtr<ID3D11ShaderResourceView> shapesView, blank;
    size_t shapeRoom = 0, pointRoom = 0;
    ComPtr<ID3D11Texture2D> multi, depth, resolved, readable;
    ComPtr<ID3D11RenderTargetView> multiView;
    ComPtr<ID3D11DepthStencilView> stencilView;
    int targetWidth = 0, targetHeight = 0;
    struct KeptTexture { ComPtr<ID3D11ShaderResourceView> view; uint64_t lastFrame; };
    std::unordered_map<uint64_t, KeptTexture> textures;
    uint64_t frame = 0;

    // The card was lost (a driver update, the card reset, or taken out): start again.
    bool again()
    {
        textures.clear(); thisFrame.clear();
        shapesView.Reset(); shapeBuffer.Reset(); points.Reset(); shapeRoom = pointRoom = 0;
        multi.Reset(); depth.Reset(); resolved.Reset(); readable.Reset(); multiView.Reset(); stencilView.Reset();
        targetWidth = targetHeight = 0;
        context.Reset(); device.Reset();
        lost = ! start();
        return ! lost;
    }

    bool setConstants (const Constants& k)
    {
        D3D11_MAPPED_SUBRESOURCE m {};
        if (FAILED (context->Map (constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { lost = true; return false; }
        std::memcpy (m.pData, &k, sizeof k);
        context->Unmap (constants.Get(), 0);
        return true;
    }

    // A buffer the processor writes each frame, grown as needed (never shrunk).
    bool room (ComPtr<ID3D11Buffer>& buffer, size_t& have, size_t bytes, UINT bind, UINT stride)
    {
        if (buffer != nullptr && have >= bytes) return true;
        size_t want = std::max<size_t> (bytes, 4096);
        want = std::max (want, have * 2);
        want = (want + stride - 1) / stride * stride;
        D3D11_BUFFER_DESC d {};
        d.ByteWidth = (UINT) want;
        d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = bind;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (bind == D3D11_BIND_SHADER_RESOURCE)
        {
            d.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            d.StructureByteStride = stride;
        }
        buffer.Reset();
        if (FAILED (device->CreateBuffer (&d, nullptr, &buffer))) { have = 0; return false; }
        have = want;
        return true;
    }

    bool fill (ID3D11Buffer* buffer, const void* data, size_t bytes)
    {
        D3D11_MAPPED_SUBRESOURCE m {};
        if (FAILED (context->Map (buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { lost = true; return false; }
        std::memcpy (m.pData, data, bytes);
        context->Unmap (buffer, 0);
        return true;
    }

    bool upload (const Batch& b)
    {
        if (! b.shapes.empty())
        {
            const size_t bytes = b.shapes.size() * sizeof (Shape);
            const size_t had = shapeRoom;
            if (! room (shapeBuffer, shapeRoom, bytes, D3D11_BIND_SHADER_RESOURCE, sizeof (Shape))) return false;
            if (shapesView == nullptr || had != shapeRoom)
            {
                D3D11_SHADER_RESOURCE_VIEW_DESC v {};
                v.Format = DXGI_FORMAT_UNKNOWN;
                v.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
                v.Buffer.FirstElement = 0;
                v.Buffer.NumElements = (UINT) (shapeRoom / sizeof (Shape));
                shapesView.Reset();
                if (FAILED (device->CreateShaderResourceView (shapeBuffer.Get(), &v, &shapesView))) return false;
            }
            if (! fill (shapeBuffer.Get(), b.shapes.data(), bytes)) return false;
        }
        if (! b.pathPoints.empty())
        {
            const size_t bytes = b.pathPoints.size() * sizeof (float);
            if (! room (points, pointRoom, bytes, D3D11_BIND_VERTEX_BUFFER, sizeof (float) * 2)) return false;
            if (! fill (points.Get(), b.pathPoints.data(), bytes)) return false;
        }
        return true;
    }

    bool targetsFor (int w, int h)
    {
        if (multi != nullptr && targetWidth == w && targetHeight == h) return true;
        multi.Reset(); depth.Reset(); resolved.Reset(); readable.Reset(); multiView.Reset(); stencilView.Reset();
        targetWidth = targetHeight = 0;
        D3D11_TEXTURE2D_DESC d {};
        d.Width = (UINT) w;
        d.Height = (UINT) h;
        d.MipLevels = d.ArraySize = 1;
        d.Format = colourFormat;
        d.SampleDesc = { samples, 0 };
        d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED (device->CreateTexture2D (&d, nullptr, &multi))) return false;
        if (FAILED (device->CreateRenderTargetView (multi.Get(), nullptr, &multiView))) return false;
        d.Format = stencilFormat;
        d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED (device->CreateTexture2D (&d, nullptr, &depth))) return false;
        if (FAILED (device->CreateDepthStencilView (depth.Get(), nullptr, &stencilView))) return false;
        d.Format = colourFormat;
        d.SampleDesc = { 1, 0 };
        d.BindFlags = 0;
        if (FAILED (device->CreateTexture2D (&d, nullptr, &resolved))) return false;
        d.Usage = D3D11_USAGE_STAGING;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED (device->CreateTexture2D (&d, nullptr, &readable))) return false;
        targetWidth = w;
        targetHeight = h;
        return true;
    }

    bool makeTexture (int w, int h, const void* data, ComPtr<ID3D11ShaderResourceView>& view)
    {
        D3D11_TEXTURE2D_DESC d {};
        d.Width = (UINT) w;
        d.Height = (UINT) h;
        d.MipLevels = d.ArraySize = 1;
        d.Format = colourFormat;
        d.SampleDesc = { 1, 0 };
        d.Usage = D3D11_USAGE_IMMUTABLE;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        const D3D11_SUBRESOURCE_DATA init { data, (UINT) w * 4, 0 };
        ComPtr<ID3D11Texture2D> t;
        if (FAILED (device->CreateTexture2D (&d, &init, &t))) return false;
        return SUCCEEDED (device->CreateShaderResourceView (t.Get(), nullptr, &view));
    }

    ID3D11ShaderResourceView* textureFor (const Pixels& p)
    {
        if (auto it = textures.find (p.id); it != textures.end() && p.id != 0)
        {
            it->second.lastFrame = frame;
            return it->second.view.Get();
        }
        ComPtr<ID3D11ShaderResourceView> view;
        if (p.empty() || ! makeTexture (p.width, p.height, p.data.data(), view)) return blank.Get();
        if (p.id != 0) textures[p.id] = { view, frame };
        else thisFrame.push_back (view);   // a picture without a number: for this frame only
        return view.Get();
    }
    std::vector<ComPtr<ID3D11ShaderResourceView>> thisFrame;

    void forgetPictures()
    {
        thisFrame.clear();
        for (auto i = textures.begin(); i != textures.end();)
            i = frame - i->second.lastFrame > 240 ? textures.erase (i) : std::next (i);
    }
};
}

std::unique_ptr<Renderer> makeRenderer()
{
    // The graphics card; failing that, Windows' own software drawing of Direct3D
    // (WARP), which is there on every Windows since 8 (and on CI's machines).
    for (bool software : { false, true })
    {
        auto r = std::make_unique<D3D11Renderer> (software);
        if (r->start()) return r;
    }
    return nullptr;
}
}
