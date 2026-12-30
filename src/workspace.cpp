#include <workspace.hpp>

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
    io.FontDefault = io.Fonts->AddFontDefaultVector();

    auto & style = ImGui::GetStyle();
    style.WindowPadding = { 20, 18 };
    style.WindowBorderSize = 0;
    style.FramePadding = { 12, 9 };
    style.ItemSpacing = { 10, 10 };
    style.FrameRounding = 6;
    style.ScrollbarSize = 10;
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
    auto found = std::ranges::find( repos, selection_, &orbit::core::repository_t::name );
    if( found == repos.end() )
    {
        found = std::ranges::find( repos, "git_orbit", &orbit::core::repository_t::name );
    }
    if( found == repos.end() ) found = repos.begin();
    if( found == repos.end() )
    {
        selection_.clear();
        loader_->request( {} );
        push_.close();
        changes_.select( {} );
        return;
    }
    select_repository( *found );
}

void_t orbit::workspace::select_repository( orbit::core::repository_in_t repo )
{
    push_.close();
    selection_ = repo.name;
    changes_.select( repo.path );
    loader_->request( repo.path );
}

void_t orbit::workspace::draw_list()
{
    ImGui::TextColored( theme_.muted, "Repositories   %zu", scan_.repositories.size() );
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

        for( auto const & repo : scan_.repositories )
        {
            if( !query.empty() &&
                std::ranges::search( repo.name, query, {}, lower, lower ).empty() )
            {
                continue;
            }

            any = true;
            ImGui::PushID( repo.name.c_str() );
            auto const pos = ImGui::GetCursorScreenPos();
            bool_t const selected = repo.name == selection_;
            if( ImGui::Selectable( "##repo", selected, 0, { 0, 32 } ) )
            {
                select_repository( repo );
            }

            auto * draw = ImGui::GetWindowDrawList();
            draw->AddCircleFilled( { pos.x + 10, pos.y + 16 }, 3.5f,
                ImGui::GetColorU32( selected ? theme_.accent : theme_.muted ) );
            draw->AddText(
                { pos.x + 24, pos.y + 8 }, ImGui::GetColorU32( ImGuiCol_Text ), repo.name.c_str() );

            if( ImGui::BeginPopupContextItem() )
            {
                ImGui::BeginDisabled( changes_.busy() || push_.busy() || console_->busy() );
                if( ImGui::MenuItem( "Refresh" ) ) select_repository( repo );
                if( ImGui::MenuItem( "Push preview" ) )
                {
                    if( !selected ) select_repository( repo );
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
        if( !any ) ImGui::TextDisabled( "No matches" );
    }
    ImGui::EndChild();
}

void_t orbit::workspace::draw_details()
{
    if( !scan_.error.empty() ) ImGui::TextWrapped( "%s", scan_.error.c_str() );
    auto & repos = scan_.repositories;
    auto const repo = std::ranges::find( repos, selection_, &orbit::core::repository_t::name );
    if( repo == repos.end() )
    {
        ImGui::TextWrapped(
            "Enter a repository or a folder containing local repositories, then select Scan." );
        return;
    }

    if( !changes_.loaded() )
    {
        if( auto result = loader_->take() )
        {
            if( !result->branch.empty() )
            {
                repo->branch = result->branch;
                repo->detached = result->detached;
            }
            changes_.update( std::move( *result ) );
        }
    }

    if( push_.active() )
    {
        if( push_.draw( theme_ ) )
        {
            changes_.select( repo->path );
            loader_->request( repo->path );
        }
        return;
    }

    if( changes_.loaded() )
    {
        if( changes_.draw( theme_ ) ) loader_->request( repo->path );
    }
    else
    {
        ImGui::TextDisabled( "Reading Git status..." );
    }
}

void_t orbit::workspace::draw_local()
{
    auto const size = ImGui::GetIO().DisplaySize;
    bool_t const stacked = size.x < 690;
    float_t const width = std::clamp( size.x * 0.31f, 235.f, 385.f );
    ImGui::GetStyle().ChildRounding = 9;
    ImGui::BeginDisabled( changes_.busy() || push_.busy() );
    if( ImGui::BeginChild( "Repositories", stacked ? ImVec2( 0, 185 ) : ImVec2( width, 0 ),
            ImGuiChildFlags_AlwaysUseWindowPadding ) )
    {
        draw_list();
    }
    ImGui::EndChild();
    ImGui::EndDisabled();

    if( !stacked ) ImGui::SameLine();
    if( ImGui::BeginChild( "Selection", {}, ImGuiChildFlags_AlwaysUseWindowPadding ) )
    {
        ImGui::BeginDisabled( console_->busy() );
        draw_details();
        ImGui::EndDisabled();
    }
    ImGui::EndChild();
}

void_t orbit::workspace::draw_content()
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
                show_github_ = false;
            }
        }
    }
    else
        draw_local();
}

void_t orbit::workspace::command_finished( orbit::core::path_in_t path )
{
    github_->invalidate_local();
    auto & repos = scan_.repositories;
    auto const repo = std::ranges::find( repos, path, &orbit::core::repository_t::path );
    if( repo == repos.end() ) return;
    if( selection_ == repo->name )
    {
        select_repository( *repo );
        return;
    }

    // Only the active checkout caches a file list. Other rows cache just HEAD.
    // Never redirect a command's refresh to a newly selected checkout.
    auto const updated = orbit::core::scan_repositories( path );
    if( !updated.repositories.empty() && updated.repositories.front().path == path )
        *repo = updated.repositories.front();
}

void_t orbit::workspace::draw()
{
    if( auto const completed = console_->poll(); !completed.empty() ) command_finished( completed );
    github_->poll();
    if( !configured_ )
    {
        configure();
        theme_.apply( orbit::load_theme_preference() );
        configured_ = true;
    }

    bool_t switch_theme = false;
    auto const size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos( { 0, 0 } );
    ImGui::SetNextWindowSize( size );
    ImGui::PushFont( ImGui::GetIO().FontDefault, 16 );
    if( ImGui::Begin( "gitOrbit", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus ) )
    {
        auto const start = ImGui::GetCursorScreenPos();
        draw_planet( { start.x + 20, start.y + 17 }, 11 );
        ImGui::SetCursorPosX( ImGui::GetCursorPosX() + 48 );
        ImGui::PushFont( nullptr, 23 );
        ImGui::TextColored( theme_.accent, "gitOrbit" );
        ImGui::PopFont();
        ImGui::BeginDisabled( changes_.busy() || push_.busy() );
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
        float_t const reserved = theme_switch_width + ImGui::GetStyle().ItemSpacing.x;
        bool_t const inline_switch = width >= reserved + 210.f;
        ImGui::SetNextItemWidth(
            std::max( 50.f, width - 100.f - ( inline_switch ? reserved : 0.f ) ) );
        bool_t const enter = ImGui::InputTextWithHint( "##folder", "Repository folder",
            folder_.data(), folder_.size(), ImGuiInputTextFlags_EnterReturnsTrue );
        ImGui::SameLine();
        if( ImGui::Button( "Scan", { 90, 0 } ) || enter ) refresh();
        ImGui::EndDisabled();

        if( inline_switch ) ImGui::SameLine();
        switch_theme = draw_theme_switch( theme_, theme_saved_ );
        ImGui::Spacing();

        float_t const height =
            ImGui::GetContentRegionAvail().y - console_->height() - ImGui::GetStyle().ItemSpacing.y;
        if( ImGui::BeginChild( "Workspace", { 0, std::max( 70.f, height ) }, ImGuiChildFlags_None,
                ImGuiWindowFlags_NoBackground ) )
        {
            draw_content();
        }
        ImGui::EndChild();

        auto const & repos = scan_.repositories;
        auto const active =
            std::ranges::find( repos, selection_, &orbit::core::repository_t::name );
        auto const * const current = show_github_ || active == repos.end() ? nullptr : &*active;
        console_->draw( theme_, current, !changes_.busy() && !push_.busy() );
    }
    ImGui::End();
    ImGui::PopFont();

    // Switch between frames so every panel renders with the same palette.
    if( switch_theme )
    {
        auto const next = theme_.mode == orbit::theme_mode::light ? orbit::theme_mode::dark
                                                                  : orbit::theme_mode::light;
        theme_.apply( next );
        theme_saved_ = orbit::save_theme_preference( next );
    }
}
