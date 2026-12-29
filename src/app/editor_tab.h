// The tab "Editor" of the window: the cockpit laid out flat, and what can be set on the control that is chosen there. For what is
// awkward to do in the headset; where things stand exactly is arranged there.
#pragma once

#include <functional>
#include <string>

#include "app/engine.h"
#include "app/ui.h"

namespace anycockpit {

class EditorTab {
public:
    // `send` carries a command to the engine.
    EditorTab(std::function<void(Engine::Command)> send, const std::vector<Material>& materials) : send_(std::move(send)), materials_(materials) {}

    void draw(Ui& ui, Ui::Rect where, const Status& now);

private:
    using Control = Sheet::Control;
    void draw_cockpit(Ui& ui, Ui::Rect r, const Sheet& sheet);
    void draw_control(Ui& ui, const Control& c, const Sheet& sheet);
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
    Ui::View cockpit_, properties_;
    float width_ = 0, height_ = 0;  // of the drawing, when it was fitted
    std::string file_;       // that is shown
    std::string selected_;   // control
    std::string told_;       // the one that the engine named last
    std::string opened_;     // channel and condition of the binding that is being changed
    std::string axis_;       // whose response is shown
    bool fitted_ = false, listening_ = false;
};

}  // namespace anycockpit
