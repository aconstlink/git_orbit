#include <console_panel.h>
#include <orbit/core/console.h>

#include <imgui.h>

#include <algorithm>
#include <string_view>
#include <iterator>
#include <utility>

namespace
{
using namespace motor::core::types;

float_t panel_height( float_t const preferred )
{
    return std::clamp( preferred, 152.f, std::max( 152.f, ImGui::GetIO().DisplaySize.y * 0.60f ) );
}
} // namespace

void_t orbit::console_panel::toggle()
{
    expanded_ = !expanded_;
    focus_ = expanded_;
}

void_t orbit::console_panel::focus()
{
    expanded_ = true;
    focus_ = true;
}

std::string_view orbit::console_panel::last_entry() const
{
    std::string_view text = terminal_.text();
    while( !text.empty() && ( text.back() == '\n' || text.back() == '\r' ) )
        text.remove_suffix( 1 );
    auto const split = text.find_last_of( "\r\n" );
    return split == text.npos ? text : text.substr( split + 1 );
}

float_t orbit::console_panel::height() const
{
    return expanded_ ? panel_height( preferred_height_ ) : 0.f;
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
    bool_t const dragging = ImGui::IsItemActive();
    bool_t const highlight = dragging || ImGui::IsItemHovered();
    if( highlight ) ImGui::SetMouseCursor( ImGuiMouseCursor_ResizeNS );
    if( dragging ) preferred_height_ = panel_height( height() - ImGui::GetIO().MouseDelta.y );
    ImGui::GetWindowDrawList()->AddLine( { pos.x, pos.y + 2 }, { pos.x + width, pos.y + 2 },
        ImGui::GetColorU32(
            highlight ? theme.accent : ImGui::GetStyleColorVec4( ImGuiCol_Separator ) ) );

    auto const & style = ImGui::GetStyle();
    float_t const right = ImGui::GetCursorPosX() + width;
    float_t const close_width = ImGui::CalcTextSize( "Close" ).x + 2.f * style.FramePadding.x;
    float_t const cancel_width = ImGui::CalcTextSize( "Cancel" ).x + 2.f * style.FramePadding.x;
    float_t const compact_width = close_width + cancel_width + ImGui::CalcTextSize( "..." ).x +
                                  2.f * ( style.FramePadding.x + style.ItemSpacing.x );
    if( width > compact_width + 90.f )
    {
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont( theme.fonts.strong(), 0.f );
        ImGui::TextUnformatted( "Console" );
        ImGui::PopFont();
        ImGui::SameLine();
    }
    if( busy() && width >= compact_width )
    {
        if( ImGui::Button( "Cancel" ) ) terminal_.cancel();
        ImGui::SameLine();
    }

    float_t const controls_width = ImGui::GetContentRegionAvail().x - close_width;
    float_t const tools_width = ImGui::CalcTextSize( "Follow" ).x + ImGui::GetFrameHeight() +
                                style.ItemInnerSpacing.x + ImGui::CalcTextSize( "Copy all" ).x +
                                ImGui::CalcTextSize( "Clear" ).x + 4.f * style.FramePadding.x +
                                3.f * style.ItemSpacing.x;
    if( controls_width < tools_width )
    {
        if( ImGui::Button( "..." ) ) ImGui::OpenPopup( "Console actions" );
        ImGui::SetItemTooltip( "Console actions" );
        if( ImGui::BeginPopup( "Console actions" ) )
        {
            if( busy() && width < compact_width && ImGui::MenuItem( "Cancel" ) ) terminal_.cancel();
            ImGui::MenuItem( "Follow", nullptr, &follow_ );
            if( ImGui::MenuItem( "Copy all" ) ) ImGui::SetClipboardText( terminal_.text().c_str() );
            if( ImGui::MenuItem( "Clear" ) ) terminal_.clear();
            ImGui::EndPopup();
        }
    }
    else
    {
        ImGui::Checkbox( "Follow", &follow_ );
        ImGui::SameLine();
        if( ImGui::Button( "Copy all" ) ) ImGui::SetClipboardText( terminal_.text().c_str() );
        ImGui::SameLine();
        if( ImGui::Button( "Clear" ) ) terminal_.clear();
        constexpr char_cptr_t hint = "Ctrl+L   focus      Up / Down   history";
        if( controls_width > tools_width + ImGui::CalcTextSize( hint ).x + style.ItemSpacing.x )
        {
            ImGui::SameLine();
            ImGui::TextDisabled( "%s", hint );
        }
    }

    ImGui::SameLine();
    ImGui::SetCursorPosX( right - close_width );
    if( ImGui::Button( "Close" ) ) toggle();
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

    float_t const available = ImGui::GetContentRegionAvail().x;
    float_t const run_width =
        available < 240.f ? ImGui::CalcTextSize( "Run" ).x + 2.f * ImGui::GetStyle().FramePadding.x
                          : 64.f;
    float_t const spacing = ImGui::GetStyle().ItemSpacing.x;
    ImGui::PushFont( theme.fonts.code(), 0.f );
    motor::string_t const prompt = repo->name + "  [" + repo->branch + "]  >";
    auto const pos = ImGui::GetCursorScreenPos();
    float_t const limit = std::min(
        available * 0.38f, std::max( 1.f, available - run_width - 2.f * spacing - 80.f ) );
    // Keep the command marker visible and leave room for typing on narrow panels.
    auto const label = ImGui::CalcTextSize( prompt.c_str() ).x <= limit
                           ? prompt
                           : orbit::fit_name( repo->name + " >", limit );
    ImGui::Dummy( { ImGui::CalcTextSize( label.c_str() ).x, ImGui::GetFrameHeight() } );
    ImGui::GetWindowDrawList()->AddText( { pos.x, pos.y + ImGui::GetStyle().FramePadding.y },
        ImGui::GetColorU32( theme.accent ), label.c_str() );
    if( ImGui::IsItemHovered() ) ImGui::SetTooltip( "%s", prompt.c_str() );
    ImGui::SameLine();

    bool_t const can_run = allow_submit && !busy();
    ImGui::PushID( input_id_ );
    ImGui::SetNextItemWidth(
        std::max( 1.f, ImGui::GetContentRegionAvail().x - run_width - spacing ) );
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
    bool_t const run = ImGui::Button( "Run", { run_width, 0 } );
    ImGui::EndDisabled();
    if( confirm_submodule_command( theme, ( enter || run ) && can_run && input_[ 0 ] ) && can_run )
    {
        terminal_.submit( *repo, input_.data() );
        input_.fill( 0 );
        ++input_id_;
        history_index_ = -1;
        follow_ = true;
        focus_ = true;
    }
}

bool_t orbit::console_panel::confirm_submodule_command(
    orbit::theme_in_t theme, bool_t const submit )
{
    constexpr char_cptr_t title = "Review submodule command";
    if( submit )
    {
        auto const command = orbit::core::parse_console_command( input_.data() );
        auto const & args = command.arguments;
        auto verb = std::ranges::find_if(
            args, []( motor::string_in_t arg ) { return !arg.starts_with( '-' ); } );
        if( verb == args.end() || *verb != "submodule" ) return true;
        auto operation = std::find_if( std::next( verb ), args.end(),
            []( motor::string_in_t arg ) { return !arg.starts_with( '-' ); } );
        if( operation == args.end() ||
            ( *operation != "update" && *operation != "deinit" && *operation != "sync" &&
                *operation != "set-branch" && *operation != "set-url" && *operation != "init" ) )
            return true;

        reviewed_ = {};
        preview_.request( [ path = checkout_ ]( std::stop_token const & stop )
        { return orbit::core::inspect_workspace( path, stop ); } );
        ImGui::OpenPopup( title );
    }
    if( !ImGui::IsPopupOpen( title ) ) return false;
    auto const size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(
        { std::min( size.x - 24.f, 590.f ), std::min( size.y - 24.f, 435.f ) } );
    if( !ImGui::BeginPopupModal(
            title, nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings ) )
        return false;

    if( auto value = preview_.take() ) reviewed_ = std::move( *value );
    if( ImGui::BeginChild( "Submodule preview", { 0.f, -ImGui::GetFrameHeightWithSpacing() } ) )
    {
        ImGui::TextWrapped( "%s", input_.data() );
        ImGui::Separator();
        if( preview_.busy() )
            ImGui::TextDisabled( "Reading submodules..." );
        else if( !reviewed_.error.empty() )
            ImGui::TextWrapped( "%s", reviewed_.error.c_str() );
        else
        {
            if( reviewed_.shared ||
                std::ranges::any_of( reviewed_.modules, &orbit::core::module_info_t::shared ) )
            {
                ImGui::PushStyleColor( ImGuiCol_Text, theme.warning );
                ImGui::TextWrapped( "Shared Git settings. Updating or unregistering modules can "
                                    "break another worktree, including the original checkout." );
                ImGui::PopStyleColor();
            }
            ImGui::TextWrapped( "The default update checks out the index commit and may detach a "
                                "branch. Other update modes and recursive operations may affect "
                                "different commits or nested modules." );
            ImGui::SeparatorText( "Direct submodules" );
            for( auto const & item : reviewed_.modules )
            {
                ImGui::TextWrapped( "%s   %s%s", item.path.c_str(),
                    item.branch.empty() ? ( item.actual.empty() ? "Unavailable" : "Detached HEAD" )
                                        : item.branch.c_str(),
                    item.dirty ? "   Modified" : "" );
                ImGui::TextWrapped(
                    "Checkout  %s", item.actual.empty() ? "-" : item.actual.c_str() );
                ImGui::TextWrapped( "Index  %s", item.staged.empty() ? "-" : item.staged.c_str() );
                if( !item.error.empty() ) ImGui::TextWrapped( "%s", item.error.c_str() );
            }
        }
    }
    ImGui::EndChild();
    bool_t run = false;
    if( ImGui::Button( "Cancel" ) || ImGui::IsKeyPressed( ImGuiKey_Escape ) )
    {
        preview_.cancel();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(
        preview_.busy() || reviewed_.root != checkout_ || !reviewed_.error.empty() );
    if( ImGui::Button( "Run command" ) )
    {
        run = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::EndPopup();
    return run;
}

void_t orbit::console_panel::draw( orbit::theme_in_t theme,
    orbit::core::repository_t const * const repo, bool_t const allow_submit )
{
    if( !expanded_ ) return;
    float_t const space = height();

    bool_t const compact = ImGui::GetContentRegionAvail().x < 400.f;
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, compact ? ImVec2( 8, 6 ) : ImVec2( 12, 8 ) );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 8, 4 } );
    if( ImGui::BeginChild( "Git console", { 0, space }, ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) )
    {
        // The resize handle stays on the divider. Keep the workspace inset below the prompt.
        ImGui::SetCursorPosY( 0.f );
        draw_header( theme );
        if( expanded_ )
        {
            ImGui::PushFont( theme.fonts.code(), 0.f );
            draw_output( theme );
            ImGui::PopFont();
            draw_prompt( theme, repo, allow_submit );
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar( 2 );
}
