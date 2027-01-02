#include <workspace.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

motor::string_t utf8( orbit::core::path_in_t path )
{
    auto const bytes = path.u8string();
    return { bytes.begin(), bytes.end() };
}

void_t configure()
{
    auto & io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    auto & style = ImGui::GetStyle();
    style.WindowPadding = { 20, 18 };
    style.WindowBorderSize = 0;
    style.FramePadding = { 12, 9 };
    style.ItemSpacing = { 10, 10 };
    style.FrameRounding = 6;
    style.ScrollbarSize = 10;
}

// The star has its own hit target so pinning never switches the active checkout.
bool_t favorite_button( orbit::theme_in_t theme, bool_t const pinned )
{
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0, 0, 0, 0 ) );
    // Do not offset the adjacent selectable by a button's text baseline.
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, { 0, 0 } );
    bool_t const clicked = ImGui::Button( "##favorite", { 32, 32 } );
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if( !ImGui::IsItemVisible() ) return clicked;
    auto const pos = ImGui::GetItemRectMin();
    auto * draw = ImGui::GetWindowDrawList();
    auto const color =
        ImGui::GetColorU32( pinned || ImGui::IsItemHovered() ? theme.warning : theme.muted );
    for( int_t i = 0; i < 10; ++i )
    {
        float_t const a = i * 0.62831853f;
        float_t const radius = i % 2 == 0 ? 9.f : 4.5f;
        draw->PathLineTo(
            { pos.x + 16.f + radius * std::sin( a ), pos.y + 16.f - radius * std::cos( a ) } );
    }
    if( pinned )
        draw->PathFillConcave( color );
    else
        draw->PathStroke( color, 1.5f, ImDrawFlags_Closed );
    ImGui::SetItemTooltip( "%s", pinned ? "Remove from favorites" : "Add to favorites" );
    return clicked;
}

} // namespace

orbit::workspace::workspace( orbit::core::path_in_t root )
{
    auto const path = utf8( root );
    if( path.size() >= folder_.size() )
    {
        view_ = orbit::local_view::repositories;
        scan_.error = "Folder path is too long.";
        return;
    }

    std::copy( path.begin(), path.end(), folder_.begin() );
    refresh();
}

void_t orbit::workspace::refresh()
{
    std::string_view const input( folder_.data() );
    scan_ = orbit::core::scan_repositories(
        orbit::core::path_t( std::u8string( input.begin(), input.end() ) ) );
    github_->invalidate_local();
    workspace_error_.clear();
    filter_.fill( 0 );

    auto const & repos = scan_.repositories;
    auto const * active = checkout_.root();
    auto found = active ? std::ranges::find( repos, active->path, &orbit::core::repository_t::path )
                        : repos.end();
    // A named checkout can live outside the scanned parent directory.
    auto const * named = active ? catalog_.find( active->path ) : nullptr;
    if( named && found == repos.end() &&
        std::ranges::find( repos, named->project, &orbit::core::repository_t::path ) !=
            repos.end() )
    {
        auto const saved = *active;
        select_repository( saved );
        orbit::sort_favorites( scan_.repositories, favorites_ );
        return;
    }
    if( found == repos.end() )
    {
        found = std::ranges::find( repos, "git_orbit", &orbit::core::repository_t::name );
    }
    if( found == repos.end() ) found = repos.begin();
    if( found == repos.end() )
    {
        select_repository( {} );
        if( view_ != orbit::local_view::repositories ) navigate( orbit::local_view::repositories );
        return;
    }
    select_repository( *found );
    orbit::sort_favorites( scan_.repositories, favorites_ );
}

void_t orbit::workspace::select_repository( orbit::core::repository_in_t repo )
{
    keep_changes_open_ = false;
    auto named = repo;
    if( auto const * item = catalog_.find( repo.path ) ) named.name = item->name;
    checkout_.select( named );
    load_checkout();
}

void_t orbit::workspace::load_checkout( bool_t const after_pull )
{
    if( !after_pull ) history_.dismiss_pull();
    push_.close();
    checkout_.refresh();
    auto const * repo = checkout_.current();
    auto const root = repo ? repo->path : orbit::core::path_t{};
    console_->select( root );
    changes_.select( root );
    history_.select( root );
    files_.select( root );
    branches_.select( root );
    loader_->request( root );
}

void_t orbit::workspace::navigate( orbit::local_view const next )
{
    history_.dismiss_pull();
    if( push_.active() ) push_.close();
    if( view_ != orbit::local_view::repositories ) last_detail_ = view_;
    show_github_ = false;
    if( next == orbit::local_view::branches ) branches_.refresh();
    view_ = next;
}

orbit::local_view orbit::workspace::visible_view() const noexcept
{
    // Keep the requested view separate from the automatic one. A clean
    // checkout must not make History the default for the next dirty checkout.
    if( view_ == orbit::local_view::changes && !keep_changes_open_ &&
        ( changes_.can_skip() || history_.has_pull_result() ) )
        return orbit::local_view::history;
    return view_;
}

void_t orbit::workspace::open_workspace( orbit::workspace_target const & target )
{
    auto const lookup = []( orbit::core::path_in_t path ) -> orbit::core::repository_t
    {
        auto const result = orbit::core::scan_repositories( path );
        if( result.repositories.size() != 1 || result.repositories.front().path != path ) return {};
        return result.repositories.front();
    };
    auto parent = lookup( target.root );
    auto child = target.module.empty()
                     ? orbit::core::repository_t{}
                     : lookup( target.root / orbit::workspace_path( target.module ) );
    if( parent.path.empty() || ( !target.module.empty() && child.path.empty() ) )
    {
        workspace_error_ =
            "Checkout unavailable. Check the directory or open its workspace details.";
        navigate( orbit::local_view::repositories );
        return;
    }
    workspace_error_.clear();
    if( auto const * entry = catalog_.find( parent.path ) ) parent.name = entry->name;
    checkout_.select( parent );
    if( !child.path.empty() )
    {
        child.name = target.module;
        checkout_.enter( child );
    }
    load_checkout();
    choose_view( orbit::local_view::changes );
}

void_t orbit::workspace::workspace_menu()
{
    auto const path = checkout_.root()->path;
    if( ImGui::MenuItem( "Workspace details..." ) ) workspace_dialog_.show( path, catalog_ );
    auto const * active = catalog_.find( path );
    auto const project = active ? active->project : path;
    if( !std::ranges::any_of( catalog_.entries(),
            [ & ]( orbit::named_workspace_in_t row ) { return row.project == project; } ) )
        return;
    if( ImGui::BeginMenu( "Switch workspace" ) )
    {
        if( ImGui::MenuItem( "Original checkout", nullptr, !active ) )
            open_workspace( { project, {} } );
        for( auto const & row : catalog_.entries() )
        {
            if( row.project != project ) continue;
            ImGui::PushID( &row );
            if( ImGui::MenuItem( row.name.c_str(), nullptr, active == &row ) )
                open_workspace( { row.path, {} } );
            ImGui::SetItemTooltip( "%s", orbit::workspace_text( row.path ).c_str() );
            ImGui::PopID();
        }
        ImGui::EndMenu();
    }
}

void_t orbit::workspace::workspace_row( orbit::named_workspace_in_t item )
{
    ImGui::PushID( &item );
    ImGui::Indent( 44.f );
    auto const width = std::max( 1.f, ImGui::GetContentRegionAvail().x - 86.f );
    bool_t const active = checkout_.root() && checkout_.root()->path == item.path;
    ImGui::BeginDisabled( busy() || console_->busy() );
    if( ImGui::Selectable( "##workspace", active, 0, { width, 30.f } ) )
        open_workspace( { item.path, {} } );
    auto const p = ImGui::GetItemRectMin();
    auto const label = orbit::fit_name( item.name, width - 12.f );
    ImGui::GetWindowDrawList()->AddText( { p.x + 6.f, p.y + 6.f },
        ImGui::GetColorU32( active ? theme_.accent : theme_.muted ), label.c_str() );
    ImGui::SetItemTooltip(
        "%s\n%s", item.name.c_str(), orbit::workspace_text( item.path ).c_str() );
    if( ImGui::BeginPopupContextItem() )
    {
        if( ImGui::MenuItem( "Workspace details..." ) )
            workspace_dialog_.show( item.path, catalog_ );
        if( ImGui::MenuItem( "Copy working directory" ) )
            ImGui::SetClipboardText( orbit::workspace_text( item.path ).c_str() );
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if( ImGui::SmallButton( "Details" ) ) workspace_dialog_.show( item.path, catalog_ );
    ImGui::EndDisabled();
    ImGui::Unindent( 44.f );
    ImGui::PopID();
}

void_t orbit::workspace::draw_list()
{
    if( !favorites_saved_ )
    {
        ImGui::PushStyleColor( ImGuiCol_Text, theme_.warning );
        ImGui::TextWrapped( "Could not save favorites. Changes apply to this session only." );
        ImGui::PopStyleColor();
    }
    if( !scan_.error.empty() ) ImGui::TextWrapped( "%s", scan_.error.c_str() );
    if( !workspace_error_.empty() )
        ImGui::TextColored( theme_.warning, "%s", workspace_error_.c_str() );
    if( scan_.repositories.empty() && catalog_.entries().empty() && scan_.error.empty() )
        ImGui::TextWrapped(
            "Enter a repository or a folder containing local repositories, then select Scan." );
    ImGui::PushFont( theme_.fonts.strong(), 0.f );
    ImGui::TextColored( theme_.muted, "Repositories   %zu", scan_.repositories.size() );
    ImGui::PopFont();
    ImGui::SetNextItemWidth( -1 );
    ImGui::InputTextWithHint(
        "##filter", "Filter repositories and workspaces", filter_.data(), filter_.size() );

    if( ImGui::BeginChild(
            "Results", {}, ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar ) )
    {
        auto const lower = []( char_t const c )
        {
            return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : int_t( c );
        };
        std::string_view const query( filter_.data() );
        bool_t any = false;
        orbit::core::repository_cptr_t toggle = nullptr;

        auto const matches = [ & ]( motor::string_in_t name )
        {
            return query.empty() || !std::ranges::search( name, query, {}, lower, lower ).empty();
        };
        for( auto const & repo : scan_.repositories )
        {
            if( catalog_.find( repo.path ) ) continue;
            bool_t const parent_matches = matches( repo.name );
            if( !parent_matches &&
                !std::ranges::any_of( catalog_.entries(), [ & ]( orbit::named_workspace_in_t item )
            { return item.project == repo.path && matches( item.name ); } ) )
                continue;

            any = true;
            ImGui::PushID( repo.name.data(), repo.name.data() + repo.name.size() );
            bool_t const pinned = favorites_.contains( repo.path );
            if( favorite_button( theme_, pinned ) ) toggle = &repo;
            ImGui::SameLine( 0, 6.f );
            auto const pos = ImGui::GetCursorScreenPos();
            bool_t const selected = checkout_.current() && repo.path == checkout_.current()->path;
            auto const space = ImGui::GetContentRegionAvail().x;
            bool_t const compact = space < 245.f;
            float_t const row_width = std::max( 1.f, space - ( compact ? 50.f : 135.f ) );
            ImGui::BeginDisabled( busy() || console_->busy() );
            if( ImGui::Selectable( "##repo", selected, 0, { row_width, 32 } ) )
            {
                if( !selected ) select_repository( repo );
                navigate( last_detail_ );
            }

            auto * draw = ImGui::GetWindowDrawList();
            if( selected ) ImGui::PushFont( theme_.fonts.strong(), 0.f );
            draw->AddText( { pos.x + 6.f, pos.y + 8.f },
                ImGui::GetColorU32(
                    selected ? theme_.accent : ImGui::GetStyleColorVec4( ImGuiCol_Text ) ),
                orbit::fit_name( repo.name, row_width - 12.f ).c_str() );
            if( selected ) ImGui::PopFont();

            if( ImGui::BeginPopupContextItem() )
            {
                if( ImGui::MenuItem( pinned ? "Remove from favorites" : "Add to favorites" ) )
                    toggle = &repo;
                ImGui::Separator();
                ImGui::BeginDisabled( busy() || console_->busy() );
                if( ImGui::MenuItem( "Workspaces..." ) )
                    workspace_dialog_.show( repo.path, catalog_ );
                if( ImGui::MenuItem( "Refresh" ) )
                {
                    select_repository( repo );
                    navigate( last_detail_ );
                }
                if( ImGui::MenuItem( "Push preview" ) )
                {
                    if( !selected ) select_repository( repo );
                    navigate( last_detail_ );
                    push_.open( repo.path );
                }
                ImGui::EndDisabled();
                ImGui::Separator();
                if( ImGui::MenuItem( "Copy working directory" ) )
                    ImGui::SetClipboardText( utf8( repo.path ).c_str() );
                ImGui::EndPopup();
            }
            else if( ImGui::IsItemHovered() )
            {
                ImGui::SetTooltip( "%s\n%s", repo.name.c_str(), repo.branch.c_str() );
            }
            ImGui::SameLine();
            if( ImGui::SmallButton( compact ? "..." : "Workspaces" ) )
                workspace_dialog_.show( repo.path, catalog_ );
            ImGui::SetItemTooltip( "Create, register or inspect a workspace" );
            ImGui::EndDisabled();
            ImGui::PopID();
            for( auto const & item : catalog_.entries() )
                if( item.project == repo.path && ( parent_matches || matches( item.name ) ) )
                    workspace_row( item );
        }
        // Saved checkouts are still reachable after scanning another folder.
        orbit::core::path_t previous;
        for( auto const & item : catalog_.entries() )
        {
            if( std::ranges::find( scan_.repositories, item.project,
                    &orbit::core::repository_t::path ) != scan_.repositories.end() )
                continue;
            auto const project = orbit::workspace_text( item.project.filename() );
            if( !matches( item.name ) && !matches( project ) ) continue;
            if( previous != item.project )
            {
                previous = item.project;
                ImGui::TextDisabled( "%s", project.c_str() );
                ImGui::SetItemTooltip( "%s", orbit::workspace_text( item.project ).c_str() );
            }
            any = true;
            workspace_row( item );
        }
        // Reorder only after the row loop. The active checkout is tracked by path.
        if( toggle )
        {
            if( !favorites_.erase( toggle->path ) ) favorites_.insert( toggle->path );
            favorites_saved_ = orbit::save_favorites( favorites_ );
            orbit::sort_favorites( scan_.repositories, favorites_ );
        }
        if( !any && !scan_.repositories.empty() ) ImGui::TextDisabled( "No matches" );
    }
    ImGui::EndChild();
}

void_t orbit::workspace::draw_details( orbit::scene_renderer_in_t render )
{
    auto const * repo = checkout_.current();
    if( !repo ) return;
    auto const view = visible_view();
    if( push_.active() )
    {
        auto const back = view == orbit::local_view::branches  ? "Back to branches"
                          : view == orbit::local_view::files   ? "Back to files"
                          : view == orbit::local_view::history ? "Back to history"
                                                               : "Back to changes";
        if( push_.draw( theme_, back ) )
        {
            branches_.refresh();
            changes_.select( repo->path );
            loader_->request( repo->path );
        }
        return;
    }

    switch( view )
    {
    case orbit::local_view::repositories:
        break;
    case orbit::local_view::history:
        history_.draw( theme_, pretty_diff_, changes_.status(), render );
        break;
    case orbit::local_view::branches:
        if( branches_.draw( theme_ ) )
        {
            github_->invalidate_local();
            load_checkout();
        }
        break;
    case orbit::local_view::files:
        files_.draw( theme_ );
        break;
    case orbit::local_view::changes:
        if( !changes_.loaded() )
            ImGui::TextDisabled( "Reading Git status..." );
        else if( changes_.draw( theme_, pretty_diff_ ) )
        {
            history_.refresh();
            files_.refresh();
            checkout_.refresh();
            loader_->request( repo->path );
        }
        else if( auto owner = changes_.take_worktree(); !owner.path.empty() )
        {
            select_repository( owner );
            keep_changes_open_ = true;
        }
        break;
    }
}

void_t orbit::workspace::draw_content( orbit::scene_renderer_in_t render )
{
    if( view_ != orbit::local_view::repositories )
    {
        ImGui::BeginDisabled( console_->busy() );
        draw_details( render );
        ImGui::EndDisabled();
        return;
    }

    ImGui::BeginDisabled( busy() );
    ImGui::SetNextItemWidth( std::max( 50.f, ImGui::GetContentRegionAvail().x - 100.f ) );
    bool_t const enter = ImGui::InputTextWithHint( "##folder", "Repository folder", folder_.data(),
        folder_.size(), ImGuiInputTextFlags_EnterReturnsTrue );
    ImGui::SameLine();
    if( ImGui::Button( "Scan", { 90, 0 } ) || enter ) refresh();
    ImGui::EndDisabled();

    if( show_github_ )
    {
        auto const path = github_->draw( theme_, scan_ );
        if( !path.empty() )
        {
            auto const & repos = scan_.repositories;
            auto const repo = std::ranges::find( repos, path, &orbit::core::repository_t::path );
            if( repo != repos.end() )
            {
                filter_.fill( 0 );
                select_repository( *repo );
                navigate( last_detail_ );
            }
        }
    }
    else
        draw_list();
}

void_t orbit::workspace::command_finished( orbit::core::path_in_t path )
{
    github_->invalidate_local();
    if( auto const * active = checkout_.current(); active && active->path == path )
    {
        load_checkout();
        return;
    }

    auto & repos = scan_.repositories;
    auto const repo = std::ranges::find( repos, path, &orbit::core::repository_t::path );
    if( repo == repos.end() ) return;

    // Only the active checkout caches a file list. Other rows cache just HEAD.
    // Never redirect a command's refresh to a newly selected checkout.
    auto const updated = orbit::core::scan_repositories( path );
    if( !updated.repositories.empty() && updated.repositories.front().path == path )
        *repo = updated.repositories.front();
}

void_t orbit::workspace::draw( orbit::scene_renderer_in_t render )
{
    if( history_.finish_pull() )
    {
        // A failed fast-forward can still update remote refs. Keep History
        // visible while reloading the checkout so the result stays in view.
        github_->invalidate_local();
        load_checkout( true );
    }
    if( auto const completed = console_->poll(); !completed.empty() ) command_finished( completed );
    github_->poll();
    // Drain the pending status even while the repository browser is open.
    if( auto * repo = checkout_.current(); repo && !changes_.loaded() )
    {
        if( auto result = loader_->take() )
        {
            if( !result->branch.empty() )
            {
                repo->branch = result->branch;
                repo->detached = result->detached;
                auto & repos = scan_.repositories;
                auto const row =
                    std::ranges::find( repos, repo->path, &orbit::core::repository_t::path );
                if( row != repos.end() )
                {
                    row->branch = repo->branch;
                    row->detached = repo->detached;
                }
            }
            if( !result->clean() ) keep_changes_open_ = false;
            changes_.update( std::move( *result ) );
        }
    }
    if( !configured_ )
    {
        configure();
        theme_.fonts.load( *ImGui::GetIO().Fonts );
        theme_.fonts.mode = orbit::load_typography_preference();
        theme_.apply( orbit::load_theme_preference() );
        configured_ = true;
    }

    auto const size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos( { 0, 0 } );
    ImGui::SetNextWindowSize( size );
    ImGui::PushFont( theme_.fonts.body(), 16.f );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 0, 0 } );
    bool_t const visible = ImGui::Begin( "gitOrbit", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse );
    ImGui::PopStyleVar();
    if( visible )
    {
        auto const width = draw_header( size.x );
        // On very small windows the labels overlay the content, leaving the
        // width of the file list and its action buttons unchanged.
        ImGui::SetCursorPos( { size.x < overlay_threshold ? rail_width : width, header_height } );
        if( ImGui::BeginChild( "Workspace", {}, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoScrollWithMouse ) )
        {
            auto const space = ImGui::GetContentRegionAvail();
            float_t const height = std::max( 1.f, space.y - console_->height() );
            // Each view keeps its own scroll position when the sidebar or console moves.
            ImGui::PushID( push_.active() ? -1 : int_t( visible_view() ) );
            auto const padding = space.x < 400.f ? ImVec2( 8, 10 ) : ImVec2( 16, 14 );
            ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, padding );
            bool_t const show = ImGui::BeginChild(
                "Selection", { 0, height }, ImGuiChildFlags_AlwaysUseWindowPadding );
            ImGui::PopStyleVar();
            if( show )
            {
                ImGui::PushStyleVar( ImGuiStyleVar_ChildRounding, 8.f );
                draw_content( render );
                ImGui::PopStyleVar();
            }
            ImGui::EndChild();
            ImGui::PopID();

            if( console_->expanded() )
            {
                ImGui::SetCursorPosY( height );
                ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, padding );
                console_->draw( theme_, show_github_ ? nullptr : checkout_.current(), !busy() );
                ImGui::PopStyleVar();
            }
        }
        ImGui::EndChild();
        ImGui::SetCursorPos( { 0, header_height } );
        bool_t const settings = draw_navigation( width );
        draw_settings( width, settings );
        auto const count = catalog_.entries().size();
        if( auto target = workspace_dialog_.draw( theme_, catalog_ ); !target.root.empty() )
            open_workspace( target );
        if( count != catalog_.entries().size() && checkout_.root() )
        {
            auto const & path = checkout_.root()->path;
            auto const * entry = catalog_.find( path );
            checkout_.label_root( entry ? entry->name : utf8( path.filename() ) );
        }
    }
    ImGui::End();
    ImGui::PopFont();
}
