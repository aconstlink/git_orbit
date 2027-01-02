#pragma once

#include <motor/base/types.hpp>
#include <imgui.h>

#include <algorithm>

namespace orbit
{
using namespace motor::core::types;

// The pinned ImGui moves its backdrop command to the front at Render() and
// assumes it has six indices. Fractional DPI can produce an antialiased mesh
// instead. Keep the native modal behavior, but append ordinary quads around
// the dialog in index order for Motor's sequential renderer.
inline bool_t begin_modal( char_cptr_t const title, ImGuiWindowFlags const flags )
{
    auto const color = ImGui::GetColorU32( ImGuiCol_ModalWindowDimBg );
    ImGui::PushStyleColor( ImGuiCol_ModalWindowDimBg, IM_COL32( 0, 0, 0, 0 ) );
    bool_t const visible = ImGui::BeginPopupModal( title, nullptr, flags );
    ImGui::PopStyleColor();
    if( !visible || ( color & IM_COL32_A_MASK ) == 0 ) return visible;

    auto const * viewport = ImGui::GetMainViewport();
    auto const lo = viewport->Pos;
    ImVec2 const hi{ lo.x + viewport->Size.x, lo.y + viewport->Size.y };
    auto const pos = ImGui::GetWindowPos();
    auto const size = ImGui::GetWindowSize();
    auto const left = std::clamp( pos.x, lo.x, hi.x );
    auto const top = std::clamp( pos.y, lo.y, hi.y );
    auto const right = std::clamp( pos.x + size.x, lo.x, hi.x );
    auto const bottom = std::clamp( pos.y + size.y, lo.y, hi.y );

    auto * draw = ImGui::GetWindowDrawList();
    auto const shade = [ draw, color ]( ImVec2 const a, ImVec2 const b )
    {
        if( a.x < b.x && a.y < b.y )
            draw->AddRectFilledMultiColor( a, b, color, color, color, color );
    };
    draw->PushClipRectFullScreen();
    shade( lo, { hi.x, top } );
    shade( { lo.x, top }, { left, bottom } );
    shade( { right, top }, { hi.x, bottom } );
    shade( { lo.x, bottom }, hi );
    draw->PopClipRect();
    return true;
}
} // namespace orbit
