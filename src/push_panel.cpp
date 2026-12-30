#include <push_panel.hpp>

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <exception>
#include <utility>

namespace
{
using namespace motor::core::types;

constexpr ImVec4 mint{ 0.43f, 0.89f, 0.79f, 1.f };
constexpr ImVec4 amber{ 1.f, 0.78f, 0.49f, 1.f };
constexpr ImVec4 red{ 1.f, 0.57f, 0.57f, 1.f };

void_t message( ImVec4 const & color, motor::string_in_t text )
{
    ImGui::PushStyleColor( ImGuiCol_Text, color );
    ImGui::TextWrapped( "%s", text.c_str() );
    ImGui::PopStyleColor();
}

void_t target( orbit::core::push_preview_in_t preview )
{
    ImGui::TextWrapped( "%s  ->  %s / %s", preview.branch.c_str(), preview.remote.c_str(),
        preview.destination.c_str() );
}
} // namespace

void_t orbit::push_panel::open( orbit::core::path_in_t root )
{
    root_ = root;
    notice_.clear();
    load();
}

void_t orbit::push_panel::close()
{
    root_.clear();
    preview_ = {};
    notice_.clear();
}

void_t orbit::push_panel::load(
    motor::string_in_t remote, motor::string_in_t destination, std::size_t const offset )
{
    if( busy() ) return;
    started_ = ImGui::GetTime();
    set_upstream_ = false;
    reading_ = std::async( std::launch::async, [ root = root_, remote, destination, offset ]()
    { return orbit::core::read_push( root, remote, destination, {}, offset ); } );
}

bool_t orbit::push_panel::finish()
{
    if( pushing_.valid() &&
        pushing_.wait_for( std::chrono::seconds( 0 ) ) == std::future_status::ready )
    {
        orbit::core::git_result_t result;
        try
        {
            result = pushing_.get();
        } catch( std::exception const & )
        {
            result.error = "Unable to verify the push result. Check the remote before retrying.";
        }

        failed_ = result.exit_code != 0;
        notice_ = failed_ ? std::move( result.error ) : "Push completed.";
        if( failed_ )
            load( preview_.remote, preview_.destination );
        else
            load();
        return true;
    }

    if( reading_.valid() &&
        reading_.wait_for( std::chrono::seconds( 0 ) ) == std::future_status::ready )
    {
        try
        {
            preview_ = reading_.get();
        } catch( std::exception const & )
        {
            preview_ = {};
            preview_.error = "Unable to read the local push configuration.";
        }

        destination_.fill( 0 );
        if( preview_.destination.size() < destination_.size() )
            std::copy(
                preview_.destination.begin(), preview_.destination.end(), destination_.begin() );
        else
            preview_.error = "The destination branch name is too long.";
    }
    return false;
}

void_t orbit::push_panel::draw_destination()
{
    ImGui::TextDisabled( "Local branch" );
    ImGui::SameLine();
    ImGui::TextWrapped( "%s   %.10s", preview_.branch.c_str(), preview_.head.c_str() );

    if( preview_.has_upstream )
    {
        ImGui::TextDisabled( "Upstream" );
        ImGui::SameLine();
        ImGui::TextWrapped( "%s / %s", preview_.remote.c_str(), preview_.destination.c_str() );
        return;
    }

    if( preview_.remotes.empty() ) return;
    float_t const width = ImGui::GetContentRegionAvail().x;
    bool_t const wide = width >= 440.f;
    float_t const remote_width = wide ? width * 0.3f : width;
    ImGui::TextDisabled( "Remote" );
    if( wide )
    {
        ImGui::SameLine( ImGui::GetCursorPosX() + remote_width + ImGui::GetStyle().ItemSpacing.x );
        ImGui::TextDisabled( "Destination branch" );
    }
    ImGui::SetNextItemWidth( remote_width );
    if( ImGui::BeginCombo( "##remote", preview_.remote.c_str() ) )
    {
        for( auto const & name : preview_.remotes )
        {
            bool_t const selected = name == preview_.remote;
            if( ImGui::Selectable( name.c_str(), selected ) && !selected )
            {
                notice_.clear();
                load( name, destination_.data() );
            }
            if( selected ) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if( wide )
        ImGui::SameLine();
    else
        ImGui::TextDisabled( "Destination branch" );

    ImGui::SetNextItemWidth( std::max( 70.f, ImGui::GetContentRegionAvail().x - 102.f ) );
    bool_t const enter = ImGui::InputText( "##destination", destination_.data(),
        destination_.size(), ImGuiInputTextFlags_EnterReturnsTrue );
    ImGui::SameLine();
    ImGui::BeginDisabled( destination_[ 0 ] == 0 );
    if( ( ImGui::Button( "Preview", { 92, 0 } ) || enter ) && destination_[ 0 ] )
    {
        notice_.clear();
        load( preview_.remote, destination_.data() );
    }
    ImGui::EndDisabled();
}

void_t orbit::push_panel::draw_history()
{
    ImGui::Separator();
    if( !preview_.known_destination )
    {
        message( amber, "No local record of this destination. Showing all reachable commits." );
    }
    else if( preview_.behind )
    {
        message(
            amber, "The local branch is behind. Integrate the remote changes before pushing." );
    }
    else if( !preview_.outgoing_count )
    {
        ImGui::TextColored( mint, "Up to date with the last known destination." );
    }

    ImGui::Text( "%zu %s", preview_.outgoing_count,
        preview_.known_destination ? "outgoing" : "reachable commits" );
    if( preview_.known_destination )
    {
        ImGui::SameLine();
        ImGui::TextDisabled( "  %u behind   /   last known remote state", preview_.behind );
    }

    auto const page = orbit::core::push_page_size;
    auto const first = preview_.offset;
    auto const last = first + preview_.outgoing.size();
    if( preview_.outgoing_count > page )
    {
        ImGui::BeginDisabled( first == 0 );
        if( ImGui::SmallButton( "Previous" ) )
            load( preview_.remote, preview_.destination, first - page );
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled( "%zu - %zu of %zu", first + 1, last, preview_.outgoing_count );
        ImGui::SameLine();
        ImGui::BeginDisabled( last == preview_.outgoing_count );
        if( ImGui::SmallButton( "Next" ) ) load( preview_.remote, preview_.destination, last );
        ImGui::EndDisabled();
    }
    if( preview_.outgoing.empty() ) return;

    float_t const height = std::max( 96.f, ImGui::GetContentRegionAvail().y - 58.f );
    ImGui::PushStyleVar( ImGuiStyleVar_CellPadding, { 8, 6 } );
    ImGui::PushID( int_t( first ) );
    if( ImGui::BeginTable( "Outgoing", 2,
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_NoSavedSettings,
            { 0, height } ) )
    {
        ImGui::TableSetupColumn( "Commit", ImGuiTableColumnFlags_WidthFixed, 90 );
        ImGui::TableSetupColumn( "Subject", ImGuiTableColumnFlags_WidthStretch );
        for( auto const & commit : preview_.outgoing )
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored( mint, "%.9s", commit.id.c_str() );
            if( ImGui::IsItemHovered() ) ImGui::SetTooltip( "%s", commit.id.c_str() );
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( commit.subject.c_str() );
            if( ImGui::IsItemHovered() ) ImGui::SetTooltip( "%s", commit.subject.c_str() );
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
    ImGui::PopStyleVar();
}

void_t orbit::push_panel::confirm()
{
    if( !preview_.has_upstream )
    {
        ImGui::Checkbox( "Set upstream on first push", &set_upstream_ );
        if( ImGui::GetContentRegionAvail().x > 405.f ) ImGui::SameLine();
    }

    ImGui::BeginDisabled( busy() || !orbit::core::can_push( preview_, set_upstream_ ) );
    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.09f, 0.40f, 0.35f, 1.f ) );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.12f, 0.50f, 0.42f, 1.f ) );
    if( ImGui::Button( "Push...", { 118, 0 } ) ) ImGui::OpenPopup( "Confirm push" );
    ImGui::PopStyleColor( 2 );
    ImGui::EndDisabled();

    auto const size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(
        { size.x * 0.5f, size.y * 0.5f }, ImGuiCond_Appearing, { 0.5f, 0.5f } );
    ImGui::SetNextWindowSize( { std::min( 480.f, size.x * 0.92f ), 0 } );
    if( !ImGui::BeginPopupModal( "Confirm push", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
        return;

    ImGui::TextColored( mint, "Publish local branch" );
    target( preview_ );
    ImGui::TextWrapped( "Local tip %.12s   /   %zu %s", preview_.head.c_str(),
        preview_.outgoing_count, preview_.known_destination ? "outgoing" : "reachable commits" );
    if( !preview_.has_upstream )
        ImGui::TextWrapped( "Git will set this destination as the upstream." );
    if( !preview_.known_destination )
        ImGui::TextWrapped(
            "The destination has no local tracking record. Its current state is unknown." );
    ImGui::Separator();

    if( ImGui::Button( "Confirm push", { 150, 0 } ) )
    {
        ImGui::CloseCurrentPopup();
        notice_.clear();
        started_ = ImGui::GetTime();
        phase_ = std::make_shared< std::atomic< orbit::core::push_phase > >(
            orbit::core::push_phase::verifying );
        pushing_ = std::async( std::launch::async,
            [ root = root_, reviewed = preview_, set = set_upstream_, phase = phase_ ]()
        { return orbit::core::push_branch( root, reviewed, set, phase.get() ); } );
    }
    ImGui::SameLine();
    if( ImGui::Button( "Cancel" ) || ImGui::IsKeyPressed( ImGuiKey_Escape ) )
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

bool_t orbit::push_panel::draw()
{
    bool_t const refresh = finish();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted( "Push preview" );
    if( ImGui::GetContentRegionAvail().x > 345.f ) ImGui::SameLine();
    ImGui::BeginDisabled( busy() );
    if( ImGui::Button( "Back to changes" ) ) close();
    ImGui::SameLine();
    if( ImGui::Button( "Refresh" ) )
    {
        notice_.clear();
        load( preview_.remote, destination_.data() );
    }
    ImGui::EndDisabled();
    if( !active() ) return true;

    ImGui::Separator();
    if( !notice_.empty() ) message( failed_ ? red : mint, notice_ );
    if( busy() )
    {
        if( pushing_.valid() )
        {
            target( preview_ );
            bool_t const verifying = phase_->load() == orbit::core::push_phase::verifying;
            ImGui::Text( "%s   %.1f s",
                verifying ? "Checking branch and destination..." : "Pushing with Git...",
                ImGui::GetTime() - started_ );
        }
        else
            ImGui::TextDisabled( "Reading local branch and commits..." );
        ImGui::ProgressBar( -float_t( ImGui::GetTime() ) - 1.f, { -1, 6 }, "" );
        return refresh;
    }

    if( !preview_.branch.empty() ) draw_destination();
    if( busy() ) return refresh;
    if( !preview_.has_upstream && !preview_.remotes.empty() &&
        preview_.destination != destination_.data() )
    {
        set_upstream_ = false;
        ImGui::TextWrapped( "Select Preview to check the edited destination." );
    }
    else if( !preview_.error.empty() )
    {
        message( amber, preview_.error );
    }
    else
    {
        draw_history();
        confirm();
    }
    return refresh;
}
