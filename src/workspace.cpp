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
    filter_.fill( 0 );

    auto const & repos = scan_.repositories;
    auto const * active = checkout_.root();
    auto found = active ? std::ranges::find( repos, active->path, &orbit::core::repository_t::path )
                        : repos.end();
    if( found == repos.end() )
    {
        found = std::ranges::find( repos, "git_orbit", &orbit::core::repository_t::name );
    }
    if( found == repos.end() ) found = repos.begin();
    if( found == repos.end() )
    {
        select_repository( {} );
        navigate( orbit::local_view::repositories );
        return;
    }
    select_repository( *found );
    orbit::sort_favorites( scan_.repositories, favorites_ );
}

void_t orbit::workspace::select_repository( orbit::core::repository_in_t repo )
{
    keep_changes_open_ = false;
    checkout_.select( repo );
    load_checkout();
}

void_t orbit::workspace::load_checkout( bool_t const after_pull )
{
    if( !after_pull ) history_.dismiss_pull();
    push_.close();
    checkout_.refresh();
    auto const * repo = checkout_.current();
    auto const root = repo ? repo->path : orbit::core::path_t{};
    changes_.select( root );
    history_.select( root );
    files_.select( root );
    loader_->request( root );
}

void_t orbit::workspace::navigate( orbit::local_view const next )
{
    history_.dismiss_pull();
    if( push_.active() ) push_.close();
    if( view_ != orbit::local_view::repositories ) last_detail_ = view_;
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

void_t orbit::workspace::draw_navigation()
{
    bool_t const locked = busy();
    ImGui::BeginDisabled( locked );
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 6, 8 } );
    ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 0, 6 } );
    if( ImGui::BeginChild( "View navigation", { 52, 0 }, ImGuiChildFlags_AlwaysUseWindowPadding,
            ImGuiWindowFlags_NoScrollbar ) )
    {
        auto const button = [ this, locked ]( orbit::local_view const view, char_cptr_t const id,
                                char_cptr_t const hint, ImGuiKey const key )
        {
            bool_t const selected = view == visible_view() && !push_.active();
            ImGui::PushStyleColor( ImGuiCol_Button,
                selected ? ImGui::GetStyleColorVec4( ImGuiCol_Header ) : ImVec4( 0, 0, 0, 0 ) );
            ImGui::PushStyleColor(
                ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4( ImGuiCol_HeaderHovered ) );
            bool_t const clicked = ImGui::Button( id, { 40, 40 } );
            ImGui::PopStyleColor( 2 );
            ImGui::SetItemTooltip( "%s", hint );
            if( !locked && !checkout_.empty() &&
                ( clicked || ImGui::Shortcut( ImGuiMod_Ctrl | key, ImGuiInputFlags_RouteGlobal ) ) )
            {
                navigate( view );
                // An explicit choice also wins while the status read is in flight.
                keep_changes_open_ = view == orbit::local_view::changes &&
                                     ( !changes_.loaded() || changes_.can_skip() );
            }

            auto const p = ImGui::GetItemRectMin();
            auto const color = ImGui::GetColorU32( selected ? theme_.accent
                                                   : ImGui::IsItemHovered()
                                                       ? ImGui::GetStyleColorVec4( ImGuiCol_Text )
                                                       : theme_.muted );
            if( selected )
                ImGui::GetWindowDrawList()->AddRectFilled(
                    { p.x - 6, p.y + 9 }, { p.x - 3, p.y + 31 }, color, 1.5f );
            draw_view_icon( view, { p.x + 20, p.y + 20 }, color );
        };
        button( orbit::local_view::repositories, "##Repositories", "Repositories   Ctrl+0",
            ImGuiKey_0 );
        ImGui::BeginDisabled( checkout_.empty() );
        button( orbit::local_view::changes, "##Changes", "Changes   Ctrl+1", ImGuiKey_1 );
        button( orbit::local_view::history, "##History", "History   Ctrl+2", ImGuiKey_2 );
        button( orbit::local_view::files, "##Files", "Files   Ctrl+3", ImGuiKey_3 );
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar( 2 );
    ImGui::EndDisabled();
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
    if( scan_.repositories.empty() && scan_.error.empty() )
        ImGui::TextWrapped(
            "Enter a repository or a folder containing local repositories, then select Scan." );
    ImGui::PushFont( theme_.fonts.strong(), 0.f );
    ImGui::TextColored( theme_.muted, "Repositories   %zu", scan_.repositories.size() );
    ImGui::PopFont();
    ImGui::SetNextItemWidth( -1 );
    ImGui::InputTextWithHint( "##filter", "Filter repositories", filter_.data(), filter_.size() );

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

        for( auto const & repo : scan_.repositories )
        {
            if( !query.empty() &&
                std::ranges::search( repo.name, query, {}, lower, lower ).empty() )
            {
                continue;
            }

            any = true;
            ImGui::PushID( repo.name.data(), repo.name.data() + repo.name.size() );
            bool_t const pinned = favorites_.contains( repo.path );
            if( favorite_button( theme_, pinned ) ) toggle = &repo;
            ImGui::SameLine( 0, 6.f );
            auto const pos = ImGui::GetCursorScreenPos();
            bool_t const selected = checkout_.current() && repo.path == checkout_.current()->path;
            if( ImGui::Selectable( "##repo", selected, 0, { 0, 32 } ) )
            {
                if( !selected ) select_repository( repo );
                navigate( last_detail_ );
            }

            auto * draw = ImGui::GetWindowDrawList();
            if( selected ) ImGui::PushFont( theme_.fonts.strong(), 0.f );
            draw->AddText( { pos.x + 6.f, pos.y + 8.f },
                ImGui::GetColorU32(
                    selected ? theme_.accent : ImGui::GetStyleColorVec4( ImGuiCol_Text ) ),
                repo.name.c_str() );
            if( selected ) ImGui::PopFont();

            if( ImGui::BeginPopupContextItem() )
            {
                if( ImGui::MenuItem( pinned ? "Remove from favorites" : "Add to favorites" ) )
                    toggle = &repo;
                ImGui::Separator();
                ImGui::BeginDisabled( busy() || console_->busy() );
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
            ImGui::PopID();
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
        auto const back = view == orbit::local_view::files     ? "Back to files"
                          : view == orbit::local_view::history ? "Back to history"
                                                               : "Back to changes";
        if( push_.draw( theme_, back ) )
        {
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
        break;
    }
}

void_t orbit::workspace::draw_local( orbit::scene_renderer_in_t render )
{
    ImGui::GetStyle().ChildRounding = 9;
    draw_navigation();
    ImGui::SameLine();
    // Each view gets the entire remaining area and its own scroll position.
    bool_t const compact = ImGui::GetContentRegionAvail().x < 340.f;
    ImGui::PushID( int_t( visible_view() ) );
    if( compact ) ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding, { 8, 10 } );
    if( ImGui::BeginChild( "Selection", {}, ImGuiChildFlags_AlwaysUseWindowPadding ) )
    {
        if( view_ == orbit::local_view::repositories )
            draw_list();
        else
        {
            ImGui::BeginDisabled( console_->busy() );
            draw_details( render );
            ImGui::EndDisabled();
        }
    }
    ImGui::EndChild();
    if( compact ) ImGui::PopStyleVar();
    ImGui::PopID();
}

void_t orbit::workspace::draw_content( orbit::scene_renderer_in_t render )
{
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
                if( view_ == orbit::local_view::repositories ) navigate( last_detail_ );
                show_github_ = false;
            }
        }
    }
    else
        draw_local( render );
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
                if( row != repos.end() ) *row = *repo;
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

    bool_t switch_theme = false;
    auto typography = theme_.fonts.mode;
    auto const size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos( { 0, 0 } );
    ImGui::SetNextWindowSize( size );
    ImGui::PushFont( theme_.fonts.body(), 16.f );
    if( ImGui::Begin( "gitOrbit", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus ) )
    {
        auto const start = ImGui::GetCursorScreenPos();
        draw_planet( { start.x + 20, start.y + 17 }, 11 );
        ImGui::SetCursorPosX( ImGui::GetCursorPosX() + 48 );
        ImGui::PushFont( theme_.fonts.strong(), 23.f );
        ImGui::TextColored( theme_.accent, "gitOrbit" );
        ImGui::PopFont();
        ImGui::BeginDisabled( busy() );
        if( size.x >= 400 ) ImGui::SameLine( 172 );
        auto const view_button = [ this ]( char_cptr_t const label, bool_t const github )
        {
            bool_t const selected = show_github_ == github;
            if( selected ) theme_.push_action();
            if( ImGui::Button( label, { 85, 0 } ) && !selected )
            {
                github_->clear_input();
                show_github_ = github;
            }
            if( selected ) orbit::theme::pop_action();
        };
        view_button( "Local", false );
        ImGui::SameLine();
        view_button( "GitHub", true );
        if( size.x >= 840 ) ImGui::SameLine( 380 );
        float_t const width = ImGui::GetContentRegionAvail().x;
        float_t const reserved = theme_switch_width + orbit::theme::typography_button_width +
                                 2.f * ImGui::GetStyle().ItemSpacing.x;
        bool_t const inline_switch = width >= reserved + 200.f;
        float_t const available = width - ( inline_switch ? reserved : 0.f );
        if( show_github_ || view_ == orbit::local_view::repositories || checkout_.empty() )
        {
            ImGui::SetNextItemWidth( std::max( 50.f, available - 100.f ) );
            bool_t const enter = ImGui::InputTextWithHint( "##folder", "Repository folder",
                folder_.data(), folder_.size(), ImGuiInputTextFlags_EnterReturnsTrue );
            ImGui::SameLine();
            if( ImGui::Button( "Scan", { 90, 0 } ) || enter ) refresh();
        }
        else
        {
            ImGui::BeginDisabled( console_->busy() );
            auto const action = checkout_.draw( theme_, available );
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
        ImGui::EndDisabled();

        if( inline_switch ) ImGui::SameLine();
        switch_theme = draw_theme_switch( theme_, theme_saved_ );
        ImGui::SameLine();
        typography = theme_.draw_typography( typography_saved_ );
        ImGui::Spacing();

        float_t const height =
            ImGui::GetContentRegionAvail().y - console_->height() - ImGui::GetStyle().ItemSpacing.y;
        if( ImGui::BeginChild( "Workspace", { 0, std::max( 70.f, height ) }, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoBackground ) )
        {
            draw_content( render );
        }
        ImGui::EndChild();

        auto const * const current = show_github_ ? nullptr : checkout_.current();
        console_->draw( theme_, current, !busy() );
    }
    ImGui::End();
    ImGui::PopFont();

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
