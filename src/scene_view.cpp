#include <scene_view.h>

#include <algorithm>
#include <cmath>

namespace
{
using namespace motor::core::types;

void_t annotate( orbit::theme_in_t theme, orbit::core::history_in_t log,
    orbit::history_scene_in_t scene, std::size_t const selected,
    std::optional< std::size_t > const hovered, ImVec2 const origin, ImVec2 const size )
{
    auto * draw = ImGui::GetWindowDrawList();
    auto const ink = ImGui::GetColorU32( ImGuiCol_Text );
    auto const accent = ImGui::GetColorU32( theme.accent );
    auto const label_height = ImGui::GetTextLineHeight() + 6.f;
    struct box
    {
        ImVec2 low, high;
    };
    motor::vector< box > occupied;
    // Reserve room for the selection and refs before labeling ordinary nodes.
    for( int_t pass = 0; pass < 3; ++pass )
    {
        for( auto const & node : scene.nodes )
        {
            auto const & entry = log.entries[ node.row ];
            bool_t const active = selected == node.row;
            bool_t const highlight = active || hovered == node.row;
            if( pass != ( highlight ? 0 : entry.head || !entry.refs.empty() ? 1 : 2 ) ) continue;
            ImVec2 const p{ origin.x + node.screen.x(), origin.y + node.screen.y() };
            if( p.y < origin.y || p.y > origin.y + size.y || p.x < origin.x ||
                p.x > origin.x + size.x )
                continue;
            if( highlight ) draw->AddCircle( p, node.radius + 5.f, active ? ink : accent, 0, 1.5f );
            if( pass == 2 && node.radius < 4.f ) continue;

            motor::string_t label;
            if( entry.head ) label = "HEAD";
            if( !entry.refs.empty() )
            {
                auto const current =
                    std::ranges::find( entry.refs, true, &orbit::core::commit_ref_t::current );
                auto const & ref = current == entry.refs.end() ? entry.refs.front() : *current;
                if( !label.empty() ) label += "  ";
                if( ref.kind == orbit::core::ref_kind::tag ) label += "tag ";
                label += ref.name;
            }
            bool_t const shorten =
                label.empty() || ImGui::CalcTextSize( label.c_str() ).x > size.x * .50f;
            if( shorten ) label = entry.head ? "HEAD" : entry.id.substr( 0, 7 );
            bool_t const hash = shorten && !entry.head;
            if( hash ) ImGui::PushFont( theme.fonts.code(), 0.f );
            auto const width = ImGui::CalcTextSize( label.c_str() ).x + 14.f;
            auto const gap = node.radius * ( entry.head || active ? 1.7f : 1.f ) + 12.f;
            for( int_t side = 0; side < 2; ++side )
            {
                auto const x = side == 0 ? p.x + gap : p.x - gap - width;
                auto const y = std::floor( p.y - label_height * .5f );
                box const rect{ { x, y }, { x + width, y + label_height } };
                if( x < origin.x + 3.f || rect.high.x > origin.x + size.x - 3.f || y < origin.y ||
                    rect.high.y > origin.y + size.y )
                    continue;
                if( std::ranges::any_of( occupied, [ & ]( box const & other )
                {
                    return rect.low.x < other.high.x + 4.f && rect.high.x > other.low.x - 4.f &&
                           rect.low.y < other.high.y + 3.f && rect.high.y > other.low.y - 3.f;
                } ) )
                    continue;
                if( std::ranges::any_of( scene.nodes, [ & ]( orbit::scene_node_in_t other )
                {
                    auto const cx = origin.x + other.screen.x();
                    auto const cy = origin.y + other.screen.y();
                    return cx + other.radius > rect.low.x && cx - other.radius < rect.high.x &&
                           cy + other.radius > rect.low.y && cy - other.radius < rect.high.y;
                } ) )
                    continue;
                occupied.push_back( rect );
                if( pass < 2 )
                {
                    draw->AddRectFilled(
                        rect.low, rect.high, ImGui::GetColorU32( ImGuiCol_ChildBg, .95f ), 5.f );
                    draw->AddRect( rect.low, rect.high,
                        highlight ? accent : ImGui::GetColorU32( ImGuiCol_Border ), 5.f );
                }
                draw->AddText( { x + 7.f, y + 3.f },
                    pass == 2    ? ImGui::GetColorU32( theme.muted )
                    : entry.head ? accent
                                 : ink,
                    label.c_str() );
                break;
            }
            if( hash ) ImGui::PopFont();
        }
    }
    if( hovered )
    {
        auto const & entry = log.entries[ *hovered ];
        ImGui::SetMouseCursor( ImGuiMouseCursor_Hand );
        if( ImGui::BeginItemTooltip() )
        {
            ImGui::PushTextWrapPos( ImGui::GetFontSize() * 32.f );
            ImGui::Text( "%.1024s", entry.subject.c_str() );
            ImGui::TextColored(
                theme.muted, "%.256s  %s", entry.author.c_str(), entry.date.c_str() );
            for( auto const & ref : entry.refs )
                ImGui::TextColored( theme.accent, "%s", ref.name.c_str() );
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }
}
} // namespace

void_t orbit::scene_view::invalidate( bool_t const reset )
{
    dirty_ = true;
    reset_ = reset_ || reset;
}

void_t orbit::scene_view::focus( orbit::core::graph_layout_in_t layout, std::size_t const row )
{
    camera_.focus( orbit::scene_position( row, layout.lanes[ row ] ) );
}

std::optional< std::size_t > orbit::scene_view::draw( orbit::theme_in_t theme,
    orbit::core::history_in_t log, orbit::core::graph_layout_in_t layout,
    std::size_t const selected, orbit::scene_renderer_in_t render )
{
    std::optional< std::size_t > choice;
    auto const & io = ImGui::GetIO();
    auto const right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 10, 5 } );
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 8, 8 } );
    ImGui::PushStyleColor( ImGuiCol_Button, ImGui::GetStyleColorVec4( ImGuiCol_FrameBg ) );
    if( ImGui::Button( "Focus" ) ) focus( layout, selected );
    ImGui::SetItemTooltip( "Center the camera on the selected commit" );
    ImGui::SameLine();
    if( ImGui::Button( "Reset" ) ) invalidate( true );
    ImGui::SetItemTooltip( "Restore the camera around the selection" );
    ImGui::PopStyleColor();
    ImGui::SameLine();
    auto const hint = ImGui::CalcTextSize( "Drag to orbit" ).x;
    if( ImGui::GetContentRegionAvail().x >= hint + 32.f )
    {
        ImGui::SetCursorPosX( right - hint - 32.f );
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored( theme.muted, "Drag to orbit" );
        ImGui::SameLine();
    }
    ImGui::SetCursorPosX( right - 24.f );
    auto const p = ImGui::GetCursorScreenPos();
    ImGui::Dummy( { 24.f, ImGui::GetFrameHeight() } );
    auto * help = ImGui::GetWindowDrawList();
    auto const color = ImGui::GetColorU32( ImGui::IsItemHovered() ? theme.accent : theme.muted );
    auto const y = p.y + ImGui::GetFrameHeight() * .5f;
    help->AddCircle( { p.x + 12.f, y }, 9.f, color, 24, 1.4f );
    auto const size = ImGui::CalcTextSize( "?" );
    help->AddText( { p.x + 12.f - size.x * .5f, y - size.y * .5f }, color, "?" );
    ImGui::SetItemTooltip(
        "Drag to orbit, right-drag to pan, scroll to zoom.\nClick a commit to select it, "
        "double-click to focus.\nUp and Down move through the history." );
    ImGui::PopStyleVar( 2 );

    auto const available = ImGui::GetContentRegionAvail();
    if( available.x < 2 || available.y < 2 ) return choice;
    auto const origin = ImGui::GetCursorScreenPos();
    bool_t const pressed = ImGui::InvisibleButton( "##scene", available,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
            ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_EnableNav );
    bool_t const hovered = ImGui::IsItemHovered();
    bool_t const active = ImGui::IsItemActive();
    if( reset_ )
    {
        camera_.reset( layout, selected );
        reset_ = false;
    }
    if( hovered )
    {
        ImGui::SetItemKeyOwner( ImGuiKey_MouseWheelY );
        if( io.MouseWheel != 0.f )
        {
            camera_.zoom( io.MouseWheel );
            dirty_ = true;
        }
    }
    if( active && ( io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f ) )
    {
        bool_t const shift = io.KeyShift || ImGui::IsKeyDown( ImGuiKey_LeftShift ) ||
                             ImGui::IsKeyDown( ImGuiKey_RightShift );
        if( ImGui::IsMouseDragging( ImGuiMouseButton_Right ) ||
            ImGui::IsMouseDragging( ImGuiMouseButton_Middle ) ||
            ( shift && ImGui::IsMouseDragging( ImGuiMouseButton_Left ) ) )
        {
            camera_.pan( io.MouseDelta.x, io.MouseDelta.y, available.y );
            dirty_ = true;
        }
        else if( ImGui::IsMouseDragging( ImGuiMouseButton_Left ) )
        {
            camera_.orbit_by( io.MouseDelta.x, io.MouseDelta.y );
            dirty_ = true;
        }
    }
    if( ( hovered || ImGui::IsItemFocused() ) && !io.WantTextInput && !io.KeyCtrl && !io.KeyAlt )
    {
        if( selected && ImGui::IsKeyPressed( ImGuiKey_UpArrow ) ) choice = selected - 1;
        if( selected + 1 < log.entries.size() && ImGui::IsKeyPressed( ImGuiKey_DownArrow ) )
            choice = selected + 1;
        if( choice ) focus( layout, *choice );
    }

    // Only re-upload changed scenes. Supersample small viewports and cap
    // the render target on high-DPI monitors.
    auto const factor = std::min(
        2.f * io.DisplayFramebufferScale.x, 3072.f / std::max( available.x, available.y ) );
    auto const w = ( uint_t( std::ceil( available.x * factor ) ) + 1u ) & ~1u;
    auto const h = ( uint_t( std::ceil( available.y * factor ) ) + 1u ) & ~1u;
    bool_t const light = theme.mode == orbit::theme_mode::light;
    if( camera_.advance( io.DeltaTime ) || dirty_ || light != light_ || selected_ != selected ||
        available.x != size_.x || available.y != size_.y || w != pixels_x_ || h != pixels_y_ )
    {
        scene_.build( log, layout, camera_, available.x, available.y, selected, light );
        if( render ) texture_ = render( scene_.mesh, w, h );
        light_ = light;
        size_ = available;
        pixels_x_ = w;
        pixels_y_ = h;
        selected_ = selected;
        dirty_ = false;
    }

    auto const hit =
        hovered ? scene_.pick( io.MousePos.x - origin.x, io.MousePos.y - origin.y ) : std::nullopt;
    if( hit && ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) ) focus( layout, *hit );
    if( pressed && hit && ImGui::IsMouseReleased( ImGuiMouseButton_Left ) &&
        io.MouseDragMaxDistanceSqr[ ImGuiMouseButton_Left ] <
            io.MouseDragThreshold * io.MouseDragThreshold )
        choice = hit;

    auto * draw = ImGui::GetWindowDrawList();
    ImVec2 const end{ origin.x + available.x, origin.y + available.y };
    draw->PushClipRect( origin, end, true );
    if( texture_ ) draw->AddImage( *texture_, origin, end );
    annotate( theme, log, scene_, choice.value_or( selected ), hit, origin, available );
    draw->PopClipRect();
    return choice;
}
