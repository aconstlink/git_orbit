#include <orbit/core/workspaces.h>

#include <orbit/core/console.h>
#include <orbit/core/git.h>

#include <algorithm>
#include <initializer_list>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

motor::string_t utf8( orbit::core::path_in_t path )
{
    auto const value = path.generic_u8string();
    return { value.begin(), value.end() };
}

orbit::core::path_t from_utf8( std::string_view const text )
{
    return std::u8string( text.begin(), text.end() );
}

orbit::core::git_result_t local(
    orbit::core::path_in_t root, std::initializer_list< motor::string_t > const args )
{
    // Do not accidentally resolve an uninitialized module to its parent.
    motor::vector< motor::string_t > command{
        "--git-dir=.git", "--work-tree=.", "-c", "submodule.recurse=false" };
    command.insert( command.end(), args.begin(), args.end() );
    return orbit::core::run_git( root, command );
}

motor::string_t head( orbit::core::path_in_t path )
{
    auto result = local( path, { "rev-parse", "--verify", "HEAD^{commit}" } );
    if( result.exit_code != 0 || !result.output.ends_with( '\n' ) ) return {};
    result.output.pop_back();
    return std::move( result.output );
}

bool_t vacant( orbit::core::path_in_t path )
{
    std::error_code ec;
    auto const status = motor::filesystem::symlink_status( path, ec );
    return status.type() == motor::filesystem::file_type::not_found ||
           ( motor::filesystem::is_directory( status ) && motor::filesystem::is_empty( path, ec ) &&
               !ec );
}

bool_t inside_repository( orbit::core::path_t path )
{
    std::error_code ec;
    while( !path.empty() )
    {
        if( motor::filesystem::exists( path / ".git", ec ) || ec || path.filename() == ".git" )
            return true;
        if( path == path.root_path() ) break;
        path = path.parent_path();
    }
    return false;
}

// Only follow ordinary directories, including every component of a nested
// gitlink. A source folder may have been replaced by a symlink locally.
bool_t module_directory( orbit::core::path_in_t root, std::string_view const name )
{
#if defined( _WIN32 )
    if( name.find_first_of( "\\:" ) != name.npos ) return false;
#endif
    auto path = root;
    for( auto const & part : from_utf8( name ) )
    {
        if( part.has_root_path() || part.empty() || part == ".." || part == "." || part == ".git" )
            return false;
        path /= part;
        std::error_code ec;
        if( !motor::filesystem::is_directory( motor::filesystem::symlink_status( path, ec ) ) )
            return false;
    }
    return !name.empty();
}

struct checkout
{
    orbit::core::path_t source;
    orbit::core::path_t destination;
    motor::string_t branch;
    bool_t create;
    motor::string_t commit;
    bool_t modules = false;
};

std::string_view consume( std::string_view & data, char_t const delimiter )
{
    auto const end = data.find( delimiter );
    auto const value = data.substr( 0, end );
    data.remove_prefix( end == data.npos ? data.size() : end + 1 );
    return value;
}

orbit::core::workspace_result_t select_branch( checkout & item, bool_t const linked )
{
    auto const & name = item.branch;
    auto const ref = "refs/heads/" + name;
    if( name.empty() || name.front() == '-' || name == "HEAD" || name == "@" ||
        name.starts_with( "refs/" ) || name.find( '\0' ) != name.npos ||
        local( item.source, { "check-ref-format", ref } ).exit_code != 0 )
        return { "Enter a valid local branch name for " + utf8( item.source ) };

    auto const refs = local(
        item.source, { "for-each-ref", "--format=%(refname)%00%(objectname)%00%(worktreepath)%00",
                         "refs/heads" } );
    if( refs.exit_code != 0 ) return { "Cannot read branches in " + utf8( item.source ) };
    std::string_view rows = refs.output;
    while( !rows.empty() )
    {
        auto const current = consume( rows, '\0' );
        auto const oid = consume( rows, '\0' );
        auto const owner = consume( rows, '\0' );
        if( !rows.starts_with( '\n' ) ) return { "Incomplete Git branch record." };
        rows.remove_prefix( 1 );
        if( current == ref )
        {
            if( linked && !owner.empty() )
                return { name + " is already checked out in " + motor::string_t( owner ),
                    from_utf8( owner ) };
            if( item.create )
                return { "Branch " + name + " already exists in " + utf8( item.source ) };
            item.commit = oid;
            return {};
        }
        if( item.create && ( current.starts_with( ref + "/" ) ||
                               ( ref.starts_with( current ) && ref[ current.size() ] == '/' ) ) )
            return { name + " conflicts with a branch in " + utf8( item.source ) };
    }
    if( !item.create ) return { "Missing local branch " + name + " in " + utf8( item.source ) };
    return {};
}

// Resolve the committed tree before creating anything. Recursion follows
// gitlinks, never URLs or paths taken from .gitmodules. A nested dependency is
// always pinned to the commit in its immediate parent's selected tree.
orbit::core::workspace_result_t prepare( orbit::core::workspace_request_in_t request,
    motor::vector< checkout > & plan, checkout item, bool_t const parent )
{
    auto const marker = motor::filesystem::symlink_status( item.source / ".git" );
    if( !motor::filesystem::is_regular_file( marker ) &&
        !motor::filesystem::is_directory( marker ) )
        return { "Initialize the source checkout first at " + utf8( item.source ) };

    // Object reads can fetch lazily from a promisor remote, including when
    // walking gitlinks. Older Git versions lack --no-lazy-fetch.
    auto const promisor =
        local( item.source, { "config", "--name-only", "--get-regexp",
                                "^(extensions\\.partialclone|remote\\..*\\.promisor)$" } );
    if( promisor.exit_code == 0 )
        return {
            "Use a full local clone. Partial clone settings detected in " + utf8( item.source ) };
    if( promisor.exit_code != 1 )
        return { "Cannot read Git configuration in " + utf8( item.source ) };

    if( parent || item.create || !item.branch.empty() )
    {
        auto const result =
            select_branch( item, request.mode == orbit::core::workspace_mode::linked );
        if( !result.error.empty() ) return result;
    }
    if( parent && item.create ) item.commit = head( item.source );
    if( item.commit.empty() ) return { "No source commit in " + utf8( item.source ) };

    auto const tree =
        local( item.source, { "ls-tree", "-rz", "--full-tree", item.commit + "^{commit}" } );
    if( tree.exit_code != 0 )
        return { "Cannot read commit " + item.commit + " in " + utf8( item.source ) +
                 ". Fetch missing commits first." };

    auto const index = plan.size();
    plan.push_back( item );
    std::size_t matched = 0;
    std::string_view records = tree.output;
    while( !records.empty() )
    {
        auto record = consume( records, '\0' );
        constexpr std::string_view prefix = "160000 commit ";
        if( !record.starts_with( prefix ) ) continue;
        record.remove_prefix( prefix.size() );
        auto const oid = consume( record, '\t' );
        if( !module_directory( item.source, record ) )
            return { "Check the source submodule at " + utf8( item.source ) + "/" +
                     motor::string_t( record ) };

        plan[ index ].modules = true;
        auto const relative = from_utf8( record );
        checkout child{ item.source / relative, item.destination / relative, {}, false,
            motor::string_t( oid ) };
        if( parent )
        {
            auto const choice =
                std::ranges::find( request.modules, record, &orbit::core::module_choice_t::path );
            if( choice != request.modules.end() )
            {
                ++matched;
                child.branch = choice->branch;
                child.create = choice->create;
            }
        }
        auto const result = prepare( request, plan, std::move( child ), false );
        if( !result.error.empty() ) return result;
    }
    if( parent && matched != request.modules.size() )
        return { "Check for duplicate submodules or paths missing from the selected branch." };
    return {};
}

// A clone of a local checkout initially points back at that checkout. Do not
// push into another session or copy authentication, mirrors or split URLs.
motor::string_t public_origin( orbit::core::path_in_t source )
{
    auto fetch = local( source, { "remote", "get-url", "--all", "origin" } );
    if( fetch.exit_code != 0 || !fetch.output.ends_with( '\n' ) ) return {};
    auto const push = local( source, { "remote", "get-url", "--push", "--all", "origin" } );
    if( push.exit_code != 0 || push.output != fetch.output ) return {};
    auto & url = fetch.output;
    url.pop_back();
    if( url.find_first_of( "\r\n?#" ) != url.npos || orbit::core::safe_console_text( url ) != url )
        return {};
    if( url.starts_with( "git@" ) || url.starts_with( "ssh://git@" ) )
    {
        if( url.rfind( '@' ) != url.find( '@' ) ) return {};
    }
    else if( url.find( '@' ) != url.npos ||
             ( !url.starts_with( "https://" ) && !url.starts_with( "ssh://" ) &&
                 !from_utf8( url ).is_absolute() ) )
        return {};
    return std::move( url );
}

bool_t clone_checkout( checkout const & item )
{
    motor::vector< motor::string_t > args{ "clone", "--local", "--no-hardlinks", "--dissociate",
        "--no-checkout", "--no-recurse-submodules", "--origin", "origin" };
    if( !item.create && !item.branch.empty() )
        args.insert( args.end(), { "--branch", item.branch } );
    args.insert( args.end(), { "--", utf8( item.source ), utf8( item.destination ) } );
    if( orbit::core::run_git( item.source, args ).exit_code != 0 ) return false;
    auto const & path = item.destination;
    if( local( path, { "remote", "remove", "origin" } ).exit_code != 0 ) return false;
    auto const origin = public_origin( item.source );
    if( !origin.empty() && local( path, { "remote", "add", "origin", origin } ).exit_code != 0 )
        return false;

    if( item.create )
        return local( path, { "switch", "--no-track", "-c", item.branch, "--", item.commit } )
                   .exit_code == 0;
    if( item.branch.empty() )
        return local( path, { "switch", "--detach", "--", item.commit } ).exit_code == 0;
    return local( path, { "switch", "--no-guess", "--", item.branch } ).exit_code == 0;
}

bool_t matches( checkout const & item )
{
    auto const actual =
        local( item.destination, { "rev-parse", "HEAD", "--symbolic-full-name", "HEAD" } );
    auto const ref = item.branch.empty() ? motor::string_t( "HEAD" ) : "refs/heads/" + item.branch;
    return actual.exit_code == 0 && actual.output == item.commit + "\n" + ref + "\n";
}

bool_t link_checkout( checkout const & item )
{
    auto const destination = utf8( item.destination );
    if( item.create )
        return local( item.source,
                   { "worktree", "add", "-b", item.branch, "--", destination, item.commit } )
                   .exit_code == 0;
    if( item.branch.empty() )
        return local(
                   item.source, { "worktree", "add", "--detach", "--", destination, item.commit } )
                   .exit_code == 0;
    return local( item.source, { "worktree", "add", "--", destination, item.branch } ).exit_code ==
           0;
}
} // namespace

orbit::core::workspace_result_t orbit::core::create_workspace(
    orbit::core::workspace_request_in_t request )
{
    orbit::core::path_t current;
    bool_t started = false;
    try
    {
        if( request.source.empty() || request.destination.empty() )
            return { "Choose source and destination directories." };
        auto const source = motor::filesystem::canonical( request.source );
        current = motor::filesystem::absolute( request.destination );
        if( !vacant( current ) )
            return { "Choose a new or empty directory. Check " + utf8( current ) };
        auto const destination = motor::filesystem::weakly_canonical( current );
        if( inside_repository( destination ) )
            return {
                "Choose a directory outside an existing checkout. Check " + utf8( destination ) };

        motor::vector< checkout > plan;
        auto const result = prepare(
            request, plan, { source, destination, request.branch, request.create, {} }, true );
        if( !result.error.empty() ) return result;

        bool_t const linked = request.mode == orbit::core::workspace_mode::linked;
        for( auto const & item : plan )
        {
            current = item.destination;
            if( !vacant( current ) ||
                ( current != destination &&
                    !module_directory(
                        destination, utf8( current.lexically_relative( destination ) ) ) ) )
                return { "Destination changed. Inspect " + utf8( current ), {}, started };

            started = true;
            bool_t const created = linked ? link_checkout( item ) : clone_checkout( item );
            if( !created || !matches( item ) )
                return { "Could not check out " + item.commit + " at " + utf8( current ) +
                             ". Check branch ownership, permissions and available space. Inspect "
                             "the partial workspace before retrying.",
                    {}, true };

            // Only clones own their configuration. Register modules without
            // fetching from their URLs or touching linked worktree settings.
            if( !linked && item.modules &&
                local( current, { "submodule", "init" } ).exit_code != 0 )
                return { "Could not register submodules. Inspect .gitmodules in " + utf8( current ),
                    {}, true };
        }
        return {};
    } catch( motor::filesystem::filesystem_error const & )
    {
        return { current.empty() ? "Check the source directory."
                                 : "Check paths and permissions at " + utf8( current ),
            {}, started };
    }
}
