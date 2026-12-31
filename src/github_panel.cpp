#include <github_panel.h>
#include <github_http.h>

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>

namespace
{
using namespace motor::core::types;

void_t warning( orbit::theme_in_t theme, motor::string_in_t text )
{
    if( text.empty() ) return;
    ImGui::PushStyleColor( ImGuiCol_Text, theme.warning );
    ImGui::TextWrapped( "%s", text.c_str() );
    ImGui::PopStyleColor();
}

template < typename T >
bool_t ready( std::future< T > const & task )
{
    return task.valid() && task.wait_for( std::chrono::seconds( 0 ) ) == std::future_status::ready;
}
} // namespace

orbit::github_panel::~github_panel()
{
    cancel_request_.request_stop();
    cancel_match_.request_stop();
    clear_input();
}

void_t orbit::github_panel::clear_input()
{
    volatile char_t * const bytes = token_.data();
    for( std::size_t i = 0; i < token_.size(); ++i ) bytes[ i ] = 0;
}

void_t orbit::github_panel::invalidate_local()
{
    cancel_match_.request_stop();
    local_.clear();
    unreadable_ = 0;
    needs_match_ = true;
}

void_t orbit::github_panel::sign_out()
{
    cancel_request_.request_stop();
    client_ = {};
    clear_input();
    filter_.fill( 0 );
    catalog_ = {};
    notice_.clear();
    selected_ = 0;
    visible_.clear();
    invalidate_local();
}

void_t orbit::github_panel::load()
{
    if( reading_.valid() || !client_ ) return;
    cancel_request_ = std::stop_source{};
    notice_.clear();
    reading_ =
        std::async( std::launch::async, [ get = client_, stop = cancel_request_.get_token() ]()
    { return orbit::core::read_github( get, stop ); } );
}

void_t orbit::github_panel::refilter()
{
    visible_.clear();
    for( std::size_t i = 0; i < catalog_.repositories.size(); ++i )
    {
        if( orbit::core::github_matches_filter( catalog_.repositories[ i ], filter_.data() ) )
            visible_.push_back( i );
    }
    if( !visible_.empty() && std::ranges::find( visible_, selected_ ) == visible_.end() )
        selected_ = visible_.front();
    reset_scroll_ = true;
}

void_t orbit::github_panel::poll()
{
    if( ready( reading_ ) )
    {
        auto result = reading_.get();
        if( !cancel_request_.stop_requested() )
        {
            if( result.failure == orbit::core::github_failure::none )
            {
                motor::string_t previous;
                if( selected_ < catalog_.repositories.size() )
                    previous = catalog_.repositories[ selected_ ].full_name;
                catalog_ = std::move( result );
                auto const & repos = catalog_.repositories;
                auto const entry = std::ranges::find(
                    repos, previous, &orbit::core::github_repository_t::full_name );
                selected_ = entry == repos.end() ? 0 : std::size_t( entry - repos.begin() );
                refilter();
                invalidate_local();
            }
            else
            {
                // A failed refresh never substitutes the first few pages for a complete list.
                if( catalog_.login.empty() ||
                    result.failure == orbit::core::github_failure::authentication ||
                    result.failure == orbit::core::github_failure::access ||
                    ( !result.login.empty() && result.login != catalog_.login ) )
                {
                    sign_out();
                }
                notice_ = std::move( result.error );
                if( !catalog_.login.empty() ) notice_ += " Showing the last loaded list.";
            }
        }
    }

    if( ready( matching_ ) )
    {
        try
        {
            auto matches = matching_.get();
            if( !cancel_match_.stop_requested() )
            {
                unreadable_ = matches.unreadable;
                for( auto & match : matches.checkouts )
                    local_[ match.full_name ].push_back( std::move( match.path ) );
            }
        } catch( std::exception const & )
        {
            if( !cancel_match_.stop_requested() )
                notice_ = "Could not match local checkouts. Scan again.";
        }
    }
}

void_t orbit::github_panel::draw_sign_in( orbit::theme_in_t theme )
{
    auto const width = std::min( 610.f, ImGui::GetContentRegionAvail().x );
    ImGui::SetCursorPosX(
        ImGui::GetCursorPosX() + ( ImGui::GetContentRegionAvail().x - width ) * 0.5f );
    if( ImGui::BeginChild( "Connect", { width, 0 }, ImGuiChildFlags_AlwaysUseWindowPadding ) )
    {
        ImGui::TextColored( theme.accent, "GITHUB" );
        ImGui::PushFont( theme.fonts.strong(), 25 );
        ImGui::TextUnformatted( "Connect your account" );
        ImGui::PopFont();
        ImGui::TextWrapped(
            "Browse your GitHub repositories and find their checkouts in the scanned folder." );
        ImGui::Spacing();
        ImGui::TextUnformatted( "Personal access token" );
        ImGui::SetNextItemWidth( -1 );
        bool_t const enter = ImGui::InputText( "##github-token", token_.data(), token_.size(),
            ImGuiInputTextFlags_Password | ImGuiInputTextFlags_NoUndoRedo |
                ImGuiInputTextFlags_EnterReturnsTrue );
        ImGui::TextDisabled( "Kept in memory for this session only." );
        warning( theme, notice_ );
        ImGui::BeginDisabled( !token_[ 0 ] || reading_.valid() );
        theme.push_action();
        if( ( ImGui::Button( "Sign in", { 128, 0 } ) || enter ) && token_[ 0 ] &&
            !reading_.valid() )
        {
            client_ = orbit::github_client( token_.data() );
            clear_input();
            if( client_ )
                load();
            else
                notice_ = "Check your GitHub token for spaces or invalid characters.";
        }
        orbit::theme::pop_action();
        ImGui::EndDisabled();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextWrapped( "Use a fine-grained token with read access to repository metadata. "
                            "Only repositories available to that token will appear." );
        ImGui::TextLinkOpenURL(
            "Create a token on GitHub", "https://github.com/settings/personal-access-tokens/new" );
    }
    ImGui::EndChild();
}

void_t orbit::github_panel::draw_list( orbit::theme_in_t theme )
{
    ImGui::SetNextItemWidth( -1 );
    if( ImGui::InputTextWithHint(
            "##github-filter", "Filter by owner or name", filter_.data(), filter_.size() ) )
        refilter();
    ImGui::TextDisabled( "%zu of %zu repositories", visible_.size(), catalog_.repositories.size() );
    if( visible_.empty() )
    {
        ImGui::TextWrapped(
            catalog_.repositories.empty()
                ? "No repositories available to this token. Check its repository access on GitHub."
                : "No repositories match this filter." );
        return;
    }

    if( reset_scroll_ )
    {
        ImGui::SetNextWindowScroll( { 0, 0 } );
        reset_scroll_ = false;
    }
    ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, { 8, 8 } );
    if( ImGui::BeginTable( "GitHub repositories", 3,
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings,
            { 0, 0 } ) )
    {
        ImGui::TableSetupColumn( "Repository", ImGuiTableColumnFlags_WidthStretch );
        ImGui::TableSetupColumn( "Visibility", ImGuiTableColumnFlags_WidthFixed, 75 );
        ImGui::TableSetupColumn( "Local", ImGuiTableColumnFlags_WidthFixed, 44 );
        ImGui::TableSetupScrollFreeze( 0, 1 );
        ImGui::TableHeadersRow();

        ImGuiListClipper clipper;
        clipper.Begin( int_t( visible_.size() ) );
        while( clipper.Step() )
        {
            for( int_t i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i )
            {
                auto const index = visible_[ i ];
                auto const & repo = catalog_.repositories[ index ];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if( ImGui::Selectable( repo.full_name.c_str(), index == selected_,
                        ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_SelectOnNav ) )
                    selected_ = index;
                if( ImGui::IsItemHovered() ) ImGui::SetTooltip( "%s", repo.full_name.c_str() );

                ImGui::TableNextColumn();
                ImGui::TextColored( repo.visibility == "private" ? theme.warning : theme.muted,
                    "%s", repo.visibility.c_str() );
                ImGui::TableNextColumn();
                auto const match = local_.find( orbit::core::github_remote_name( repo.url ) );
                if( match != local_.end() )
                    ImGui::TextColored( theme.accent, "%zu", match->second.size() );
                else
                    ImGui::TextDisabled( matching_.valid() ? "..." : "-" );
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar();
}

orbit::core::path_t orbit::github_panel::draw_details(
    orbit::theme_in_t theme, orbit::core::scan_result_in_t scan )
{
    if( visible_.empty() ) return {};
    auto const & repo = catalog_.repositories[ selected_ ];
    ImGui::TextColored( theme.accent, "GITHUB REPOSITORY" );
    ImGui::PushFont( theme.fonts.strong(), 23 );
    ImGui::TextWrapped( "%s", repo.full_name.c_str() );
    ImGui::PopFont();
    ImGui::TextDisabled( "%s", repo.visibility.c_str() );
    ImGui::TextWrapped( "%s", repo.url.c_str() );
    ImGui::TextLinkOpenURL( "Open on GitHub", repo.url.c_str() );
    ImGui::SameLine();
    if( ImGui::SmallButton( "Copy link" ) ) ImGui::SetClipboardText( repo.url.c_str() );
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextUnformatted( "Local checkouts" );
    warning( theme, scan.error );
    if( matching_.valid() )
    {
        ImGui::TextDisabled( "Checking local remotes..." );
        return {};
    }
    if( unreadable_ )
        ImGui::TextColored( theme.warning, "Unreadable checkouts   %zu", unreadable_ );

    auto const match = local_.find( orbit::core::github_remote_name( repo.url ) );
    if( match == local_.end() )
    {
        ImGui::TextWrapped( "No matching remote in this folder. Scan another folder to look for a "
                            "local checkout." );
        return {};
    }

    orbit::core::path_t open;
    int_t id = 0;
    for( auto const & path : match->second )
    {
        auto const utf8 = path.u8string();
        motor::string_t const label( utf8.begin(), utf8.end() );
        ImGui::PushID( id++ );
        ImGui::TextWrapped( "%s", label.c_str() );
        if( ImGui::Button( "Open checkout" ) ) open = path;
        ImGui::PopID();
        ImGui::Separator();
    }
    return open;
}

orbit::core::path_t orbit::github_panel::draw(
    orbit::theme_in_t theme, orbit::core::scan_result_in_t scan )
{
    if( !client_ )
    {
        draw_sign_in( theme );
        return {};
    }

    if( needs_match_ && !matching_.valid() && !catalog_.repositories.empty() )
    {
        needs_match_ = false;
        cancel_match_ = std::stop_source{};
        matching_ = std::async( std::launch::async, [ scan, stop = cancel_match_.get_token() ]()
        { return orbit::core::match_github_remotes( scan, stop ); } );
    }

    ImGui::AlignTextToFramePadding();
    if( catalog_.login.empty() )
        ImGui::TextDisabled( "Signing in to GitHub..." );
    else
        ImGui::TextColored( theme.accent, "@%s", catalog_.login.c_str() );

    if( ImGui::GetContentRegionAvail().x > 465.f ) ImGui::SameLine();
    if( !catalog_.login.empty() )
    {
        ImGui::BeginDisabled( reading_.valid() );
        if( ImGui::Button( "Refresh GitHub" ) ) load();
        ImGui::EndDisabled();
        ImGui::SameLine();
    }
    if( ImGui::Button( catalog_.login.empty() ? "Cancel" : "Sign out" ) )
    {
        sign_out();
        return {};
    }
    warning( theme, notice_ );
    if( reading_.valid() ) ImGui::ProgressBar( -float_t( ImGui::GetTime() ) - 1.f, { -1, 5 }, "" );
    if( catalog_.login.empty() ) return {};

    orbit::core::path_t open;
    auto const space = ImGui::GetContentRegionAvail();
    bool_t const stacked = space.x < 750.f;
    ImVec2 const list_size =
        stacked ? ImVec2( 0, std::max( 190.f, space.y * 0.5f ) ) : ImVec2( space.x * 0.54f, 0 );
    if( ImGui::BeginChild( "GitHub list", list_size, ImGuiChildFlags_AlwaysUseWindowPadding ) )
        draw_list( theme );
    ImGui::EndChild();
    if( !stacked ) ImGui::SameLine();
    if( ImGui::BeginChild( "GitHub details", {}, ImGuiChildFlags_AlwaysUseWindowPadding ) )
        open = draw_details( theme, scan );
    ImGui::EndChild();
    return open;
}
