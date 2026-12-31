#include <orbit/core/history.h>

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

void_t environment( char_cptr_t const key, char_cptr_t const value )
{
#if defined( _WIN32 )
    auto const result = _putenv_s( key, value );
#else
    auto const result = *value ? setenv( key, value, 1 ) : unsetenv( key );
#endif
    check( result == 0, "Cannot isolate Git environment" );
}

void_t isolate_git()
{
    for( auto const key : { "GIT_DIR", "GIT_COMMON_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE",
             "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_CONFIG",
             "GIT_CONFIG_PARAMETERS", "GIT_CONFIG_COUNT", "GIT_NAMESPACE", "GIT_LITERAL_PATHSPECS",
             "GIT_GLOB_PATHSPECS", "GIT_NOGLOB_PATHSPECS", "GIT_ICASE_PATHSPECS" } )
    {
        environment( key, "" );
    }
    // Tie every timestamp. Even after a merge, show children before their parents.
    environment( "GIT_AUTHOR_DATE", "2026-03-20T14:00:00+0100" );
    environment( "GIT_COMMITTER_DATE", "2026-03-20T14:00:00+0100" );
    environment( "GIT_CONFIG_NOSYSTEM", "1" );
    environment( "GIT_ALLOW_PROTOCOL", "file" );
#if defined( _WIN32 )
    environment( "GIT_CONFIG_GLOBAL", "NUL" );
#else
    environment( "GIT_CONFIG_GLOBAL", "/dev/null" );
#endif
}

motor::string_t git( orbit::core::path_in_t root, motor::vector< motor::string_t > const & args )
{
    auto const result = orbit::core::run_git( root, args );
    check( result.exit_code == 0, result.error.c_str() );
    return result.output;
}

void_t write_file( orbit::core::path_in_t path, motor::string_in_t text )
{
    motor::filesystem::create_directories( path.parent_path() );
    std::ofstream out( path, std::ios::binary );
    out << text;
    out.close();
    check( out.good(), "Cannot write fixture file" );
}

void_t test_history( orbit::core::path_in_t root )
{
    check( !orbit::core::read_history( root ).error.empty(), "Reject a missing checkout" );
    git( root, { "init", "--quiet", "--initial-branch=main", "--template=" } );
    auto const unborn = orbit::core::read_history( root );
    check( unborn.entries.empty() && unborn.error.empty(), "An unborn branch has no commits" );

    git( root, { "config", "user.name", "Orbit Test" } );
    git( root, { "config", "user.email", "fixture@example.invalid" } );
    write_file( root / "file.txt", "original\n" );
    git( root, { "add", "file.txt" } );
    git( root, { "commit", "-m", "Initial ## subject | with delimiters" } );

    git( root, { "checkout", "-b", "side" } );
    write_file( root / "file.txt", "committed\n" );
    git( root, { "commit", "-am", "Change file" } );
    git( root, { "checkout", "main" } );
    git( root, { "merge", "--no-ff", "-m", "Merge side", "side" } );

    write_file( root / "file.txt", "uncommitted\n" );
    git( root, { "add", "file.txt" } );
    auto const log = orbit::core::read_history( root );
    check( log.error.empty() && log.entries.size() == 3, "Log follows HEAD including merges" );
    auto const & first = log.entries.back();
    check( log.entries.front().subject == "Merge side" &&
               log.entries[ 1 ].subject == "Change file" &&
               first.subject == "Initial ## subject | with delimiters",
        "List merge, side commit and root in that order even when their timestamps match" );
    check( first.author == "Orbit Test" && first.date == "2026-03-20", "Author and short date" );
    auto const initial = orbit::core::read_commit_diff( root, first.id );
    check( initial.exit_code == 0 && initial.output.find( "+original" ) != initial.output.npos,
        "Initial commit compares against an empty tree" );
    auto const merge = orbit::core::read_commit_diff( root, log.entries.front().id );
    check( merge.exit_code == 0 && merge.output.find( "+committed" ) != merge.output.npos &&
               merge.output.find( "-original" ) != merge.output.npos &&
               merge.output.find( "uncommitted" ) == merge.output.npos && !merge.truncated,
        "Merge compares against its first parent, independent of the index" );
    check( orbit::core::read_commit_diff( root, "--help" ).exit_code < 0, "Reject options" );

    std::stop_source cancel;
    cancel.request_stop();
    check( !orbit::core::read_history( root, cancel.get_token() ).error.empty(),
        "Cancelled reads are not empty repositories" );

    write_file( root / "file.txt", motor::string_t( 1024 * 1024, 'x' ) );
    git( root, { "commit", "-am", "Large patch" } );
    auto const latest = orbit::core::read_history( root );
    check( latest.entries.size() == 4, "Updated history" );
    auto const large = orbit::core::read_commit_diff( root, latest.entries.front().id );
    check( large.exit_code == 0 && large.truncated && large.output.size() == 1024 * 1024,
        "Large patches have a bounded preview" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-history-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        test_history( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
