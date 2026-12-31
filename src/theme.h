#pragma once

#include <typography.h>

#include <motor/base/macros/typedef.h>
#include <imgui.h>

namespace orbit
{
using namespace motor::core::types;

// ImGui owns the standard widget colors. The workspace shares these extra
// roles across its panels so that Git states keep the same meaning everywhere.
struct theme
{
    static constexpr float_t typography_button_width = 44.f;
    orbit::typography_t fonts;
    orbit::theme_mode mode = orbit::theme_mode::dark;
    ImVec4 accent;
    ImVec4 muted;
    ImVec4 warning;
    ImVec4 info;
    ImVec4 negative;
    ImVec4 staged_header;
    ImVec4 worktree_header;
    ImVec4 diff_added;
    ImVec4 diff_removed;
    ImVec4 transcript;
    ImVec4 primary;
    ImVec4 primary_hovered;
    ImVec4 secondary;
    ImVec4 secondary_hovered;
    ImVec4 on_action;

    void_t apply( orbit::theme_mode const preset );
    orbit::typography_mode draw_typography( bool_t const saved ) const;
    void_t push_action( bool_t const use_secondary = false ) const;
    static void_t pop_action();
};
motor_typedef( theme );
} // namespace orbit
