#include <console_panel.h>

#include <imgui.h>

#include <algorithm>
#include <string_view>

namespace
{
using namespace motor::core::types;

float_t panel_height( float_t const preferred )
{
    return std::clamp( preferred, 152.f, std::max( 152.f, ImGui::GetIO().DisplaySize.y * 0.60f ) );
}

std::string_view last_line( std::string_view text )
{
    while( !text.empty() && ( text.back() == '\n' || text.back() == '\r' ) )
        text.remove_suffix( 1 );
    auto const split = text.find_last_of( "\r\n" );
    return split == text.npos ? text : text.substr( split + 1 );
}
} // namespace

float_t orbit::console_panel::height() const
{
    return expanded_ ? panel_height( preferred_height_ ) : 36.f;
}

int_t orbit::console_panel::history_callback( ImGuiInputTextCallbackData * const data )
{
    auto & panel = *static_cast< orbit::console_panel_t * >( data->UserData );
    auto const & history = panel.terminal_.history();
    if( history.empty() ) return 0;

    auto & index = panel.history_index_;
    if( data->EventKey == ImGuiKey_UpArrow )
    {
        if( index < 0 ) index = int_t( history.size() );
        if( index > 0 ) --index;
    }
    else if( data->EventKey == ImGuiKey_DownArrow && index >= 0 )
    {
        if( ++index >= int_t( history.size() ) ) index = -1;
    }
    else
        return 0;

    data->DeleteChars( 0, data->BufTextLen );
    if( index >= 0 ) data->InsertChars( 0, history[ index ].c_str() );
    return 0;
}

void_t orbit::console_panel::draw_header( orbit::theme_in_t theme )
{
    auto const pos = ImGui::GetCursorScreenPos();
    float_t const width = ImGui::GetContentRegionAvail().x;
    ImGui::InvisibleButton( "##resize", { width, 6 } );
    bool_t const dragging = expanded_ && ImGui::IsItemActive();
    bool_t const highlight = expanded_ && ( dragging || ImGui::IsItemHovered() );
    if( highlight ) ImGui::SetMouseCursor( ImGuiMouseCursor_ResizeNS );
    if( dragging ) preferred_height_ = panel_height( height() - ImGui::GetIO().MouseDelta.y );
    ImGui::GetWindowDrawList()->AddLine( { pos.x, pos.y + 2 }, { pos.x + width, pos.y + 2 },
        ImGui::GetColorU32(
            highlight ? theme.accent : ImGui::GetStyleColorVec4( ImGuiCol_Separator ) ) );

    if( ImGui::Button( "Console" ) )
    {
        expanded_ = !expanded_;
        focus_ = expanded_;
    }
    if( ImGui::IsItemHovered() ) ImGui::SetTooltip( "Toggle console   /   Ctrl+L to focus" );
    if( busy() )
    {
        ImGui::SameLine();
        if( ImGui::Button( "Cancel" ) ) terminal_.cancel();
    }

    if( !expanded_ )
    {
        auto const tail = last_line( terminal_.text() );
        ImGui::SameLine();
        ImGui::PushStyleColor( ImGuiCol_Text, theme.muted );
        if( tail.empty() )
            ImGui::TextUnformatted( "Ctrl+L to enter a Git command" );
        else
        {
            ImGui::PushFont( theme.fonts.code(), 0.f );
            ImGui::TextUnformatted( tail.data(), tail.data() + tail.size() );
            ImGui::PopFont();
        }
        ImGui::PopStyleColor();
        return;
    }

    ImGui::SameLine();
    ImGui::Checkbox( "Follow", &follow_ );
    ImGui::SameLine();
    if( ImGui::Button( "Copy all" ) ) ImGui::SetClipboardText( terminal_.text().c_str() );
    ImGui::SameLine();
    if( ImGui::Button( "Clear" ) ) terminal_.clear();
    if( width > 630.f )
    {
        ImGui::SameLine();
        ImGui::TextDisabled( "Ctrl+L   focus      Up / Down   history" );
    }
}

void_t orbit::console_panel::draw_output( orbit::theme_in_t theme )
{
    // InputTextMultiline requires writable storage even for a selectable read-only view.
    if( output_ != terminal_.text() ) output_ = terminal_.text();
    auto const space = ImGui::GetContentRegionAvail();
    float_t const height = space.y - ImGui::GetFrameHeightWithSpacing();
    ImGui::PushStyleColor( ImGuiCol_FrameBg, theme.transcript );
    if( follow_ ) ImGui::SetNextWindowScroll( { -1, 1.0e8f } );
    ImGui::InputTextMultiline( "##transcript", output_.data(), output_.size() + 1,
        { space.x, std::max( 42.f, height ) },
        ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_WordWrap |
            ImGuiInputTextFlags_NoUndoRedo );
    ImGui::PopStyleColor();

    if( ImGui::IsItemHovered() &&
        ( ImGui::GetIO().MouseWheel > 0 || ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) )
        follow_ = false;
}

void_t orbit::console_panel::draw_prompt( orbit::theme_in_t theme,
    orbit::core::repository_t const * const repo, bool_t const allow_submit )
{
    if( !repo )
    {
        ImGui::TextDisabled( "Select a local checkout to run Git commands." );
        return;
    }

    if( checkout_ != repo->path )
    {
        // A draft typed for one checkout must never run in a different one.
        checkout_ = repo->path;
        input_.fill( 0 );
        history_index_ = -1;
        ++input_id_;
    }

    ImGui::PushFont( theme.fonts.code(), 0.f );
    motor::string_t const prompt = repo->name + "  [" + repo->branch + "]  >";
    auto const pos = ImGui::GetCursorScreenPos();
    float_t const width = std::min(
        ImGui::CalcTextSize( prompt.c_str() ).x, ImGui::GetContentRegionAvail().x * 0.38f );
    float_t const bottom = pos.y + ImGui::GetFrameHeight();
    ImGui::Dummy( { width, ImGui::GetFrameHeight() } );
    ImGui::PushClipRect( pos, { pos.x + width, bottom }, true );
    ImGui::GetWindowDrawList()->AddText( { pos.x, pos.y + ImGui::GetStyle().FramePadding.y },
        ImGui::GetColorU32( theme.accent ), prompt.c_str() );
    ImGui::PopClipRect();
    if( ImGui::IsItemHovered() ) ImGui::SetTooltip( "%s", prompt.c_str() );
    ImGui::SameLine();

    bool_t const can_run = allow_submit && !busy();
    ImGui::PushID( input_id_ );
    ImGui::SetNextItemWidth( std::max( 60.f, ImGui::GetContentRegionAvail().x - 70.f ) );
    if( focus_ )
    {
        ImGui::SetKeyboardFocusHere();
        focus_ = false;
    }

    bool_t const enter =
        ImGui::InputTextWithHint( "##command", "git status", input_.data(), input_.size(),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory |
                ImGuiInputTextFlags_NoUndoRedo,
            history_callback, this );
    ImGui::PopID();
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::BeginDisabled( !can_run || !input_[ 0 ] );
    bool_t const run = ImGui::Button( "Run", { 64, 0 } );
    ImGui::EndDisabled();
    if( ( enter || run ) && can_run && input_[ 0 ] )
    {
        terminal_.submit( *repo, input_.data() );
        input_.fill( 0 );
        ++input_id_;
        history_index_ = -1;
        follow_ = true;
        focus_ = true;
    }
}

void_t orbit::console_panel::draw( orbit::theme_in_t theme,
    orbit::core::repository_t const * const repo, bool_t const allow_submit )
{
    // Layout was reserved before the workspace was drawn. Resize on the next frame.
    bool_t const show_body = expanded_;
    float_t const space = height();
    if( ImGui::Shortcut( ImGuiMod_Ctrl | ImGuiKey_L ) )
    {
        expanded_ = true;
        focus_ = true;
    }

    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 8, 0 } );
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 6, 4 } );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 8, 4 } );
    if( ImGui::BeginChild( "Git console", { 0, space }, ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) )
    {
        draw_header( theme );
        if( show_body && expanded_ )
        {
            ImGui::PushFont( theme.fonts.code(), 0.f );
            draw_output( theme );
            ImGui::PopFont();
            draw_prompt( theme, repo, allow_submit );
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar( 3 );
}
