#include <orbit/core/push.hpp>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const message )
{
    if( !passed ) throw std::runtime_error( message );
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

    // Only the disposable local repositories can be reached by this test.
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
    if( result.output.ends_with( '\n' ) ) result.output.pop_back();
    return result.output;
}

motor::string_t commit( orbit::core::path_in_t root, motor::string_in_t subject )
{
    git( root, { "-c", "user.name=gitOrbit Test", "-c", "user.email=fixture@example.invalid",
                   "commit", "--quiet", "--allow-empty", "--no-gpg-sign", "-m", subject } );
    return git( root, { "rev-parse", "HEAD" } );
}

void_t check_destination_hidden( orbit::core::git_result_in_t result )
{
    // Git's raw push output contains the transport URL, even on success.
    check( result.output.find( "private-marker" ) == result.output.npos &&
               result.error.find( "private-marker" ) == result.error.npos,
        "Push results must omit raw transport addresses" );
}

void_t test_first_push( orbit::core::path_in_t root )
{
    auto const local = root / "local checkout";
    auto const remote = root / "private-marker.git";
    git( root, { "init", "--quiet", "--template=", "--initial-branch=topic", "local checkout" } );
    git( root, { "init", "--quiet", "--template=", "--bare", "origin.git" } );
    git( root, { "init", "--quiet", "--template=", "--bare", "--initial-branch=release/topic",
                   "private-marker.git" } );

    git( local, { "remote", "add", "origin", "../origin.git" } );
    check( !orbit::core::can_push( orbit::core::read_push( local ), true ),
        "A branch without commits cannot be pushed" );
    auto const first = commit( local, "First commit" );
    git( local, { "remote", "remove", "origin" } );
    check( !orbit::core::can_push( orbit::core::read_push( local ), true ),
        "No push without a configured remote" );

    git( local, { "remote", "add", "origin", "../origin.git" } );
    git( local, { "remote", "add", "publish", "../private-marker.git" } );
    auto const defaults = orbit::core::read_push( local );
    check( defaults.error.empty() && defaults.remotes.size() == 2 && defaults.remote == "origin" &&
               defaults.destination == "topic" && !defaults.has_upstream,
        "First push defaults to origin and the current branch" );

    auto const invalid = orbit::core::read_push( local, "publish", "bad..name" );
    check( !orbit::core::can_push( invalid, true ), "Reject invalid destination names" );

    auto const preview = orbit::core::read_push( local, "publish", "release/topic" );
    check( preview.error.empty() && preview.branch == "topic" && preview.head == first &&
               preview.remote == "publish" && preview.destination == "release/topic" &&
               !preview.has_upstream && !preview.known_destination &&
               preview.outgoing.size() == 1 && preview.outgoing.front().id == first &&
               preview.outgoing.front().subject == "First commit",
        "Preview the selected destination and outgoing history before publishing" );
    check( !orbit::core::can_push( preview, false ) && orbit::core::can_push( preview, true ) &&
               orbit::core::push_branch( local, preview, false ).exit_code != 0 &&
               git( remote, { "for-each-ref" } ).empty(),
        "The first push requires explicit upstream consent" );

    // The remote name alone does not identify a destination if another client edits its URL.
    git( local, { "remote", "set-url", "--push", "publish", "../origin.git" } );
    auto const redirected = orbit::core::push_branch( local, preview, true );
    check_destination_hidden( redirected );
    check( redirected.exit_code != 0 && git( root / "origin.git", { "for-each-ref" } ).empty(),
        "Changed push URL must invalidate the review" );

    git( local, { "remote", "set-url", "--add", "--push", "publish", "../private-marker.git" } );
    check(
        !orbit::core::can_push( orbit::core::read_push( local, "publish", "release/topic" ), true ),
        "A single branch confirmation cannot authorize multiple push destinations" );
    git( local, { "config", "--unset-all", "remote.publish.pushurl" } );
    git( local, { "config", "remote.publish.mirror", "true" } );
    check(
        !orbit::core::can_push( orbit::core::read_push( local, "publish", "release/topic" ), true ),
        "Do not push a mirror from a single branch preview" );
    git( local, { "config", "--unset", "remote.publish.mirror" } );

    auto const result = orbit::core::push_branch( local, preview, true );
    check_destination_hidden( result );
    check( result.exit_code == 0, result.error.c_str() );
    check( git( root / "origin.git", { "for-each-ref" } ).empty() &&
               git( remote, { "for-each-ref", "--format=%(refname)" } ) ==
                   "refs/heads/release/topic" &&
               git( remote, { "rev-parse", "refs/heads/release/topic" } ) == first &&
               git( local, { "rev-parse", "--symbolic-full-name", "@{upstream}" } ) ==
                   "refs/remotes/publish/release/topic",
        "Push only the selected branch and record the selected upstream" );
}

void_t test_follow_up( orbit::core::path_in_t root )
{
    auto const local = root / "local checkout";
    auto const remote = root / "private-marker.git";
    auto const published = orbit::core::read_push( local );
    check( published.error.empty() && published.has_upstream && published.known_destination &&
               published.remote == "publish" && published.destination == "release/topic" &&
               published.outgoing.empty() && !orbit::core::can_push( published, false ),
        "After publishing, the configured upstream is up to date" );

    git( local, { "branch", "--unset-upstream" } );
    auto const same = orbit::core::read_push( local, "publish", "release/topic" );
    check( !same.has_upstream && same.known_destination && same.outgoing.empty() &&
               !orbit::core::can_push( same, false ) && orbit::core::can_push( same, true ) &&
               orbit::core::push_branch( local, same, true ).exit_code == 0 &&
               orbit::core::read_push( local ).has_upstream,
        "Set tracking explicitly when the destination already has the local commit" );

    commit( local, "Second commit" );
    auto const stale = orbit::core::read_push( local );
    auto const latest = commit( local, "Third commit" );
    check( orbit::core::can_push( stale, false ) &&
               orbit::core::push_branch( local, stale, false ).exit_code != 0 &&
               git( remote, { "rev-parse", "refs/heads/release/topic" } ) == published.head,
        "Do not publish an unreviewed local commit" );

    auto const preview = orbit::core::read_push( local );
    check( preview.outgoing.size() == 2 && preview.head == latest && preview.behind == 0 &&
               orbit::core::can_push( preview, false ),
        "Show only the two commits since the first push" );
    auto const next = orbit::core::read_push( local, {}, {}, {}, 1 );
    check( next.outgoing_count == 2 && next.outgoing.size() == 1 &&
               next.outgoing.front().subject == "Second commit",
        "Preview pages retain the total and start at the requested commit" );

    auto const result = orbit::core::push_branch( local, preview, false );
    check_destination_hidden( result );
    check( result.exit_code == 0, result.error.c_str() );
    check( git( remote, { "rev-parse", "refs/heads/release/topic" } ) == latest &&
               orbit::core::read_push( local ).outgoing.empty(),
        "Normal follow-up updates the configured destination and its tracking ref" );

    git( local, { "switch", "--quiet", "--detach" } );
    auto const detached = orbit::core::read_push( local );
    check( detached.detached && !orbit::core::can_push( detached, true ),
        "Detached HEAD cannot be pushed as the current branch" );
    git( local, { "switch", "--quiet", "topic" } );
}

void_t test_rejection( orbit::core::path_in_t root )
{
    auto const local = root / "local checkout";
    auto const peer = root / "peer";
    auto const remote = root / "private-marker.git";

    // A second checkout advances the bare remote without updating our tracking ref.
    git( root, { "clone", "--quiet", "--template=", "--no-local", "private-marker.git", "peer" } );
    auto const theirs = commit( peer, "Published elsewhere" );
    git( peer, { "push", "--quiet", "origin", "HEAD:refs/heads/release/topic" } );
    auto const ours = commit( local, "Local change" );
    auto const preview = orbit::core::read_push( local );
    check( preview.behind == 0 && preview.outgoing.size() == 1 &&
               preview.outgoing.front().id == ours && orbit::core::can_push( preview, false ),
        "Preview uses the last known upstream, without fetching" );

    auto const rejected = orbit::core::push_branch( local, preview, false );
    check_destination_hidden( rejected );
    check( rejected.exit_code != 0 &&
               ( rejected.error.find( "rejected" ) != rejected.error.npos ||
                   rejected.error.find( "fast-forward" ) != rejected.error.npos ),
        "Explain the remote rejection" );
    check( git( remote, { "rev-parse", "refs/heads/release/topic" } ) == theirs &&
               git( local, { "rev-parse", "HEAD" } ) == ours,
        "Non-fast-forward rejection preserves both histories" );

    git( local, { "fetch", "--quiet", "publish" } );
    auto const diverged = orbit::core::read_push( local );
    check( diverged.behind == 1 && diverged.outgoing.size() == 1 &&
               diverged.outgoing.front().id == ours,
        "After fetch, count incoming and outgoing commits separately" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-push-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        test_first_push( root );
        test_follow_up( root );
        test_rejection( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
