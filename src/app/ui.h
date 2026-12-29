// A small dark user interface for the desktop: every paint lists the widgets anew, so nothing has to be kept in step.
// Drawn by the processor, so that it takes nothing from the game on the graphics card.
#pragma once

#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/math.h"

namespace anycockpit {

std::wstring wide(const std::string& utf8);
std::string narrow(const std::wstring& text);  // UTF-8

class Ui {
public:
    using Action = std::function<void()>;
    using Slide = std::function<void(float value, bool first)>;  // `first`: a new movement begins
    enum class Font { Body, Strong, Title, Small, Icon };
    enum class Align { Left, Center, Right };
    struct Rect { float x, y, w, h; };
    struct Option { std::string text; Action action; bool chosen = false; std::optional<Vec3> color = std::nullopt; };

    struct View { float x = 0, y = 0, zoom = 1; };  // the place of the content that is at the left upper corner of an area

    explicit Ui(HWND window);

    std::function<void(Ui&)> content;  // draws one frame
    Vec3 accent{1, 0.6f, 0.2f};

    // Handles input and painting; false: the message is not for it.
    bool handle(UINT message, WPARAM wp, LPARAM lp);
    void changed() { InvalidateRect(window_, nullptr, FALSE); }
    bool dragging() const { return !dragged_.empty(); }

    // ---- widgets, only from `content`. An empty action: shown, but cannot be used. Ids are unique in the window.
    void card(Rect r, const std::string& title);
    void text(Rect r, const std::string& s, Font font = Font::Body, std::optional<Vec3> color = std::nullopt, Align align = Align::Left, bool wrap = false);
    void dot(float x, float y, Vec3 color);
    float button_width(const std::string& s) { return width(s, Font::Strong) + 28; }
    void button(const std::string& id, Rect r, const std::string& s, Action action, bool primary = false, Font font = Font::Strong);
    void toggle(const std::string& id, Rect r, const std::string& s, bool on, Action action);
    void slider(const std::string& id, Rect r, float value, float high, Slide slide);
    void choice(const std::string& id, Rect r, const std::string& shown, std::vector<Option> options, std::optional<Vec3> color = std::nullopt);

    // One line of text, `most` characters long. `first`: he begins to type.
    void field(const std::string& id, Rect r, const std::string& text, size_t most, std::function<void(const std::string&, bool first)> typed);
    // Something on a drawing that can be chosen.
    void box(const std::string& id, Rect r, float radius, Vec3 color, Vec3 edge, Action action);
    // Unseen, under what is drawn after it.
    void ground(Rect r, Action action) { add({"ground", r, 0, std::move(action), nullptr}); }
    // The widget that was drawn last can also be carried away with the mouse, which is then at x, y of the window.
    enum class Carry { Move, Drop, Cancel };
    void carried(std::function<void(Carry, float x, float y)> carry) { if (added_) items_.back().carry = std::move(carry); }
    void shade(Rect r, float radius, Vec3 color, float alpha) { fill(r, radius, color, alpha); }
    void outline_of(Rect r, float radius) { outline(r, radius, accent); }  // it is chosen
    void graph(Rect r, const std::function<float(float)>& y);  // both 0..1

    // What is drawn until end_area() is seen only inside of `r`, moved by `view`. A drawing is moved with the mouse and zoomed with its
    // wheel; other areas only scroll, over `height`.
    void begin_area(Rect r, View& view, bool drawing);
    void end_area(float height = 0);
    D2D1_SIZE_F size() const { return target_->GetSize(); }  // of the window

    std::function<bool(UINT message, WPARAM wp, LPARAM lp)> keys;  // gets the keyboard before anyone else, until a mouse button is pressed

    // Keys that no widget wants: Delete, Ctrl+Z.
    std::function<bool(WPARAM key, bool ctrl)> shortcut;

    // What `draw` draws as a picture of this size at 96 dpi, PNG. Not from `content`.
    bool picture(const std::filesystem::path& file, int width, int height, const std::function<void()>& draw);

    // A question or a text over everything else, until one of the buttons is pressed. Esc closes it and does nothing.
    void ask(const std::string& title, const std::string& s, std::vector<Option> buttons);

    static constexpr Vec3 kText{0.90f, 0.92f, 0.94f}, kDim{0.58f, 0.63f, 0.69f}, kGood{0.30f, 0.79f, 0.55f}, kWarn{0.96f, 0.66f, 0.26f};

private:
    struct Item {
        std::string id;
        Rect r;
        int layer;
        Action action;
        Slide slide;
        float value = 0, high = 1;
        std::optional<std::string> text = std::nullopt;  // of a field
        size_t most = 0;
        std::function<void(const std::string&, bool)> typed = nullptr;
        std::function<void(Carry, float, float)> carry = nullptr;
    };
    struct Area { Rect r; View* view; bool drawing; float height; };
    struct Dialog { std::string title, text; std::vector<Option> buttons; };

    void paint();
    void popup();
    void dialog();
    void fill(Rect r, float radius, Vec3 color, float alpha = 1);
    void outline(Rect r, float radius, Vec3 color, float alpha = 1);
    float width(const std::string& s, Font font);
    float height(const std::string& s, float width);
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout(const std::string& s, Font font, float w, float h);
    bool usable(const Item& i) const { return i.action || i.slide || i.typed; }
    Rect on_screen(Rect r) const;
    void type_into(const Item& field);
    void type(const std::wstring& text);  // at the caret
    void typed();                         // tells it
    bool edit(WPARAM key);
    bool wheel(float x, float y, float steps);
    void add(Item item);
    bool hot(const std::string& id) const { return hovered_ == id; }
    void focus_ring(const std::string& id, Rect r, float radius);
    const Item* at(float x, float y) const;
    const Item* find(const std::string& id) const;
    void slide_to(float x);
    void move_focus(int by);
    bool key(WPARAM key);
    void close_popup();

    HWND window_;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    std::map<Font, Microsoft::WRL::ComPtr<IDWriteTextFormat>> fonts_;

    std::vector<Item> items_;  // of the last paint, the topmost last
    int layer_ = 0, top_ = 0;
    std::string hovered_, pressed_, dragged_, focused_;
    bool keyboard_ = false, tracking_ = false;

    std::vector<Area> areas_;  // of the last paint
    bool in_area_ = false;
    std::optional<Area> moved_;  // the mouse went down on this drawing
    View moved_from_;
    float down_x_ = 0, down_y_ = 0;
    bool moving_ = false;

    std::function<void(Carry, float, float)> carry_;  // the mouse went down on something with this
    bool added_ = false;  // the last widget can be reached

    std::string typing_;  // the field
    std::wstring line_;   // what is in it
    size_t caret_ = 0;
    bool first_ = true;

    std::string open_;  // the choice whose options are shown
    std::vector<Option> options_;
    Rect anchor_{};
    int first_option_ = 0;
    std::optional<Dialog> dialog_;
};

}  // namespace anycockpit
