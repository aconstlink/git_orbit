#include <head_recovery.h>
#include <modal.hpp>

#include <algorithm>
#include <utility>

namespace
{
using namespace motor::core::types;

bool_t recovery_button( orbit::theme_in_t theme, char_cptr_t const label, bool_t const enabled )
{
    ImGui::BeginDisabled( !enabled || ImGui::GetMouseClickedCount( ImGuiMouseButton_Left ) > 1 );
    theme.push_action();
    bool_t const clicked = ImGui::Button( label, { -1, 0 } );
    orbit::theme::pop_action();
    ImGui::EndDisabled();
    return clicked;
}
} // namespace

void_t orbit::head_recovery::open(
    orbit::core::path_in_t root, motor::string_in_t preferred, bool_t const committing )
{
    list_.reset();
    preferred_ = preferred;
    committing_ = committing;
    name_.fill( 0 );
    owner_ = {};
    owner_missing_ = false;
    reader_.request( [ root ]( std::stop_token const & stop )
    { return orbit::core::read_branches( root, stop ); } );
    ImGui::OpenPopup( "Detached HEAD" );
}

void_t orbit::head_recovery::pick( orbit::core::branch_list_t && list )
{
    // Propose the previous destination first. Never switch without a click.
    std::erase_if(
        list.branches, []( orbit::core::branch_in_t branch ) { return !branch.remote.empty(); } );
    auto const preferred =
        std::ranges::find( list.branches, preferred_, &orbit::core::branch_t::name );
    auto const same =
        std::ranges::find_if( list.branches, [ &list ]( orbit::core::branch_in_t branch )
    { return branch.oid == list.head && branch.worktree.empty(); } );
    selected_ = preferred != list.branches.end() ? std::size_t( preferred - list.branches.begin() )
                : same != list.branches.end()    ? std::size_t( same - list.branches.begin() )
                                                 : 0;
    list_ = std::make_shared< orbit::core::branch_list_t >( std::move( list ) );
}

orbit::head_recovery::choice orbit::head_recovery::draw_choices( orbit::theme_in_t theme )
{
    auto const & branches = list_->branches;
    if( !branches.empty() )
    {
        ImGui::TextDisabled( "Local branch" );
        ImGui::SetNextItemWidth( -1 );
        auto const & current = branches[ selected_ ];
        auto const preview =
            orbit::fit_name( current.name, ImGui::GetContentRegionAvail().x - 55.f );
        if( ImGui::BeginCombo( "##destination", preview.c_str() ) )
        {
            for( std::size_t i = 0; i < branches.size(); ++i )
            {
                auto const & item = branches[ i ];
                ImGui::PushID( int_t( i ) );
                auto const p = ImGui::GetCursorScreenPos();
                if( ImGui::Selectable(
                        "##candidate", selected_ == i, 0, { 0, ImGui::GetTextLineHeight() } ) )
                {
                    selected_ = i;
                    owner_missing_ = false;
                }
                auto const label =
                    orbit::fit_name( item.name, ImGui::GetContentRegionAvail().x - 86.f );
                auto * draw = ImGui::GetWindowDrawList();
                draw->AddText( p, ImGui::GetColorU32( ImGuiCol_Text ), label.c_str() );
                char_cptr_t const detail =
                    !item.worktree.empty() ? "In use" : item.short_id.c_str();
                draw->AddText(
                    { p.x + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize( detail ).x,
                        p.y },
                    ImGui::GetColorU32( item.oid == list_->head ? theme.accent : theme.muted ),
                    detail );
                ImGui::SetItemTooltip( "%s", item.name.c_str() );
                if( selected_ == i ) ImGui::SetItemDefaultFocus();
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        auto const & target = branches[ selected_ ];
        ImGui::SetItemTooltip( "%s", target.name.c_str() );
        if( !target.worktree.empty() )
        {
            ImGui::TextWrapped( "This branch is checked out in %s. Your edits will stay here.",
                target.worktree.c_str() );
            if( ImGui::Button( "Open worktree", { -1, 0 } ) )
            {
                auto const & path = target.worktree;
                orbit::core::path_t const folder( std::u8string( path.begin(), path.end() ) );
                auto const scan = orbit::core::scan_repositories( folder );
                if( scan.repositories.size() == 1 &&
                    scan.repositories.front().path == folder.lexically_normal() &&
                    !scan.repositories.front().detached &&
                    scan.repositories.front().branch == target.name )
                {
                    owner_ = scan.repositories.front();
                    return orbit::head_recovery::choice::open_worktree;
                }
                owner_missing_ = true;
            }
            if( owner_missing_ )
                ImGui::TextWrapped(
                    "This worktree is no longer available. Refresh and try again." );
        }
        else if( target.oid != list_->head )
        {
            ImGui::TextWrapped( "%s points to %s. Create a branch here to keep your current commit "
                                "before switching.",
                target.name.c_str(), target.short_id.c_str() );
        }
        else if( recovery_button( theme, "Attach to branch", !list_->conflicted ) )
            return orbit::head_recovery::choice::attach;
        ImGui::Separator();
    }

    ImGui::TextDisabled( "New branch at this commit" );
    ImGui::SetNextItemWidth( -1 );
    ImGui::InputTextWithHint( "##new-branch", "Branch name", name_.data(), name_.size() );
    if( recovery_button( theme, "Create branch here", name_[ 0 ] != 0 && !list_->conflicted ) )
        return orbit::head_recovery::choice::create;
    return orbit::head_recovery::choice::none;
}

orbit::head_recovery::choice orbit::head_recovery::draw(
    orbit::theme_in_t theme, orbit::core::status_in_t status )
{
    if( !ImGui::IsPopupOpen( "Detached HEAD" ) ) return orbit::head_recovery::choice::none;
    auto const size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize( { std::clamp( size.x - 32.f, 180.f, 460.f ), 0 }, ImGuiCond_Always );
    ImGui::SetNextWindowSizeConstraints( { 0, 0 }, { size.x, std::max( 100.f, size.y - 32.f ) } );
    if( !orbit::begin_modal( "Detached HEAD", ImGuiWindowFlags_AlwaysAutoResize ) )
        return orbit::head_recovery::choice::none;
    auto result = orbit::head_recovery::choice::none;
    ImGui::PushTextWrapPos( 0.f );
    ImGui::TextColored( theme.warning, "No branch is checked out at %s.", status.branch.c_str() );
    ImGui::TextUnformatted( "A commit here will not advance a branch. Attaching keeps your edits "
                            "and returns you to review." );
    if( auto list = reader_.take() ) pick( std::move( *list ) );
    if( !list_ )
        ImGui::TextDisabled( "Checking local branches..." );
    else if( !list_->error.empty() )
        ImGui::TextWrapped( "%s", list_->error.c_str() );
    else if( !list_->detached || list_->head != status.head ||
             list_->index_state != status.index_state )
        ImGui::TextWrapped( "The checkout changed. Cancel and refresh before continuing." );
    else
    {
        if( list_->conflicted )
            ImGui::TextWrapped( "Resolve conflicts before switching branches." );
        result = draw_choices( theme );
    }

    ImGui::Separator();
    bool_t const cancel = ImGui::Button( "Cancel" ) || ImGui::IsKeyPressed( ImGuiKey_Escape );
    if( committing_ && list_ && list_->error.empty() && list_->detached && !list_->conflicted &&
        list_->head == status.head && list_->index_state == status.index_state )
    {
        if( ImGui::GetContentRegionAvail().x > 265.f ) ImGui::SameLine();
        ImGui::PushStyleColor( ImGuiCol_Text, theme.warning );
        ImGui::BeginDisabled( ImGui::GetMouseClickedCount( ImGuiMouseButton_Left ) > 1 );
        if( ImGui::Button( "Commit detached" ) ) result = orbit::head_recovery::choice::commit;
        ImGui::EndDisabled();
        ImGui::PopStyleColor();
    }
    ImGui::PopTextWrapPos();
    if( cancel ) result = orbit::head_recovery::choice::none;
    if( cancel || result != orbit::head_recovery::choice::none )
    {
        reader_.cancel();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return result;
}

std::future< orbit::core::git_result_t > orbit::head_recovery::start(
    orbit::head_recovery::choice const decision ) const
{
    orbit::core::branch_request_t request;
    if( decision == orbit::head_recovery::choice::create )
        request = { orbit::core::branch_action::create, {}, name_.data() };
    else
        request = { orbit::core::branch_action::checkout, list_->branches[ selected_ ].ref, {} };
    return std::async( std::launch::async, [ list = list_, request = std::move( request ) ]()
    { return orbit::core::run_branch_action( list->root, *list, request ); } );
}
