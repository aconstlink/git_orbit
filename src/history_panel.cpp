#include <history_panel.h>

#include <history_graph.h>
#include <orbit/core/pull.h>

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>

namespace
{
using namespace motor::core::types;
constexpr std::size_t page_size = 100;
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
    if( match == entries.end() )
    {
        reveal_ = history_->head.value_or( 0 );
        read_patch( entries[ *reveal_ ].id );
    }
    else if( !extending )
        reveal_ = std::size_t( match - entries.begin() );
}

void_t orbit::history_panel::read_patch( motor::string_in_t id )
{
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
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 5, 3 } );
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 5, 6 } );
    auto const width = ImGui::GetContentRegionAvail().x;
    auto const right = ImGui::GetCursorPosX() + width;
    bool_t const more = history_ && history_->has_more;
    bool_t const small = width < ( more ? 425.f : 325.f );
    bool_t const all = scope_ == orbit::core::history_scope::all_branches;
    char_cptr_t const label =
        all ? ( small ? "All" : "All branches" ) : ( small ? "Current" : "Current branch" );
    auto const scope_width =
        std::max( ImGui::CalcTextSize( small ? "Current" : "Current branch" ).x,
            ImGui::CalcTextSize( small ? "All" : "All branches" ).x );
    ImGui::SetNextItemWidth( scope_width + ImGui::GetFrameHeight() + 10.f );
    if( ImGui::BeginCombo( "##history-scope", label ) )
    {
        for( auto const scope : { orbit::core::history_scope::all_branches,
                 orbit::core::history_scope::current_branch } )
        {
            bool_t const active = scope == scope_;
            if( ImGui::Selectable( scope == orbit::core::history_scope::all_branches
                                       ? "All branches"
                                       : "Current branch",
                    active ) &&
                !active )
            {
                scope_ = scope;
                history_.reset();
                reveal_.reset();
                request_history( page_size );
            }
            if( active ) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine();
    if( show_scene_ ) theme.push_action();
    bool_t const toggle = ImGui::Button( "3D" );
    if( show_scene_ ) orbit::theme::pop_action();
    ImGui::SetItemTooltip( show_scene_ ? "Return to the commit list" : "Explore the graph in 3D" );
    if( toggle )
    {
        show_scene_ = !show_scene_;
        if( show_scene_ ) scene_.invalidate( true );
    }

    if( history_ && history_->head )
    {
        ImGui::SameLine();
        if( ImGui::Button( "HEAD" ) )
        {
            reveal_ = history_->head;
            auto const & id = history_->entries[ *reveal_ ].id;
            if( id != selected_ ) read_patch( id );
            if( show_scene_ ) scene_.focus( history_->graph, *reveal_ );
        }
        ImGui::SetItemTooltip( "Jump to the checked-out commit" );
    }
    // Keep Pull available in both history layouts, independent of the selected commit.
    auto const next_button = [ right ]( char_cptr_t const text, bool_t const align_right )
    {
        auto const width = ImGui::CalcTextSize( text ).x + 2.f * ImGui::GetStyle().FramePadding.x;
        auto const left = right - width;
        if( ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x <=
            ImGui::GetWindowPos().x + left )
            ImGui::SameLine();
        if( align_right ) ImGui::SetCursorPosX( std::max( ImGui::GetCursorPosX(), left ) );
    };

    auto const reason = status ? orbit::core::pull_unavailable( *status ) : "Reading Git status...";
    char_cptr_t const pull = busy() ? "Pulling..." : "Pull";
    next_button( pull, false );
    ImGui::BeginDisabled( busy() || reason != nullptr );
    if( ImGui::Button( pull ) )
    {
        dismiss_pull();
        pulling_ = std::async( std::launch::async,
            [ root = root_, status ]() { return orbit::core::pull_branch( root, *status ); } );
    }
    ImGui::EndDisabled();
    if( ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenDisabled ) )
    {
        if( reason )
            ImGui::SetTooltip( "%s", reason );
        else
            ImGui::SetTooltip(
                "Fast-forward %s from %s", status->branch.c_str(), status->upstream.c_str() );
    }

    if( history_ && history_->has_more )
    {
        char_cptr_t const button = small ? "More" : "Load more";
        next_button( button, true );
        ImGui::BeginDisabled( log_reader_.busy() );
        if( ImGui::Button( button ) ) request_history( history_->entries.size() + page_size );
        ImGui::EndDisabled();
        ImGui::SetItemTooltip( "Load the next %zu commits", page_size );
    }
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
    ImGui::PopStyleVar( 2 );
    if( !load_error_.empty() ) ImGui::TextColored( theme.warning, "%s", load_error_.c_str() );
}

void_t orbit::history_panel::draw_list( orbit::theme_in_t theme )
{
    auto const & entries = history_->entries;
    auto const space = ImGui::GetContentRegionAvail();
    auto const stride = 2.f * ImGui::GetTextLineHeight() + 14.f;
    auto const minimum = stride + 10.f;
    auto const maximum = std::max( minimum, space.y - 135.f );
    auto const height = std::clamp(
        std::min( space.y * .50f, stride * float_t( entries.size() ) + 10.f ), minimum, maximum );
    ImGui::SetNextWindowSizeConstraints( { space.x, minimum }, { space.x, maximum } );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 4, 4 } );
    if( ImGui::BeginChild( "##history-list", { 0, height },
            ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeY,
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_HorizontalScrollbar ) )
    {
        ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 0, 0 } );
        orbit::history_graph_t const graph( history_->graph.tracks.size(), stride );
        auto const width = std::max( graph.width + 156.f, ImGui::GetContentRegionAvail().x );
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
                bool_t const selected = selected_ == entry.id;
                ImGui::PushID( entry.id.c_str() );
                if( ImGui::Selectable( "##history-commit", selected,
                        ImGuiSelectableFlags_SelectOnNav, { width, stride } ) &&
                    !selected )
                    read_patch( entry.id );
                graph.draw_row( theme, entry, width );
                ImGui::PopID();
            }
        }
        graph.draw_tracks( theme, *history_, history_->graph, selected_ );
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void_t orbit::history_panel::draw_scene(
    orbit::theme_in_t theme, bool_ref_t pretty, orbit::scene_renderer_in_t render )
{
    auto const & entries = history_->entries;
    auto row =
        std::size_t( std::ranges::find( entries, selected_, &orbit::core::history_entry_t::id ) -
                     entries.begin() );
    if( row >= entries.size() ) return;
    auto const space = ImGui::GetContentRegionAvail();
    bool_t const stacked = space.x < 665.f;
    float_t const gap = ImGui::GetStyle().ItemSpacing.x;
    float_t const height = std::max( 190.f, space.y );
    auto const split = stacked ? ImVec2{ space.x, std::max( 180.f, height * .48f ) }
                               : ImVec2{ space.x * .58f, height };
    if( stacked )
        ImGui::SetNextWindowSizeConstraints(
            { space.x, 170.f }, { space.x, std::max( 170.f, height - 185.f ) } );
    else
        ImGui::SetNextWindowSizeConstraints( { 280.f, height }, { space.x - gap - 260.f, height } );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 7, 6 } );
    if( ImGui::BeginChild( stacked ? "##scene-above" : "##scene-beside", split,
            ImGuiChildFlags_Borders |
                ( stacked ? ImGuiChildFlags_ResizeY : ImGuiChildFlags_ResizeX ),
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                ImGuiWindowFlags_NoScrollWithMouse ) )
    {
        auto const pick = scene_.draw( theme, *history_, history_->graph, row, render );
        if( pick && *pick != row )
        {
            row = *pick;
            read_patch( entries[ row ].id );
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    reveal_ = row;

    if( !stacked ) ImGui::SameLine();
    if( ImGui::BeginChild( "##commit-details",
            { 0, stacked ? std::max( 170.f, ImGui::GetContentRegionAvail().y ) : height } ) )
    {
        auto const & entry = entries[ row ];
        ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 6, 6 } );
        ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 6, 2 } );
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont( theme.fonts.code(), 0.f );
        ImGui::TextColored( theme.accent, "%.12s", entry.id.c_str() );
        ImGui::SetItemTooltip( "%s", entry.id.c_str() );
        ImGui::PopFont();
        ImGui::SameLine();
        if( ImGui::Button( "Copy ID" ) ) ImGui::SetClipboardText( entry.id.c_str() );
        ImGui::PopStyleVar();
        ImGui::PushFont( theme.fonts.strong(), 0.f );
        ImGui::TextWrapped(
            "%.1024s", entry.subject.empty() ? "(no subject)" : entry.subject.c_str() );
        ImGui::PopFont();
        ImGui::PushStyleColor( ImGuiCol_Text, theme.muted );
        ImGui::TextWrapped( "%s   %.256s", entry.date.c_str(), entry.author.c_str() );
        ImGui::PopStyleColor();
        ImGui::Separator();
        ImGui::PopStyleVar();
        draw_patch( theme, pretty );
    }
    ImGui::EndChild();
}

void_t orbit::history_panel::draw_patch( orbit::theme_in_t theme, bool_ref_t pretty )
{
    if( auto patch = patch_reader_.take() ) preview_ = std::move( *patch );
    if( patch_reader_.busy() )
        ImGui::TextDisabled( "Reading commit diff..." );
    else if( !preview_.error.empty() )
        ImGui::TextColored( theme.warning, "%s", preview_.error.c_str() );
    else if( preview_.text.empty() )
        ImGui::TextDisabled( "This commit has no file changes." );
    else
        preview_.draw_patch(
            theme, pretty, "##history-patch", selected_.substr( 0, 8 ).c_str(), theme.info );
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
    else if( show_scene_ )
        draw_scene( theme, pretty, render );
    else
    {
        draw_list( theme );
        draw_patch( theme, pretty );
    }
}
