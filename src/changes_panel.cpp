#include <changes_panel.h>
#include <commit_destination.hpp>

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
constexpr float_t message_height = 48.f;

auto const & paths_for( orbit::core::status_in_t status, orbit::core::change_kind const kind )
{
    if( kind == orbit::core::change_kind::staged ) return status.staged;
    if( kind == orbit::core::change_kind::unstaged ) return status.unstaged;
    return status.untracked;
}

// Space permitting, keep the full action label and right-align it with the path column.
bool_t action_link( char_cptr_t const label, char_cptr_t const compact, float_t const right )
{
    auto const size = ImGui::CalcTextSize( label ).x;
    bool_t const shorten = right - size < ImGui::GetCursorPosX();
    char_cptr_t const text = shorten ? compact : label;
    ImGui::SetCursorPosX(
        std::max( ImGui::GetCursorPosX(), right - ImGui::CalcTextSize( text ).x ) );
    bool_t const clicked = ImGui::TextLink( text );
    if( shorten ) ImGui::SetItemTooltip( "%s", label );
    return clicked;
}

// Give the destination priority over the editor title in a narrow checkout.
bool_t draw_commit_destination( orbit::theme_in_t theme, orbit::core::status_in_t status )
{
    auto const left = ImGui::GetCursorPosX();
    auto const width = ImGui::GetContentRegionAvail().x;
    auto const label = orbit::fit_commit_destination( status, width );
    auto const offset = width - ImGui::CalcTextSize( label.c_str() ).x;
    if( offset >= ImGui::CalcTextSize( "Commit message" ).x + 16.f )
    {
        ImGui::TextUnformatted( "Commit message" );
        ImGui::SameLine();
    }
    ImGui::SetCursorPosX( left + std::max( 0.f, offset ) );
    bool_t clicked = false;
    if( status.detached )
    {
        ImGui::PushStyleColor( ImGuiCol_TextLink, theme.warning );
        clicked = ImGui::TextLink( label.c_str() );
        ImGui::PopStyleColor();
    }
    else
        ImGui::TextColored( theme.muted, "%s", label.c_str() );
    if( ImGui::BeginItemTooltip() )
    {
        ImGui::PushTextWrapPos( ImGui::GetFontSize() * 32.f );
        ImGui::TextUnformatted( status.detached ? "Detached HEAD" : "Current branch" );
        ImGui::TextUnformatted( status.detached ? status.head.c_str() : status.branch.c_str() );
        if( status.detached ) ImGui::TextUnformatted( "Click to choose or create a branch." );
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    return clicked;
}

// Keep the end of long paths visible. A filename can contain literal ImGui ID markers.
void_t draw_path( orbit::theme_in_t theme, motor::string_in_t path, bool_t const selected,
    bool_t const untracked )
{
    auto * draw = ImGui::GetWindowDrawList();
    auto const p = ImGui::GetItemRectMin();
    auto const q = ImGui::GetItemRectMax();
    float_t const center = ( p.y + q.y ) * .5f;
    float_t const x = p.x + 10.f;
    float_t right = q.x - 7.f;
    if( untracked )
    {
        right -= ImGui::CalcTextSize( "New" ).x;
        draw->AddText( { right, center - ImGui::GetFontSize() * .5f },
            ImGui::GetColorU32( theme.accent ), "New" );
        right -= 10.f;
    }
    ImGui::PushFont( selected ? theme.fonts.strong() : theme.fonts.body(), 18.f );
    float_t const y = center - ImGui::GetFontSize() * .5f;
    auto const width = ImGui::CalcTextSize( path.c_str() ).x;
    auto const color = ImGui::GetColorU32( ImGuiCol_Text );
    if( width > right - x )
    {
        draw->AddText( { x, y }, ImGui::GetColorU32( theme.muted ), "..." );
        draw->PushClipRect( { x + ImGui::CalcTextSize( "..." ).x, p.y }, { right, q.y }, true );
        draw->AddText( { right - width, y }, color, path.c_str() );
        draw->PopClipRect();
    }
    else
        draw->AddText( { x, y }, color, path.c_str() );
    ImGui::PopFont();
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
        // Restore only this checkout's selection. update() validates the
        // selected paths against its new status before any actions are enabled.
        if( !root_.empty() )
            selections_[ root_ ] = { std::move( staged_ ), std::move( worktree_ ), selected_kind_,
                std::move( selected_path_ ) };
        auto saved = selections_.extract( root );
        if( saved.empty() )
        {
            staged_ = {};
            worktree_ = {};
            selected_path_.clear();
        }
        else
        {
            staged_ = std::move( saved.mapped().staged );
            worktree_ = std::move( saved.mapped().worktree );
            selected_kind_ = saved.mapped().kind;
            selected_path_ = std::move( saved.mapped().path );
        }
    }
    root_ = root;
    status_.reset();
    notice_.clear();
}

void_t orbit::changes_panel::update( orbit::core::status_rref_t status )
{
    invalidate_diff();
    if( !status.detached && status.error.empty() && !status.branch.empty() )
        last_branch_[ root_ ] = status.branch;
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

orbit::core::repository_t orbit::changes_panel::take_worktree()
{
    return std::exchange( open_worktree_, {} );
}

void_t orbit::changes_panel::start( action const operation, bool_t const allow_detached )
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
        [ root = root_, reviewed = status_, operation, allow_detached,
            message = std::move( message ), files = std::move( files ) ]()
    {
        if( operation == action::commit )
        {
            return orbit::core::commit_index( root, *reviewed, message, allow_detached );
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
    else if( operation_ == action::recover )
        notice_ = "Branch attached. Review the destination before committing.";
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
    reading_.cancel();
    preview_ = {};
}

void_t orbit::changes_panel::read_selection()
{
    if( auto result = reading_.take() ) preview_ = std::move( *result );
    if( busy() || reading_.busy() || !show_diff_ || selected_path_.empty() ||
        !preview_.text.empty() || !preview_.error.empty() )
        return;

    reading_.request( [ root = root_, reviewed = status_, kind = selected_kind_,
                          path = selected_path_ ]( std::stop_token const & stop )
    {
        auto diff = orbit::core::read_diff( root, *reviewed, kind, path, stop );
        orbit::patch_preview_t result;
        if( stop.stop_requested() ) return result;

        if( diff.exit_code != 0 )
        {
            result.error = std::move( diff.error );
            if( result.error.empty() ) result.error = "Could not read the file diff.";
            return result;
        }

        result.text = std::move( diff.output );
        if( result.text.empty() ) result.text = "No textual differences.";
        result.index_patch( stop );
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

void_t orbit::changes_panel::draw_options( bool_ref_t pretty )
{
    ImGui::MenuItem( "Show diff", nullptr, &show_diff_ );
    ImGui::MenuItem( "Pretty", nullptr, &pretty );
}

void_t orbit::changes_panel::draw_title( orbit::theme_in_t theme, float_t const width )
{
    auto const start = ImGui::GetCursorPos();
    float_t right = start.x + width - 6.f;
    ImGui::SetCursorPos( { start.x + 6.f, start.y + 1.f } );
    ImGui::PushFont( theme.fonts.strong(), 24.f );
    ImGui::TextUnformatted( "Changes" );
    ImGui::PopFont();

    bool_t const marked = !staged_.marked.empty() || !worktree_.marked.empty();
    auto const x = start.x + 6.f + ImGui::GetItemRectSize().x + 8.f;
    if( !show_diff_ && !status_->clean() )
    {
        ImGui::SetCursorPos( { x + ( marked ? 50.f : 0.f ), start.y + 7.f } );
        if( action_link( "Show diff", "Diff", right ) ) show_diff_ = true;
        right = ImGui::GetItemRectMin().x - ImGui::GetWindowPos().x - 14.f;
    }
    if( marked )
    {
        ImGui::SetCursorPos( { x, start.y + 7.f } );
        if( action_link( "Clear selection", "Clear", right ) )
        {
            staged_ = {};
            worktree_ = {};
        }
    }
    ImGui::SetCursorPos( { start.x, start.y + 40.f } );
}

void_t orbit::changes_panel::draw_group( orbit::theme_in_t theme, bool_t const staged )
{
    auto const total =
        staged ? status_->staged.size() : status_->unstaged.size() + status_->untracked.size();
    if( total == 0 ) return;

    if( !staged && !status_->staged.empty() ) ImGui::Dummy( { 0, 12 } );
    auto const start = ImGui::GetCursorPos();
    float_t const width = ImGui::GetContentRegionAvail().x;
    auto const p = ImGui::GetCursorScreenPos();
    auto const label = staged ? "Staged" : "Working tree";
    ImGui::PushID( label );
    ImGui::SetCursorPos( { start.x + 6, start.y + 7 } );
    ImGui::PushFont( theme.fonts.strong(), 19.f );
    ImGui::Text( "%s (%zu)", label, total );
    ImGui::PopFont();
    ImGui::SetCursorPos( { start.x + ImGui::GetItemRectSize().x + 14, start.y + 10 } );
    if( action_link( "Select all", "All", start.x + width - 7 ) )
    {
        auto & side = staged ? staged_ : worktree_;
        for( auto const kind : groups )
        {
            if( ( kind == orbit::core::change_kind::staged ) != staged ) continue;
            for( auto const & path : paths_for( *status_, kind ) )
                if( !path.ends_with( '/' ) ) side.marked[ path ] = kind;
        }
    }
    ImGui::PopID();
    ImGui::GetWindowDrawList()->AddLine( { p.x + 6, p.y + 37 }, { p.x + width - 4, p.y + 37 },
        ImGui::GetColorU32( ImGuiCol_Border ) );
    ImGui::SetCursorPos( { start.x, start.y + 38 } );
}

void_t orbit::changes_panel::draw_rows( orbit::theme_in_t theme )
{
    auto const & io = ImGui::GetIO();
    bool_t const shift = io.KeyShift;
    bool_t const ctrl = io.KeyCtrl;
    auto const width = ImGui::GetContentRegionAvail().x;
    auto * draw = ImGui::GetWindowDrawList();
    constexpr float_t height = 32.f;
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 0, 0 } );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 0, 0 } );
    ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 3.f );
    ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.f );
    ImGui::PushStyleColor( ImGuiCol_FrameBg, ImVec4( 0, 0, 0, 0 ) );
    ImGui::PushStyleColor( ImGuiCol_BorderShadow, ImVec4( 0, 0, 0, 0 ) );
    auto outline = theme.muted;
    outline.w = 0.8f;
    for( auto const kind : groups )
    {
        auto const & paths = paths_for( *status_, kind );
        auto const label = change_label( kind );
        bool_t const staged = kind == orbit::core::change_kind::staged;
        bool_t const untracked = kind == orbit::core::change_kind::untracked;
        if( !untracked ) draw_group( theme, staged );
        auto & side = staged ? staged_ : worktree_;
        auto const offset = untracked ? status_->unstaged.size() : 0;
        ImGui::PushID( label );
        ImGuiListClipper clipper;
        clipper.Begin( int_t( paths.size() ), height );
        while( clipper.Step() )
        {
            for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
            {
                ImGui::PushID( i );
                auto const row = offset + std::size_t( i );
                auto const & path = paths[ i ];
                bool_t const eligible = !path.ends_with( '/' );
                bool_t checked = eligible && side.marked.contains( path );
                bool_t const selected = kind == selected_kind_ && path == selected_path_;
                auto const p = ImGui::GetCursorScreenPos();
                if( selected )
                {
                    draw->AddRectFilled( p, { p.x + width, p.y + height },
                        ImGui::GetColorU32( theme.file_selection ) );
                    draw->AddRectFilled(
                        p, { p.x + 4, p.y + height }, ImGui::GetColorU32( theme.accent ) );
                }
                else
                    draw->AddLine( { p.x + 6, p.y + height - 1 },
                        { p.x + width - 4, p.y + height - 1 },
                        ImGui::GetColorU32( ImGuiCol_Border ) );

                if( eligible )
                {
                    ImGui::SetCursorScreenPos( { p.x + 13, p.y + 8 } );
                    ImGui::PushStyleColor( ImGuiCol_Border, outline );
                    if( ImGui::Checkbox( "##mark", &checked ) )
                        set_checked( staged, row, shift, checked );
                    ImGui::PopStyleColor();
                    ImGui::SetItemTooltip( "Select for %s. Shift-click to check or clear a range.",
                        staged ? "unstaging" : "staging" );
                }

                ImGui::SetCursorScreenPos( { p.x + 35, p.y } );
                if( selected )
                    ImGui::PushStyleColor( ImGuiCol_HeaderHovered, theme.file_selection );
                if( ImGui::Selectable(
                        "##file", false, ImGuiSelectableFlags_SelectOnNav, { 0, height } ) )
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
                if( selected ) ImGui::PopStyleColor();
                auto const source = status_->renames.find( path );
                motor::string_t rename;
                if( staged && source != status_->renames.end() )
                    rename = source->second + " -> " + path;
                auto const & text = rename.empty() ? path : rename;
                draw_path( theme, text, selected, untracked );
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
    ImGui::PopStyleColor( 2 );
    ImGui::PopStyleVar( 4 );
}

void_t orbit::changes_panel::draw_files( orbit::theme_in_t theme, bool_ref_t pretty )
{
    auto const start = ImGui::GetCursorScreenPos();
    auto const space = ImGui::GetContentRegionAvail();
    bool_t const split = show_diff_ && !status_->clean();
    bool_t const stacked = split && space.x < stacked_width;
    constexpr float_t gap = 16.f;
    float_t const editor = 14.f + 19.f + ImGui::GetStyle().ItemSpacing.y + message_height + 8.f;
    float_t const height = std::max( stacked ? 288.f : 144.f, space.y - editor );
    ImVec2 list_size{ space.x, height };
    ImGuiChildFlags flags = ImGuiChildFlags_None;
    if( stacked )
    {
        flags = ImGuiChildFlags_ResizeY;
        list_size.y = height * 0.44f;
        ImGui::SetNextWindowSizeConstraints( { space.x, 120 }, { space.x, height - gap - 132 } );
    }
    else if( split )
    {
        flags = ImGuiChildFlags_ResizeX;
        list_size.x = std::max( 268.f, space.x * 0.37f );
        ImGui::SetNextWindowSizeConstraints( { 268, height }, { space.x - gap - 242, height } );
    }

    // Keep the title and draft in place while scrolling the list or resizing the preview.
    ImGui::PushStyleVar( ImGuiStyleVar_ChildRounding, 0.f );
    auto const id = stacked ? "Files above" : split ? "Files beside" : "Files only";
    if( ImGui::BeginChild( id, list_size, flags,
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) )
    {
        auto const width = ImGui::GetContentRegionAvail().x - ( split && !stacked ? 12.f : 0.f );
        ImGui::PushStyleColor( ImGuiCol_TextLink, theme.accent );
        draw_title( theme, width );
        if( status_->clean() )
            ImGui::TextColored( theme.accent, "Working tree clean" );
        else
        {
            if( ImGui::BeginChild( "Changed paths", { width, stacked ? -6.f : 0.f },
                    ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground ) )
                draw_rows( theme );
            ImGui::EndChild();
        }
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    if( split )
    {
        auto const edge = ImGui::GetItemRectMax();
        auto const line = ImGui::GetColorU32( ImGuiCol_Border );
        auto * draw = ImGui::GetWindowDrawList();
        if( stacked )
        {
            draw->AddLine( { start.x, edge.y - 1 }, { edge.x, edge.y - 1 }, line );
            ImGui::SetCursorScreenPos( { start.x, edge.y + gap } );
        }
        else
        {
            float_t const top = notice_.empty() && !status_->conflicted && !busy()
                                    ? ImGui::GetWindowPos().y
                                    : start.y;
            draw->AddLine( { edge.x - 1, top }, { edge.x - 1, edge.y }, line );
            ImGui::SameLine( 0, gap );
        }

        float_t const remaining = stacked ? start.y + height - edge.y - gap : height;
        if( ImGui::BeginChild( "File diff", { 0, remaining } ) )
        {
            read_selection();
            draw_diff( theme, pretty );
            if( ImGui::IsWindowHovered( ImGuiHoveredFlags_ChildWindows ) &&
                ImGui::IsMouseReleased( ImGuiMouseButton_Right ) )
                ImGui::OpenPopup( "Diff options" );
            if( ImGui::BeginPopup( "Diff options" ) )
            {
                draw_options( pretty );
                ImGui::EndPopup();
            }
        }
        ImGui::EndChild();
    }
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos( { start.x, start.y + height } );
}

void_t orbit::changes_panel::draw_editor( orbit::theme_in_t theme )
{
    auto & message = drafts_[ root_ ];
    auto const origin = ImGui::GetCursorScreenPos();
    auto const available = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine(
        origin, { origin.x + available, origin.y }, ImGui::GetColorU32( ImGuiCol_Border ) );
    ImGui::SetCursorScreenPos( { origin.x + 3.f, origin.y + 14.f } );
    ImGui::PushFont( theme.fonts.strong(), 19.f );
    if( draw_commit_destination( theme, *status_ ) )
        recovery_.open( root_, last_branch_[ root_ ], false );

    // Working tree checks take priority. Staged checks only control Unstage.
    bool_t const stage = !worktree_.marked.empty();
    auto const count = stage ? worktree_.marked.size() : status_->staged.size();
    auto const label = ( stage ? "Stage (" : "Commit (" ) + motor::to_string( count ) + ")";
    constexpr float_t gap = 2.f;
    constexpr float_t arrow_width = 32.f;
    constexpr float_t height = message_height;
    bool_t const menu = !staged_.marked.empty();
    float_t const action_width = std::max( available < 390.f ? 112.f : 152.f,
        ImGui::CalcTextSize( label.c_str() ).x + ( available < 390.f ? 16.f : 34.f ) +
            ( menu ? arrow_width + gap : 0.f ) );
    float_t const button_width = action_width - ( menu ? arrow_width + gap : 0.f );
    ImGui::PopFont();

    float_t const spacing = available < 390.f ? 8.f : 16.f;
    float_t const width = available - spacing - action_width;
    bool_t const stacked = width < 76.f;
    ImGui::PushID( &message );
    ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.f );
    // Center a short subject while leaving room for two lines in a longer draft.
    ImGui::PushFont( theme.fonts.body(), 18.f );
    bool_t const multiline =
        std::string_view( message.data() ).find( '\n' ) != std::string_view::npos;
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 12, multiline ? 6.f : 15.f } );
    ImGui::PushStyleColor( ImGuiCol_FrameBg, ImGui::GetStyleColorVec4( ImGuiCol_ChildBg ) );
    ImGui::InputTextMultiline(
        "##message", message.data(), message.size(), { stacked ? available : width, height } );
    ImGui::PopStyleColor();
    ImGui::PopStyleVar( 2 );
    ImGui::PopFont();
    ImGui::PopID();
    if( !stacked ) ImGui::SameLine( 0, spacing );

    // A fast refresh between clicks on Stage must not turn a double-click into a commit.
    bool_t const allow_commit = ImGui::GetMouseClickedCount( ImGuiMouseButton_Left ) <= 1 &&
                                orbit::core::can_commit( *status_, message.data() );
    theme.push_action( stage );
    ImGui::PushFont( theme.fonts.strong(), 19.f );
    ImGui::BeginDisabled( !stage && !allow_commit );
    if( ImGui::Button( label.c_str(), { button_width, height } ) )
    {
        if( !stage && status_->detached )
            recovery_.open( root_, last_branch_[ root_ ], true );
        else
            start( stage ? action::stage : action::commit );
    }
    ImGui::EndDisabled();
    ImGui::PopFont();
    orbit::theme::pop_action();
    ImGui::SetItemTooltip( stage ? "Stage checked working tree files"
                                 : "Commit all staged changes, including unchecked files" );

    auto const decision = recovery_.draw( theme, *status_ );
    switch( decision )
    {
    case orbit::head_recovery::choice::create:
    case orbit::head_recovery::choice::attach:
        operation_ = action::recover;
        notice_.clear();
        invalidate_diff();
        pending_ = recovery_.start( decision );
        break;
    case orbit::head_recovery::choice::open_worktree:
        open_worktree_ = recovery_.worktree();
        break;
    case orbit::head_recovery::choice::commit:
        start( action::commit, true );
        break;
    case orbit::head_recovery::choice::none:
        break;
    }

    if( !menu ) return;
    ImGui::SameLine( 0, gap );
    theme.push_action( stage );
    if( ImGui::Button( "##index_menu", { arrow_width, height } ) )
        ImGui::OpenPopup( "Index actions" );
    auto const min = ImGui::GetItemRectMin();
    float_t const x = min.x + arrow_width * 0.5f;
    float_t const y = min.y + height * 0.5f;
    ImGui::GetWindowDrawList()->AddTriangleFilled(
        { x - 5, y - 3 }, { x + 5, y - 3 }, { x, y + 3 }, ImGui::GetColorU32( ImGuiCol_Text ) );
    orbit::theme::pop_action();
    ImGui::SetItemTooltip( "Unstage selected files" );

    if( ImGui::BeginPopup( "Index actions" ) )
    {
        auto const unstage = "Unstage selected (" + motor::to_string( staged_.marked.size() ) + ")";
        if( ImGui::MenuItem( unstage.c_str(), nullptr, false, !staged_.marked.empty() ) )
            start( action::unstage );
        ImGui::EndPopup();
    }
}

void_t orbit::changes_panel::draw_diff( orbit::theme_in_t theme, bool_ref_t pretty )
{
    if( selected_path_.empty() )
    {
        ImGui::PushFont( theme.fonts.strong(), 24.f );
        ImGui::TextUnformatted( "File diff" );
        ImGui::PopFont();
        ImGui::PushStyleColor( ImGuiCol_Text, ImGui::GetStyleColorVec4( ImGuiCol_TextDisabled ) );
        ImGui::TextWrapped( "Select a file to review its changes." );
        ImGui::PopStyleColor();
        return;
    }

    if( !preview_.error.empty() )
    {
        ImGui::PushStyleColor( ImGuiCol_Text, theme.negative );
        ImGui::TextWrapped( "%s", preview_.error.c_str() );
        ImGui::PopStyleColor();
        return;
    }
    if( preview_.text.empty() )
    {
        if( !busy() ) ImGui::TextDisabled( "Reading diff..." );
        return;
    }

    preview_.draw_patch(
        theme, pretty, "Patch", selected_path_.c_str(), change_label( selected_kind_ ) );
}

bool_t orbit::changes_panel::draw( orbit::theme_in_t theme, bool_ref_t pretty )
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
        ImGui::TextDisabled( "%s", operation_ == action::commit    ? "Committing..."
                                   : operation_ == action::recover ? "Attaching branch..."
                                                                   : "Updating index..." );
    }

    ImGui::BeginDisabled( busy() );
    draw_files( theme, pretty );
    draw_editor( theme );
    ImGui::EndDisabled();
    return false;
}
