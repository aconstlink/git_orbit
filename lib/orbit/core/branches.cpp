#include <orbit/core/branches.h>
#include <orbit/core/console.h>
#include <orbit/core/status.h>

#include <algorithm>
#include <functional>
#include <initializer_list>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace
{
using namespace motor::core::types;

constexpr std::string_view local_prefix = "refs/heads/";
constexpr std::string_view remote_prefix = "refs/remotes/";

struct checkout
{
    orbit::core::path_in_t root;
    std::stop_token const & stop;

    orbit::core::git_result_t run( std::initializer_list< motor::string_t > const args ) const
    {
        motor::vector< motor::string_t > command{ "--git-dir=.git", "--work-tree=." };
        command.insert( command.end(), args.begin(), args.end() );
        return orbit::core::run_git( root, command, stop );
    }
};

std::string_view consume( std::string_view & data, char_t const delimiter )
{
    auto const end = data.find( delimiter );
    auto const part = data.substr( 0, end );
    data.remove_prefix( end == data.npos ? data.size() : end + 1 );
    return part;
}

bool_t valid_name( std::string_view const name )
{
    return !name.empty() && name.front() != '-' && name != "HEAD" && name != "@" &&
           !name.starts_with( "refs/" ) && !name.starts_with( "@{" ) &&
           name.find( '\0' ) == name.npos && name.find_first_of( ":\\ \t\r\n" ) == name.npos;
}

// Names may themselves contain slashes. Match the longest configured remote.
// Keep stale refs visible after the remote disappears but disable writes to it.
void_t identify_remote( orbit::core::branch_ref_t branch, std::string_view const path,
    motor::vector< std::string_view > const & remotes, std::size_t const endpoint_id )
{
    auto split = path.find( '/' );
    for( auto const remote : remotes )
    {
        if( path.size() > remote.size() && path.starts_with( remote ) &&
            path[ remote.size() ] == '/' )
        {
            split = remote.size();
            branch.endpoint_id = endpoint_id;
            break;
        }
    }
    branch.remote = path.substr( 0, split );
    branch.name = path.substr( split + 1 );
}

motor::string_t collect_branches( checkout const & repo, orbit::core::branch_list_ref_t list )
{
    // Use one query for all worktree owners and upstream names. A NUL also
    // separates the path and subject, both of which can contain whitespace.
    auto const refs = repo.run( { "for-each-ref", "--sort=refname",
        "--format=%(refname)%00%(objectname)%00%(objectname:short)%00%(symref)%00"
        "%(upstream:short)%00%(worktreepath)%00%(subject)%00",
        "refs/heads", "refs/remotes" } );
    if( refs.exit_code != 0 ) return "Cannot read branch references.";
    if( refs.output.empty() ) return {};

    orbit::core::git_result_t merged;
    std::unordered_set< std::string_view > included;
    if( !list.head.empty() )
    {
        merged = repo.run( { "for-each-ref", "--merged=" + list.head, "--format=%(refname)",
            "refs/heads", "refs/remotes" } );
        if( merged.exit_code != 0 ) return "Cannot compare branches with the current commit.";
        std::string_view lines = merged.output;
        while( !lines.empty() ) included.insert( consume( lines, '\n' ) );
    }

    // Retain a fingerprint of effective remote destinations, never their URLs.
    auto const configured = repo.run( { "remote", "-v" } );
    if( configured.exit_code != 0 ) return "Cannot read Git remotes.";
    auto const endpoint_id = std::hash< std::string_view >{}( configured.output );
    motor::vector< std::string_view > remotes;
    std::string_view entries = configured.output;
    while( !entries.empty() )
    {
        auto line = consume( entries, '\n' );
        auto const name = consume( line, '\t' );
        if( !line.empty() && valid_name( name ) && name != "." && name.find( "@" ) == name.npos )
            remotes.push_back( name );
    }
    std::ranges::sort( remotes, std::greater<>(), &std::string_view::size );

    std::unordered_set< std::string_view > defaults;
    std::string_view rows = refs.output;
    while( !rows.empty() )
    {
        if( repo.stop.stop_requested() ) return "Branch scan cancelled.";
        auto const ref = consume( rows, '\0' );
        auto const oid = consume( rows, '\0' );
        auto const short_id = consume( rows, '\0' );
        auto const symref = consume( rows, '\0' );
        auto const upstream = consume( rows, '\0' );
        auto const worktree = consume( rows, '\0' );
        auto const subject = consume( rows, '\0' );
        if( !rows.starts_with( '\n' ) || oid.empty() ) return "Incomplete Git branch record.";
        rows.remove_prefix( 1 );
        if( !symref.empty() )
        {
            if( ref.starts_with( remote_prefix ) && ref.ends_with( "/HEAD" ) )
                defaults.insert( symref );
            continue;
        }

        orbit::core::branch_t item;
        if( ref.starts_with( local_prefix ) )
        {
            item.name = ref.substr( local_prefix.size() );
            item.current = item.name == list.current;
            if( !upstream.empty() ) item.endpoint_id = endpoint_id;
        }
        else if( ref.starts_with( remote_prefix ) )
        {
            auto const path = ref.substr( remote_prefix.size() );
            if( path.find( '/' ) == path.npos ) continue;
            identify_remote( item, path, remotes, endpoint_id );
        }
        else
            continue;
        item.ref = ref;
        item.oid = oid;
        item.short_id = short_id;
        item.upstream = upstream;
        item.worktree = worktree;
        item.subject = orbit::core::safe_console_text( subject );
        item.merged = included.contains( ref );
        list.branches.push_back( std::move( item ) );
    }

    // Remote HEAD may be absent until fetched. Protect conventional primary
    // branches as well as an explicitly advertised default.
    std::unordered_set< std::string_view > default_names{ "main", "master" };
    for( auto const & item : list.branches )
        if( defaults.contains( item.ref ) ) default_names.insert( item.name );
    for( auto & item : list.branches ) item.is_default = default_names.contains( item.name );
    return {};
}

orbit::core::git_result_t failure( char_cptr_t const reason )
{
    return { -1, {}, reason };
}

orbit::core::branch_t const * find_branch(
    orbit::core::branch_list_in_t list, motor::string_in_t ref )
{
    auto const found = std::ranges::find( list.branches, ref, &orbit::core::branch_t::ref );
    return found == list.branches.end() ? nullptr : &*found;
}

bool_t same_branch( orbit::core::branch_list_in_t reviewed, orbit::core::branch_list_in_t current,
    motor::string_in_t ref )
{
    auto const * expected = find_branch( reviewed, ref );
    auto const * actual = find_branch( current, ref );
    return expected && actual && actual->oid == expected->oid &&
           actual->worktree == expected->worktree && actual->upstream == expected->upstream &&
           actual->remote == expected->remote && actual->endpoint_id == expected->endpoint_id;
}

// Only remove a single branch on an unambiguous remote. A push URL that
// points elsewhere would invalidate the user's review of the tracking ref.
orbit::core::git_result_t remove_remote( checkout const & repo, orbit::core::branch_in_t target )
{
    auto const & remote = target.remote;
    auto const destination = "refs/heads/" + target.name;
    auto const key = "remote." + remote;
    auto const mirror = repo.run( { "config", "--bool", "--get", key + ".mirror" } );
    if( mirror.exit_code != 1 && ( mirror.exit_code != 0 || mirror.output != "false\n" ) )
        return failure( "Cannot delete a single branch on a mirror remote." );

    auto const fetch = repo.run( { "config", "--get-all", key + ".fetch" } );
    auto const mapping = "refs/heads/*:refs/remotes/" + remote + "/*\n";
    auto const single = destination + ":" + target.ref + "\n";
    if( fetch.exit_code != 0 || ( fetch.output != "+" + mapping && fetch.output != mapping &&
                                    fetch.output != "+" + single && fetch.output != single ) )
        return failure( "Cannot verify the remote branch with this fetch mapping." );

    auto const source = repo.run( { "remote", "get-url", "--all", remote } );
    auto const push = repo.run( { "remote", "get-url", "--all", "--push", remote } );
    if( source.exit_code != 0 || push.exit_code != 0 || source.output != push.output ||
        push.output.empty() || push.output.find( '\n' ) != push.output.size() - 1 )
        return failure( "Choose a remote with a single matching fetch and push URL." );

    auto const advertised =
        repo.run( { "ls-remote", "--symref", "--", remote, "HEAD", destination } );
    if( advertised.exit_code != 0 )
        return failure( "Cannot verify the remote branch. Check credentials and connectivity." );
    bool_t matched = false;
    std::string_view lines = advertised.output;
    while( !lines.empty() )
    {
        auto row = consume( lines, '\n' );
        auto const value = consume( row, '\t' );
        if( row == "HEAD" && value == "ref: " + destination )
            return failure( "Cannot delete the remote's default branch." );
        if( row == destination ) matched = value == target.oid;
    }
    if( !matched ) return failure( "The remote branch changed. Fetch and review the new tip." );

    // A server-side comparison closes the gap between ls-remote and the push.
    auto const result = repo.run( { "push", "--porcelain", "--no-follow-tags",
        "--recurse-submodules=no", "--force-with-lease=" + destination + ":" + target.oid, "--",
        remote, ":" + destination } );
    if( result.exit_code == 0 ) return { 0, "Remote branch deleted.", {} };
    if( result.error.find( "stale info" ) != result.error.npos ||
        result.output.find( "stale info" ) != result.output.npos )
        return failure( "The remote branch changed. Fetch and review the new tip." );
    return failure(
        "Remote deletion failed. Check branch protection, permissions and connectivity." );
}

orbit::core::git_result_t apply( checkout const & repo, orbit::core::branch_request_in_t request,
    orbit::core::branch_in_t target )
{
    auto const & name = request.name;
    if( request.action == orbit::core::branch_action::create ||
        request.action == orbit::core::branch_action::track ||
        request.action == orbit::core::branch_action::rename )
    {
        if( !valid_name( name ) ||
            repo.run( { "check-ref-format", "refs/heads/" + name } ).exit_code != 0 )
            return failure( "Enter a valid local branch name such as feature/navigation." );
    }

    orbit::core::git_result_t result;
    switch( request.action )
    {
    case orbit::core::branch_action::create:
        result = repo.run( { "switch", "--no-recurse-submodules", "--no-track", "-c", name } );
        break;
    case orbit::core::branch_action::checkout:
        result =
            repo.run( { "switch", "--no-recurse-submodules", "--no-guess", "--", target.name } );
        break;
    case orbit::core::branch_action::track:
        result = repo.run(
            { "switch", "--no-recurse-submodules", "--track", "-c", name, "--", target.ref } );
        break;
    case orbit::core::branch_action::rename:
        result = repo.run( { "branch", "--move", "--", target.name, name } );
        break;
    case orbit::core::branch_action::delete_local:
        result = repo.run( { "branch", "--delete", "--", target.name } );
        break;
    case orbit::core::branch_action::delete_remote:
        return remove_remote( repo, target );
    default:
        return failure( "Unknown branch action." );
    }
    if( result.exit_code == 0 ) return { 0, "Branch updated.", {} };
    if( result.error.find( "already exists" ) != result.error.npos )
        return failure( "That branch already exists. Choose another name." );
    if( result.error.find( "would be overwritten" ) != result.error.npos )
        return failure(
            "Local changes would be overwritten. Commit or stash them before switching." );
    if( request.action == orbit::core::branch_action::delete_local )
        return failure(
            "Git refused deletion. Check the upstream, merge status and linked worktrees." );
    return failure(
        "Git could not update the branch. Review local changes and worktree ownership." );
}
} // namespace

orbit::core::branch_list_t orbit::core::read_branches(
    orbit::core::path_in_t root, std::stop_token const & stop )
{
    orbit::core::branch_list_t list;
    list.root = root;
    auto status = orbit::core::read_status( root, stop );
    if( !status.error.empty() )
    {
        list.error = "Cannot read checkout status. Refresh the repository and try again.";
        return list;
    }
    list.detached = status.detached;
    list.conflicted = status.conflicted;
    if( !list.detached ) list.current = status.branch;
    list.head = std::move( status.head );
    list.index_state = std::move( status.index_state );
    if( !list.head.empty() ) list.base = status.branch;
    list.error = collect_branches( { root, stop }, list );
    if( !list.error.empty() ) list.branches.clear();
    return list;
}

char_cptr_t orbit::core::branch_unavailable( orbit::core::branch_list_in_t list,
    orbit::core::branch_action const action, orbit::core::branch_in_t target )
{
    if( !list.error.empty() ) return "Refresh the branch list first.";
    if( list.conflicted ) return "Resolve conflicts before changing branches.";
    if( action == orbit::core::branch_action::create )
        return list.head.empty() ? "Create an initial commit first." : nullptr;

    bool_t const remote = !target.remote.empty();
    if( remote != ( action == orbit::core::branch_action::track ||
                      action == orbit::core::branch_action::delete_remote ) )
        return "Choose a branch of the appropriate type.";
    if( !valid_name( target.name ) || target.oid.empty() ) return "Select a valid branch.";
    if( remote && !target.endpoint_id ) return "The remote is no longer configured.";
    if( !target.current && !target.worktree.empty() )
        return "The branch is checked out in another worktree.";
    if( action == orbit::core::branch_action::rename ) return nullptr;
    if( target.current ) return "This branch is already checked out.";

    if( action == orbit::core::branch_action::checkout ||
        action == orbit::core::branch_action::track )
    {
        if( list.detached && target.oid != list.head )
            return "Create a branch here before switching away from detached HEAD.";
        return nullptr;
    }
    if( target.is_default ) return "Cannot delete a default branch.";
    if( !target.merged ) return "The current checkout does not contain all commits on this branch.";
    if( remote )
    {
        auto const upstream = target.remote + "/" + target.name;
        for( auto const & local : list.branches )
            if( local.remote.empty() && ( local.current || !local.worktree.empty() ) &&
                ( local.upstream == upstream || local.name == target.name ) )
                return "A checked-out local branch uses this remote branch.";
    }
    return nullptr;
}

orbit::core::git_result_t orbit::core::run_branch_action( orbit::core::path_in_t root,
    orbit::core::branch_list_in_t reviewed, orbit::core::branch_request_in_t request )
{
    if( !reviewed.error.empty() || reviewed.root != root )
        return failure( "Review the branches in the selected checkout first." );
    auto const current = orbit::core::read_branches( root );
    if( !current.error.empty() || current.index_state != reviewed.index_state ||
        current.conflicted != reviewed.conflicted || current.head != reviewed.head ||
        current.current != reviewed.current || current.detached != reviewed.detached )
        return failure( "The branch, HEAD or index changed. Refresh and review the checkout." );

    // HEAD and staged contents alone cannot reveal an upstream configuration change.
    if( !current.current.empty() && !current.head.empty() &&
        !same_branch( reviewed, current, "refs/heads/" + current.current ) )
        return failure( "The active branch or upstream changed. Refresh and review it." );

    orbit::core::branch_t const empty;
    auto const * target = &empty;
    if( request.action != orbit::core::branch_action::create )
    {
        if( !same_branch( reviewed, current, request.ref ) )
            return failure( "The selected branch or destination changed. Refresh and review it." );
        target = find_branch( current, request.ref );
    }

    if( auto const reason = orbit::core::branch_unavailable( current, request.action, *target ) )
        return failure( reason );
    return apply( { root, {} }, request, *target );
}
