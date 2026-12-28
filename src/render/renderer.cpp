#include "render/renderer.h"

#include <d3dcompiler.h>
#include <dxgi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>

#include "platform/log.h"

namespace anycockpit {

namespace {

constexpr float kNear = 0.03f, kFar = 50.0f;
constexpr float kBehind = 1.012f;  // what hides others is taken to be that much farther away, or it would eat what lies on it

const char kShader[] = R"(
cbuffer C : register(b0) { row_major float4x4 mvp; row_major float4x4 model; float4 color; float4 eye; float4 tint; float4 look; float4 surface; };
struct V { float4 pos : SV_Position; float3 normal : NORMAL; float3 world : POSITION; float2 uv : TEXCOORD0; float3 edge : TEXCOORD1; float4 paint : COLOR; float3 at : TEXCOORD2; float3 facet : TEXCOORD3; };
Texture2D atlas : register(t0);
Texture2D picture : register(t1);
SamplerState smooth_sampler : register(s0);
V vs(float3 p : POSITION, float3 n : NORMAL, float2 uv : TEXCOORD0, float3 edge : TEXCOORD1, float4 paint : COLOR) {
    V o; o.paint = paint; o.uv = uv; o.edge = edge; o.pos = mul(mvp, float4(p, 1)); o.normal = mul((float3x3)model, n);
    o.world = mul(model, float4(p, 1)).xyz;
    o.at = p * float3(length(model._m00_m10_m20), length(model._m01_m11_m21), length(model._m02_m12_m22)); o.facet = n; return o;  // on the item itself, metres
}
// The room that metal and varnish reflect: a dark floor, a grey wall, a bright strip overhead. `soft` 0..1 blurs it.
float hangar(float y, float soft) {
    float sharp = lerp(0.05, 0.30, smoothstep(-0.35, 0.1, y)) + 0.6 * smoothstep(0.35, 0.6, y) * (1 - 0.9 * smoothstep(0.6, 0.85, y));
    return lerp(sharp, lerp(0.08, 0.42, smoothstep(-0.7, 0.9, y)), soft);
}
float hash(float2 p) { p = frac(p * float2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return frac((p.x + p.y) * p.x); }
float noise(float2 p) {
    float2 c = floor(p), f = p - c; f = f * f * (3 - 2 * f);
    return lerp(lerp(hash(c), hash(c + float2(1, 0)), f.x), lerp(hash(c + float2(0, 1)), hash(c + float2(1, 1)), f.x), f.y);
}
// How much of a pattern with this many repeats per metre can still be seen without flicker.
float seen(float2 at, float repeats) { float2 w = fwidth(at) * repeats; return saturate(1.5 - 3 * max(w.x, w.y)); }
// Everything in the materials but plain metal. Patterns lie on the item, on the side it turns to.
float3 material(V i, float3 n, float3 to_eye, float3 key) {
    float kind = surface.x;
    float3 a = abs(i.facet);
    // u goes along the longer way of most parts.
    float2 at = a.y > a.x && a.y > a.z ? i.at.xz : a.x > a.z ? i.at.zy : i.at.xy;
    float3 base = color.rgb, h = normalize(key + to_eye);
    float down = n.y * 0.5 + 0.5, lamp = saturate(dot(n, key)), nh = saturate(dot(n, h));
    float up = reflect(-to_eye, n).y, fresnel = pow(1 - saturate(dot(n, to_eye)), 5), varnish = 0.04 + 0.6 * fresnel;
    float ambient = lerp(0.35, 0.8, down) + 0.6 * lamp;
    if (kind < 2.5) {  // brushed
        float grain = (noise(at * float2(180, 5200)) - 0.5) * seen(at, 5200) + (noise(at * float2(60, 1400)) - 0.5) * 0.7 * seen(at, 1400);
        float3 mirror = lerp(0.03 + 0.85 * base, 1, fresnel * 0.4);
        return base * 0.25 * ambient + mirror * (hangar(up + 0.25 * grain, 0.65) * (1 + 0.5 * grain) + 0.25 * pow(nh, 14));
    }
    if (kind < 3.5) {  // paint, slightly uneven as from a spray gun
        float grain = (noise(at * 2600) - 0.5) * seen(at, 2600);
        return base * ambient * (1 + 0.10 * grain) + varnish * hangar(up + 0.06 * grain, 0.75) + 0.05 * pow(nh, 22);
    }
    if (kind < 4.5) {  // rubber
        float grain = (noise(at * 1900) - 0.5) * seen(at, 1900);
        return base * ambient * (1 + 0.5 * grain) + 0.012 * pow(nh, 5) + 0.05 * fresnel;
    }
    if (kind < 5.5) {  // carbon: a twill of 2 over 2, bands of 2 mm, under varnish
        float2 cell = floor(at * 500), inside = frac(at * 500) - 0.5;
        float over = step(1.5, fmod(cell.x + cell.y + 4000, 4)), clear = seen(at, 500);
        float across = over > 0.5 ? inside.x : inside.y;
        float sheen = pow(saturate(1 - abs(across + (over - 0.5) * 0.35)), 3);
        float cloth = lerp(1.35, lerp(0.35, 1.1, over) + 1.5 * sheen * (0.35 + lamp), clear);
        return base * cloth * ambient + (0.05 + 0.6 * fresnel) * hangar(up, 0.1) + 0.30 * pow(nh, 90);
    }
    if (kind < 6.5) {  // wood under varnish
        float3 p = i.at * float3(1, 0.13, 0.35);  // stretched along the handle
        float bend = noise(p.xz * 90 + p.y * 300) * 0.9 + noise(p.zy * 60) * 0.7;
        float rings = 0.5 + 0.5 * sin((length(p.xz + 0.013) * 1100 + bend * 5));
        float pores = noise(float2(at.x * 3600, at.y * 260)) * seen(at, 3600);
        float3 grown = base * lerp(0.42, 1.25, rings) * (1 - 0.35 * pores);
        return grown * ambient + varnish * hangar(up, 0.25) + 0.16 * pow(nh, 45);
    }
    float2 q = at * 900;  // leather
    float wrinkles = (0.6 * noise(q) + 0.4 * noise(q * 2.3 + 7)) - 0.5, clear = seen(at, 900);
    return base * ambient * (1 + 0.9 * wrinkles * clear) + (0.035 + 0.25 * fresnel) * hangar(up, 1) + 0.05 * pow(nh, 10) * (1 + 1.6 * wrinkles * clear);
}
float4 ps(V i) : SV_Target {
    if (eye.w > 1.5) return float4(picture.Sample(smooth_sampler, color.xy + i.uv * color.zw).rgb, 1) * saturate(look.z / 0.86);
    if (eye.w > 0 && look.x > 0) return float4(color.r < 0.1 ? tint.rgb * 0.08 : lerp(tint.rgb, 1, 0.55), 1) * atlas.Sample(smooth_sampler, i.uv).r * look.w;
    if (eye.w > 0 && surface.y > 0) {
        // Dark letters on a light body turn bright once the body is dark enough.
        float3 lamp = lerp(tint.rgb, 1, 0.3), day = color.r < 0.1 ? color.rgb : 1;
        float share = color.r < 0.1 ? step(0.45, surface.y) : saturate(surface.y * 2);
        return float4(lerp(day, lamp, share), 1) * atlas.Sample(smooth_sampler, i.uv).r * color.a * saturate(look.z / 0.86);
    }
    if (eye.w > 0) return float4(color.r < 0.1 ? color.rgb : 1, 1) * atlas.Sample(smooth_sampler, i.uv).r * color.a * saturate(look.z / 0.86);
    float day = 1 - 0.72 * surface.y;  // how much of the light around is left
    float3 n = normalize(i.normal), to_eye = normalize(eye.xyz - i.world), key = normalize(float3(0.3, 0.8, 0.5));
    if (i.paint.a > 0.5) {  // a glove
        bool light = i.paint.a > 3.5, hard = i.paint.a > 2.5, leather = i.paint.a > 1.5 && !hard;
        if (light) return float4(tint.rgb * 1.1 + 0.12, 1) * color.a;
        float3 px = i.edge / max(fwidth(i.edge), 1e-5), wide = saturate((1 / max(fwidth(i.edge), 1e-5) - 3) / 6);
        float3 seams = (1 - smoothstep(0.6, 1.9, px)) * wide;
        float seam = max(seams.x, max(seams.y, seams.z)), facing = saturate(dot(n, to_eye)), rim = pow(1 - facing, 3);
        float2 thread = i.uv * 5200;
        float fine = saturate(1 - 0.8 * max(fwidth(thread.x), fwidth(thread.y)));
        float weave = hard || leather ? 1 : 1 + 0.10 * fine * sin(thread.x) * sin(thread.y);
        float3 lit = i.paint.rgb * weave * (lerp(0.45, 1.0, n.y * 0.5 + 0.5) + 0.75 * saturate(dot(n, key)));
        float3 h = normalize(key + to_eye);
        float shine = hard ? 0.30 * pow(saturate(dot(n, h)), 50) + 0.10 * smoothstep(0.2, 0.7, reflect(-to_eye, n).y) * (0.3 + i.paint.r)
                    : leather ? 0.045 * pow(saturate(dot(n, h)), 12) : 0;
        // The rim keeps a dark glove visible against a dark cockpit.
        lit = lit * lerp(1, hard ? 1.5 : 0.45, seam) + shine + rim * (0.035 + 0.25 * i.paint.rgb) + 0.02 * rim * tint.rgb;
        return float4(lit * day, 1) * color.a;
    }
    if (look.x > 0) {
        // Saturated parts keep their colour; grey ones take the tint, and the lighter the grey, the more they shine.
        float strongest = max(color.r, max(color.g, color.b)), weakest = min(color.r, min(color.g, color.b));
        float saturated = step(0.3, strongest - weakest);
        float3 hue = lerp(tint.rgb, color.rgb / max(strongest, 0.001), saturated);
        float fill = lerp(0.8 * smoothstep(0.1, 0.8, strongest), 0.5 * strongest, saturated);
        float3 px = i.edge / max(fwidth(i.edge), 1e-5);
        // Lines around details only a few pixels wide would flicker.
        float3 wide = saturate((1 / max(fwidth(i.edge), 1e-5) - 3) / 6);
        float3 lines = (1 - smoothstep(0.5, 1.8, px)) * wide, halos = exp(-px * 0.25) * wide;
        float edge = max(lines.x, max(lines.y, lines.z)), halo = max(halos.x, max(halos.y, halos.z));
        float outline = pow(1 - saturate(abs(dot(n, to_eye))), 2.5);
        float bands = lerp(0.5 + 0.5 * sin(i.world.y * 1600), 0.5, saturate(fwidth(i.world.y) * 700));
        float body = 0.05 + 0.03 * bands + 0.06 * saturate(n.y) + 0.14 * look.y;
        float power = lerp(0.6, 1.15, look.y);
        float3 light = hue * (body + fill * lerp(0.75, 1, look.y) + power * (0.5 * outline + 0.16 * halo + 0.8 * edge))
                     + 0.25 * look.y * edge;
        // The dark backing keeps the light readable in front of a bright sky. SteamVR blends in linear light, where
        // even 14 % of a white background is clearly visible.
        return float4(light, saturate(look.z + (1 - look.z) * edge + 0.1 * fill)) * color.a * look.w;
    }
    if (dot(n, to_eye) < 0) n = -n;
    float strongest = max(color.r, max(color.g, color.b)), weakest = min(color.r, min(color.g, color.b));
    float grey = surface.x > 0.5 ? 1 : 1 - step(0.3, strongest - weakest);
    float3 r = reflect(-to_eye, n);
    float room = hangar(r.y, 0);
    float fresnel = pow(1 - saturate(dot(n, to_eye)), 5);
    float3 mirror = lerp(lerp(0.04, 0.10 + 0.55 * color.rgb, grey), 1, fresnel * 0.6);
    float3 diffuse = color.rgb * lerp(0.34, 0.3, grey) * (lerp(0.3, 0.7, n.y * 0.5 + 0.5) + 0.6 * saturate(dot(n, key)));
    float gloss = 0.35 * pow(saturate(dot(n, normalize(key + to_eye))), 40);
    // Bevelled edges catch the light; near a hand they take the colour of the profile.
    float3 px = i.edge / max(fwidth(i.edge), 1e-5), wide = saturate((1 / max(fwidth(i.edge), 1e-5) - 3) / 6);
    float3 lines = (1 - smoothstep(0.5, 1.8, px)) * wide, halos = exp(-px * 0.25) * wide;
    float edge = max(lines.x, max(lines.y, lines.z)), halo = max(halos.x, max(halos.y, halos.z));
    float3 shine = tint.rgb * look.y * (0.6 * edge + 0.12 * halo + 0.03);
    shine += surface.y * (surface.z > 1.5 ? color.rgb * (0.55 + 0.35 * edge) : tint.rgb * (surface.z > 0.5 ? 0.75 : 0.10 * edge + 0.02 * halo));
    float alpha = saturate(look.z / 0.86) * color.a;
    if (surface.x > 1.5) return float4((material(i, n, to_eye, key) * (1 + 0.5 * edge) + (surface.x < 3.5 || surface.x > 4.5 ? 0.03 : 0.01) * edge) * day + shine, 1) * alpha;
    return float4((diffuse + mirror * room + gloss * (0.3 + strongest) + 0.10 * edge) * day + shine, 1) * alpha;
}
)";

struct Constants { float mvp[16], model[16]; Color color; float eye[4]; Color tint; float look[4], surface[4]; };

void multiply(const float a[16], const float b[16], float out[16]) {
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            out[r * 4 + c] = 0;
            for (int k = 0; k < 4; ++k) out[r * 4 + c] += a[r * 4 + k] * b[k * 4 + c];
        }
}

void to_matrix(const Pose& p, Vec3 s, float out[16]) {
    const float m[16] = {p.m[0][0] * s.x, p.m[0][1] * s.y, p.m[0][2] * s.z, p.p.x,
                         p.m[1][0] * s.x, p.m[1][1] * s.y, p.m[1][2] * s.z, p.p.y,
                         p.m[2][0] * s.x, p.m[2][1] * s.y, p.m[2][2] * s.z, p.p.z,
                         0, 0, 0, 1};
    std::memcpy(out, m, sizeof m);
}

void projection(const Fov& f, float out[16]) {
    const float w = f.right - f.left, h = f.up - f.down;
    const float m[16] = {2 / w, 0, (f.right + f.left) / w, 0,
                         0, 2 / h, (f.up + f.down) / h, 0,
                         0, 0, kFar / (kNear - kFar), kNear * kFar / (kNear - kFar),
                         0, 0, -1, 0};
    std::memcpy(out, m, sizeof m);
}

std::vector<Vertex> unit_cube() {
    std::vector<Vertex> v;
    for (int axis = 0; axis < 3; ++axis)
        for (float side : {-1.0f, 1.0f}) {
            const auto corner = [&](float a, float b) {
                float c[3];
                c[axis] = side;
                c[(axis + 1) % 3] = a;
                c[(axis + 2) % 3] = b;
                return Vec3{c[0], c[1], c[2]};
            };
            float n[3] = {0, 0, 0};
            n[axis] = side;
            const Vec3 quad[4] = {corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, 1)};
            for (int i : {0, 1, 2, 0, 2, 3}) v.push_back({quad[i], {n[0], n[1], n[2]}, 0, 0, {1, 1, 1}});
        }
    return v;
}

// Gives every triangle its own vertices and marks which of its sides are sharp edges of the model.
void mark_edges(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
    using Key = std::array<int, 3>;
    const auto key = [](Vec3 p) {
        return Key{static_cast<int>(std::lround(p.x * 2e5f)), static_cast<int>(std::lround(p.y * 2e5f)), static_cast<int>(std::lround(p.z * 2e5f))};
    };
    const auto normal = [&](size_t t) {
        const Vec3 a = vertices[indices[t]].position, u = vertices[indices[t + 1]].position - a, v = vertices[indices[t + 2]].position - a;
        const Vec3 n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const float size = length(n);
        return size > 0 ? n * (1 / size) : n;
    };
    std::map<std::pair<Key, Key>, std::vector<Vec3>> sides;
    const auto side = [&](size_t t, int opposite) {
        Key a = key(vertices[indices[t + (opposite + 1) % 3]].position), b = key(vertices[indices[t + (opposite + 2) % 3]].position);
        return a < b ? std::pair{a, b} : std::pair{b, a};
    };
    for (size_t t = 0; t < indices.size(); t += 3)
        for (int k = 0; k < 3; ++k) sides[side(t, k)].push_back(normal(t));
    std::vector<Vertex> out;
    out.reserve(indices.size());
    for (size_t t = 0; t < indices.size(); t += 3) {
        const Vec3 n = normal(t);
        bool sharp[3];
        for (int k = 0; k < 3; ++k) {
            sharp[k] = false;
            for (const Vec3 other : sides[side(t, k)]) sharp[k] = sharp[k] || dot(n, other) < 0.80f;
        }
        for (int k = 0; k < 3; ++k) {
            Vertex v = vertices[indices[t + k]];
            v.edge = {!sharp[0] || k == 0 ? 1.0f : 0.0f, !sharp[1] || k == 1 ? 1.0f : 0.0f, !sharp[2] || k == 2 ? 1.0f : 0.0f};
            out.push_back(v);
        }
    }
    vertices = std::move(out);
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = static_cast<uint32_t>(i);
    indices.resize(vertices.size());
}

}  // namespace

bool Renderer::init(int adapter_index, unsigned size) {
    size_ = size;
    const auto ok = [](HRESULT hr, const char* what) {
        if (FAILED(hr)) logf("D3D11: %s failed, 0x%08lX", what, static_cast<unsigned long>(hr));
        return SUCCEEDED(hr);
    };
    Ptr<IDXGIFactory1> factory;
    if (!ok(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1")) return false;
    Ptr<IDXGIAdapter> adapter;
    if (adapter_index >= 0) factory->EnumAdapters(static_cast<UINT>(adapter_index), &adapter);
    if (!ok(D3D11CreateDevice(adapter.Get(), adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                              D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &device_, nullptr,
                              &context_), "D3D11CreateDevice"))
        return false;

    if (!ok(surface(size) >= 0 ? S_OK : E_FAIL, "render target")) return false;
    Ptr<ID3DBlob> vs, ps, errors;
    if (!ok(D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "vs", "vs_5_0", 0, 0, &vs, &errors), "vs") ||
        !ok(D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0, &ps, &errors), "ps")) {
        if (errors) logf("%s", static_cast<const char*>(errors->GetBufferPointer()));
        return false;
    }
    device_->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vs_);
    device_->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &ps_);
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 44, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    if (!ok(device_->CreateInputLayout(elements, 5, vs->GetBufferPointer(), vs->GetBufferSize(), &layout_), "layout"))
        return false;

    const auto cube = unit_cube();
    std::vector<uint32_t> indices(cube.size());
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = static_cast<uint32_t>(i);
    if (add_mesh(cube, indices) != 0) return false;
    D3D11_BUFFER_DESC b{};
    b.ByteWidth = sizeof(Constants);
    b.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (!ok(device_->CreateBuffer(&b, nullptr, &constants_), "constants")) return false;

    D3D11_RASTERIZER_DESC r{};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_NONE;
    r.DepthClipEnable = r.MultisampleEnable = TRUE;
    if (!ok(device_->CreateRasterizerState(&r, &raster_), "rasterizer")) return false;

    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    if (!ok(device_->CreateBlendState(&blend, &blend_), "blend state")) return false;
    blend.RenderTarget[0].RenderTargetWriteMask = 0;
    if (!ok(device_->CreateBlendState(&blend, &no_color_), "blend state")) return false;
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (!ok(device_->CreateDepthStencilState(&depth, &depth_equal_), "depth state")) return false;
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_ANISOTROPIC;
    sampler.MaxAnisotropy = 8;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = 4;  // smaller levels would mix neighbouring glyphs
    if (!ok(device_->CreateSamplerState(&sampler, &sampler_), "sampler")) return false;

    for (auto& timer : timers_) {
        D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
        device_->CreateQuery(&q, &timer.disjoint);
        q.Query = D3D11_QUERY_TIMESTAMP;
        device_->CreateQuery(&q, &timer.start);
        device_->CreateQuery(&q, &timer.stop);
        if (!timer.disjoint || !timer.start || !timer.stop) return false;
    }
    return vs_ && ps_;
}

int Renderer::add_mesh(const std::vector<Vertex>& source, const std::vector<uint32_t>& source_indices, bool outline) {
    std::vector<Vertex> vertices = source;
    std::vector<uint32_t> indices = source_indices;
    if (outline) mark_edges(vertices, indices);
    Mesh mesh;
    D3D11_BUFFER_DESC b{};
    b.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(Vertex));
    b.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{vertices.data(), 0, 0};
    if (FAILED(device_->CreateBuffer(&b, &data, &mesh.vertices))) return -1;
    b.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
    b.BindFlags = D3D11_BIND_INDEX_BUFFER;
    data.pSysMem = indices.data();
    if (FAILED(device_->CreateBuffer(&b, &data, &mesh.indices))) return -1;
    mesh.count = static_cast<unsigned>(indices.size());
    meshes_.push_back(mesh);
    return static_cast<int>(meshes_.size()) - 1;
}

bool Renderer::make_text_atlas(unsigned side) {
    D3D11_TEXTURE2D_DESC t{};
    t.Width = t.Height = atlas_side_ = side;
    t.ArraySize = 1;
    t.Format = DXGI_FORMAT_R8_UNORM;
    t.SampleDesc.Count = 1;
    t.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    t.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    if (FAILED(device_->CreateTexture2D(&t, nullptr, &atlas_texture_)) || FAILED(device_->CreateShaderResourceView(atlas_texture_.Get(), nullptr, &atlas_)))
        return false;
    update_text_atlas(0, side, std::vector<uint8_t>(static_cast<size_t>(side) * side));
    return true;
}

void Renderer::update_text_atlas(unsigned top, unsigned bottom, const std::vector<uint8_t>& coverage) {
    const D3D11_BOX rows{0, top, 0, atlas_side_, bottom, 1};
    context_->UpdateSubresource(atlas_texture_.Get(), 0, &rows, coverage.data(), atlas_side_, 0);
    context_->GenerateMips(atlas_.Get());
}

bool Renderer::update_picture(int& number, ID3D11Texture2D* from, unsigned width, unsigned height) {
    if (!number) {
        const auto free = std::find_if(shown_.begin(), shown_.end(), [](const Picture& p) { return !p.used; });
        number = static_cast<int>(free - shown_.begin()) + 1;
        if (free == shown_.end()) shown_.emplace_back();
        shown_[static_cast<size_t>(number - 1)].used = true;
    }
    Picture& p = shown_[static_cast<size_t>(number - 1)];
    if (p.width != width || p.height != height) {
        D3D11_TEXTURE2D_DESC t{};
        t.Width = width, t.Height = height;
        t.ArraySize = 1;
        t.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        t.SampleDesc.Count = 1;
        t.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        t.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;  // it is seen much smaller than it is
        Picture made{width, height, nullptr, nullptr, true};
        if (FAILED(device_->CreateTexture2D(&t, nullptr, &made.texture)) || FAILED(device_->CreateShaderResourceView(made.texture.Get(), nullptr, &made.view))) {
            if (!p.view) drop_picture(std::exchange(number, 0));
            return false;
        }
        p = made;
    }
    const D3D11_BOX part{0, 0, 0, width, height, 1};
    context_->CopySubresourceRegion(p.texture.Get(), 0, 0, 0, 0, from, 0, &part);
    context_->GenerateMips(p.view.Get());
    return true;
}

void Renderer::drop_picture(int number) { shown_[static_cast<size_t>(number - 1)] = {}; }

void Renderer::update_mesh(int mesh, const std::vector<Vertex>& vertices) {
    context_->UpdateSubresource(meshes_[mesh].vertices.Get(), 0, nullptr, vertices.data(), 0, 0);
}

int Renderer::surface(unsigned size) {
    for (size_t i = 0; i < surfaces_.size(); ++i)
        if (surfaces_[i].size == size) return static_cast<int>(i);
    Canvas s;
    s.size = size;
    D3D11_TEXTURE2D_DESC t{};
    t.Width = 2 * size;
    t.Height = size;
    t.MipLevels = t.ArraySize = 1;
    t.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    t.SampleDesc.Count = 4;
    t.BindFlags = D3D11_BIND_RENDER_TARGET;
    D3D11_TEXTURE2D_DESC d = t;
    d.Format = DXGI_FORMAT_D32_FLOAT;
    d.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(device_->CreateTexture2D(&t, nullptr, &s.color)) || FAILED(device_->CreateRenderTargetView(s.color.Get(), nullptr, &s.rtv)) ||
        FAILED(device_->CreateTexture2D(&d, nullptr, &s.depth)) || FAILED(device_->CreateDepthStencilView(s.depth.Get(), nullptr, &s.dsv)))
        return -1;
    surfaces_.push_back(s);
    return static_cast<int>(surfaces_.size()) - 1;
}

int Renderer::add_target(unsigned size) {
    targets_.emplace_back();
    const int target = static_cast<int>(targets_.size()) - 1;
    if (resize_target(target, size ? size : size_)) return target;
    targets_.pop_back();
    return -1;
}

bool Renderer::resize_target(int target, unsigned size) {
    Target& to = targets_[target];
    if (to.surface >= 0 && surfaces_[to.surface].size == size) return true;
    D3D11_TEXTURE2D_DESC t{};
    t.Width = 2 * size;
    t.Height = size;
    t.MipLevels = t.ArraySize = 1;
    t.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    t.SampleDesc.Count = 1;
    t.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    t.MiscFlags = D3D11_RESOURCE_MISC_SHARED;
    Target made;
    made.surface = surface(size);
    if (made.surface < 0 || FAILED(device_->CreateTexture2D(&t, nullptr, &made.texture))) return false;
    to = made;
    return true;
}

void Renderer::begin_frame() {
    timer_ = (timer_ + 1) % kQueries;
    Timer& timer = timers_[timer_];
    if (timer.pending) {  // kQueries frames old: the result is ready unless the GPU is badly behind
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT info{};
        UINT64 start = 0, stop = 0;
        if (context_->GetData(timer.disjoint.Get(), &info, sizeof info, 0) == S_OK && !info.Disjoint &&
            context_->GetData(timer.start.Get(), &start, sizeof start, 0) == S_OK &&
            context_->GetData(timer.stop.Get(), &stop, sizeof stop, 0) == S_OK)
            gpu_ms_ = static_cast<float>(1000.0 * static_cast<double>(stop - start) / static_cast<double>(info.Frequency));
    }
    context_->Begin(timer.disjoint.Get());
    context_->End(timer.start.Get());
}

void Renderer::begin_target(int target, Color color) {
    target_ = target;
    ++pictures_;
    const Canvas& to = surfaces_[targets_[target].surface];
    const float clear[4] = {color.r, color.g, color.b, color.a};
    context_->ClearRenderTargetView(to.rtv.Get(), clear);
    context_->ClearDepthStencilView(to.dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    context_->OMSetRenderTargets(1, to.rtv.GetAddressOf(), to.dsv.Get());
    context_->RSSetState(raster_.Get());
    context_->OMSetBlendState(blend_.Get(), nullptr, 0xFFFFFFFF);
    context_->PSSetSamplers(0, 1, sampler_.GetAddressOf());
    context_->PSSetShaderResources(0, 1, atlas_.GetAddressOf());
    context_->IASetInputLayout(layout_.Get());
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vs_.Get(), nullptr, 0);
    context_->PSSetShader(ps_.Get(), nullptr, 0);
    context_->VSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context_->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());

}

void Renderer::next_layer() { context_->ClearDepthStencilView(surfaces_[targets_[target_].surface].dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0); }

void Renderer::draw_eye(int eye, const PanelView& panel_view, const std::vector<Item>& items, const std::vector<Item>& hiding) {
    const float size = static_cast<float>(surfaces_[targets_[target_].surface].size);
    const D3D11_VIEWPORT viewport{eye * size, 0, size, size, 0, 1};
    context_->RSSetViewports(1, &viewport);
    float proj[16], view[16], view_proj[16], view_behind[16];
    projection(panel_view.fov, proj);
    to_matrix(inverse(panel_view.camera), {1, 1, 1}, view);
    multiply(proj, view, view_proj);
    proj[11] /= kBehind;
    multiply(proj, view, view_behind);
    context_->OMSetDepthStencilState(depth_equal_.Get(), 0);
    // A translucent model would show its own far side; laying down depth first leaves only the nearest surface.
    // Veils come afterwards in the same two steps. What hides something in another picture comes first.
    for (int pass = -1; pass < 4; ++pass) {
    const bool depth_only = pass % 2 == 0 || pass < 0;
    context_->OMSetBlendState(depth_only ? no_color_.Get() : blend_.Get(), nullptr, 0xFFFFFFFF);
    for (const Item& item : pass < 0 ? hiding : items) {
        if ((depth_only && item.text) || (pass >= 0 && item.veil != (pass >= 2))) continue;
        Constants c{};
        float model[16];
        to_matrix(item.pose, item.scale, model);
        multiply(pass < 0 ? view_behind : view_proj, model, c.mvp);
        to_matrix(item.pose, item.scale, c.model);
        const Vec3 eye_position = panel_view.camera.p;
        c.eye[0] = eye_position.x, c.eye[1] = eye_position.y, c.eye[2] = eye_position.z, c.eye[3] = item.picture ? 2.0f : item.text ? 1.0f : 0.0f;
        if (item.picture) context_->PSSetShaderResources(1, 1, shown_[static_cast<size_t>(item.picture - 1)].view.GetAddressOf());
        c.color = item.picture ? Color{item.region[0], item.region[1], item.region[2], item.region[3]} : item.color;
        c.tint = light;
        c.look[0] = item.style == Style::Hologram ? 1.0f : 0.0f;
        c.look[1] = item.glow;
        c.look[2] = item.opacity;
        c.look[3] = std::min(item.opacity * 2, 1.0f);
        c.surface[0] = static_cast<float>(item.surface);
        c.surface[1] = item.style == Style::Metal ? item.night : 0.0f;
        c.surface[2] = static_cast<float>(item.backlit);
        context_->UpdateSubresource(constants_.Get(), 0, nullptr, &c, 0, 0);
        const Mesh& mesh = meshes_[item.mesh];
        const UINT stride = sizeof(Vertex), offset = 0;
        context_->IASetVertexBuffers(0, 1, mesh.vertices.GetAddressOf(), &stride, &offset);
        context_->IASetIndexBuffer(mesh.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
        context_->DrawIndexed(mesh.count, 0, 0);
    }
    }
}

void Renderer::end_target() {
    const Target& to = targets_[target_];
    context_->ResolveSubresource(to.texture.Get(), 0, surfaces_[to.surface].color.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
}

void Renderer::end_frame() {
    Timer& timer = timers_[timer_];
    context_->End(timer.stop.Get());
    context_->End(timer.disjoint.Get());
    timer.pending = true;
    context_->Flush();
}

}  // namespace anycockpit
