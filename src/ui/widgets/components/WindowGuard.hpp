#pragma once

#include <imgui.h>

// RAII guard for ImGui windows. Usage:
//   WindowGuard g("Title", &open_); if (!g.visible()) return;
class WindowGuard {
public:
    WindowGuard(const char* title, bool* p_open = nullptr, ImGuiWindowFlags flags = 0)
        : visible_(ImGui::Begin(title, p_open, flags)) {}

    ~WindowGuard() { ImGui::End(); }

    bool visible() const { return visible_; }

private:
    bool visible_;
};
