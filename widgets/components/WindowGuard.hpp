#pragma once

#include <imgui.h>

namespace ImGuiHelpers {

// RAII guard for ImGui windows. Usage:
// ImGuiHelpers::WindowGuard g("Title", &isOpen); if (!g.visible()) return;
class WindowGuard {
public:
    WindowGuard(const char* title, bool* p_open = nullptr, ImGuiWindowFlags flags = 0)
        : m_visible(ImGui::Begin(title, p_open, flags)) {}

    ~WindowGuard() { ImGui::End(); }

    bool visible() const { return m_visible; }

private:
    bool m_visible;
};

} // namespace ImGuiHelpers
