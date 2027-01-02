#include <branches_panel.h>
#include <modal.hpp>

#include <algorithm>
#include <chrono>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

motor::string_t display_ref( orbit::core::branch_in_t branch )
{
    return branch.remote.empty() ? branch.name : branch.remote + "/" + branch.name;
}

char_cptr_t action_label( orbit::core::branch_action const action )
{
    switch( action )
    {
    case orbit::core::branch_action::checkout:
        return "Switch branch";
    case orbit::core::branch_action::create:
        return "Create branch";
    case orbit::core::branch_action::track:
        return "Track remote branch";
    case orbit::core::branch_action::rename:
        return "Rename branch";
    case orbit::core::branch_action::delete_local:
        return "Delete local branch";
    case orbit::core::branch_action::delete_remote:
        return "Delete remote branch";
    }
    return "";
}

void_t draw_branch_row(
    orbit::theme_in_t theme, orbit::core::branch_in_t branch, bool_t const has_base )
{
    auto const p = ImGui::GetItemRectMin();
    auto const q = ImGui::GetItemRectMax();
    float_t const width = q.x - p.x;
    float_t const x = p.x + 22.f;
    float_t const right = q.x - 34.f;
    auto * draw = ImGui::GetWindowDrawList();
    bool_t const in_use = !branch.current && !branch.worktree.empty();
    auto const state = branch.current      ? "Current"
                       : in_use            ? "In use"
                       : branch.is_default ? "Default"
                       : !has_base         ? ""
                       : branch.merged     ? "Merged"
                                           : "Unmerged";
    auto const tint = branch.current      ? theme.accent
                      : in_use            ? theme.warning
                      : branch.is_default ? theme.info
                                          : theme.muted;
    float_t const status_width = width >= 200.f ? ImGui::CalcTextSize( state ).x : 0.f;
    if( status_width > 0.f )
        draw->AddText( { right - status_width, p.y + 5 }, ImGui::GetColorU32( tint ), state );
    if( branch.current )
        draw->AddCircleFilled( { p.x + 9, p.y + 14 }, 4, ImGui::GetColorU32( theme.accent ) );
    else
        draw->AddCircle( { p.x + 9, p.y + 14 }, 3, ImGui::GetColorU32( tint ), 12, 1.5f );

    auto const label = display_ref( branch );
    ImGui::PushFont( theme.fonts.strong(), 0.f );
    auto const name = orbit::fit_name( label, right - x - status_width - 12.f );
    draw->AddText( { x, p.y + 4 },
        branch.current ? ImGui::GetColorU32( theme.accent ) : ImGui::GetColorU32( ImGuiCol_Text ),
        name.c_str() );
    ImGui::PopFont();

    float_t details_right = right;
    if( !branch.upstream.empty() && width > 480.f )
    {
        auto const upstream = orbit::fit_name( branch.upstream, width * .35f );
        details_right -= ImGui::CalcTextSize( upstream.c_str() ).x;
        draw->AddText(
            { details_right, p.y + 25 }, ImGui::GetColorU32( theme.info ), upstream.c_str() );
        details_right -= 16.f;
    }
    if( details_right > x )
    {
        draw->PushClipRect( { x, p.y }, { details_right, q.y }, true );
        ImGui::PushFont( theme.fonts.code(), 15.f );
        draw->AddText(
            { x, p.y + 25 }, ImGui::GetColorU32( theme.muted ), branch.short_id.c_str() );
        float_t const offset = ImGui::CalcTextSize( branch.short_id.c_str() ).x + 10.f;
        ImGui::PopFont();
        draw->AddText(
            { x + offset, p.y + 24 }, ImGui::GetColorU32( theme.muted ), branch.subject.c_str() );
        draw->PopClipRect();
    }
    for( int_t i = -1; i <= 1; ++i )
        draw->AddCircleFilled( { q.x - 15.f + float_t( i ) * 5.f, p.y + 22 }, 1.4f,
            ImGui::GetColorU32( theme.muted ) );

    if( ImGui::BeginItemTooltip() )
    {
        ImGui::PushTextWrapPos( ImGui::GetCursorPosX() + 440.f );
        ImGui::TextUnformatted( label.c_str() );
        ImGui::TextColored(
            theme.muted, "%s  %s", branch.short_id.c_str(), branch.subject.c_str() );
        if( !branch.upstream.empty() ) ImGui::Text( "Upstream  %s", branch.upstream.c_str() );
        if( !branch.worktree.empty() ) ImGui::Text( "Worktree  %s", branch.worktree.c_str() );
        if( branch.is_default ) ImGui::TextUnformatted( "Default branch" );
        if( has_base && !branch.current )
            ImGui::TextUnformatted(
                branch.merged ? "Merged into HEAD" : "Contains commits outside HEAD" );
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}
} // namespace

void_t orbit::branches_panel::select( orbit::core::path_in_t root )
{
    if( root_ != root )
    {
        query_.fill( 0 );
        notice_.clear();
    }
    root_ = root;
    refresh();
}

void_t orbit::branches_panel::refresh()
{
    reading_.cancel();
    list_.reset();
    local_.clear();
    remote_.clear();
    selected_ = 0;
}

void_t orbit::branches_panel::filter()
{
    local_.clear();
    remote_.clear();
    auto const lower = []( char_t const c )
    {
        return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : int_t( c );
    };
    std::string_view const query( query_.data() );
    for( std::size_t i = 0; i < list_->branches.size(); ++i )
    {
        auto const & branch = list_->branches[ i ];
        if( !query.empty() )
        {
            auto const label = display_ref( branch );
            if( std::ranges::search( label, query, {}, lower, lower ).empty() ) continue;
        }
        ( branch.remote.empty() ? local_ : remote_ ).push_back( i );
    }
}

bool_t orbit::branches_panel::draw_group( orbit::theme_in_t theme, bool_t const remote )
{
    auto const & rows = remote ? remote_ : local_;
    if( rows.empty() ) return false;
    ImGui::PushFont( theme.fonts.strong(), 18.f );
    ImGui::TextColored(
        theme.muted, "%s   %zu", remote ? "Remote branches" : "Local branches", rows.size() );
    ImGui::PopFont();
    ImGui::Separator();
    bool_t open = false;
    ImGuiListClipper clipper;
    clipper.Begin( int_t( rows.size() ) );
    while( clipper.Step() )
    {
        for( int_t row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row )
        {
            auto const i = rows[ row ];
            auto const & branch = list_->branches[ i ];
            ImGui::PushID( int_t( i ) );
            if( ImGui::Selectable( "##branch", false, 0, { 0, 46 } ) ||
                ImGui::IsItemClicked( ImGuiMouseButton_Right ) )
            {
                selected_ = i;
                open = true;
            }
            if( ImGui::IsItemVisible() ) draw_branch_row( theme, branch, !list_->base.empty() );
            ImGui::PopID();
        }
    }
    return open;
}

void_t orbit::branches_panel::start()
{
    notice_.clear();
    writing_ =
        std::async( std::launch::async, [ root = root_, reviewed = list_, request = request_ ]()
    { return orbit::core::run_branch_action( root, *reviewed, request ); } );
}

void_t orbit::branches_panel::actions(
    orbit::theme_in_t theme, bool_t const open, bool_t const create )
{
    bool_t opening = create;
    if( create ) request_ = { orbit::core::branch_action::create, {}, {} };
    if( open ) ImGui::OpenPopup( "Branch options" );
    if( ImGui::BeginPopup( "Branch options" ) )
    {
        if( selected_ < list_->branches.size() )
        {
            auto const & branch = list_->branches[ selected_ ];
            ImGui::PushTextWrapPos( ImGui::GetCursorPosX() + 320.f );
            ImGui::TextUnformatted( display_ref( branch ).c_str() );
            if( !branch.worktree.empty() )
                ImGui::TextColored( theme.muted, "%s", branch.worktree.c_str() );
            ImGui::PopTextWrapPos();
            ImGui::Separator();
            auto const item = [ & ]( orbit::core::branch_action const action )
            {
                auto const reason = orbit::core::branch_unavailable( *list_, action, branch );
                if( ImGui::MenuItem( action_label( action ), nullptr, false, !reason ) )
                {
                    request_ = { action, branch.ref, {} };
                    opening = true;
                }
                if( reason && ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenDisabled ) )
                    ImGui::SetTooltip( "%s", reason );
            };
            if( branch.remote.empty() )
            {
                item( orbit::core::branch_action::checkout );
                item( orbit::core::branch_action::rename );
                item( orbit::core::branch_action::delete_local );
            }
            else
            {
                item( orbit::core::branch_action::track );
                item( orbit::core::branch_action::delete_remote );
            }
            ImGui::Separator();
            if( ImGui::MenuItem( "Copy branch name" ) )
                ImGui::SetClipboardText( branch.name.c_str() );
        }
        ImGui::EndPopup();
    }
    confirm( theme, opening );
}

void_t orbit::branches_panel::confirm( orbit::theme_in_t theme, bool_t const opening )
{
    auto const action = request_.action;
    bool_t const create = action == orbit::core::branch_action::create;
    bool_t const rename = action == orbit::core::branch_action::rename;
    bool_t const track = action == orbit::core::branch_action::track;
    bool_t const removing = action == orbit::core::branch_action::delete_local ||
                            action == orbit::core::branch_action::delete_remote;
    bool_t const needs_name = create || rename || track;
    if( opening )
    {
        name_.fill( 0 );
        if( rename || track )
        {
            auto const & name = list_->branches[ selected_ ].name;
            if( name.size() < name_.size() ) std::copy( name.begin(), name.end(), name_.begin() );
        }
        ImGui::OpenPopup( "Branch action" );
    }
    float_t const width = std::clamp( ImGui::GetIO().DisplaySize.x - 36.f, 180.f, 450.f );
    ImGui::SetNextWindowSize( { width, 0 }, ImGuiCond_Always );
    if( !orbit::begin_modal(
            "Branch action", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar ) )
        return;
    ImGui::PushFont( theme.fonts.strong(), 19.f );
    ImGui::TextColored( removing ? theme.negative : ImGui::GetStyleColorVec4( ImGuiCol_Text ), "%s",
        action_label( action ) );
    ImGui::PopFont();
    if( create )
        ImGui::TextWrapped( "Create and switch from %s.", list_->base.c_str() );
    else
    {
        auto const & target = list_->branches[ selected_ ];
        ImGui::TextWrapped( "%s  (%s)", display_ref( target ).c_str(), target.short_id.c_str() );
        if( removing )
        {
            if( !target.remote.empty() )
                ImGui::TextWrapped( "Delete this branch from %s for everyone who uses the remote.",
                    target.remote.c_str() );
            else
                ImGui::TextWrapped(
                    "Delete only this local branch. Its remote branch will be kept." );
            if( !target.merged ) ImGui::TextColored( theme.warning, "Unmerged commits" );
        }
        else if( track )
            ImGui::TextWrapped( "Create and switch to a local tracking branch." );
    }
    if( needs_name )
    {
        if( opening ) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth( -1 );
        ImGui::InputTextWithHint(
            "##branch-name", "New local branch name", name_.data(), name_.size() );
    }
    ImGui::Separator();
    if( ImGui::Button( "Cancel" ) || ImGui::IsKeyPressed( ImGuiKey_Escape ) )
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    auto const label = action_label( action );
    if( ImGui::GetContentRegionAvail().x > ImGui::CalcTextSize( label ).x + 118.f )
        ImGui::SameLine();
    // A second click on the menu item may land on the newly opened dialog.
    bool_t const repeated = ImGui::GetMouseClickedCount( ImGuiMouseButton_Left ) > 1;
    ImGui::BeginDisabled( ( needs_name && !name_[ 0 ] ) || ( removing && repeated ) );
    if( removing )
        ImGui::PushStyleColor( ImGuiCol_Text, theme.negative );
    else
        theme.push_action();
    if( ImGui::Button( label ) )
    {
        if( needs_name ) request_.name = name_.data();
        start();
        ImGui::CloseCurrentPopup();
    }
    if( removing )
        ImGui::PopStyleColor();
    else
        orbit::theme::pop_action();
    ImGui::EndDisabled();
    ImGui::EndPopup();
}

bool_t orbit::branches_panel::draw( orbit::theme_in_t theme )
{
    if( busy() )
    {
        if( writing_.wait_for( std::chrono::seconds( 0 ) ) != std::future_status::ready )
        {
            ImGui::TextDisabled( "Updating branches..." );
            return false;
        }
        try
        {
            auto result = writing_.get();
            failed_ = result.exit_code != 0;
            notice_ = std::move( failed_ ? result.error : result.output );
        } catch( std::exception const & error )
        {
            failed_ = true;
            notice_ = error.what();
        }
        return true;
    }

    if( !list_ && !reading_.busy() )
        reading_.request( [ root = root_ ]( std::stop_token const & stop )
        { return orbit::core::read_branches( root, stop ); } );
    if( auto result = reading_.take() )
    {
        list_ = std::make_shared< orbit::core::branch_list_t >( std::move( *result ) );
        filter();
    }
    if( !list_ )
    {
        ImGui::TextDisabled( "Reading branches..." );
        return false;
    }

    float_t const width = ImGui::GetContentRegionAvail().x;
    bool_t const compact = width < 395.f;
    ImGui::SetNextItemWidth( compact ? -1.f : width - 238.f );
    if( ImGui::InputTextWithHint(
            "##filter-branches", "Filter branches", query_.data(), query_.size() ) )
        filter();
    if( !compact ) ImGui::SameLine();
    if( ImGui::Button( "Refresh", { 88.f, 0 } ) )
    {
        notice_.clear();
        refresh();
        return false;
    }
    if( width > 220.f ) ImGui::SameLine();
    auto const reason =
        orbit::core::branch_unavailable( *list_, orbit::core::branch_action::create, {} );
    ImGui::BeginDisabled( reason || !list_->error.empty() );
    theme.push_action();
    bool_t const create = ImGui::Button( "New branch", { 126.f, 0 } );
    orbit::theme::pop_action();
    ImGui::EndDisabled();
    if( reason && ImGui::IsItemHovered( ImGuiHoveredFlags_AllowWhenDisabled ) )
        ImGui::SetTooltip( "%s", reason );
    if( !notice_.empty() || !list_->error.empty() )
    {
        ImGui::PushStyleColor(
            ImGuiCol_Text, failed_ || !list_->error.empty() ? theme.warning : theme.accent );
        ImGui::TextWrapped( "%s", list_->error.empty() ? notice_.c_str() : list_->error.c_str() );
        ImGui::PopStyleColor();
    }
    if( !list_->error.empty() ) return false;
    if( list_->head.empty() )
        ImGui::TextWrapped(
            "Create the first commit on %s to start a new branch.", list_->current.c_str() );
    else
    {
        ImGui::PushStyleColor( ImGuiCol_Text, list_->detached ? theme.warning : theme.muted );
        ImGui::TextWrapped( "%s  %s",
            list_->detached ? "Detached HEAD  /  Compared with" : "Compared with",
            list_->base.c_str() );
        ImGui::PopStyleColor();
    }

    bool_t open = false;
    if( ImGui::BeginChild( "Branch list" ) )
    {
        if( local_.empty() && remote_.empty() )
            ImGui::TextDisabled( "%s", query_[ 0 ] ? "No matching branches" : "No branches yet" );
        ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing, { 8, 5 } );
        open = draw_group( theme, false );
        if( !local_.empty() && !remote_.empty() ) ImGui::Spacing();
        if( draw_group( theme, true ) ) open = true;
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
    actions( theme, open, create );
    return false;
}
