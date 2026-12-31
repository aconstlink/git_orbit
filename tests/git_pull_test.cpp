#include <orbit/core/pull.h>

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
    if( result.output.ends_with( '\n' ) ) result.output.pop_back();
    return result.output;
}

void_t write_file( orbit::core::path_in_t path, motor::string_in_t text )
{
    std::ofstream out( path, std::ios::binary );
    out << text << '\n';
    out.close();
    check( out.good(), "Cannot write fixture file" );
}

motor::string_t commit(
    orbit::core::path_in_t root, motor::string_in_t path, motor::string_in_t text )
{
    write_file( root / path, text );
    git( root, { "add", "--", path } );
    git( root, { "-c", "user.name=gitOrbit Test", "-c", "user.email=fixture@example.invalid",
                   "commit", "--quiet", "--no-gpg-sign", "-m", text } );
    return git( root, { "rev-parse", "HEAD" } );
}

bool_t pull( orbit::core::path_in_t local, orbit::core::status_in_t reviewed )
{
    check( reviewed.error.empty(), "Cannot read status before pull" );
    auto const result = orbit::core::pull_branch( local, reviewed );
    check( result.output.find( "private-marker" ) == result.output.npos &&
               result.error.find( "private-marker" ) == result.error.npos,
        "Pull messages must omit raw transport addresses" );
    check( result.exit_code == 0 || !result.error.empty(), "Explain pull failures" );
    return result.exit_code == 0;
}

void_t test_target( orbit::core::path_in_t local )
{
    auto const reviewed = orbit::core::read_status( local );
    check( reviewed.branch == "main" && reviewed.upstream == "origin/main" &&
               reviewed.head == git( local, { "rev-parse", "HEAD" } ),
        "Read the checked-out branch, full HEAD and configured upstream" );

    git( local, { "branch", "-m", "topic" } );
    check( !pull( local, reviewed ), "Reject a changed local branch even at the same commit" );
    auto const topic = orbit::core::read_status( local );
    git( local, { "branch", "--set-upstream-to=origin/other" } );
    check( !pull( local, topic ), "Reject a changed upstream" );

    git( local, { "branch", "--unset-upstream" } );
    check( !pull( local, orbit::core::read_status( local ) ), "Do not guess a missing upstream" );
    git( local, { "switch", "--quiet", "--detach" } );
    check( !pull( local, orbit::core::read_status( local ) ), "Reject detached HEAD" );
    git( local, { "switch", "--quiet", "topic" } );
    git( local, { "branch", "--set-upstream-to=origin/main" } );
}

void_t test_pull( orbit::core::path_in_t root )
{
    auto const remote = root / "private-marker";
    auto const local = root / "local checkout";
    git( root, { "init", "--quiet", "--template=", "--initial-branch=main", "private-marker" } );
    commit( remote, "tracked", "Initial" );
    git( remote, { "branch", "other" } );
    git( root,
        { "clone", "--quiet", "--template=", "--no-local", "private-marker", "local checkout" } );
    test_target( local );

    auto const before = orbit::core::read_status( local );
    auto const latest = commit( remote, "tracked", "Upstream update" );
    check( pull( local, before ) && git( local, { "rev-parse", "HEAD" } ) == latest &&
               git( local, { "rev-parse", "@{upstream}" } ) == latest &&
               git( local, { "show", ":tracked" } ) == "Upstream update" &&
               orbit::core::read_status( local ).clean(),
        "Fast-forward topic from origin/main, updating the index and working tree" );
    check( !pull( local, before ), "Reject a changed HEAD on the same branch" );
    auto const current = orbit::core::read_status( local );
    check( pull( local, current ) && git( local, { "rev-parse", "HEAD" } ) == latest,
        "An up-to-date branch needs no new commit" );

    git( local, { "config", "user.name", "gitOrbit Test" } );
    git( local, { "config", "user.email", "fixture@example.invalid" } );
    git( local, { "config", "merge.autoStash", "true" } );
    git( local, { "config", "rebase.autoStash", "true" } );
    git( local, { "config", "pull.rebase", "true" } );
    commit( remote, "tracked", "Incoming edit" );
    write_file( local / "tracked", "Uncommitted work" );
    check( !pull( local, orbit::core::read_status( local ) ) &&
               git( local, { "rev-parse", "HEAD" } ) == latest &&
               git( local, { "diff", "--", "tracked" } ).find( "+Uncommitted work" ) !=
                   motor::string_t::npos &&
               git( local, { "stash", "list" } ).empty(),
        "Preserve overlapping edits without automatic stashing" );

    // A rebase could replay this independent commit without conflicts.
    git( local, { "restore", "--", "tracked" } );
    auto const ours = commit( local, "independent", "Local commit" );
    check( !pull( local, orbit::core::read_status( local ) ) &&
               git( local, { "rev-parse", "HEAD" } ) == ours &&
               orbit::core::read_status( local ).clean(),
        "Divergence must not create a merge commit or rebase local work" );

    git( local, { "remote", "set-url", "origin", "../missing-private-marker" } );
    check( !pull( local, orbit::core::read_status( local ) ), "Report an unreachable remote" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-pull-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        test_pull( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    motor::filesystem::remove_all( root );
    return status;
}
