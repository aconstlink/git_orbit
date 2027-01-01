#include <history_panel.h>

#include <history_graph.h>
#include <orbit/core/pull.h>

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <exception>
#include <utility>

namespace
{
using namespace motor::core::types;
constexpr std::size_t page_size = 100;

// The view toggle, branch filter and Git actions share a single toolbar.
constexpr float_t control_height = 30.f;
constexpr float_t mode_width = 42.f;

bool_t draw_modes( orbit::theme_in_t theme, bool_t const scene )
{
    auto const pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled( pos,
        { pos.x + 2.f * mode_width + 4.f, pos.y + control_height },
        ImGui::GetColorU32( ImGuiCol_FrameBg ), 6.f );
    auto const button = [ & ]( bool_t const graph )
    {
        bool_t const active = scene == graph;
        ImGui::PushStyleColor(
            ImGuiCol_Button, active ? theme.file_selection : ImVec4{ 0, 0, 0, 0 } );
        ImGui::PushStyleColor( ImGuiCol_Text, active ? theme.accent : theme.muted );
        ImGui::PushFont( active ? theme.fonts.strong() : theme.fonts.body(), 16.f );
        bool_t const click = ImGui::Button( graph ? "3D" : "2D", { mode_width, control_height } );
        ImGui::PopFont();
        ImGui::PopStyleColor( 2 );
        ImGui::SetItemTooltip( graph ? "Explore the graph in 3D" : "Show the commit list" );
        return click && !active;
    };
    bool_t const list = button( false );
    ImGui::SameLine( 0, 4.f );
    return button( true ) || list;
}

void_t draw_scope( orbit::core::history_scope & scope, float_t const width )
{
    bool_t const short_label = width < ImGui::CalcTextSize( "Current branch" ).x + 38.f;
    auto const preview = scope == orbit::core::history_scope::all_branches
                             ? ( short_label ? "All" : "All branches" )
                             : ( short_label ? "Current" : "Current branch" );
    auto const pos = ImGui::GetCursorScreenPos();
    ImGui::SetNextItemWidth( width );
    ImGui::SetNextWindowSizeConstraints(
        { ImGui::CalcTextSize( "Current branch" ).x + 42.f, 0 }, { FLT_MAX, FLT_MAX } );
    if( ImGui::BeginCombo( "##history-scope", preview, ImGuiComboFlags_NoArrowButton ) )
    {
        for( auto const item : { orbit::core::history_scope::all_branches,
                 orbit::core::history_scope::current_branch } )
        {
            bool_t const active = item == scope;
            if( ImGui::Selectable( item == orbit::core::history_scope::all_branches
                                       ? "All branches"
                                       : "Current branch",
                    active ) )
                scope = item;
            if( active ) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    auto * draw = ImGui::GetWindowDrawList();
    auto const x = pos.x + width - 16.f;
    auto const y = pos.y + control_height * .5f;
    draw->PathLineTo( { x - 5, y - 2 } );
    draw->PathLineTo( { x, y + 3 } );
    draw->PathLineTo( { x + 5, y - 2 } );
    draw->PathStroke( ImGui::GetColorU32( ImGuiCol_TextDisabled ), 1.6f );
}

bool_t pull_button( orbit::theme_in_t theme, bool_t const busy, char_cptr_t const reason,
    float_t const width, bool_t const icon )
{
    if( !reason ) theme.push_action();
    ImGui::BeginDisabled( busy || reason );
    ImGui::PushFont( theme.fonts.strong(), 16.f );
    bool_t const clicked = ImGui::Button( "##pull", { width, control_height } );
    auto const p = ImGui::GetItemRectMin();
    auto * draw = ImGui::GetWindowDrawList();
    auto const ink = ImGui::GetColorU32( ImGuiCol_Text );
    char_cptr_t const label = busy ? ( icon ? "Pulling..." : "..." ) : "Pull";
    auto const size = ImGui::CalcTextSize( label );
    auto const mid = p.y + control_height * .5f;
    auto const left = p.x + ( width - size.x ) * .5f;
    if( icon && !busy )
    {
        auto const x = left - 4.f;
        draw->AddLine( { x, mid - 7 }, { x, mid + 2 }, ink, 1.7f );
        draw->PathLineTo( { x - 5, mid - 1 } );
        draw->PathLineTo( { x, mid + 4 } );
        draw->PathLineTo( { x + 5, mid - 1 } );
        draw->PathStroke( ink, 1.7f );
        draw->AddLine( { x - 6, mid + 7 }, { x + 6, mid + 7 }, ink, 1.7f );
    }
    draw->AddText( { left + ( icon && !busy ? 11.f : 0.f ), mid - size.y * .5f }, ink, label );
    ImGui::PopFont();
    ImGui::EndDisabled();
    if( !reason ) orbit::theme::pop_action();
    return clicked;
}

// Keep the patch reachable even with a very long single-line commit subject.
void_t draw_subject( orbit::theme_in_t theme, orbit::core::history_entry_in_t entry )
{
    float_t const width = ImGui::GetContentRegionAvail().x;
    ImGui::PushFont( theme.fonts.strong(), width >= 360.f ? 22.f : 20.f );
    auto const subject = entry.subject.empty() ? "(no subject)" : entry.subject.c_str();
    auto const end =
        subject + ( entry.subject.empty() ? sizeof( "(no subject)" ) - 1 : entry.subject.size() );
    auto const second =
        ImGui::GetFont()->CalcWordWrapPosition( ImGui::GetFontSize(), subject, end, width );
    if( second < end &&
        ImGui::GetFont()->CalcWordWrapPosition( ImGui::GetFontSize(), second, end, width ) < end )
    {
        char_cptr_t remaining;
        auto const dots = ImGui::CalcTextSize( "..." ).x;
        ImGui::GetFont()->CalcTextSizeA(
            ImGui::GetFontSize(), width - dots, 0.f, second, end, &remaining );
        auto const title = motor::string_t( subject, remaining ) + "...";
        ImGui::TextWrapped( "%s", title.c_str() );
        if( ImGui::BeginItemTooltip() )
        {
            ImGui::PushTextWrapPos(
                std::min( ImGui::GetFontSize() * 28.f, ImGui::GetIO().DisplaySize.x - 56.f ) );
            ImGui::Text( "%.1024s", subject );
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }
    else
        ImGui::TextWrapped( "%s", subject );
    ImGui::PopFont();
}

void_t draw_metadata( orbit::theme_in_t theme, orbit::core::history_entry_in_t entry )
{
    auto const start = ImGui::GetCursorPos();
    float_t const width = ImGui::GetContentRegionAvail().x;
    ImGui::PushFont( theme.fonts.code(), 15.f );
    auto const hash = entry.id.substr( 0, 8 );
    auto const copy_width = ImGui::CalcTextSize( hash.c_str() ).x + 36.f;
    ImGui::PopFont();

    float_t const date_width = ImGui::CalcTextSize( entry.date.c_str() ).x;
    float_t const author_width = ImGui::CalcTextSize( entry.author.c_str() ).x;
    bool_t const wrap = width < copy_width + date_width + author_width + 28.f;
    float_t const room = width - date_width - 18.f - ( wrap ? 0.f : copy_width + 10.f );
    auto const author = orbit::fit_name( entry.author, room );
    ImGui::SetCursorPosY( start.y + 5.f );
    ImGui::TextColored( theme.muted, "%s", author.c_str() );
    if( author != entry.author ) ImGui::SetItemTooltip( "%.256s", entry.author.c_str() );
    auto const end = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddCircleFilled(
        { end.x + 9.f, end.y - 7.f }, 1.3f, ImGui::GetColorU32( theme.muted ) );
    ImGui::SameLine( 0, 18.f );
    ImGui::TextColored( theme.muted, "%s", entry.date.c_str() );

    if( wrap )
        ImGui::SetCursorPos( { start.x, start.y + 25.f } );
    else
        ImGui::SetCursorPos( { start.x + width - copy_width, start.y } );
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4{ 0, 0, 0, 0 } );
    if( ImGui::Button( "##copy-commit", { copy_width, 26.f } ) )
        ImGui::SetClipboardText( entry.id.c_str() );
    ImGui::PopStyleColor();
    auto const p = ImGui::GetItemRectMin();
    auto const color = ImGui::GetColorU32( ImGui::IsItemHovered() ? theme.accent : theme.muted );
    ImGui::PushFont( theme.fonts.code(), 15.f );
    ImGui::GetWindowDrawList()->AddText( { p.x + 5.f, p.y + 5.f }, color, hash.c_str() );
    ImGui::PopFont();
    orbit::draw_copy_icon( { p.x + copy_width - 13.f, p.y + 13.f }, color );
    ImGui::SetItemTooltip( "Copy full commit ID\n%s", entry.id.c_str() );
    if( entry.parents.size() > 1 )
    {
        ImGui::PushStyleColor( ImGuiCol_Text, theme.muted );
        ImGui::TextWrapped( "Merge compared with the first parent" );
        ImGui::PopStyleColor();
    }
}
} // namespace

void_t orbit::history_panel::select( orbit::core::path_in_t root )
{
    if( root_ != root ) scope_ = orbit::core::history_scope::all_branches;
    root_ = root;
    refresh();
}

void_t orbit::history_panel::refresh()
{
    log_reader_.cancel();
    patch_reader_.cancel();
    history_.reset();
    reveal_.reset();
    load_error_.clear();
    selected_.clear();
    preview_ = {};
}

void_t orbit::history_panel::request_history( std::size_t const limit )
{
    load_error_.clear();
    log_reader_.request( [ root = root_, scope = scope_, limit ]( std::stop_token const & stop )
    {
        snapshot result{ orbit::core::read_history( root, stop, scope, limit ), {}, {} };
        if( result.error.empty() && !stop.stop_requested() )
        {
            result.graph = orbit::core::layout_history( result, stop );
            auto const head =
                std::ranges::find( result.entries, true, &orbit::core::history_entry_t::head );
            if( head != result.entries.end() )
                result.head = std::size_t( head - result.entries.begin() );
        }
        return result;
    } );
}

void_t orbit::history_panel::update_history()
{
    auto next = log_reader_.take();
    if( !next )
    {
        if( !history_ && !log_reader_.busy() ) request_history( page_size );
        return;
    }

    // Keep the existing graph and patch usable if loading more fails.
    bool_t const extending = history_.has_value();
    if( extending && !next->error.empty() )
    {
        load_error_ = std::move( next->error );
        return;
    }
    history_ = std::move( next );
    scene_.invalidate( !extending );
    auto const & entries = history_->entries;
    if( entries.empty() )
    {
        patch_reader_.cancel();
        selected_.clear();
        preview_ = {};
        return;
    }

    auto const match = std::ranges::find( entries, selected_, &orbit::core::history_entry_t::id );
    bool_t const found = match != entries.end();
    auto const row = found ? std::size_t( match - entries.begin() ) : history_->head.value_or( 0 );
    if( !extending || !found ) reveal_ = row;
    select_row( row );
}

void_t orbit::history_panel::select_row( std::size_t const row )
{
    // Resolve the stable commit ID once per snapshot, even when Load more moves a row.
    row_ = row;
    auto const & id = history_->entries[ row ].id;
    if( selected_ == id ) return;
    selected_ = id;
    preview_ = {};
    patch_reader_.request( [ root = root_, id ]( std::stop_token const & stop )
    {
        auto diff = orbit::core::read_commit_diff( root, id, stop );
        orbit::patch_preview_t result;
        if( stop.stop_requested() ) return result;
        if( diff.exit_code != 0 )
        {
            result.error = std::move( diff.error );
            if( result.error.empty() ) result.error = "Unable to load commit diff.";
            return result;
        }
        result.truncated = diff.truncated;
        result.text = std::move( diff.output );
        result.index_patch( stop );
        return result;
    } );
}

bool_t orbit::history_panel::finish_pull()
{
    if( !busy() || pulling_.wait_for( std::chrono::seconds( 0 ) ) != std::future_status::ready )
        return false;

    try
    {
        pull_result_ = pulling_.get();
    } catch( std::exception const & )
    {
        pull_result_ = { -1, {}, "Could not verify the pull. Review History before retrying." };
    }
    notice_until_ = ImGui::GetTime() + 5.0;
    return true;
}

void_t orbit::history_panel::draw_controls(
    orbit::theme_in_t theme, std::shared_ptr< orbit::core::status_t const > const & status )
{
    auto const start = ImGui::GetCursorPos();
    float_t const width = ImGui::GetContentRegionAvail().x;
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 10, 7 } );
    ImGui::PushFont( theme.fonts.strong(), 24.f );
    ImGui::SetCursorPos( { start.x + 5.f, start.y + 2.f } );
    ImGui::TextUnformatted( "History" );
    float_t const title = ImGui::GetItemRectSize().x + 22.f;
    ImGui::PopFont();

    constexpr float_t modes = 2.f * mode_width + 4.f;
    bool_t const compact = width < 285.f;
    float_t const head_width = ImGui::CalcTextSize( "HEAD" ).x + 20.f;
    float_t const pull_width = compact ? 62.f : 92.f;
    float_t const actions = pull_width + head_width + 10.f;
    float_t const combo = ImGui::CalcTextSize( "Current branch" ).x + 42.f;
    bool_t const wrap = title + combo + modes + actions + 40.f > width;
    float_t const row = start.y + ( wrap ? control_height + 10.f : 0.f );
    ImGui::SetCursorPos( { start.x + title, start.y } );
    auto const previous = scope_;
    draw_scope( scope_, std::min( combo, width - title ) );
    if( previous != scope_ )
    {
        history_.reset();
        reveal_.reset();
        request_history( page_size );
    }

    auto const modes_x = wrap ? start.x : start.x + title + combo + 16.f;
    ImGui::SetCursorPos( { modes_x, row } );
    if( draw_modes( theme, show_scene_ ) )
    {
        show_scene_ = !show_scene_;
        if( show_scene_ ) scene_.invalidate( true );
    }

    // Keep Pull anchored at the right edge, even if HEAD is outside the loaded range.
    auto const right = start.x + width;
    auto const actions_y =
        modes_x + modes + 6.f > right - actions ? row + control_height + 8.f : row;
    if( history_ && history_->head )
    {
        ImGui::SetCursorPos( { right - actions, actions_y } );
        if( ImGui::Button( "HEAD", { head_width, control_height } ) )
        {
            reveal_ = history_->head;
            select_row( *reveal_ );
            if( show_scene_ ) scene_.focus( history_->graph, *reveal_ );
        }
        ImGui::SetItemTooltip( "Jump to the checked-out commit" );
    }
    ImGui::SetCursorPos( { right - pull_width, actions_y } );
    auto const reason = status ? orbit::core::pull_unavailable( *status ) : "Reading Git status...";
    if( pull_button( theme, busy(), reason, pull_width, !compact ) )
    {
        dismiss_pull();
        pulling_ = std::async( std::launch::async,
            [ root = root_, status ]() { return orbit::core::pull_branch( root, *status ); } );
    }
    if( ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenDisabled ) )
    {
        if( reason )
            ImGui::SetTooltip( "%s", reason );
        else
            ImGui::SetTooltip(
                "Fast-forward %s from %s", status->branch.c_str(), status->upstream.c_str() );
    }
    ImGui::PopStyleVar();
    if( !pull_result_.error.empty() )
    {
        if( ImGui::SmallButton( "Dismiss" ) ) dismiss_pull();
        ImGui::SameLine();
        ImGui::PushStyleColor( ImGuiCol_Text, theme.warning );
        ImGui::TextWrapped( "%s", pull_result_.error.c_str() );
        ImGui::PopStyleColor();
    }
    else if( !pull_result_.output.empty() && ImGui::GetTime() < notice_until_ )
        ImGui::TextColored( theme.accent, "%s", pull_result_.output.c_str() );
    if( !load_error_.empty() )
    {
        ImGui::PushStyleColor( ImGuiCol_Text, theme.warning );
        ImGui::TextWrapped( "%s", load_error_.c_str() );
        ImGui::PopStyleColor();
    }
    ImGui::Separator();
}

void_t orbit::history_panel::draw_list( orbit::theme_in_t theme )
{
    auto const & entries = history_->entries;
    constexpr float_t stride = 56.f;
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 0, 0 } );
    ImGui::PushStyleColor( ImGuiCol_Header, theme.file_selection );
    orbit::history_graph_t const graph( history_->graph.tracks.size(), stride );
    auto const width = std::max( graph.width + 184.f, ImGui::GetContentRegionAvail().x );
    if( reveal_ )
    {
        ImGui::SetScrollY( std::max(
            0.f, ( float_t( *reveal_ ) + .5f ) * stride - ImGui::GetWindowHeight() * .5f ) );
        ImGui::SetScrollX( 0.f );
        reveal_.reset();
    }
    ImGuiListClipper clipper;
    clipper.Begin( int_t( entries.size() ), stride );
    while( clipper.Step() )
    {
        for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
        {
            auto const & entry = entries[ i ];
            bool_t const selected = row_ == std::size_t( i );
            ImGui::PushID( entry.id.c_str() );
            if( selected ) ImGui::PushStyleColor( ImGuiCol_HeaderHovered, theme.file_selection );
            if( ImGui::Selectable( "##history-commit", selected, ImGuiSelectableFlags_SelectOnNav,
                    { width, stride } ) )
                select_row( std::size_t( i ) );
            if( selected )
            {
                ImGui::PopStyleColor();
                auto const p = ImGui::GetItemRectMin();
                ImGui::GetWindowDrawList()->AddRectFilled(
                    p, { p.x + 4.f, p.y + stride }, ImGui::GetColorU32( theme.accent ) );
            }
            graph.draw_row( theme, entry, width, selected );
            ImGui::PopID();
        }
    }
    graph.draw_tracks( theme, *history_, history_->graph, selected_ );
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void_t orbit::history_panel::draw_graph(
    orbit::theme_in_t theme, orbit::scene_renderer_in_t render, bool_t const stacked )
{
    auto const space = ImGui::GetContentRegionAvail();
    float_t const width = space.x - ( stacked ? 0.f : 10.f );
    float_t const footer = history_->has_more ? 36.f : 0.f;
    float_t const height = space.y - footer - ( stacked ? 6.f : 0.f );
    auto const flags = show_scene_
                           ? ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
                           : ImGuiWindowFlags_HorizontalScrollbar;
    if( ImGui::BeginChild( show_scene_ ? "##scene" : "##commits", { width, height },
            ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | flags ) )
    {
        if( show_scene_ )
        {
            auto const pick = scene_.draw( theme, *history_, history_->graph, row_, render );
            if( pick ) select_row( *pick );
            reveal_ = row_;
        }
        else
            draw_list( theme );
    }
    ImGui::EndChild();
    if( !history_->has_more ) return;

    auto const edge = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddLine( { edge.x - width, edge.y + 1 }, { edge.x, edge.y + 1 },
        ImGui::GetColorU32( ImGuiCol_Border ) );
    ImGui::SetCursorScreenPos( { edge.x - width + 5.f, edge.y + 10.f } );
    ImGui::TextColored( theme.muted, "%zu commits", history_->entries.size() );
    char_cptr_t const label = log_reader_.busy() ? "Loading..." : "Load more";
    ImGui::SetCursorScreenPos( { edge.x - ImGui::CalcTextSize( label ).x - 6.f, edge.y + 10.f } );
    ImGui::BeginDisabled( log_reader_.busy() );
    ImGui::PushStyleColor( ImGuiCol_TextLink, theme.accent );
    if( ImGui::TextLink( label ) ) request_history( history_->entries.size() + page_size );
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    ImGui::SetItemTooltip( "Load the next %zu commits", page_size );
}

void_t orbit::history_panel::draw_details( orbit::theme_in_t theme, bool_ref_t pretty )
{
    auto const & entry = history_->entries[ row_ ];
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 8, 5 } );
    draw_subject( theme, entry );
    draw_metadata( theme, entry );
    ImGui::PopStyleVar();
    ImGui::Separator();

    if( auto patch = patch_reader_.take() ) preview_ = std::move( *patch );
    if( patch_reader_.busy() )
        ImGui::TextDisabled( "Reading commit diff..." );
    else if( !preview_.error.empty() )
        ImGui::TextColored( theme.warning, "%s", preview_.error.c_str() );
    else if( preview_.text.empty() )
        ImGui::TextDisabled( "This commit has no file changes." );
    else
        preview_.draw_patch( theme, pretty, "##history-patch" );
}

void_t orbit::history_panel::draw_split(
    orbit::theme_in_t theme, bool_ref_t pretty, orbit::scene_renderer_in_t render )
{
    auto const start = ImGui::GetCursorScreenPos();
    auto const space = ImGui::GetContentRegionAvail();
    constexpr float_t gap = 16.f;
    bool_t const stacked = space.x < 665.f;
    float_t const min_graph = show_scene_ ? 184.f : 148.f;
    float_t const height = std::max( stacked ? min_graph + gap + 225.f : 240.f, space.y );
    ImVec2 size{ space.x, height };
    if( stacked )
    {
        size.y = std::max( min_graph, height * .44f );
        ImGui::SetNextWindowSizeConstraints(
            { space.x, min_graph }, { space.x, height - gap - 225.f } );
    }
    else
    {
        size.x = space.x * ( show_scene_ ? .52f : .45f );
        ImGui::SetNextWindowSizeConstraints( { 286.f, height }, { space.x - gap - 282.f, height } );
    }

    // Both graph modes use the same selected commit and the same patch pane.
    ImGui::PushStyleVar( ImGuiStyleVar_ChildRounding, 0.f );
    if( ImGui::BeginChild( stacked ? "History above" : "History beside", size,
            stacked ? ImGuiChildFlags_ResizeY : ImGuiChildFlags_ResizeX,
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) )
        draw_graph( theme, render, stacked );
    ImGui::EndChild();
    auto const edge = ImGui::GetItemRectMax();
    auto const rule = ImGui::GetColorU32( ImGuiCol_Border );
    auto * draw = ImGui::GetWindowDrawList();
    if( stacked )
    {
        draw->AddLine( { start.x, edge.y - 1 }, { edge.x, edge.y - 1 }, rule );
        ImGui::SetCursorScreenPos( { start.x, edge.y + gap } );
    }
    else
    {
        draw->AddLine( { edge.x - 1, start.y - 10.f }, { edge.x - 1, edge.y }, rule );
        ImGui::SameLine( 0, gap );
    }
    float_t const remaining = stacked ? start.y + height - edge.y - gap : height;
    if( ImGui::BeginChild( "##commit-details", { 0, remaining } ) ) draw_details( theme, pretty );
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void_t orbit::history_panel::draw( orbit::theme_in_t theme, bool_ref_t pretty,
    std::shared_ptr< orbit::core::status_t const > const & status,
    orbit::scene_renderer_in_t render )
{
    if( root_.empty() ) return;
    update_history();
    draw_controls( theme, status );
    if( !history_ )
        ImGui::TextDisabled( "Reading commit history..." );
    else if( !history_->error.empty() )
        ImGui::TextColored( theme.warning, "%s", history_->error.c_str() );
    else if( history_->entries.empty() )
        ImGui::TextDisabled( scope_ == orbit::core::history_scope::current_branch
                                 ? "No commits yet on this branch."
                                 : "No commits yet." );
    else
        draw_split( theme, pretty, render );
}
