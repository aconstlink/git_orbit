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

constexpr ImVec4 mint{ 0.43f, 0.89f, 0.79f, 1.f };
constexpr ImVec4 amber{ 1.f, 0.78f, 0.49f, 1.f };
constexpr ImVec4 blue{ 0.59f, 0.76f, 1.f, 1.f };
constexpr ImVec4 red{ 1.f, 0.57f, 0.57f, 1.f };

constexpr orbit::core::change_kind groups[] = { orbit::core::change_kind::staged,
    orbit::core::change_kind::unstaged, orbit::core::change_kind::untracked };

auto const & paths_for( orbit::core::status_in_t status, orbit::core::change_kind const kind )
{
    if( kind == orbit::core::change_kind::staged ) return status.staged;
    if( kind == orbit::core::change_kind::unstaged ) return status.unstaged;
    return status.untracked;
}

ImVec4 change_color( orbit::core::change_kind const kind )
{
    if( kind == orbit::core::change_kind::staged ) return mint;
    if( kind == orbit::core::change_kind::unstaged ) return amber;
    return blue;
}

ImVec4 diff_color( std::string_view const line )
{
    if( line.starts_with( "@@" ) ) return blue;
    if( line.starts_with( '+' ) ) return mint;
    if( line.starts_with( '-' ) ) return red;
    return ImGui::GetStyleColorVec4( ImGuiCol_Text );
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

void_t orbit::changes_panel::start(
    action const operation, orbit::core::change_kind const kind, motor::string_in_t path )
{
    if( busy() ) return;

    operation_ = operation;
    motor::string_t message;
    if( operation == action::commit ) message = drafts_[ root_ ].data();
    motor::vector< orbit::core::stage_entry_t > files;
    if( operation == action::stage_selection || operation == action::unstage_selection )
    {
        auto const & side = operation == action::unstage_selection ? staged_ : worktree_;
        files.reserve( side.marked.size() );
        for( auto const & [ name, state ] : side.marked ) files.push_back( { state, name } );
    }

    invalidate_diff();
    notice_.clear();

    // Capture a stable snapshot. Writes run to completion even if the app closes.
    pending_ = std::async( std::launch::async,
        [ root = root_, reviewed = status_, operation, kind, path, message = std::move( message ),
            files = std::move( files ) ]()
    {
        if( operation == action::commit )
        {
            return orbit::core::commit_index( root, *reviewed, message );
        }
        if( operation == action::stage_selection )
            return orbit::core::stage_files( root, *reviewed, files );
        if( operation == action::unstage_selection )
            return orbit::core::unstage_files( root, *reviewed, files );
        return orbit::core::set_staged( root, *reviewed, kind, path );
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
    else if( operation_ == action::stage_selection )
    {
        worktree_ = {};
    }
    else if( operation_ == action::unstage_selection )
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
void_t orbit::changes_panel::toggle_or_extend(
    bool_t const staged, std::size_t const row, bool_t const range )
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

        if( range || !side.marked.contains( name ) )
            side.marked[ name ] = kind;
        else
            side.marked.erase( name );
    }
}

void_t orbit::changes_panel::draw_selection()
{
    if( status_->clean() ) return;

    auto const & style = ImGui::GetStyle();
    float_t const right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    auto const next_button = [ & ]( char_cptr_t const label, float_t const extra = 0.f )
    {
        auto const width = ImGui::CalcTextSize( label ).x + 2.f * style.FramePadding.x + extra;
        if( ImGui::GetItemRectMax().x + style.ItemSpacing.x + width <= right ) ImGui::SameLine();
    };

    bool_t const has_staged = !status_->staged.empty();
    auto const draw_action = [ & ]( bool_t const staged )
    {
        auto const & side = staged ? staged_ : worktree_;
        auto const count = motor::to_string( side.marked.size() );
        auto const label = staged ? "Unstage selected" : "Stage selected";
        auto const color =
            staged ? ImVec4( 0.09f, 0.40f, 0.35f, 1.f ) : ImVec4( 0.46f, 0.30f, 0.14f, 1.f );
        if( !staged && has_staged )
            next_button( label, style.ItemSpacing.x + ImGui::CalcTextSize( count.c_str() ).x );

        ImGui::BeginDisabled( side.marked.empty() );
        ImGui::PushStyleColor( ImGuiCol_Button, color );
        if( ImGui::SmallButton( label ) )
            start( staged ? action::unstage_selection : action::stage_selection,
                staged ? orbit::core::change_kind::staged : orbit::core::change_kind::unstaged );
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextColored( staged ? mint : amber, "%s", count.c_str() );
        ImGui::EndDisabled();
    };

    if( has_staged ) draw_action( true );
    if( !status_->unstaged.empty() || !status_->untracked.empty() ) draw_action( false );

    next_button( "Clear selection" );
    ImGui::BeginDisabled( staged_.marked.empty() && worktree_.marked.empty() );
    if( ImGui::SmallButton( "Clear selection" ) )
    {
        staged_ = {};
        worktree_ = {};
    }
    ImGui::EndDisabled();
}

void_t orbit::changes_panel::draw_group( bool_t const staged )
{
    auto const total =
        staged ? status_->staged.size() : status_->unstaged.size() + status_->untracked.size();
    if( total == 0 ) return;

    auto & side = staged ? staged_ : worktree_;
    auto const label = staged ? "Staged" : "Working tree";
    auto const color = staged ? mint : amber;
    auto const background = staged ? IM_COL32( 24, 66, 65, 255 ) : IM_COL32( 69, 53, 38, 255 );

    ImGui::PushID( label );
    ImGui::TableNextRow();
    ImGui::TableSetBgColor( ImGuiTableBgTarget_RowBg0, background );
    ImGui::TableNextColumn();
    auto const pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled( pos,
        { pos.x + 4.f, pos.y + ImGui::GetTextLineHeight() }, ImGui::GetColorU32( color ), 2.f );
    ImGui::TableNextColumn();
    ImGui::TextColored( color, "%s  %zu", label, total );

    ImGui::TableNextColumn();
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 2, 0 } );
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

void_t orbit::changes_panel::draw_rows( float_t const height )
{
    // Motor reports the two sides separately, without always sending ImGuiMod_* events.
    auto const & io = ImGui::GetIO();
    bool_t const shift = io.KeyShift || ImGui::IsKeyDown( ImGuiKey_LeftShift ) ||
                         ImGui::IsKeyDown( ImGuiKey_RightShift );
    bool_t const ctrl = io.KeyCtrl || ImGui::IsKeyDown( ImGuiKey_LeftCtrl ) ||
                        ImGui::IsKeyDown( ImGuiKey_RightCtrl );

    bool_t const compact = ImGui::GetContentRegionAvail().x < 390.f;
    float_t const label_width = compact ? 19.f : ImGui::CalcTextSize( "Untracked" ).x + 12.f;
    float_t const button_width = std::max( ImGui::CalcTextSize( "Select all" ).x + 4.f,
        ImGui::CalcTextSize( "Unstage" ).x + 2.f * ImGui::GetStyle().FramePadding.x );
    ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, { 6, 6 } );
    if( ImGui::BeginTable( "Changed paths", 3,
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings,
            { 0, height } ) )
    {
        ImGui::TableSetupColumn(
            "Mark", ImGuiTableColumnFlags_WidthFixed, ImGui::GetTextLineHeight() + 2 );
        ImGui::TableSetupColumn( "File", ImGuiTableColumnFlags_WidthStretch );
        ImGui::TableSetupColumn( "Index", ImGuiTableColumnFlags_WidthFixed, button_width );

        for( auto const kind : groups )
        {
            auto const & paths = paths_for( *status_, kind );
            auto const label = change_label( kind );
            bool_t const staged = kind == orbit::core::change_kind::staged;
            if( kind != orbit::core::change_kind::untracked ) draw_group( staged );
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
                            toggle_or_extend( staged, row, shift );
                        ImGui::PopStyleVar();
                        if( ImGui::IsItemHovered() )
                            ImGui::SetTooltip( "Select for %s. Shift selects a range.",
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
                                toggle_or_extend( staged, row, shift );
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

                    // The state and path share one selection target. The index button
                    // occupies its own column and never changes the selected row.
                    auto * draw = ImGui::GetWindowDrawList();
                    if( compact )
                        draw->AddCircleFilled( { pos.x + 5, pos.y + 9 }, 4,
                            ImGui::GetColorU32( change_color( kind ) ) );
                    else
                        draw->AddText( pos, ImGui::GetColorU32( change_color( kind ) ), label );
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
                            ImGui::SetTooltip( "%s   %s\nShift-click to select a range. Ctrl-click "
                                               "to toggle a file.",
                                label, text.c_str() );
                        else
                            ImGui::SetTooltip( "%s   %s", label, text.c_str() );
                    }

                    ImGui::TableNextColumn();
                    if( ImGui::SmallButton( staged ? "Unstage" : "Stage" ) )
                    {
                        start( staged ? action::unstage : action::stage, kind, path );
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

void_t orbit::changes_panel::draw_files()
{
    auto const & style = ImGui::GetStyle();
    float_t const toggle_width =
        ImGui::CalcTextSize( "Show diff" ).x + ImGui::GetFrameHeight() + style.ItemInnerSpacing.x;
    float_t const width = ImGui::GetContentRegionAvail().x;
    bool_t const fit = width >= 480.f;
    float_t const counts_width = fit ? width - toggle_width - style.ItemSpacing.x : width;
    if( ImGui::BeginTable( "Counts", 3, ImGuiTableFlags_SizingStretchSame, { counts_width, 0 } ) )
    {
        for( auto const kind : groups )
        {
            ImGui::TableNextColumn();
            if( fit ) ImGui::AlignTextToFramePadding();
            ImGui::TextColored( change_color( kind ), "%s  %zu", change_label( kind ),
                paths_for( *status_, kind ).size() );
        }
        ImGui::EndTable();
    }
    if( fit ) ImGui::SameLine();
    if( ImGui::Checkbox( "Show diff", &show_diff_ ) ) invalidate_diff();

    draw_selection();
    auto const space = ImGui::GetContentRegionAvail();
    bool_t const stacked = space.x < 600.f;
    bool_t const split = show_diff_ && !status_->clean();
    float_t const height = std::max( stacked && split ? 280.f : 144.f, space.y - 112.f );
    if( status_->clean() )
    {
        ImGui::TextColored( mint, "Working tree clean" );
        ImGui::Dummy( { 0, height - ImGui::GetTextLineHeightWithSpacing() } );
        return;
    }
    if( !show_diff_ )
    {
        draw_rows( height );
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
        draw_rows( 0 );
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    float_t const remaining = stacked ? height - ImGui::GetItemRectSize().y - gap.y : height;
    if( !stacked ) ImGui::SameLine();
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 10, 8 } );
    if( ImGui::BeginChild( "File diff", { 0, remaining }, ImGuiChildFlags_Borders ) )
    {
        read_selection();
        draw_diff();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void_t orbit::changes_panel::draw_editor()
{
    auto & message = drafts_[ root_ ];
    ImGui::Separator();
    ImGui::TextUnformatted( "Commit message" );
    ImGui::SameLine();
    ImGui::TextDisabled( "  %zu staged", status_->staged.size() );

    ImGui::PushID( &message );
    float_t const width = std::max( 80.f, ImGui::GetContentRegionAvail().x - 116.f );
    ImGui::InputTextMultiline( "##message", message.data(), message.size(), { width, 62 } );
    ImGui::PopID();
    ImGui::SameLine();

    bool_t const allowed = orbit::core::can_commit( *status_, message.data() );
    ImGui::BeginDisabled( !allowed );
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.09f, 0.40f, 0.35f, 1.f ) );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.12f, 0.50f, 0.42f, 1.f ) );
    if( ImGui::Button( "Commit", { 106, 62 } ) )
    {
        start( action::commit, orbit::core::change_kind::staged );
    }
    if( ImGui::IsItemHovered() )
        ImGui::SetTooltip( "Commit all staged changes in this repository" );
    ImGui::PopStyleColor( 2 );
    ImGui::EndDisabled();
}

void_t orbit::changes_panel::draw_diff()
{
    if( selected_path_.empty() )
    {
        ImGui::TextUnformatted( "File diff" );
        ImGui::PushStyleColor( ImGuiCol_Text, ImGui::GetStyleColorVec4( ImGuiCol_TextDisabled ) );
        ImGui::TextWrapped( "Select a file to review its changes." );
        ImGui::PopStyleColor();
        return;
    }

    ImGui::TextColored( change_color( selected_kind_ ), "%s", change_label( selected_kind_ ) );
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
        ImGui::PushStyleColor( ImGuiCol_Text, red );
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
                ImGui::PushStyleColor( ImGuiCol_Text, diff_color( line ) );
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

bool_t orbit::changes_panel::draw()
{
    if( finish() ) return true;

    if( !notice_.empty() )
    {
        ImGui::PushStyleColor( ImGuiCol_Text, failed_ ? red : mint );
        ImGui::TextWrapped( "%s", notice_.c_str() );
        ImGui::PopStyleColor();
    }

    if( !status_->error.empty() )
    {
        ImGui::TextColored( amber, "Could not load Git status" );
        ImGui::TextWrapped( "%s", status_->error.c_str() );
        return false;
    }

    if( status_->conflicted )
        ImGui::TextColored( amber, "Resolve all conflicts before committing." );
    if( busy() )
    {
        ImGui::TextDisabled( operation_ == action::commit ? "Committing..." : "Updating index..." );
    }

    ImGui::BeginDisabled( busy() );
    draw_files();
    draw_editor();
    ImGui::EndDisabled();
    return false;
}
