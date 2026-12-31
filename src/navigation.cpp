#include <workspace.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace
{
using namespace motor::core::types;

struct navigation_entry
{
    orbit::local_view view;
    char_cptr_t label;
    char_cptr_t hint;
    ImGuiKey key;
};

constexpr navigation_entry views[] = {
    { orbit::local_view::repositories, "Repositories", "Ctrl+0", ImGuiKey_0 },
    { orbit::local_view::changes, "Changes", "Ctrl+1", ImGuiKey_1 },
    { orbit::local_view::history, "History", "Ctrl+2", ImGuiKey_2 },
    { orbit::local_view::files, "Files", "Ctrl+3", ImGuiKey_3 } };

// Simple geometry keeps both icons independent of the current font.
void_t draw_theme_icon( ImVec2 const center, bool_t const sun )
{
    auto * draw = ImGui::GetWindowDrawList();
    auto const color = ImGui::GetColorU32( ImGuiCol_Text );
    if( sun )
    {
        draw->AddCircle( center, 3.5f, color, 16, 1.5f );
        for( int_t i = 0; i < 8; ++i )
        {
            float_t const a = i * 0.78539816f;
            float_t const x = std::cos( a );
            float_t const y = std::sin( a );
            draw->AddLine( { center.x + 5.5f * x, center.y + 5.5f * y },
                { center.x + 7.5f * x, center.y + 7.5f * y }, color, 1.5f );
        }
        return;
    }

    // Follow the outer arc clockwise and return along the crescent's inner edge.
    draw->PathArcTo( center, 7.f, 0.35f, 4.36f, 20 );
    draw->PathArcTo( { center.x + 3.f, center.y - 3.f }, 6.5f, 3.65f, 1.08f, 16 );
    draw->PathFillConcave( color );
}

constexpr float_t theme_button_width = 80.f;
constexpr float_t theme_switch_width = theme_button_width * 2.f + 8.f;

bool_t draw_theme_switch( orbit::theme_in_t theme, bool_t const saved )
{
    auto const pos = ImGui::GetCursorScreenPos();
    float_t const height = ImGui::GetFrameHeight();
    ImGui::GetWindowDrawList()->AddRectFilled( pos, { pos.x + theme_switch_width, pos.y + height },
        ImGui::GetColorU32( ImGuiCol_FrameBg ), 9.f );
    ImGui::BeginGroup();
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 8, 4 } );
    ImGui::PushStyleVar( ImGuiStyleVar_ButtonTextAlign, { 0.9f, 0.5f } );
    bool_t changed = false;
    for( auto const mode : { orbit::theme_mode::light, orbit::theme_mode::dark } )
    {
        bool_t const active = mode == theme.mode;
        bool_t const light = mode == orbit::theme_mode::light;
        float_t const offset = light ? 3.f : theme_button_width + 5.f;
        ImGui::SetCursorScreenPos( { pos.x + offset, pos.y + 3.f } );
        if( active )
            theme.push_action();
        else
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );

        if( ImGui::Button( light ? "Light" : "Dark", { theme_button_width, height - 6.f } ) &&
            !active )
            changed = true;
        auto const start = ImGui::GetItemRectMin();
        draw_theme_icon( { start.x + 15.f, pos.y + height * 0.5f }, light );
        if( active )
            orbit::theme::pop_action();
        else
            ImGui::PopStyleColor();
    }
    ImGui::PopStyleVar( 2 );
    ImGui::EndGroup();
    if( ImGui::IsItemHovered() )
        ImGui::SetTooltip(
            saved ? "Switch theme" : "Theme changed for this session. Could not save preference." );
    return changed;
}

// The navigation glyphs use logical coordinates like the toolbar and the diff toggle.
void_t draw_view_icon( orbit::local_view const view, ImVec2 const center, ImU32 const color )
{
    auto * draw = ImGui::GetWindowDrawList();
    auto const point = [ center ]( float_t const x, float_t const y )
    {
        return ImVec2( center.x + x, center.y + y );
    };
    constexpr float_t stroke = 1.8f;
    switch( view )
    {
    case orbit::local_view::repositories:
        // Bound notebook with a ribbon bookmark.
        draw->AddRect( point( -8, -10 ), point( 8, 10 ), color, 2.f, stroke );
        draw->AddLine( point( -8, 5 ), point( 8, 5 ), color, stroke );
        draw->AddLine( point( -4, -10 ), point( -4, 5 ), color, stroke );
        draw->PathLineTo( point( 0, 5 ) );
        draw->PathLineTo( point( 0, 11 ) );
        draw->PathLineTo( point( 2, 9 ) );
        draw->PathLineTo( point( 4, 11 ) );
        draw->PathLineTo( point( 4, 5 ) );
        draw->PathStroke( color, stroke );
        break;
    case orbit::local_view::changes:
        draw->AddRect( point( -8, -10 ), point( 8, 10 ), color, 3.f, stroke );
        draw->AddLine( point( -4, -4 ), point( 4, -4 ), color, stroke );
        draw->AddLine( point( 0, -8 ), point( 0, 0 ), color, stroke );
        draw->AddLine( point( -4, 5 ), point( 4, 5 ), color, stroke );
        break;
    case orbit::local_view::history:
        draw->PathArcTo( center, 9.5f, -2.94f, 2.45f, 32 );
        draw->PathStroke( color, stroke );
        draw->PathLineTo( point( -10, -8 ) );
        draw->PathLineTo( point( -10, -1 ) );
        draw->PathLineTo( point( -3, -1 ) );
        draw->PathStroke( color, stroke );
        draw->PathLineTo( point( 0, -5 ) );
        draw->PathLineTo( center );
        draw->PathLineTo( point( 4, 3 ) );
        draw->PathStroke( color, stroke );
        break;
    case orbit::local_view::files:
        draw->PathLineTo( point( -10, 8 ) );
        draw->PathLineTo( point( -10, -8 ) );
        draw->PathLineTo( point( -3, -8 ) );
        draw->PathLineTo( point( 0, -5 ) );
        draw->PathLineTo( point( 10, -5 ) );
        draw->PathLineTo( point( 10, 8 ) );
        draw->PathStroke( color, stroke, ImDrawFlags_Closed );
        draw->AddLine( point( -10, -1 ), point( 10, -1 ), color, stroke );
        break;
    }
}

// Orbital mark in the application toolbar.
void_t draw_planet( ImVec2 const center, float_t const r )
{
    auto * draw = ImGui::GetWindowDrawList();
    float_t const tilt = -0.38f;

    auto const point = [ & ]( float_t const a )
    {
        float_t const x = 1.86f * r * std::cos( a );
        float_t const y = 0.46f * r * std::sin( a );
        return ImVec2( center.x + x * std::cos( tilt ) - y * std::sin( tilt ),
            center.y + x * std::sin( tilt ) + y * std::cos( tilt ) );
    };

    auto const ring = [ & ]( float_t const start, ImU32 const color )
    {
        for( int_t i = 0; i <= 48; ++i )
        {
            draw->PathLineTo( point( start + 3.141593f * i / 48 ) );
        }

        draw->PathStroke( color, std::max( 1.5f, r / 28.0f ) );
    };

    ring( 3.141593f, IM_COL32( 97, 158, 181, 255 ) );
    draw->AddCircleFilled( center, r, IM_COL32( 65, 78, 157, 255 ), 64 );
    for( int_t i = 1; i <= 24; ++i )
    {
        float_t const f = i / 24.f;
        draw->AddCircleFilled( { center.x - r * f * 0.41f, center.y - r * f * 0.50f },
            r * ( 1.f - 0.65f * f ), IM_COL32( 65 + i * 2, 78 + i * 6, 157 + i * 2, 255 ), 64 );
    }

    ring( 0, IM_COL32( 160, 239, 222, 255 ) );
    draw->AddCircleFilled(
        point( 2.42f ), std::max( 2.f, 0.074f * r ), IM_COL32( 255, 209, 127, 255 ) );
}

bool_t icon_button( char_cptr_t const id )
{
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
    bool_t const clicked = ImGui::Button( id, { 34, 34 } );
    ImGui::PopStyleColor();
    return clicked;
}

// The pinned Motor backend reports Ctrl as a physical key only. It also
// reverses letter and digit key codes, but emits the original character.
// Consume only the matching shortcut so it cannot enter a draft or filter.
bool_t ctrl_shortcut( ImGuiKey const key )
{
    bool_t const blocked = ImGui::IsPopupOpen( nullptr, ImGuiPopupFlags_AnyPopup );
    if( !blocked && ImGui::Shortcut( ImGuiMod_Ctrl | key, ImGuiInputFlags_RouteGlobal ) )
        return true;

    auto & io = ImGui::GetIO();
    if( io.KeyMods != ImGuiMod_None ||
        !( ImGui::IsKeyDown( ImGuiKey_LeftCtrl ) || ImGui::IsKeyDown( ImGuiKey_RightCtrl ) ) ||
        ImGui::IsKeyDown( ImGuiKey_LeftAlt ) || ImGui::IsKeyDown( ImGuiKey_RightAlt ) ||
        ImGui::IsKeyDown( ImGuiKey_LeftShift ) || ImGui::IsKeyDown( ImGuiKey_RightShift ) )
        return false;

    auto const character =
        ImWchar( key >= ImGuiKey_A ? 'a' + ( key - ImGuiKey_A ) : '0' + ( key - ImGuiKey_0 ) );
    auto & input = io.InputQueueCharacters;
    auto const match = std::find( input.begin(), input.end(), character );
    if( match == input.end() ) return false;
    input.erase( match );
    return !blocked;
}

bool_t sidebar_toggle( orbit::theme_in_t theme, bool_t const collapsed, bool_t const saved )
{
    bool_t const shortcut = ctrl_shortcut( ImGuiKey_B );
    bool_t const clicked = icon_button( "##sidebar" ) || shortcut;
    ImGui::SetItemTooltip( "%s navigation   Ctrl+B%s", collapsed ? "Expand" : "Collapse",
        saved ? "" : "\nCould not save this preference." );
    auto const p = ImGui::GetItemRectMin();
    auto * draw = ImGui::GetWindowDrawList();
    auto const color = ImGui::GetColorU32( theme.muted );
    draw->AddRect( { p.x + 8, p.y + 9 }, { p.x + 26, p.y + 25 }, color, 3.f, 1.5f );
    draw->AddLine( { p.x + 14, p.y + 9 }, { p.x + 14, p.y + 25 }, color, 1.5f );
    float_t const dx = collapsed ? 1.5f : -1.5f;
    draw->PathLineTo( { p.x + 20 - dx, p.y + 14 } );
    draw->PathLineTo( { p.x + 20 + dx, p.y + 17 } );
    draw->PathLineTo( { p.x + 20 - dx, p.y + 20 } );
    draw->PathStroke( color, 1.5f );
    return clicked;
}

void_t draw_sources( bool_t & github, float_t const available, orbit::github_panel_t & panel )
{
    auto const button = [ & ]( char_cptr_t const label, bool_t const remote )
    {
        bool_t const active = github == remote;
        ImGui::PushStyleColor( ImGuiCol_Button,
            active ? ImGui::GetStyleColorVec4( ImGuiCol_Header ) : ImVec4( 0, 0, 0, 0 ) );
        if( ImGui::Button( label, { std::min( 88.f, available * 0.5f ), 34 } ) && !active )
        {
            panel.clear_input();
            github = remote;
        }
        ImGui::PopStyleColor();
    };
    button( "Local", false );
    ImGui::SameLine( 0, 4.f );
    button( "GitHub", true );
}

// Reserve the right edge for the active branch. A long ref must not crowd out the checkout switch.
float_t draw_branch( orbit::theme_in_t theme, orbit::core::repository_in_t repo,
    float_t const right, float_t const available )
{
    // Leave room for the checkout name and the quick switch before showing the branch.
    float_t const limit = std::min( available * 0.38f, available - 190.f );
    if( repo.branch.empty() || limit < 88.f ) return 0.f;
    constexpr float_t label_offset = 35.f;
    float_t const name_width = ImGui::CalcTextSize( repo.branch.c_str() ).x;
    float_t const width = std::min( name_width + label_offset, limit );
    ImGui::SetCursorPos( { right - width, 9.f } );
    ImGui::Dummy( { width, 34.f } );
    ImGui::SetItemTooltip(
        "%s\n%s", repo.detached ? "Detached HEAD" : "Current branch", repo.branch.c_str() );
    auto const p = ImGui::GetItemRectMin();
    auto * draw = ImGui::GetWindowDrawList();
    auto const color = ImGui::GetColorU32( repo.detached ? theme.warning : theme.muted );
    float_t const x = p.x + 5;
    float_t const y = p.y + 17;
    draw->AddCircle( { x, y - 7 }, 2.4f, color, 12, 1.7f );
    draw->AddCircle( { x, y + 7 }, 2.4f, color, 12, 1.7f );
    draw->AddCircle( { x + 11, y - 7 }, 2.4f, color, 12, 1.7f );
    draw->AddLine( { x, y - 5 }, { x, y + 5 }, color, 1.7f );
    draw->AddBezierCubic(
        { x + 11, y - 5 }, { x + 11, y + 3 }, { x, y - 1 }, { x, y + 5 }, color, 1.7f );
    auto const label = orbit::fit_name( repo.branch, width - label_offset );
    draw->AddText( { p.x + label_offset, y - ImGui::GetFontSize() * .5f },
        repo.detached ? color : ImGui::GetColorU32( ImGuiCol_Text ), label.c_str() );
    return width + 18.f;
}

bool_t open_actions( float_t const x )
{
    ImGui::SetCursorPos( { x, 9 } );
    bool_t const clicked = icon_button( "##actions" );
    ImGui::SetItemTooltip( "Repository actions" );
    auto * draw = ImGui::GetWindowDrawList();
    auto const p = ImGui::GetItemRectMin();
    draw->AddLine(
        { p.x - 12, p.y + 4 }, { p.x - 12, p.y + 30 }, ImGui::GetColorU32( ImGuiCol_Border ) );
    for( float_t const offset : { 10.f, 17.f, 24.f } )
        draw->AddCircleFilled(
            { p.x + offset, p.y + 17 }, 2.f, ImGui::GetColorU32( ImGuiCol_Text ) );
    if( clicked ) ImGui::OpenPopup( "Repository actions" );
    ImGui::SetNextWindowPos( { p.x + 34, p.y + 38 }, ImGuiCond_Always, { 1.f, 0.f } );
    return ImGui::BeginPopup( "Repository actions" );
}

void_t draw_terminal( ImVec2 const center, ImU32 const color )
{
    auto * draw = ImGui::GetWindowDrawList();
    float_t const x = center.x, y = center.y;
    draw->AddRect( { x - 10, y - 8 }, { x + 10, y + 8 }, color, 2.f, 1.7f );
    draw->AddLine( { x - 10, y - 4 }, { x + 10, y - 4 }, color, 1.5f );
    draw->PathLineTo( { x - 6, y - 1 } );
    draw->PathLineTo( { x - 3, y + 2 } );
    draw->PathLineTo( { x - 6, y + 5 } );
    draw->PathStroke( color, 1.5f );
    draw->AddLine( { x, y + 4 }, { x + 5, y + 4 }, color, 1.5f );
}

void_t draw_gear( ImVec2 const center, ImU32 const color )
{
    auto * draw = ImGui::GetWindowDrawList();
    for( int_t i = 0; i < 32; ++i )
    {
        float_t const a = ( i - 0.5f ) * 0.19634954f;
        float_t const r = i % 4 < 2 ? 10.f : 7.5f;
        draw->PathLineTo( { center.x + std::cos( a ) * r, center.y + std::sin( a ) * r } );
    }
    draw->PathStroke( color, 1.6f, ImDrawFlags_Closed );
    draw->AddCircle( center, 3.2f, color, 16, 1.6f );
}

bool_t sidebar_button( orbit::theme_in_t theme, char_cptr_t const label, bool_t const selected,
    float_t const height, auto const & icon, char_cptr_t const hint = nullptr )
{
    float_t const width = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleColor( ImGuiCol_Button,
        selected ? ImGui::GetStyleColorVec4( ImGuiCol_Header ) : ImVec4( 0, 0, 0, 0 ) );
    ImGui::PushStyleColor(
        ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4( ImGuiCol_HeaderHovered ) );
    ImGui::PushID( label );
    bool_t const clicked = ImGui::Button( "##entry", { width, height } );
    ImGui::PopID();
    ImGui::PopStyleColor( 2 );

    auto const p = ImGui::GetItemRectMin();
    float_t const y = p.y + height * 0.5f;
    bool_t const expanded = width > 100.f;
    icon( { p.x + ( expanded ? 22.f : width * 0.5f ), y },
        ImGui::GetColorU32( selected ? theme.accent : theme.muted ) );
    if( expanded )
    {
        auto * draw = ImGui::GetWindowDrawList();
        if( selected ) ImGui::PushFont( theme.fonts.strong(), 0.f );
        draw->AddText( { p.x + 46, y - ImGui::GetFontSize() * 0.5f },
            selected ? ImGui::GetColorU32( theme.accent ) : ImGui::GetColorU32( ImGuiCol_Text ),
            label );
        if( selected ) ImGui::PopFont();
        if( hint )
        {
            ImGui::PushFont( theme.fonts.body(), 14.f );
            float_t const x = p.x + width - 9 - ImGui::CalcTextSize( hint ).x;
            draw->AddText( { x, y - 7 }, ImGui::GetColorU32( theme.muted ), hint );
            ImGui::PopFont();
        }
    }
    return clicked;
}
} // namespace

void_t orbit::workspace::choose_view( orbit::local_view const view )
{
    navigate( view );
    // An explicit choice also wins while the status read is in flight.
    keep_changes_open_ =
        view == orbit::local_view::changes && ( !changes_.loaded() || changes_.can_skip() );
    if( ImGui::GetIO().DisplaySize.x < overlay_threshold ) expand_narrow_ = false;
}

float_t orbit::workspace::draw_header( float_t const width )
{
    // Resolve shortcuts before a focused input in the workspace can consume them.
    if( ctrl_shortcut( ImGuiKey_L ) )
    {
        console_->focus();
        if( width < overlay_threshold ) expand_narrow_ = false;
    }
    for( auto const & entry : views )
    {
        if( ctrl_shortcut( entry.key ) && !busy() &&
            ( entry.view == orbit::local_view::repositories || !checkout_.empty() ) )
            choose_view( entry.view );
    }

    bool_t const narrow = width < 800.f;
    if( !narrow ) expand_narrow_ = false;
    bool_t collapsed = narrow ? !expand_narrow_ : collapsed_;
    if( ImGui::BeginChild( "Header", { 0, header_height }, ImGuiChildFlags_None,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) )
    {
        auto const p = ImGui::GetWindowPos();
        auto * draw = ImGui::GetWindowDrawList();
        auto const line = ImGui::GetColorU32( ImGuiCol_Border );
        draw->AddLine(
            { p.x, p.y + header_height - 1 }, { p.x + width, p.y + header_height - 1 }, line );

        bool_t const show_title = width >= 530.f;
        float_t brand = 94.f;
        float_t const planet_x = narrow ? 28.f : 39.f;
        draw_planet( { p.x + planet_x, p.y + 26 }, 11.f );
        if( show_title )
        {
            ImGui::PushFont( theme_.fonts.strong(), narrow ? 23.f : 25.f );
            float_t const title_x = planet_x + 28.f;
            auto const title = ImGui::CalcTextSize( "gitOrbit" );
            // Classic and fallback fonts can be wider than the default UI font.
            brand = std::max( sidebar_width, title_x + title.x + 52.f );
            draw->AddText( { p.x + title_x, p.y + ( header_height - title.y ) * .5f },
                ImGui::GetColorU32( ImGuiCol_Text ), "gitOrbit" );
            ImGui::PopFont();
        }
        draw->AddLine( { p.x + brand, p.y + 13 }, { p.x + brand, p.y + 39 }, line );
        ImGui::SetCursorPos( { brand - 42, 9 } );
        if( sidebar_toggle( theme_, collapsed, navigation_saved_ ) )
        {
            collapsed = !collapsed;
            if( narrow )
                expand_narrow_ = !collapsed;
            else
            {
                collapsed_ = collapsed;
                navigation_saved_ = orbit::save_navigation_collapsed( collapsed );
            }
        }

        float_t const left = brand + ( narrow ? 10.f : 14.f );
        if( view_ == orbit::local_view::repositories )
        {
            ImGui::SetCursorPos( { left, 9 } );
            draw_sources( show_github_, width - left - 12.f, *github_ );
        }
        else if( !checkout_.empty() )
        {
            float_t const right = width - ( narrow ? 76.f : 94.f );
            float_t const available = right - left;
            ImGui::PushFont( theme_.fonts.body(), narrow ? 16.f : 20.f );
            float_t const branch = draw_branch( theme_, *checkout_.current(), right, available );
            ImGui::BeginDisabled( busy() || console_->busy() );
            ImGui::SetCursorPos( { left, 9 } );
            auto action = checkout_.draw( theme_, std::max( 80.f, available - branch ) );
            ImGui::PopFont();
            if( open_actions( width - ( narrow ? 46.f : 50.f ) ) )
            {
                if( branch == 0.f && !checkout_.current()->branch.empty() )
                {
                    ImGui::PushTextWrapPos(
                        ImGui::GetCursorPosX() + std::min( 250.f, width - 58.f ) );
                    ImGui::TextColored( theme_.muted, "%s", checkout_.current()->branch.c_str() );
                    ImGui::PopTextWrapPos();
                    ImGui::Separator();
                }
                if( visible_view() == orbit::local_view::changes && !push_.active() )
                {
                    changes_.draw_options( pretty_diff_ );
                    ImGui::Separator();
                }
                action = checkout_.actions_menu();
                ImGui::Separator();
                if( ImGui::MenuItem( "GitHub repositories" ) )
                {
                    navigate( orbit::local_view::repositories );
                    show_github_ = true;
                }
                ImGui::EndPopup();
            }
            ImGui::EndDisabled();
            if( action == orbit::checkout_switcher::action::switched )
            {
                keep_changes_open_ = false;
                navigate( orbit::local_view::changes );
                load_checkout();
            }
            else if( action == orbit::checkout_switcher::action::refresh )
                load_checkout();
            else if( action == orbit::checkout_switcher::action::push )
                push_.open( checkout_.current()->path );
        }
    }
    ImGui::EndChild();
    return collapsed ? rail_width : sidebar_width;
}

bool_t orbit::workspace::draw_navigation( float_t const width )
{
    bool_t settings = false;
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 8, 12 } );
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 0, 5 } );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 0, 0 } );
    ImGui::PushStyleColor( ImGuiCol_ChildBg, ImGui::GetStyleColorVec4( ImGuiCol_WindowBg ) );
    if( ImGui::BeginChild( "View navigation", { width, 0 }, ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_NoScrollbar ) )
    {
        auto const p = ImGui::GetWindowPos();
        auto * draw = ImGui::GetWindowDrawList();
        float_t const height = ImGui::GetWindowHeight();
        float_t const row = std::clamp( std::floor( ( height - 70.f ) / 6.f ), 30.f, 40.f );
        auto const line = ImGui::GetColorU32( ImGuiCol_Border );
        draw->AddLine( { p.x + width - 1, p.y }, { p.x + width - 1, p.y + height }, line );

        for( auto const & entry : views )
        {
            bool_t const selected = entry.view == visible_view() && !push_.active();
            auto const icon = [ &entry ]( ImVec2 const center, ImU32 const color )
            {
                draw_view_icon( entry.view, center, color );
            };
            ImGui::BeginDisabled(
                busy() || ( checkout_.empty() && entry.view != orbit::local_view::repositories ) );
            if( sidebar_button( theme_, entry.label, selected, row, icon ) )
                choose_view( entry.view );
            ImGui::SetItemTooltip( "%s   %s", entry.label, entry.hint );
            ImGui::EndDisabled();
        }

        ImGui::SetCursorPosY( std::max( ImGui::GetCursorPosY() + 12.f, height - 2 * row - 17.f ) );
        auto const y = ImGui::GetCursorScreenPos().y - 6.f;
        draw->AddLine( { p.x + 12, y }, { p.x + width - 12, y }, line );
        if( sidebar_button(
                theme_, "Console", console_->expanded(), row, draw_terminal, "Ctrl+L" ) )
        {
            console_->toggle();
            if( ImGui::GetIO().DisplaySize.x < overlay_threshold ) expand_narrow_ = false;
        }
        if( console_->busy() )
        {
            auto const corner = ImGui::GetItemRectMin();
            draw->AddCircleFilled( { corner.x + 32, corner.y + row * 0.5f - 9 }, 4.f,
                ImGui::GetColorU32( theme_.warning ) );
        }
        if( ImGui::BeginItemTooltip() )
        {
            ImGui::TextUnformatted( "Console   Ctrl+L" );
            if( console_->busy() )
                ImGui::TextColored( theme_.warning, "Command running. Open Console to cancel." );
            if( auto const last = console_->last_entry(); !last.empty() )
            {
                ImGui::PushTextWrapPos( ImGui::GetCursorPosX() + 360.f );
                ImGui::TextUnformatted( last.data(), last.data() + last.size() );
                ImGui::PopTextWrapPos();
            }
            ImGui::EndTooltip();
        }
        settings = sidebar_button( theme_, "Settings", false, row, draw_gear );
        ImGui::SetItemTooltip( "Settings" );
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar( 3 );
    return settings;
}

void_t orbit::workspace::draw_settings( float_t const width, bool_t const open )
{
    if( open ) ImGui::OpenPopup( "Settings" );
    auto const size = ImGui::GetIO().DisplaySize;
    float_t const popup_width = std::min( 310.f, size.x - 16.f );
    ImGui::SetNextWindowPos( { std::min( width + 6.f, size.x - popup_width - 8.f ), size.y - 10.f },
        ImGuiCond_Always, { 0.f, 1.f } );
    ImGui::SetNextWindowSize( { popup_width, 0.f } );
    ImGui::PushStyleVar( ImGuiStyleVar_PopupRounding, 8.f );
    bool_t const shown = ImGui::BeginPopup( "Settings" );
    ImGui::PopStyleVar();
    if( !shown ) return;

    ImGui::PushFont( theme_.fonts.strong(), 19.f );
    ImGui::TextUnformatted( "Appearance" );
    ImGui::PopFont();
    bool_t const switch_theme = draw_theme_switch( theme_, theme_saved_ );
    ImGui::Separator();
    auto const typography = theme_.draw_typography( typography_saved_ );
    ImGui::EndPopup();

    // Apply preferences between frames so measuring and drawing use the same fonts.
    if( typography != theme_.fonts.mode )
    {
        theme_.fonts.mode = typography;
        typography_saved_ = orbit::save_typography_preference( typography );
    }
    if( switch_theme )
    {
        auto const next = theme_.mode == orbit::theme_mode::light ? orbit::theme_mode::dark
                                                                  : orbit::theme_mode::light;
        theme_.apply( next );
        theme_saved_ = orbit::save_theme_preference( next );
    }
}
