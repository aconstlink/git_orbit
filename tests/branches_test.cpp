#include <orbit/core/branches.h>
#include <orbit/core/changes.h>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const description )
{
    if( !passed ) throw std::runtime_error( description );
}

void_t environment( char_cptr_t const name, char_cptr_t const value )
{
#if defined( _WIN32 )
    auto const result = _putenv_s( name, value );
#else
    auto const result = *value ? setenv( name, value, 1 ) : unsetenv( name );
#endif
    check( result == 0, "Cannot isolate Git environment" );
}

void_t isolate_git()
{
    for( auto const key : { "GIT_DIR", "GIT_COMMON_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE",
             "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_CONFIG",
             "GIT_CONFIG_PARAMETERS", "GIT_CONFIG_COUNT", "GIT_NAMESPACE" } )
    {
        environment( key, "" );
    }
    environment( "GIT_ALLOW_PROTOCOL", "file" );
    environment( "GIT_CONFIG_NOSYSTEM", "1" );
#if defined( _WIN32 )
    environment( "GIT_CONFIG_GLOBAL", "NUL" );
#else
    environment( "GIT_CONFIG_GLOBAL", "/dev/null" );
#endif
}

motor::string_t git( orbit::core::path_in_t root, motor::vector< motor::string_t > const & args )
{
    auto result = orbit::core::run_git( root, args );
    check( result.exit_code == 0, result.error.c_str() );
    while( result.output.ends_with( '\n' ) || result.output.ends_with( '\r' ) )
        result.output.pop_back();
    return result.output;
}

void_t commit( orbit::core::path_in_t root, motor::string_in_t subject )
{
    git( root, { "-c", "user.name=gitOrbit Test", "-c", "user.email=fixture@example.invalid",
                   "commit", "--quiet", "--allow-empty", "--no-gpg-sign", "-m", subject } );
}

orbit::core::branch_list_t read( orbit::core::path_in_t root )
{
    auto result = orbit::core::read_branches( root );
    check( result.error.empty(), result.error.c_str() );
    return result;
}

orbit::core::branch_in_t branch( orbit::core::branch_list_in_t list, motor::string_in_t ref )
{
    for( auto const & entry : list.branches )
    {
        if( entry.ref == ref ) return entry;
    }
    throw std::runtime_error( ( "Missing branch " + ref ).c_str() );
}

void_t apply( orbit::core::path_in_t root, orbit::core::branch_list_in_t reviewed,
    orbit::core::branch_request_in_t request, bool_t const expect_success )
{
    auto const result = orbit::core::run_branch_action( root, reviewed, request );
    check( result.output.find( "private-marker" ) == result.output.npos &&
               result.error.find( "private-marker" ) == result.error.npos,
        "Branch actions must hide transport addresses" );
    if( expect_success )
        check( result.exit_code == 0, result.error.c_str() );
    else
        check( result.exit_code != 0 && !result.error.empty(), "Expected an explained refusal" );
}

void_t test_inventory( orbit::core::path_in_t root )
{
    auto const local = root / "local checkout";
    git( root,
        { "init", "--quiet", "--template=", "--initial-branch=integration", "local checkout" } );
    auto const empty = read( local );
    check( empty.current == "integration" && empty.head.empty() && !empty.detached &&
               empty.branches.empty(),
        "An unborn branch is not detached" );

    git( root, { "init", "--quiet", "--template=", "--bare", "--initial-branch=integration",
                   "private-marker.git" } );
    git( local, { "remote", "add", "origin", "../private-marker.git" } );
    commit( local, "Initial" );
    git( local, { "branch", "old" } );
    commit( local, "New tip" );
    git( local, { "push", "--quiet", "-u", "origin", "integration" } );
    git( local, { "push", "--quiet", "origin", "HEAD:refs/heads/team/topic" } );
    git( local, { "remote", "set-head", "origin", "integration" } );

    auto const list = read( local );
    auto const & current = branch( list, "refs/heads/integration" );
    auto const & remote = branch( list, "refs/remotes/origin/team/topic" );
    check( list.current == "integration" && list.base == "integration" && current.current &&
               current.name == list.current && current.remote.empty() &&
               current.upstream == "origin/integration" && current.subject == "New tip" &&
               current.oid == list.head && !current.short_id.empty() &&
               list.head.starts_with( current.short_id ),
        "Identify the local branch, its commit and its upstream" );
    check( list.branches.size() == 4 && remote.name == "team/topic" && remote.remote == "origin" &&
               remote.merged && branch( list, "refs/heads/old" ).merged &&
               branch( list, "refs/remotes/origin/integration" ).is_default,
        "Keep nested branch names and exclude symbolic remote HEAD" );

    git( local, { "branch", "ahead" } );
    git( local, { "switch", "--quiet", "--detach", "old" } );
    auto const detached = read( local );
    check( detached.detached && detached.current.empty() && !detached.base.empty() &&
               !branch( detached, current.ref ).merged,
        "Evaluate merge status against the detached commit" );
    apply( local, detached, { orbit::core::branch_action::delete_local, "refs/heads/ahead", {} },
        false );
    apply( local, detached, { orbit::core::branch_action::checkout, current.ref, {} }, false );
    apply( local, detached, { orbit::core::branch_action::checkout, "refs/heads/old", {} }, true );
    apply( local, read( local ), { orbit::core::branch_action::checkout, current.ref, {} }, true );
}

void_t test_local( orbit::core::path_in_t local )
{
    auto const list = read( local );
    apply( local, list, { orbit::core::branch_action::create, {}, "--force" }, false );
    apply( local, list, { orbit::core::branch_action::create, {}, "feature/test" }, true );
    auto const created = read( local );
    check( created.current == "feature/test" && created.head == list.head,
        "Create and switch at HEAD" );

    // A branch change invalidates a review even at the same commit.
    apply( local, list, { orbit::core::branch_action::delete_local, "refs/heads/old", {} }, false );
    apply( local, created,
        { orbit::core::branch_action::delete_local, "refs/heads/integration", {} }, false );
    apply( local, created, { orbit::core::branch_action::checkout, "refs/heads/integration", {} },
        true );

    auto const reviewed = read( local );
    apply( local, reviewed,
        { orbit::core::branch_action::rename, "refs/heads/feature/test", "renamed" }, true );
    auto const renamed = read( local );
    check(
        branch( renamed, "refs/heads/renamed" ).oid == list.head && renamed.current == list.current,
        "Rename only the selected branch" );

    // The target moves to a different merged commit while the confirmation is open.
    git( local, { "branch", "-f", "renamed", "old" } );
    apply( local, renamed, { orbit::core::branch_action::delete_local, "refs/heads/renamed", {} },
        false );
    apply( local, read( local ),
        { orbit::core::branch_action::delete_local, "refs/heads/renamed", {} }, true );
    check(
        git( local, { "for-each-ref", "refs/heads/renamed" } ).empty(), "Delete a merged branch" );

    git( local, { "worktree", "add", "--quiet", "../other checkout", "old" } );
    auto const occupied = read( local );
    auto const & old = branch( occupied, "refs/heads/old" );
    check( old.worktree.ends_with( "other checkout" ) &&
               orbit::core::branch_unavailable(
                   occupied, orbit::core::branch_action::checkout, old ) &&
               orbit::core::branch_unavailable(
                   occupied, orbit::core::branch_action::delete_local, old ),
        "A linked worktree owns the merged branch" );
    apply( local, occupied, { orbit::core::branch_action::delete_local, old.ref, {} }, false );

    std::ofstream( local / "file.txt" ) << "new content\n";
    git( local, { "add", "--", "file.txt" } );
    apply( local, occupied, { orbit::core::branch_action::create, {}, "unexpected" }, false );
    check(
        git( local, { "show", ":file.txt" } ) == "new content", "Preserve the newly staged file" );
    commit( local, "Local work" );
}

void_t test_recovery( orbit::core::path_in_t root )
{
    auto const local = root / "recovery";
    git( root, { "init", "--quiet", "--template=", "--initial-branch=main", "recovery" } );
    git( local, { "config", "user.name", "gitOrbit Test" } );
    git( local, { "config", "user.email", "fixture@example.invalid" } );
    commit( local, "Base" );
    git( local, { "switch", "--quiet", "--detach" } );

    auto const file = local / "file.txt";
    std::ofstream( file ) << "staged\n";
    git( local, { "add", "--", "file.txt" } );
    std::ofstream( file ) << "edited\n";
    auto const reviewed = orbit::core::read_status( local );
    check( reviewed.detached && reviewed.staged.size() == 1 && reviewed.unstaged.size() == 1 &&
               orbit::core::commit_index( local, reviewed, "Unconfirmed" ).exit_code != 0,
        "An ordinary commit must stop at detached HEAD" );

    orbit::core::branch_request_t const attach{
        orbit::core::branch_action::checkout, "refs/heads/main", {} };
    apply( local, read( local ), attach, true );
    auto const attached = orbit::core::read_status( local );
    check(
        !attached.detached && attached.branch == "main" && attached.head == reviewed.head &&
            git( local, { "show", ":file.txt" } ) == "staged" &&
            git( local, { "diff", "--", "file.txt" } ).find( "+edited" ) != motor::string_t::npos,
        "Attaching at the same commit preserves the index and working copy" );

    git( local, { "switch", "--quiet", "--detach" } );
    auto const stale = orbit::core::read_status( local );
    git( local, { "add", "--", "file.txt" } );
    std::ofstream( file ) << "working\n";
    check( orbit::core::commit_index( local, stale, "Stale", true ).exit_code != 0,
        "Explicit detached consent does not authorize a changed index" );

    auto const fresh = orbit::core::read_status( local );
    check( fresh.head == reviewed.head && fresh.detached &&
               orbit::core::commit_index( local, fresh, "Intentional", true ).exit_code == 0,
        "Commit the reviewed index after explicit consent" );
    auto const detached = read( local );
    check( detached.detached && detached.head != reviewed.head &&
               branch( detached, attach.ref ).oid == reviewed.head &&
               git( local, { "show", "HEAD:file.txt" } ) == "edited",
        "A detached commit must leave the original branch unchanged" );
    apply( local, detached, attach, false );
    apply( local, detached, { orbit::core::branch_action::create, {}, "saved" }, true );
    auto const saved = orbit::core::read_status( local );
    check(
        saved.branch == "saved" && !saved.detached && saved.head == detached.head &&
            saved.staged.empty() &&
            git( local, { "diff", "--", "file.txt" } ).find( "+working" ) != motor::string_t::npos,
        "Save the detached commit on a branch without losing the remaining edit" );
}

void_t test_remote( orbit::core::path_in_t root )
{
    auto const local = root / "local checkout";
    auto const remote = root / "private-marker.git";
    auto const topic = "refs/remotes/origin/team/topic";
    apply( local, read( local ), { orbit::core::branch_action::track, topic, "topic" }, true );
    auto const tracking = read( local );
    check( tracking.current == "topic" &&
               branch( tracking, "refs/heads/topic" ).upstream == "origin/team/topic",
        "Switch to the new local branch tracking the chosen remote branch" );
    check( orbit::core::branch_unavailable( tracking, orbit::core::branch_action::delete_remote,
               branch( tracking, topic ) ) != nullptr,
        "An active local branch protects its upstream" );
    apply( local, tracking, { orbit::core::branch_action::checkout, "refs/heads/integration", {} },
        true );

    auto const reviewed = read( local );
    apply( local, reviewed,
        { orbit::core::branch_action::delete_remote, "refs/remotes/origin/integration", {} },
        false );
    orbit::core::branch_request_t const remove{
        orbit::core::branch_action::delete_remote, topic, {} };

    // Changing the destination after review must not delete an identical ref on a different server.
    git( root, { "clone", "--bare", "--quiet", "--template=", "--no-local", "private-marker.git",
                   "other.git" } );
    git( local, { "remote", "set-url", "--push", "origin", "../other.git" } );
    apply( local, reviewed, remove, false );
    check( git( root / "other.git", { "rev-parse", "refs/heads/team/topic" } ) == tracking.head,
        "Preserve the same ref on another server" );
    git( local, { "config", "--unset-all", "remote.origin.pushurl" } );

    // Change the server from its own checkout. A push from the client can also
    // update its tracking ref when Git associates the URL with a named remote.
    git( remote, { "fetch", "--quiet", "../local checkout",
                     "refs/heads/integration:refs/heads/team/topic" } );
    check( reviewed.head != tracking.head &&
               git( remote, { "rev-parse", "refs/heads/team/topic" } ) == reviewed.head &&
               git( local, { "rev-parse", topic } ) == tracking.head,
        "Only the server tip advances after review" );
    apply( local, reviewed, remove, false );
    check( git( remote, { "rev-parse", "refs/heads/team/topic" } ) == reviewed.head,
        "Do not remove an unreviewed server commit" );

    git( local, { "fetch", "--quiet", "origin" } );
    auto const fresh = read( local );
    git( remote, { "config", "receive.denyDeletes", "true" } );
    apply( local, fresh, remove, false );
    git( remote, { "config", "--unset", "receive.denyDeletes" } );
    apply( local, fresh, remove, true );
    check( git( remote, { "for-each-ref", "--format=%(refname)" } ) == "refs/heads/integration" &&
               git( local, { "rev-parse", "refs/heads/topic" } ) == tracking.head,
        "Remove only the selected remote branch and retain the local branch" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-branches-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        test_inventory( root );
        test_local( root / "local checkout" );
        test_remote( root );
        test_recovery( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
