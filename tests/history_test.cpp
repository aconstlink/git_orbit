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

bool_t has_ref( orbit::core::history_entry_in_t entry, orbit::core::ref_kind const kind,
    motor::string_in_t name, bool_t const current = false )
{
    for( auto const & ref : entry.refs )
        if( ref.kind == kind && ref.name == name && ref.current == current ) return true;
    return false;
}

orbit::core::history_entry_in_t find_commit(
    orbit::core::history_in_t log, motor::string_in_t subject )
{
    for( auto const & entry : log.entries )
        if( entry.subject == subject ) return entry;
    throw std::runtime_error( "Missing fixture commit" );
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
    check( log.entries.front().head &&
               has_ref( log.entries.front(), orbit::core::ref_kind::local, "main", true ) &&
               !log.entries[ 1 ].head &&
               has_ref( log.entries[ 1 ], orbit::core::ref_kind::local, "side" ),
        "Current branch and merged branch labels" );

    motor::string_t parents;
    for( auto const & entry : log.entries )
    {
        parents += entry.id;
        for( auto const & parent : entry.parents ) parents += " " + parent;
        parents += "\n";
    }
    check( log.entries.front().parents.size() == 2 && first.parents.empty() &&
               parents == git( root, { "rev-list", "--date-order", "--parents", "HEAD" } ),
        "Graph links match Git including both ordered merge parents" );
    auto const page =
        orbit::core::read_history( root, {}, orbit::core::history_scope::all_branches, 1 );
    check( page.entries.size() == 1 && page.has_more &&
               page.entries.front().parents == log.entries.front().parents,
        "Parent links survive the loaded range boundary" );
    auto const exact =
        orbit::core::read_history( root, {}, orbit::core::history_scope::current_branch, 3 );
    check( exact.entries.size() == 3 && !exact.has_more, "No extra page at an exact boundary" );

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

void_t test_refs( orbit::core::path_in_t root )
{
    // Independent tips only reachable from a local branch, a tag, a remote ref or HEAD.
    git( root, { "checkout", "-b", "feature,##/menu" } );
    git( root, { "commit", "--allow-empty", "-m", "Unmerged work" } );
    git( root, { "tag", "feature,##/menu" } );
    git( root, { "checkout", "--detach", "main" } );
    git( root, { "commit", "--allow-empty", "-m", "Release" } );
    git( root, { "tag", "-a", "v1,2", "-m", "Annotated release" } );
    git( root, { "checkout", "--detach", "main" } );
    git( root, { "commit", "--allow-empty", "-m", "On origin" } );
    git( root, { "update-ref", "refs/remotes/origin/other", "HEAD" } );
    git( root, { "checkout", "--detach", "main" } );
    git( root, { "commit", "--allow-empty", "-m", "Internal ref" } );
    git( root, { "update-ref", "refs/stash", "HEAD" } );
    git( root, { "checkout", "--detach", "main" } );
    git( root, { "commit", "--allow-empty", "-m", "Detached work" } );

    auto const all = orbit::core::read_history( root );
    check( all.error.empty() && all.entries.size() == 8 && !all.has_more,
        "Each commit appears once, including detached HEAD and excluding stash" );
    auto const & detached = find_commit( all, "Detached work" );
    check( detached.head && detached.refs.empty(), "Detached HEAD" );
    auto const & branch = find_commit( all, "Unmerged work" );
    check( has_ref( branch, orbit::core::ref_kind::local, "feature,##/menu" ) &&
               has_ref( branch, orbit::core::ref_kind::tag, "feature,##/menu" ),
        "Distinct labels for a branch and tag with the same name and punctuation" );
    check( has_ref( find_commit( all, "Release" ), orbit::core::ref_kind::tag, "v1,2" ),
        "An annotated tag points to the underlying commit" );
    check(
        has_ref( find_commit( all, "On origin" ), orbit::core::ref_kind::remote, "origin/other" ),
        "Remote-tracking label" );
    auto const current =
        orbit::core::read_history( root, {}, orbit::core::history_scope::current_branch );
    check( current.entries.size() == 5 && current.entries.front().id == detached.id,
        "Current scope follows detached HEAD without other tips" );

    git( root, { "checkout", "--orphan", "new" } );
    auto const empty =
        orbit::core::read_history( root, {}, orbit::core::history_scope::current_branch );
    check( empty.error.empty() && empty.entries.empty(), "Unborn branch is empty" );
    auto const others = orbit::core::read_history( root );
    check( others.error.empty() && others.entries.size() == 7,
        "Unborn HEAD still allows browsing other branches" );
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
        test_refs( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
