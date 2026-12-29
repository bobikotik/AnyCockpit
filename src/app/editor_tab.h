// The tab "Editor" of the window: the cockpit laid out flat, and what can be set on the control that is chosen there. For what is
// awkward to do in the headset; where things stand exactly is arranged there.
#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "app/engine.h"
#include "app/ui.h"
#include "editor/drop.h"

namespace anycockpit {

class EditorTab {
public:
    // `send` carries a command to the engine.
    EditorTab(std::function<void(Engine::Command)> send, const std::vector<Material>& materials) : send_(std::move(send)), materials_(materials) {}

    void draw(Ui& ui, Ui::Rect where, const Status& now);
    // The whole cockpit with all bindings, to be printed or kept at hand. False: it could not be saved.
    bool save_picture(Ui& ui, const std::filesystem::path& file, const std::string& title);
    bool has_picture() const { return sheet_ && !sheet_->controls.empty(); }

private:
    using Control = Sheet::Control;
    void draw_cockpit(Ui& ui, Ui::Rect r, const Sheet& sheet);
    void draw_control(Ui& ui, const Control& c, const Sheet& sheet);
    void draw_carried(Ui& ui, Ui::Rect r, const Sheet& sheet);
    void draw_catalogue(Ui& ui, Ui::Rect r, const Sheet& sheet);
    void carry(Ui& ui, const Model& model, const std::string& id, const std::string& name);  // the widget that was drawn last
    void choose(const std::string& control);  // "": none, then the catalogue is shown
    void erase(Ui& ui, const Control& c);
    void keep_view(const Status& now);  // when the cockpit is laid out anew
    void fit(Ui::Rect r, const Sheet& sheet);
    void draw_properties(Ui& ui, Ui::Rect r, const Sheet& sheet);

    // Each draws from `y` on and returns where the next one begins.
    float names(Ui& ui, const Control& c, float w, float y);
    float settings(Ui& ui, const Control& c, float w, float y);
    float response(Ui& ui, const Control& c, float w, float y);
    float bindings(Ui& ui, const Control& c, const Sheet& sheet, float w, float y);
    float binding(Ui& ui, const Sheet::Line& line, const Sheet::Bound* bound, const Sheet& sheet, float w, float y);
    void listen(Ui& ui, const std::string& channel, const std::string& when);  // for the key to bind
    void bind(const std::string& channel, const std::string& when, const std::string& target);

    std::function<void(Engine::Command)> send_;
    const std::vector<Material>& materials_;
    Ui::View cockpit_, properties_, catalogue_;
    Ui::View fit_;  // as fit() has made it
    std::shared_ptr<const Sheet> sheet_;  // that was drawn last
    struct Carried { Model model; std::string id, name; float x, y; };
    std::optional<Carried> carried_;  // with the mouse
    Ui::Rect drawing_{};
    float width_ = 0, height_ = 0;  // of the drawing, when it was fitted
    std::string file_;       // that is shown
    std::string selected_;   // control
    std::string told_;       // the one that the engine named last
    std::string opened_;     // channel and condition of the binding that is being changed
    std::string axis_;       // whose response is shown
    bool fitted_ = false, listening_ = false;
};

}  // namespace anycockpit
