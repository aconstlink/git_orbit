#include <workspace_dialog.h>
#include <modal.hpp>

#include <algorithm>
#include <chrono>
#include <utility>

namespace
{
using namespace motor::core::types;

void_t path_line( orbit::core::path_in_t path )
{
    auto const text = orbit::workspace_text( path );
    if( ImGui::SmallButton( "Copy path" ) ) ImGui::SetClipboardText( text.c_str() );
    if( ImGui::GetContentRegionAvail().x > 310.f ) ImGui::SameLine();
    ImGui::TextWrapped( "%s", text.c_str() );
}

motor::string_t short_id( motor::string_in_t id )
{
    return id.empty() ? motor::string_t( "-" ) : id.substr( 0, 9 );
}

void_t warning( orbit::theme_in_t theme, motor::string_in_t text )
{
    ImGui::PushStyleColor( ImGuiCol_Text, theme.warning );
    ImGui::TextWrapped( "%s", text.c_str() );
    ImGui::PopStyleColor();
}

void_t show_commit( char_cptr_t const label, motor::string_in_t oid )
{
    ImGui::TextDisabled( "%s", label );
    ImGui::SameLine();
    ImGui::TextUnformatted( short_id( oid ).c_str() );
    if( !oid.empty() ) ImGui::SetItemTooltip( "%s", oid.c_str() );
}
} // namespace

void_t orbit::workspace_dialog::show(
    orbit::core::path_in_t path, orbit::workspace_catalog const & catalog )
{
    path_ = path;
    auto const * entry = catalog.find( path );
    project_ = entry ? entry->project : path;
    requested_ = true;
    registering_ = false;
    page_ = page::overview;
    owner_.clear();
    error_.clear();
    inspect();
}

void_t orbit::workspace_dialog::inspect()
{
    info_ = {};
    reader_.request( [ path = path_ ]( std::stop_token const & stop )
    { return orbit::core::inspect_workspace( path, stop ); } );
}

void_t orbit::workspace_dialog::open( orbit::core::path_in_t path, motor::string_in_t module )
{
    target_ = { path, module };
    ImGui::CloseCurrentPopup();
}

void_t orbit::workspace_dialog::save( orbit::workspace_catalog & catalog )
{
    error_ = catalog.add( pending_ );
    if( !error_.empty() )
    {
        page_ = page::attach;
        error_ += " The folder is still available for registration.";
        return;
    }
    path_ = pending_.path;
    owner_.clear();
    page_ = page::overview;
    inspect();
}

void_t orbit::workspace_dialog::poll( orbit::workspace_catalog & catalog )
{
    if( auto result = reader_.take() )
    {
        if( registering_ )
        {
            registering_ = false;
            if( !result->error.empty() )
                error_ = result->error;
            else
                save( catalog );
        }
        else
            info_ = std::move( *result );
    }

    if( !busy() || setup_.wait_for( std::chrono::seconds( 0 ) ) != std::future_status::ready )
        return;
    try
    {
        auto result = setup_.get();
        if( result.error.empty() )
            save( catalog );
        else
        {
            error_ = std::move( result.error );
            owner_ = std::move( result.owner );
            if( result.partial )
                error_ += " Inspect the destination before retrying. You can register a valid "
                          "checkout here or choose another folder.";
        }
    } catch( std::exception const & )
    {
        error_ = "Workspace setup failed. Inspect the destination before retrying.";
    }
}

void_t orbit::workspace_dialog::submit( orbit::workspace_catalog & catalog )
{
    owner_.clear();
    pending_ = { project_, orbit::workspace_path( directory_.data() ), name_.data() };
    error_ = catalog.validate( pending_ );
    if( !error_.empty() ) return;
    if( page_ == page::attach )
    {
        registering_ = true;
        reader_.request( [ path = pending_.path ]( std::stop_token const & stop )
        { return orbit::core::inspect_workspace( path, stop ); } );
        return;
    }

    orbit::core::workspace_request_t request;
    request.source = path_;
    request.destination = pending_.path;
    request.mode =
        linked_ ? orbit::core::workspace_mode::linked : orbit::core::workspace_mode::clone;
    request.branch = parent_.name.data();
    request.create = parent_.create;
    for( std::size_t i = 0; i < modules_.size(); ++i )
    {
        auto const & choice = modules_[ i ];
        if( choice.name[ 0 ] )
            request.modules.push_back(
                { info_.modules[ i ].path, choice.name.data(), choice.create } );
    }
    setup_ = std::async( std::launch::async,
        [ request = std::move( request ) ] { return orbit::core::create_workspace( request ); } );
}

void_t orbit::workspace_dialog::branch_input( branch_field & field, bool_t const module )
{
    ImGui::PushID( &field );
    auto const & style = ImGui::GetStyle();
    auto const checkbox = ImGui::GetFrameHeight() + style.ItemInnerSpacing.x +
                          ImGui::CalcTextSize( "New branch" ).x + style.ItemSpacing.x + 2.f;
    bool_t const wide = ImGui::GetContentRegionAvail().x > checkbox + 178.f;
    ImGui::SetNextItemWidth( wide ? -checkbox : -1.f );
    ImGui::InputTextWithHint( "##branch",
        module && !field.create ? "Pinned commit"
        : field.create          ? "New branch name"
                                : "Existing local branch",
        field.name.data(), field.name.size() );
    if( wide ) ImGui::SameLine();
    ImGui::Checkbox( "New branch", &field.create );
    ImGui::PopID();
}

void_t orbit::workspace_dialog::form( orbit::theme_in_t theme, orbit::workspace_catalog & catalog )
{
    bool_t const create = page_ == page::create;
    ImGui::TextDisabled( "Workspace name" );
    ImGui::SetNextItemWidth( -1.f );
    ImGui::InputTextWithHint( "##name", "Rendering", name_.data(), name_.size() );
    ImGui::TextDisabled( "%s", create ? "New or empty destination" : "Existing checkout" );
    ImGui::SetNextItemWidth( -1.f );
    ImGui::InputTextWithHint(
        "##directory", "Absolute folder path", directory_.data(), directory_.size() );
    bool_t ready = name_[ 0 ] && directory_[ 0 ];
    if( create )
    {
        if( ImGui::RadioButton( "Independent clone", !linked_ ) ) linked_ = false;
        if( ImGui::GetContentRegionAvail().x > 380.f ) ImGui::SameLine();
        if( ImGui::RadioButton( "Linked worktree", linked_ ) ) linked_ = true;
        if( linked_ )
            warning( theme,
                "Linked checkouts share refs and configuration. Use a different branch in "
                "each worktree. Updating or unregistering modules can affect other worktrees." );
        else
            ImGui::TextWrapped( "Copies committed files from local repositories. Initialize all "
                                "source submodules first." );

        ImGui::SeparatorText( "Parent branch" );
        branch_input( parent_, false );
        ready = ready && parent_.name[ 0 ];
        if( parent_.create )
            ImGui::TextDisabled( "Starts at the source HEAD (%s)", short_id( info_.head ).c_str() );
        if( !modules_.empty() )
        {
            ImGui::SeparatorText( "Submodules" );
            ImGui::TextWrapped( "Leave a branch blank to check out the parent commit's pin with "
                                "detached HEAD. New branches start at that pin." );
        }
        for( std::size_t i = 0; i < modules_.size(); ++i )
        {
            auto const & module = info_.modules[ i ];
            ImGui::TextUnformatted( module.path.c_str() );
            branch_input( modules_[ i ], true );
            ready = ready && ( !modules_[ i ].create || modules_[ i ].name[ 0 ] );
        }
    }
    else
        ImGui::TextWrapped(
            "Adds this checkout to the list. Its branches, index and files stay as they are." );

    ImGui::BeginDisabled( !ready );
    theme.push_action();
    if( ImGui::Button( create ? "Create workspace" : "Register workspace" ) ) submit( catalog );
    orbit::theme::pop_action();
    ImGui::EndDisabled();
    if( create && !error_.empty() && ImGui::Button( "Register existing checkout" ) )
    {
        page_ = page::attach;
        error_.clear();
        owner_.clear();
    }
}

void_t orbit::workspace_dialog::overview( orbit::theme_in_t theme )
{
    if( ImGui::Button( "New workspace" ) )
    {
        linked_ = false;
        page_ = page::create;
        parent_ = {};
        if( info_.branch.size() < parent_.name.size() )
            std::copy( info_.branch.begin(), info_.branch.end(), parent_.name.begin() );
        modules_.assign( info_.modules.size(), branch_field{} );
    }
    if( ImGui::GetContentRegionAvail().x > 340.f ) ImGui::SameLine();
    if( ImGui::Button( "Register existing" ) ) page_ = page::attach;
    if( page_ != page::overview )
    {
        name_.fill( 0 );
        directory_.fill( 0 );
        return;
    }

    ImGui::SeparatorText( "Current checkout" );
    if( ImGui::Button( "Changes##parent" ) ) open( path_ );
    ImGui::SameLine();
    ImGui::TextWrapped( "%s   %s", info_.branch.empty() ? "Detached HEAD" : info_.branch.c_str(),
        short_id( info_.head ).c_str() );
    if( info_.shared )
        warning( theme, "This checkout shares Git configuration with other worktrees." );
    if( !info_.modules.empty() ) ImGui::SeparatorText( "Submodules" );
    for( auto const & module : info_.modules )
    {
        ImGui::PushID( &module );
        ImGui::BeginDisabled( module.actual.empty() );
        if( ImGui::Button( "Changes" ) ) open( path_, module.path );
        ImGui::EndDisabled();
        ImGui::SameLine();
        auto const state = !module.branch.empty()  ? module.branch.c_str()
                           : module.actual.empty() ? "Unavailable"
                                                   : "Detached HEAD";
        ImGui::TextWrapped(
            "%s   %s%s", module.path.c_str(), state, module.dirty ? "   Modified" : "" );
        auto const wide = ImGui::GetContentRegionAvail().x > 520.f;
        ImGui::PushFont( theme.fonts.code(), 0.f );
        show_commit( "Parent", module.recorded );
        if( wide ) ImGui::SameLine();
        show_commit( "Index", module.staged );
        if( wide ) ImGui::SameLine();
        show_commit( "Checkout", module.actual );
        ImGui::PopFont();
        if( module.shared ) warning( theme, "Shared submodule configuration" );
        if( !module.error.empty() ) warning( theme, module.error );
        ImGui::PopID();
    }
    if( !info_.modules.empty() )
        ImGui::TextWrapped( "Review and stage a changed submodule pointer explicitly in the "
                            "parent's Changes view." );
}

orbit::workspace_target_t orbit::workspace_dialog::draw(
    orbit::theme_in_t theme, orbit::workspace_catalog & catalog )
{
    if( requested_ )
    {
        ImGui::OpenPopup( "Workspaces" );
        requested_ = false;
    }
    auto const display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(
        { std::min( 675.f, display.x - 24.f ), std::min( 630.f, display.y - 32.f ) } );
    ImGui::SetNextWindowPos( { display.x * .5f, display.y * .5f }, ImGuiCond_Always, { .5f, .5f } );
    if( !orbit::begin_modal(
            "Workspaces", ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings ) )
        return {};
    poll( catalog );
    bool_t const running = busy() || registering_;
    auto const * item = catalog.find( path_ );
    ImGui::TextColored( theme.accent, "%s",
        item ? item->name.c_str() : orbit::workspace_text( path_.filename() ).c_str() );
    if( ImGui::BeginChild( "Workspace details", { 0, -ImGui::GetFrameHeightWithSpacing() } ) )
    {
        path_line( path_ );
        ImGui::Separator();
        if( running )
            ImGui::TextWrapped( "%s", busy() ? "Creating workspace..." : "Checking checkout..." );
        else if( page_ == page::forget )
        {
            ImGui::TextWrapped( "Remove this entry from the workspace list? All files, branches "
                                "and Git worktrees will stay on disk." );
            if( ImGui::Button( "Forget workspace" ) )
            {
                error_ = catalog.forget( path_ );
                if( error_.empty() )
                {
                    path_ = project_;
                    page_ = page::overview;
                    inspect();
                }
            }
        }
        else if( page_ != page::overview )
            form( theme, catalog );
        else if( reader_.busy() )
            ImGui::TextDisabled( "Reading checkout..." );
        else if( !info_.error.empty() )
            warning( theme, info_.error );
        else
            overview( theme );
        if( !error_.empty() )
        {
            warning( theme, error_ );
            if( !owner_.empty() )
            {
                // An owner can be a module in another named workspace.
                // Keep its parent trail so Alt+Left still returns to that workspace.
                orbit::workspace_target_t target{ owner_, {} };
                for( auto const & module : info_.modules )
                {
                    auto const relative = orbit::workspace_path( module.path );
                    if( project_ / relative == owner_ )
                    {
                        target = { project_, module.path };
                        break;
                    }
                    auto const & items = catalog.entries();
                    auto const match =
                        std::ranges::find_if( items, [ & ]( orbit::named_workspace_in_t row )
                    { return row.project == project_ && row.path / relative == owner_; } );
                    if( match != items.end() )
                    {
                        target = { match->path, module.path };
                        break;
                    }
                }
                if( auto const * owner = catalog.find( target.root ) )
                    ImGui::TextColored( theme.accent, "%s", owner->name.c_str() );
                if( ImGui::Button( "Open owning checkout" ) ) open( target.root, target.module );
            }
        }
    }
    ImGui::EndChild();
    ImGui::BeginDisabled( busy() || registering_ );
    if( ImGui::Button( "Close" ) ||
        ( !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed( ImGuiKey_Escape ) ) )
    {
        reader_.cancel();
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if( page_ == page::overview )
    {
        if( ImGui::Button( "Refresh" ) ) inspect();
        if( catalog.find( path_ ) )
        {
            ImGui::SameLine();
            if( ImGui::Button(
                    ImGui::GetWindowWidth() < 370.f ? "Forget" : "Forget workspace..." ) )
                page_ = page::forget;
        }
    }
    else if( ImGui::Button( "Back" ) )
    {
        page_ = page::overview;
        owner_.clear();
        error_.clear();
    }
    ImGui::EndDisabled();
    ImGui::EndPopup();
    return std::exchange( target_, {} );
}
