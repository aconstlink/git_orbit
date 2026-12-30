#include <workspace.hpp>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

constexpr ImVec4 accent{ 0.43f, 0.89f, 0.79f, 1.0f };
constexpr ImVec4 muted{ 0.60f, 0.67f, 0.77f, 1.0f };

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
    style.Colors[ ImGuiCol_WindowBg ] = { 0.055f, 0.075f, 0.11f, 1 };
    style.Colors[ ImGuiCol_ChildBg ] = { 0.082f, 0.107f, 0.154f, 1 };
    style.Colors[ ImGuiCol_FrameBg ] = { 0.12f, 0.16f, 0.22f, 1 };
    style.Colors[ ImGuiCol_TextDisabled ] = muted;
    style.Colors[ ImGuiCol_Button ] = { 0.14f, 0.21f, 0.28f, 1 };
    style.Colors[ ImGuiCol_ButtonHovered ] = { 0.18f, 0.32f, 0.39f, 1 };
    style.Colors[ ImGuiCol_ButtonActive ] = { 0.15f, 0.39f, 0.40f, 1 };
    style.Colors[ ImGuiCol_Header ] = { 0.10f, 0.25f, 0.28f, 1 };
    style.Colors[ ImGuiCol_HeaderHovered ] = { 0.14f, 0.27f, 0.34f, 1 };
    style.Colors[ ImGuiCol_HeaderActive ] = { 0.13f, 0.32f, 0.36f, 1 };
}

// A small orbital mark shared by the toolbar and the selected repository.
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

void_t detail( char_cptr_t const label, motor::string_in_t value )
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored( muted, "%s", label );
    ImGui::TableNextColumn();
    ImGui::TextWrapped( "%s", value.c_str() );
    ImGui::TableNextColumn();

    ImGui::PushID( label );
    if( ImGui::SmallButton( "Copy" ) ) ImGui::SetClipboardText( value.c_str() );
    ImGui::PopID();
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
    ImGui::TextColored( muted, "Repositories   %zu", scan_.repositories.size() );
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
            draw->AddCircleFilled(
                { pos.x + 10, pos.y + 16 }, 3.5f, ImGui::GetColorU32( selected ? accent : muted ) );
            draw->AddText(
                { pos.x + 24, pos.y + 8 }, ImGui::GetColorU32( ImGuiCol_Text ), repo.name.c_str() );

            if( ImGui::IsItemHovered() )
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

    auto const pos = ImGui::GetCursorScreenPos();
    float_t const width = ImGui::GetContentRegionAvail().x;
    bool_t const show_planet = width >= 440.f;
    if( show_planet )
    {
        ImVec2 const center{ pos.x + width - 58.f, pos.y + 32.f };
        auto * draw = ImGui::GetWindowDrawList();
        for( int_t i = 0; i < 26; ++i )
        {
            float_t const x = pos.x + width - 132.f + std::fmod( i * 0.618034f, 1.f ) * 130.f;
            float_t const y = pos.y + std::fmod( i * i * 0.03183f, 1.f ) * 65.f;
            draw->AddCircleFilled( { x, y }, 1.f, IM_COL32( 136, 161, 219, 140 ) );
        }
        draw_planet( center, 26.f );
    }

    ImGui::TextColored( accent, "LOCAL REPOSITORY" );
    ImGui::PushTextWrapPos( ImGui::GetCursorPosX() + width - ( show_planet ? 140.f : 0.f ) );
    ImGui::PushFont( nullptr, 26 );
    ImGui::TextUnformatted( repo->name.c_str() );
    ImGui::PopFont();
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    if( push_.active() )
    {
        if( push_.draw() )
        {
            changes_.select( repo->path );
            loader_->request( repo->path );
        }
        return;
    }

    if( ImGui::BeginTable( "Repository", 3 ) )
    {
        ImGui::TableSetupColumn( "Property", ImGuiTableColumnFlags_WidthFixed, 140.f );
        ImGui::TableSetupColumn( "Value", ImGuiTableColumnFlags_WidthStretch );
        ImGui::TableSetupColumn( "Action", ImGuiTableColumnFlags_WidthFixed, 64.f );
        detail( repo->detached ? "Detached HEAD" : "Current branch", repo->branch );
        detail( "Working directory", utf8( repo->path ) );
        ImGui::EndTable();
    }
    ImGui::Separator();

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted( "Changes" );
    ImGui::SameLine();
    ImGui::SetCursorPosX(
        ImGui::GetCursorPosX() + std::max( 0.f, ImGui::GetContentRegionAvail().x - 220.f ) );
    ImGui::BeginDisabled( changes_.busy() );
    if( ImGui::Button( "Push preview", { 120, 0 } ) ) push_.open( repo->path );
    ImGui::SameLine();
    if( ImGui::Button( "Refresh", { 90, 0 } ) ) select_repository( *repo );
    ImGui::EndDisabled();

    if( push_.active() ) return;
    if( changes_.loaded() )
    {
        if( changes_.draw() ) loader_->request( repo->path );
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
        auto const path = github_->draw( scan_ );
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
        configured_ = true;
    }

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
        ImGui::TextColored( accent, "gitOrbit" );
        ImGui::PopFont();
        ImGui::BeginDisabled( changes_.busy() || push_.busy() );
        if( size.x >= 400 ) ImGui::SameLine( 172 );
        auto const view_button = [ this ]( char_cptr_t const label, bool_t const github )
        {
            bool_t const selected = show_github_ == github;
            if( selected )
                ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.09f, 0.40f, 0.35f, 1.f ) );
            if( ImGui::Button( label, { 85, 0 } ) && !selected )
            {
                github_->clear_input();
                show_github_ = github;
            }
            if( selected ) ImGui::PopStyleColor();
        };
        view_button( "Local", false );
        ImGui::SameLine();
        view_button( "GitHub", true );
        if( size.x >= 735 ) ImGui::SameLine( 380 );
        ImGui::SetNextItemWidth( std::max( 50.f, ImGui::GetContentRegionAvail().x - 100.f ) );
        bool_t const enter = ImGui::InputTextWithHint( "##folder", "Repository folder",
            folder_.data(), folder_.size(), ImGuiInputTextFlags_EnterReturnsTrue );
        ImGui::SameLine();
        if( ImGui::Button( "Scan", { 90, 0 } ) || enter ) refresh();
        ImGui::Spacing();

        ImGui::EndDisabled();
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
        console_->draw( current, !changes_.busy() && !push_.busy() );
    }
    ImGui::End();
    ImGui::PopFont();
}
