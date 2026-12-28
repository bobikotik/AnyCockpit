// Small D3D11 forward renderer: lit meshes into side-by-side stereo textures, one texture per panel.
#pragma once

#include <array>
#include <d3d11.h>
#include <wrl/client.h>

#include <cstdint>
#include <utility>
#include <vector>

#include "core/materials.h"
#include "core/panel.h"
#include "core/style.h"

namespace anycockpit {

struct Color { float r = 1, g = 1, b = 1, a = 1; bool operator==(const Color&) const = default; };

struct Vertex {
    Vec3 position, normal;
    float u = 0, v = 0;  // only for text
    Vec3 edge{1, 1, 1};   // filled in by add_mesh: 0 on a sharp edge of the model
    Color paint{1, 1, 1, 0};  // times the colour of the item; alpha: a Finish of a glove, 0 for controls
};

struct Item {
    Pose pose;
    Vec3 scale;  // for the cube: half extents, metres
    Color color;
    int mesh = 0;  // 0 is the cube; others come from Renderer::add_mesh
    float glow = 0;     // 0 idle .. 1 in use
    bool text = false;  // drawn through the glyph atlas; put it after whatever is behind it
    bool veil = false;  // drawn over the finished rest, which shows through
    float opacity = kReadable;  // hologram: down to 0.5 only the dark backing fades, then the light too; metal: opaque from here up
    int picture = 0;  // shows this one, see update_picture(); needs a mesh with u and v
    unsigned revision = 0;  // of the picture: another one has to be drawn
    std::array<float, 4> region{0, 0, 1, 1};  // of the picture: left, top, width, height
    Surface surface = Surface::Plain;  // only seen in metal
    // Only in metal. `night` 0..1 dims the item; what is backlit shines instead, letters always do.
    float night = 0;
    enum class Backlit { No, Light, Own } backlit = Backlit::No;  // Light: in the colour of the light, Own: in that of the item
    Style style = Style::Hologram;
    static constexpr float kReadable = 0.86f;
    bool operator==(const Item&) const = default;
};

class Renderer {
public:
    Color light{1.0f, 0.36f, 0.05f, 1};  // colour of whatever shines

    // `adapter` must be the GPU SteamVR composites on (IVRSystem::GetDXGIOutputInfo).
    bool init(int adapter, unsigned size);  // size: pixels per eye, square

    int add_mesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, bool outline = true);  // -1 on failure
    void update_mesh(int mesh, const std::vector<Vertex>& vertices);  // only without outline; same number of vertices
    bool make_text_atlas(unsigned side);
    void update_text_atlas(unsigned top, unsigned bottom, const std::vector<uint8_t>& coverage);  // whole rows of pixels
    // Copies the left upper part of `from` and makes it ready to be drawn. `picture` 0: a new one, whose number is put there.
    bool update_picture(int& picture, ID3D11Texture2D* from, unsigned width, unsigned height);
    void drop_picture(int picture);
    int add_target(unsigned size = 0);  // pixels per eye, 0: as given to init; -1 on failure
    bool resize_target(int target, unsigned size);  // does nothing if it has this size

    void begin_frame();
    void begin_target(int target, Color clear = {0, 0, 0, 0});
    // `hiding` is not seen, but what is behind it is left out, see ScenePanel::hiding.
    void draw_eye(int eye, const PanelView& view, const std::vector<Item>& items, const std::vector<Item>& hiding = {});
    void next_layer();  // what is drawn from now on lies over the rest, however near that is
    void end_target();
    void end_frame();  // flushes; the textures may then be handed to SteamVR

    ID3D11Device* device() const { return device_.Get(); }
    ID3D11Texture2D* texture(int target) const { return targets_[target].texture.Get(); }  // left|right, premultiplied alpha
    unsigned size() const { return size_; }
    int take_pictures() { return std::exchange(pictures_, 0); }  // targets drawn since the last call
    float gpu_ms() const { return gpu_ms_; }  // last measured frame, a few frames old

private:
    template <typename T> using Ptr = Microsoft::WRL::ComPtr<T>;
    static constexpr int kQueries = 5;
    struct Timer {
        Ptr<ID3D11Query> disjoint, start, stop;
        bool pending = false;
    };

    Ptr<ID3D11Device> device_;
    Ptr<ID3D11DeviceContext> context_;
    struct Mesh {
        Ptr<ID3D11Buffer> vertices, indices;
        unsigned count = 0;
    };

    // What is drawn into before the result is resolved into a target; shared by all targets of one size.
    struct Canvas {
        unsigned size = 0;
        Ptr<ID3D11Texture2D> color, depth;
        Ptr<ID3D11RenderTargetView> rtv;
        Ptr<ID3D11DepthStencilView> dsv;
    };
    struct Target {
        Ptr<ID3D11Texture2D> texture;
        int surface = -1;
    };
    int surface(unsigned size);  // -1 on failure

    struct Picture {
        unsigned width = 0, height = 0;
        Ptr<ID3D11Texture2D> texture;
        Ptr<ID3D11ShaderResourceView> view;
        bool used = false;
    };
    std::vector<Picture> shown_;  // number 1 is the first

    std::vector<Canvas> surfaces_;
    std::vector<Target> targets_;
    int target_ = 0;  // being drawn
    std::vector<Mesh> meshes_;
    Ptr<ID3D11VertexShader> vs_;
    Ptr<ID3D11PixelShader> ps_;
    Ptr<ID3D11InputLayout> layout_;
    Ptr<ID3D11Buffer> constants_;
    Ptr<ID3D11RasterizerState> raster_;
    Ptr<ID3D11BlendState> blend_, no_color_;
    Ptr<ID3D11DepthStencilState> depth_equal_;
    Ptr<ID3D11SamplerState> sampler_;
    Ptr<ID3D11Texture2D> atlas_texture_;
    unsigned atlas_side_ = 0;
    Ptr<ID3D11ShaderResourceView> atlas_;
    Timer timers_[kQueries];
    int timer_ = 0, pictures_ = 0;
    unsigned size_ = 0;
    float gpu_ms_ = 0;
};

}  // namespace anycockpit
