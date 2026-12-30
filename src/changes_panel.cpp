#include <changes_panel.hpp>

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <iterator>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

constexpr orbit::core::change_kind groups[] = { orbit::core::change_kind::staged,
    orbit::core::change_kind::unstaged, orbit::core::change_kind::untracked };

constexpr float_t stacked_width = 600.f;

auto const & paths_for( orbit::core::status_in_t status, orbit::core::change_kind const kind )
{
    if( kind == orbit::core::change_kind::staged ) return status.staged;
    if( kind == orbit::core::change_kind::unstaged ) return status.unstaged;
    return status.untracked;
}

ImVec4 change_color( orbit::theme_in_t theme, orbit::core::change_kind const kind )
{
    if( kind == orbit::core::change_kind::staged ) return theme.accent;
    if( kind == orbit::core::change_kind::unstaged ) return theme.warning;
    return theme.info;
}

ImVec4 diff_color( orbit::theme_in_t theme, std::string_view const line )
{
    if( line.starts_with( "@@" ) ) return theme.info;
    if( line.starts_with( '+' ) ) return theme.accent;
    if( line.starts_with( '-' ) ) return theme.negative;
    return ImGui::GetStyleColorVec4( ImGuiCol_Text );
}

// Match the icon to the actual position of the preview pane.
void_t draw_split_icon( bool_t const stacked, bool_t const visible )
{
    auto const top = ImGui::GetItemRectMin();
    float_t const center = top.y + ImGui::GetItemRectSize().y * 0.5f;
    ImVec2 const min{ top.x + 8.f, center - 6.f };
    ImVec2 const max{ min.x + 16.f, center + 6.f };
    auto * draw = ImGui::GetWindowDrawList();
    auto const color = ImGui::GetColorU32( ImGuiCol_Text );
    draw->AddRect( min, max, color, 2.f );

    ImVec2 const split = stacked ? ImVec2( min.x + 2, center ) : ImVec2( min.x + 8, min.y + 2 );
    ImVec2 const end{ max.x - 2, max.y - 2 };
    if( visible )
        draw->AddRectFilled( split, end, color, 1.f );
    else
        draw->AddLine( split, stacked ? ImVec2( end.x, center ) : ImVec2( split.x, end.y ), color );
}

char_cptr_t change_label( orbit::core::change_kind const kind )
{
    switch( kind )
    {
    case orbit::core::change_kind::staged:
        return "Staged";
    case orbit::core::change_kind::unstaged:
        return "Unstaged";
    case orbit::core::change_kind::untracked:
        return "Untracked";
    }
    return "";
}
} // namespace

void_t orbit::changes_panel::select( orbit::core::path_in_t root )
{
    invalidate_diff();
    if( root_ != root )
    {
        selected_path_.clear();
        staged_ = {};
        worktree_ = {};
    }
    root_ = root;
    status_.reset();
    notice_.clear();
}

void_t orbit::changes_panel::update( orbit::core::status_rref_t status )
{
    invalidate_diff();
    status_ = std::make_shared< orbit::core::status_t >( std::move( status ) );
    for( auto * const side : { &staged_, &worktree_ } )
    {
        side->anchor = std::string_view::npos;
        std::erase_if( side->marked, [ this ]( auto const & entry )
        {
            auto const & paths = paths_for( *status_, entry.second );
            return std::ranges::find( paths, entry.first ) == paths.end();
        } );
    }

    if( selected_path_.empty() ) return;

    // A partially staged path has two different previews. Keep the chosen side
    // on refresh and follow the file if a write moved it to another group.
    auto const contains = [ this ]( orbit::core::change_kind const kind )
    {
        auto const & paths = paths_for( *status_, kind );
        return std::ranges::find( paths, selected_path_ ) != paths.end();
    };
    if( contains( selected_kind_ ) ) return;

    auto const found = std::ranges::find_if( groups, contains );
    if( found == std::end( groups ) )
        selected_path_.clear();
    else
        selected_kind_ = *found;
}

void_t orbit::changes_panel::start( action const operation )
{
    if( busy() ) return;

    operation_ = operation;
    motor::string_t message;
    motor::vector< orbit::core::stage_entry_t > files;
    if( operation == action::commit )
        message = drafts_[ root_ ].data();
    else
    {
        auto const & side = operation == action::unstage ? staged_ : worktree_;
        files.reserve( side.marked.size() );
        for( auto const & [ name, state ] : side.marked ) files.push_back( { state, name } );
    }

    invalidate_diff();
    notice_.clear();

    // Capture a stable snapshot. Writes run to completion even if the app closes.
    pending_ = std::async( std::launch::async,
        [ root = root_, reviewed = status_, operation, message = std::move( message ),
            files = std::move( files ) ]()
    {
        if( operation == action::commit )
        {
            return orbit::core::commit_index( root, *reviewed, message );
        }
        if( operation == action::stage ) return orbit::core::stage_files( root, *reviewed, files );
        return orbit::core::unstage_files( root, *reviewed, files );
    } );
}

bool_t orbit::changes_panel::finish()
{
    if( !busy() || pending_.wait_for( std::chrono::seconds( 0 ) ) != std::future_status::ready )
    {
        return false;
    }

    orbit::core::git_result_t result;
    try
    {
        result = pending_.get();
    } catch( std::exception const & error )
    {
        result.error = error.what();
    }

    failed_ = result.exit_code != 0;
    if( failed_ && result.error.empty() )
    {
        result.error = result.output.empty() ? "Git command failed." : result.output;
    }

    if( failed_ )
    {
        notice_ = std::move( result.error );
    }
    else if( operation_ == action::stage )
    {
        worktree_ = {};
    }
    else if( operation_ == action::unstage )
    {
        staged_ = {};
    }
    else if( operation_ == action::commit )
    {
        drafts_[ root_ ].fill( 0 );
        notice_ = "Commit created.";
    }
    status_.reset();
    return true;
}

void_t orbit::changes_panel::invalidate_diff()
{
    cancel_preview_.request_stop();
    preview_ = {};
    reset_scroll_ = true;
}

void_t orbit::changes_panel::read_selection()
{
    // Do not replace a running async future. Its destructor would wait for Git.
    // Reap the cancelled read first, then launch only the most recent selection.
    if( reading_.valid() )
    {
        if( reading_.wait_for( std::chrono::seconds( 0 ) ) != std::future_status::ready ) return;

        patch result;
        try
        {
            result = reading_.get();
        } catch( std::exception const & error )
        {
            result.failed = true;
            result.text = error.what();
        }

        if( !cancel_preview_.stop_requested() ) preview_ = std::move( result );
    }

    if( busy() || !show_diff_ || selected_path_.empty() || !preview_.text.empty() ) return;

    cancel_preview_ = std::stop_source{};
    reading_ = std::async( std::launch::async,
        [ root = root_, reviewed = status_, kind = selected_kind_, path = selected_path_,
            stop = cancel_preview_.get_token() ]()
    {
        auto diff = orbit::core::read_diff( root, *reviewed, kind, path, stop );
        patch result;
        if( stop.stop_requested() ) return result;

        if( diff.exit_code != 0 )
        {
            result.failed = true;
            result.text = std::move( diff.error );
            if( result.text.empty() ) result.text = "Could not read the file diff.";
            return result;
        }

        result.text = std::move( diff.output );
        if( result.text.empty() ) result.text = "No textual differences.";

        for( std::size_t pos = 0; pos < result.text.size() && !stop.stop_requested(); )
        {
            result.lines.push_back( pos );
            auto const end = result.text.find( '\n', pos );
            if( end == result.text.npos ) break;
            pos = end + 1;
        }
        return result;
    } );
}

// The same path may have both a staged and a worktree diff. Keep their checks
// and range anchors independent. Untracked rows follow unstaged rows.
void_t orbit::changes_panel::set_checked(
    bool_t const staged, std::size_t const row, bool_t const range, bool_t const checked )
{
    auto & side = staged ? staged_ : worktree_;
    if( !range || side.anchor == std::string_view::npos ) side.anchor = row;

    auto const split = status_->unstaged.size();
    for( auto i = std::min( row, side.anchor ); i <= std::max( row, side.anchor ); ++i )
    {
        auto const kind = staged      ? orbit::core::change_kind::staged
                          : i < split ? orbit::core::change_kind::unstaged
                                      : orbit::core::change_kind::untracked;
        auto const index = kind == orbit::core::change_kind::untracked ? i - split : i;
        auto const & name = paths_for( *status_, kind )[ index ];
        if( name.ends_with( '/' ) ) continue;

        // Apply the clicked row's new state to every eligible row in the range.
        if( checked )
            side.marked[ name ] = kind;
        else
            side.marked.erase( name );
    }
}

void_t orbit::changes_panel::draw_selection( orbit::theme_in_t theme )
{
    if( status_->clean() ) return;

    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 8, 4 } );
    auto const & style = ImGui::GetStyle();
    float_t const width = ImGui::GetContentRegionAvail().x;
    float_t const diff_width = ImGui::CalcTextSize( "Diff" ).x + 38.f;
    float_t const diff_x = ImGui::GetCursorPosX() + std::max( 0.f, width - diff_width );
    float_t const right = ImGui::GetCursorScreenPos().x + width - diff_width - style.ItemSpacing.x;

    ImGui::BeginDisabled( staged_.marked.empty() && worktree_.marked.empty() );
    if( ImGui::Button( "Clear selection" ) )
    {
        staged_ = {};
        worktree_ = {};
    }
    ImGui::EndDisabled();

    if( ImGui::GetItemRectMax().x <= right ) ImGui::SameLine();
    ImGui::SetCursorPosX( diff_x );
    ImGui::PushStyleVar( ImGuiStyleVar_ButtonTextAlign, { 1.f, 0.5f } );
    if( show_diff_ ) theme.push_action();
    bool_t const toggle = ImGui::Button( "Diff", { diff_width, 0 } );
    draw_split_icon( width < stacked_width, show_diff_ );
    if( show_diff_ ) orbit::theme::pop_action();
    ImGui::PopStyleVar( 2 );

    if( ImGui::IsItemHovered() )
        ImGui::SetTooltip( show_diff_ ? "Hide diff preview" : "Show diff preview" );
    if( toggle )
    {
        show_diff_ = !show_diff_;
        invalidate_diff();
    }
}

void_t orbit::changes_panel::draw_group( orbit::theme_in_t theme, bool_t const staged )
{
    auto const total =
        staged ? status_->staged.size() : status_->unstaged.size() + status_->untracked.size();
    if( total == 0 ) return;

    auto & side = staged ? staged_ : worktree_;
    auto const label = staged ? "Staged" : "Working tree";
    auto const color = staged ? theme.accent : theme.warning;
    auto const background =
        ImGui::GetColorU32( staged ? theme.staged_header : theme.worktree_header );

    ImGui::PushID( label );
    ImGui::TableNextRow();
    ImGui::TableSetBgColor( ImGuiTableBgTarget_RowBg0, background );
    ImGui::TableNextColumn();
    auto const pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled( pos,
        { pos.x + 4.f, pos.y + ImGui::GetTextLineHeight() }, ImGui::GetColorU32( color ), 2.f );
    ImGui::TableNextColumn();
    float_t const width = ImGui::GetContentRegionAvail().x;
    float_t const right = ImGui::GetCursorPosX() + width;
    ImGui::TextColored( color, "%s  %zu", label, total );

    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 2, 0 } );
    float_t const button_width = ImGui::CalcTextSize( "Select all" ).x + 4.f;
    if( ImGui::GetItemRectSize().x + ImGui::GetStyle().ItemSpacing.x + button_width <= width )
        ImGui::SameLine();
    ImGui::SetCursorPosX( std::max( ImGui::GetCursorPosX(), right - button_width ) );
    if( ImGui::SmallButton( "Select all" ) )
    {
        for( auto const kind : groups )
        {
            if( ( kind == orbit::core::change_kind::staged ) != staged ) continue;
            for( auto const & path : paths_for( *status_, kind ) )
                if( !path.ends_with( '/' ) ) side.marked[ path ] = kind;
        }
    }
    ImGui::PopStyleVar();
    ImGui::PopID();
}

void_t orbit::changes_panel::draw_rows( orbit::theme_in_t theme, float_t const height )
{
    // Motor reports the two sides separately, without always sending ImGuiMod_* events.
    auto const & io = ImGui::GetIO();
    bool_t const shift = io.KeyShift || ImGui::IsKeyDown( ImGuiKey_LeftShift ) ||
                         ImGui::IsKeyDown( ImGuiKey_RightShift );
    bool_t const ctrl = io.KeyCtrl || ImGui::IsKeyDown( ImGuiKey_LeftCtrl ) ||
                        ImGui::IsKeyDown( ImGuiKey_RightCtrl );

    bool_t const compact = ImGui::GetContentRegionAvail().x < 390.f;
    float_t const label_width = compact ? 19.f : ImGui::CalcTextSize( "Untracked" ).x + 12.f;
    ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, { 6, 6 } );
    if( ImGui::BeginTable( "Changed paths", 2,
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings,
            { 0, height } ) )
    {
        ImGui::TableSetupColumn(
            "Mark", ImGuiTableColumnFlags_WidthFixed, ImGui::GetTextLineHeight() + 2 );
        ImGui::TableSetupColumn( "File", ImGuiTableColumnFlags_WidthStretch );

        for( auto const kind : groups )
        {
            auto const & paths = paths_for( *status_, kind );
            auto const label = change_label( kind );
            bool_t const staged = kind == orbit::core::change_kind::staged;
            if( kind != orbit::core::change_kind::untracked ) draw_group( theme, staged );
            auto & side = staged ? staged_ : worktree_;
            auto const offset =
                kind == orbit::core::change_kind::untracked ? status_->unstaged.size() : 0;
            ImGui::PushID( label );
            ImGuiListClipper clipper;
            clipper.Begin( int_t( paths.size() ) );
            while( clipper.Step() )
            {
                for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
                {
                    ImGui::PushID( i );
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    auto const row = offset + std::size_t( i );
                    auto const & path = paths[ i ];
                    bool_t const eligible = !path.ends_with( '/' );
                    bool_t checked = eligible && side.marked.contains( path );
                    if( eligible )
                    {
                        ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 1, 1 } );
                        if( ImGui::Checkbox( "##mark", &checked ) )
                            set_checked( staged, row, shift, checked );
                        ImGui::PopStyleVar();
                        if( ImGui::IsItemHovered() )
                            ImGui::SetTooltip(
                                "Select for %s. Shift-click to check or clear a range.",
                                staged ? "unstaging" : "staging" );
                    }

                    ImGui::TableNextColumn();
                    auto const pos = ImGui::GetCursorScreenPos();
                    bool_t const selected = kind == selected_kind_ && path == selected_path_;
                    if( ImGui::Selectable( "##file", selected || checked,
                            ImGuiSelectableFlags_SelectOnNav,
                            { 0, ImGui::GetTextLineHeight() + 2 } ) )
                    {
                        if( eligible )
                        {
                            if( ctrl || shift )
                                set_checked( staged, row, shift, !checked );
                            else
                                side.anchor = row;
                        }
                        if( !selected )
                        {
                            selected_kind_ = kind;
                            selected_path_ = path;
                            invalidate_diff();
                        }
                    }

                    // The state and path share one selection target.
                    auto * draw = ImGui::GetWindowDrawList();
                    if( compact )
                        draw->AddCircleFilled( { pos.x + 5, pos.y + 9 }, 4,
                            ImGui::GetColorU32( change_color( theme, kind ) ) );
                    else
                        draw->AddText(
                            pos, ImGui::GetColorU32( change_color( theme, kind ) ), label );
                    auto const source = status_->renames.find( path );
                    motor::string_t rename;
                    if( staged && source != status_->renames.end() )
                        rename = source->second + " -> " + path;
                    auto const & text = rename.empty() ? path : rename;
                    draw->AddText( { pos.x + label_width, pos.y },
                        ImGui::GetColorU32( ImGuiCol_Text ), text.c_str() );
                    if( ImGui::IsItemHovered() )
                    {
                        if( eligible )
                            ImGui::SetTooltip(
                                "%s   %s\nShift-click to check or clear a range. Ctrl-click "
                                "to toggle a file.",
                                label, text.c_str() );
                        else
                            ImGui::SetTooltip( "%s   %s", label, text.c_str() );
                    }

                    ImGui::PopID();
                }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
}

void_t orbit::changes_panel::draw_files( orbit::theme_in_t theme )
{
    auto const & style = ImGui::GetStyle();
    draw_selection( theme );
    auto const space = ImGui::GetContentRegionAvail();
    bool_t const stacked = space.x < stacked_width;
    bool_t const split = show_diff_ && !status_->clean();
    float_t const height = std::max( stacked && split ? 280.f : 144.f, space.y - 112.f );
    if( status_->clean() )
    {
        ImGui::TextColored( theme.accent, "Working tree clean" );
        ImGui::Dummy( { 0, height - ImGui::GetTextLineHeightWithSpacing() } );
        return;
    }
    if( !show_diff_ )
    {
        draw_rows( theme, height );
        return;
    }

    // Constrain the draggable divider so neither pane can hide the other.
    auto const gap = style.ItemSpacing;
    ImVec2 const left_size =
        stacked ? ImVec2( space.x, height * 0.4f ) : ImVec2( space.x * 0.48f, height );
    if( stacked )
        ImGui::SetNextWindowSizeConstraints( { space.x, 100 }, { space.x, height - gap.y - 144 } );
    else
        ImGui::SetNextWindowSizeConstraints( { 280, height }, { space.x - gap.x - 250, height } );

    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 4, 4 } );
    if( ImGui::BeginChild( stacked ? "Files above" : "Files beside", left_size,
            ImGuiChildFlags_Borders |
                ( stacked ? ImGuiChildFlags_ResizeY : ImGuiChildFlags_ResizeX ),
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar ) )
    {
        draw_rows( theme, 0 );
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    float_t const remaining = stacked ? height - ImGui::GetItemRectSize().y - gap.y : height;
    if( !stacked ) ImGui::SameLine();
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 10, 8 } );
    if( ImGui::BeginChild( "File diff", { 0, remaining }, ImGuiChildFlags_Borders ) )
    {
        read_selection();
        draw_diff( theme );
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void_t orbit::changes_panel::draw_editor( orbit::theme_in_t theme )
{
    auto & message = drafts_[ root_ ];
    ImGui::Separator();
    ImGui::TextUnformatted( "Commit message" );

    // Working tree checks take priority. Staged checks only control Unstage.
    bool_t const stage = !worktree_.marked.empty();
    auto const count = stage ? worktree_.marked.size() : status_->staged.size();
    auto const label = ( stage ? "Stage (" : "Commit (" ) + motor::to_string( count ) + ")";
    constexpr float_t gap = 2.f;
    constexpr float_t arrow_width = 32.f;
    constexpr float_t height = 62.f;
    auto const & style = ImGui::GetStyle();
    float_t const button_width =
        std::max( ImGui::CalcTextSize( "Commit (00)" ).x, ImGui::CalcTextSize( label.c_str() ).x ) +
        2.f * style.FramePadding.x;
    float_t const width = std::max( 80.f,
        ImGui::GetContentRegionAvail().x - style.ItemSpacing.x - button_width - gap - arrow_width );
    ImGui::PushID( &message );
    ImGui::InputTextMultiline( "##message", message.data(), message.size(), { width, height } );
    ImGui::PopID();
    ImGui::SameLine();

    // A fast refresh between clicks on Stage must not turn a double-click into a commit.
    bool_t const allow_commit = ImGui::GetMouseClickedCount( ImGuiMouseButton_Left ) <= 1 &&
                                orbit::core::can_commit( *status_, message.data() );
    theme.push_action( stage );
    ImGui::BeginDisabled( !stage && !allow_commit );
    if( ImGui::Button( label.c_str(), { button_width, height } ) )
        start( stage ? action::stage : action::commit );
    ImGui::EndDisabled();
    orbit::theme::pop_action();
    ImGui::SetItemTooltip( stage ? "Stage checked working tree files"
                                 : "Commit all staged changes, including unchecked files" );

    ImGui::SameLine( 0, gap );
    theme.push_action( stage );
    ImGui::BeginDisabled( staged_.marked.empty() );
    if( ImGui::Button( "##index_menu", { arrow_width, height } ) )
        ImGui::OpenPopup( "Index actions" );
    auto const min = ImGui::GetItemRectMin();
    float_t const x = min.x + arrow_width * 0.5f;
    float_t const y = min.y + height * 0.5f;
    ImGui::GetWindowDrawList()->AddTriangleFilled(
        { x - 5, y - 3 }, { x + 5, y - 3 }, { x, y + 3 }, ImGui::GetColorU32( ImGuiCol_Text ) );
    ImGui::EndDisabled();
    orbit::theme::pop_action();
    ImGui::SetItemTooltip( staged_.marked.empty() ? "Check files under Staged to unstage them"
                                                  : "Unstage selected files" );

    if( ImGui::BeginPopup( "Index actions" ) )
    {
        auto const unstage = "Unstage selected (" + motor::to_string( staged_.marked.size() ) + ")";
        if( ImGui::MenuItem( unstage.c_str(), nullptr, false, !staged_.marked.empty() ) )
            start( action::unstage );
        ImGui::EndPopup();
    }
}

void_t orbit::changes_panel::draw_diff( orbit::theme_in_t theme )
{
    if( selected_path_.empty() )
    {
        ImGui::TextUnformatted( "File diff" );
        ImGui::PushStyleColor( ImGuiCol_Text, ImGui::GetStyleColorVec4( ImGuiCol_TextDisabled ) );
        ImGui::TextWrapped( "Select a file to review its changes." );
        ImGui::PopStyleColor();
        return;
    }

    ImGui::TextColored(
        change_color( theme, selected_kind_ ), "%s", change_label( selected_kind_ ) );
    float_t const button_width =
        ImGui::CalcTextSize( "Copy diff" ).x + 2.f * ImGui::GetStyle().FramePadding.x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(
        ImGui::GetCursorPosX() + std::max( 0.f, ImGui::GetContentRegionAvail().x - button_width ) );
    ImGui::BeginDisabled( preview_.failed || preview_.text.empty() );
    if( ImGui::SmallButton( "Copy diff" ) ) ImGui::SetClipboardText( preview_.text.c_str() );
    ImGui::EndDisabled();
    ImGui::TextUnformatted( selected_path_.c_str() );
    if( ImGui::IsItemHovered() ) ImGui::SetTooltip( "%s", selected_path_.c_str() );
    ImGui::Separator();

    if( preview_.failed )
    {
        ImGui::PushStyleColor( ImGuiCol_Text, theme.negative );
        ImGui::TextWrapped( "%s", preview_.text.c_str() );
        ImGui::PopStyleColor();
        return;
    }
    if( preview_.text.empty() )
    {
        if( !busy() ) ImGui::TextDisabled( "Reading diff..." );
        return;
    }

    if( reset_scroll_ )
    {
        ImGui::SetNextWindowScroll( { 0, 0 } );
        reset_scroll_ = false;
    }
    if( ImGui::BeginChild(
            "Patch", {}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar ) )
    {
        ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 0, 3 } );
        ImGuiListClipper clipper;
        clipper.Begin( int_t( preview_.lines.size() ) );
        while( clipper.Step() )
        {
            for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
            {
                auto const offset = preview_.lines[ i ];
                auto const end = i + 1 < int_t( preview_.lines.size() )
                                     ? preview_.lines[ i + 1 ] - 1
                                     : preview_.text.size();
                std::string_view line( preview_.text.data() + offset, end - offset );
                if( line.ends_with( '\n' ) ) line.remove_suffix( 1 );
                if( line.ends_with( '\r' ) ) line.remove_suffix( 1 );
                ImGui::PushStyleColor( ImGuiCol_Text, diff_color( theme, line ) );
                if( line.empty() )
                    ImGui::NewLine();
                else
                    ImGui::TextUnformatted( line.data(), line.data() + line.size() );
                ImGui::PopStyleColor();
            }
        }
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
}

bool_t orbit::changes_panel::draw( orbit::theme_in_t theme )
{
    if( finish() ) return true;

    if( !notice_.empty() )
    {
        ImGui::PushStyleColor( ImGuiCol_Text, failed_ ? theme.negative : theme.accent );
        ImGui::TextWrapped( "%s", notice_.c_str() );
        ImGui::PopStyleColor();
    }

    if( !status_->error.empty() )
    {
        ImGui::TextColored( theme.warning, "Could not load Git status" );
        ImGui::TextWrapped( "%s", status_->error.c_str() );
        return false;
    }

    if( status_->conflicted )
        ImGui::TextColored( theme.warning, "Resolve all conflicts before committing." );
    if( busy() )
    {
        ImGui::TextDisabled( operation_ == action::commit ? "Committing..." : "Updating index..." );
    }

    ImGui::BeginDisabled( busy() );
    draw_files( theme );
    draw_editor( theme );
    ImGui::EndDisabled();
    return false;
}
