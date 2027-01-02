#include <orbit/core/changes.h>
#include <orbit/core/git.h>
#include <orbit/core/status.h>
#include <orbit/core/status_loader.hpp>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <semaphore>
#include <stdexcept>
#include <thread>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const message )
{
    if( !passed ) throw std::runtime_error( message );
}

// A test launched by a Git hook must never reuse the caller's repository or index.
void_t isolate_git()
{
    for( auto const key : { "GIT_DIR", "GIT_COMMON_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE",
             "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_CONFIG",
             "GIT_CONFIG_PARAMETERS", "GIT_CONFIG_COUNT" } )
    {
#if defined( _WIN32 )
        check( _putenv_s( key, "" ) == 0, "Cannot clear Git environment" );
#else
        check( unsetenv( key ) == 0, "Cannot clear Git environment" );
#endif
    }

#if defined( _WIN32 )
    check( _putenv_s( "GIT_CONFIG_NOSYSTEM", "1" ) == 0, "Cannot disable system Git config" );
    check( _putenv_s( "GIT_CONFIG_GLOBAL", "NUL" ) == 0, "Cannot disable user Git config" );
#else
    check( setenv( "GIT_CONFIG_NOSYSTEM", "1", 1 ) == 0, "Cannot disable system Git config" );
    check( setenv( "GIT_CONFIG_GLOBAL", "/dev/null", 1 ) == 0, "Cannot disable user Git config" );
#endif
}

motor::string_t git( orbit::core::path_in_t root, motor::vector< motor::string_t > const & args )
{
    auto const result = orbit::core::run_git( root, args );
    check( result.exit_code == 0, result.error.c_str() );
    return result.output;
}

void_t write_file( orbit::core::path_in_t path, motor::string_in_t contents )
{
    motor::filesystem::create_directories( path.parent_path() );

    std::ofstream out( path, std::ios::binary );
    out << contents;
    out.close();

    check( out.good(), "Cannot write fixture" );
}

void_t test_status( orbit::core::path_in_t root )
{
    auto const invalid = orbit::core::read_status( root );
    check( !invalid.error.empty() && !invalid.clean(), "A non-repository must report an error" );

    git( root, { "init", "--quiet", "--template=" } );
    auto const unborn = orbit::core::read_status( root );
    check( unborn.error.empty() && unborn.clean(), "An empty repository must be clean" );
    check( !unborn.detached && unborn.head.empty() &&
               unborn.branch + "\n" == git( root, { "symbolic-ref", "--short", "HEAD" } ),
        "A branch without a first commit is still a named destination" );

    write_file( root / "tracked file.txt", "original\n" );
    write_file( root / "old.txt", "rename me\n" );
    git( root, { "add", "--", "tracked file.txt", "old.txt" } );

    auto const staged = orbit::core::read_status( root );
    check( staged.error.empty() && !staged.clean() && staged.staged.size() == 2 &&
               staged.unstaged.empty() && staged.untracked.empty(),
        "Files can be staged before the first commit" );

    git( root, { "-c", "user.name=gitOrbit Test", "-c", "user.email=fixture@example.invalid", "-c",
                   "core.hooksPath=.git/no-hooks", "commit", "--quiet", "--no-gpg-sign", "-m",
                   "Initial fixture" } );
    auto const clean = orbit::core::read_status( root );
    check( clean.error.empty() && clean.clean(), "A fresh commit must be clean" );

    git( root, { "mv", "--", "old.txt", "new name.txt" } );
    auto const renamed = orbit::core::read_status( root );
    check( renamed.error.empty() &&
               renamed.staged == motor::vector< motor::string_t >{ "new name.txt" } &&
               renamed.unstaged.empty() && renamed.untracked.empty(),
        "Only the rename destination is a changed path" );

    write_file( root / "tracked file.txt", "staged\n" );
    git( root, { "add", "--", "tracked file.txt" } );
    write_file( root / "tracked file.txt", "edited again\n" );
    write_file( root / u8"new folder/gr\u00fcn 1.txt", "untracked\n" );

    auto const mixed = orbit::core::read_status( root );
    check( mixed.error.empty() && !mixed.clean(), "Mixed changes must be visible" );
    check( mixed.staged == motor::vector< motor::string_t >{ "new name.txt", "tracked file.txt" },
        "Rename and partially staged file" );
    check( mixed.unstaged == motor::vector< motor::string_t >{ "tracked file.txt" },
        "Partially staged file also unstaged" );
    check( mixed.untracked == motor::vector< motor::string_t >{ "new folder/gr\xc3\xbcn 1.txt" },
        "Nested untracked path with spaces and non-ASCII characters" );

    // Exceed the pipe buffer and verify that the final NUL-delimited entry arrives.
    for( int_t i = 0; i < 180; ++i )
    {
        write_file( root / "extra paths" / ( "additional file " + motor::to_string( i ) ), "x" );
    }
    auto const many = orbit::core::read_status( root );
    check( many.error.empty() && many.untracked.size() == 181, "Complete multi-buffer output" );
}

orbit::core::status_t toggle( orbit::core::path_in_t root, orbit::core::status_in_t reviewed,
    orbit::core::change_kind const kind, motor::string_in_t path )
{
    auto const result = orbit::core::set_staged( root, reviewed, kind, path );
    check( result.exit_code == 0, result.error.c_str() );

    auto const current = orbit::core::read_status( root );
    check( current.error.empty(), current.error.c_str() );
    return current;
}

void_t test_changes( orbit::core::path_in_t root )
{
    motor::filesystem::create_directory( root );
    git( root, { "init", "--quiet", "--template=" } );
    git( root, { "config", "user.name", "gitOrbit Test" } );
    git( root, { "config", "user.email", "fixture@example.invalid" } );
    git( root, { "config", "core.hooksPath", ".git/no-hooks" } );
    git( root, { "config", "commit.gpgSign", "false" } );

    // A glob interpretation of the first name would stage the second file as well.
    motor::string_t const name = "gr\xc3\xbcn [ab].txt";
    motor::string_t const other = "gr\xc3\xbcn a.txt";
    auto const file = root / u8"gr\u00fcn [ab].txt";
    auto const sibling = root / u8"gr\u00fcn a.txt";
    write_file( file, "original\n" );
    write_file( sibling, "another file\n" );

    auto status = orbit::core::read_status( root );
    check( !orbit::core::can_commit( status, "No index" ), "Cannot commit an empty index" );
    auto const preview =
        orbit::core::read_diff( root, status, orbit::core::change_kind::untracked, name );
    check( preview.exit_code == 0 && preview.output.find( "+original" ) != preview.output.npos,
        "Untracked file preview" );

    auto const untracked = status;
    status = toggle( root, status, orbit::core::change_kind::untracked, name );
    auto const outdated =
        orbit::core::read_diff( root, untracked, orbit::core::change_kind::untracked, name );
    check( outdated.exit_code != 0 && outdated.output.empty(),
        "A stale untracked selection cannot preview an already staged file" );
    check( status.staged == motor::vector< motor::string_t >{ name } &&
               status.untracked == motor::vector< motor::string_t >{ other },
        "Stage only the literal path" );
    status = toggle( root, status, orbit::core::change_kind::staged, name );
    check( status.staged.empty() && status.untracked.size() == 2,
        "Unstage without HEAD preserves both working files" );

    git( root, { "add", "--all" } );
    status = orbit::core::read_status( root );
    check( !orbit::core::can_commit( status, " \t\n" ) &&
               orbit::core::commit_index( root, status, " \t\n" ).exit_code != 0,
        "Reject whitespace messages" );
    check( orbit::core::can_commit( status, "Baseline" ), "First commit enabled" );

    // A real Git error must leave the staged files untouched.
    git( root, { "config", "commit.cleanup", "invalid-mode" } );
    auto const rejected = orbit::core::commit_index( root, status, "Baseline" );
    check( rejected.exit_code != 0 && !rejected.error.empty() &&
               orbit::core::read_status( root ).staged == status.staged,
        "Git rejected the commit without changing the index" );
    git( root, { "config", "--unset", "commit.cleanup" } );

    motor::string_t const message = "Baseline \"gr\xc3\xbcn\"\n\nBody with a trailing slash\\";
    auto const initial = orbit::core::commit_index( root, status, message );
    check( initial.exit_code == 0, initial.error.c_str() );
    check( git( root, { "log", "-1", "--format=%B" } ) == message + "\n\n",
        "Commit message with quotes, Unicode and line breaks" );
    check( orbit::core::read_status( root ).clean(), "First commit succeeded" );

    write_file( sibling, "external\n" );
    git( root, { "add", "--", other } );
    write_file( file, "staged edit\n" );
    status = orbit::core::read_status( root );
    status = toggle( root, status, orbit::core::change_kind::unstaged, name );
    status = toggle( root, status, orbit::core::change_kind::staged, name );
    check( status.staged == motor::vector< motor::string_t >{ other } &&
               status.unstaged == motor::vector< motor::string_t >{ name },
        "Unstaging one file preserves unrelated staged changes" );
    status = toggle( root, status, orbit::core::change_kind::unstaged, name );
    write_file( file, "working edit\n" );
    status = orbit::core::read_status( root );

    auto const staged =
        orbit::core::read_diff( root, status, orbit::core::change_kind::staged, name );
    auto const unstaged =
        orbit::core::read_diff( root, status, orbit::core::change_kind::unstaged, name );
    check( staged.exit_code == 0 && staged.output.find( "+staged edit" ) != staged.output.npos &&
               staged.output.find( "external" ) == staged.output.npos,
        "Selected index diff excludes unrelated staged content" );
    check( unstaged.exit_code == 0 &&
               unstaged.output.find( "-staged edit" ) != unstaged.output.npos &&
               unstaged.output.find( "+working edit" ) != unstaged.output.npos,
        "Worktree diff compares against the index" );

    // An external branch switch can leave both the commit and the entire index unchanged.
    auto const head = git( root, { "rev-parse", "HEAD" } );
    auto const index = git( root, { "ls-files", "--stage" } );
    git( root, { "switch", "--quiet", "-c", "review/other" } );
    auto const switched = orbit::core::read_status( root );
    check( switched.error.empty() && !switched.detached && switched.branch == "review/other" &&
               switched.head == status.head && git( root, { "ls-files", "--stage" } ) == index,
        "The new destination has the same HEAD and staged content" );
    auto const wrong_branch = orbit::core::commit_index( root, status, "Wrong branch" );
    check( wrong_branch.exit_code != 0 && !wrong_branch.error.empty() &&
               git( root, { "rev-parse", "HEAD" } ) == head &&
               git( root, { "ls-files", "--stage" } ) == index,
        "Reject a changed destination without committing or changing the index" );
    status = switched;

    // Only the staged bytes change. The list of paths and status codes stays the same.
    write_file( sibling, "new external edit\n" );
    git( root, { "add", "--", other } );
    auto const stale = orbit::core::commit_index( root, status, "Stale review" );
    check( stale.exit_code != 0 && !stale.error.empty() &&
               git( root, { "rev-parse", "HEAD" } ) == head &&
               git( root, { "show", ":" + other } ) == "new external edit\n",
        "Reject a changed index without moving HEAD or losing the external edit" );

    status = orbit::core::read_status( root );
    auto const commit = orbit::core::commit_index( root, status, "Reviewed index" );
    check( commit.exit_code == 0, commit.error.c_str() );
    check( git( root, { "show", "HEAD:" + name } ) == "staged edit\n" &&
               git( root, { "show", "HEAD:" + other } ) == "new external edit\n",
        "Commit includes exactly the reviewed bytes from both files" );
    status = orbit::core::read_status( root );
    check( status.staged.empty() && status.unstaged == motor::vector< motor::string_t >{ name } &&
               git( root, { "diff" } ).find( "+working edit" ) != motor::string_t::npos,
        "Unstaged edits survive the commit" );

    git( root, { "mv", "--", other, "moved.txt" } );
    status = orbit::core::read_status( root );
    auto const rename =
        orbit::core::read_diff( root, status, orbit::core::change_kind::staged, "moved.txt" );
    check(
        rename.exit_code == 0 && rename.output.find( "rename to moved.txt" ) != rename.output.npos,
        "A staged rename preview includes both endpoints" );
    status = toggle( root, status, orbit::core::change_kind::staged, "moved.txt" );
    check( status.staged.empty() && status.unstaged.size() == 2 &&
               status.untracked == motor::vector< motor::string_t >{ "moved.txt" },
        "Unstage both sides of the rename without moving the file back" );

    git( root, { "switch", "--detach", "--quiet" } );
    auto const detached = orbit::core::read_status( root );
    check( detached.error.empty() && detached.detached &&
               detached.head + "\n" == git( root, { "rev-parse", "HEAD" } ) &&
               detached.branch == detached.head.substr( 0, 7 ),
        "A detached checkout supplies the short ID for display and the full ID for hover" );
}

void_t test_switch()
{
    std::binary_semaphore entered( 0 );
    std::binary_semaphore release( 0 );

    // Hold each request until the UI has had a chance to change the selection.
    orbit::core::status_loader_t loader(
        [ & ]( orbit::core::path_in_t path, std::stop_token const & )
    {
        entered.release();
        if( !release.try_acquire_for( std::chrono::seconds( 5 ) ) )
            throw std::runtime_error( "Test reader timed out" );

        orbit::core::status_t result;
        result.staged.push_back( motor::from_std( path.string() ) );
        return result;
    } );

    loader.request( "first" );
    check( entered.try_acquire_for( std::chrono::seconds( 5 ) ), "First request started" );
    loader.request( "second" );
    release.release();

    check( entered.try_acquire_for( std::chrono::seconds( 5 ) ), "Second request started" );
    check( !loader.take(), "Old repository result was discarded" );
    loader.request( "second" );
    release.release();

    check( entered.try_acquire_for( std::chrono::seconds( 5 ) ), "Refresh started" );
    check( !loader.take(), "Superseded refresh result was discarded" );
    release.release();

    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 5 );
    while( std::chrono::steady_clock::now() < deadline )
    {
        if( auto result = loader.take() )
        {
            check( result->staged == motor::vector< motor::string_t >{ "second" },
                "Newest result was delivered" );
            return;
        }
        std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
    }
    throw std::runtime_error( "Status worker did not finish" );
}
} // namespace

int_t main()
{
    auto const cwd = motor::filesystem::current_path();
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-status-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        auto const checkout = root / u8"repo \u00fc";
        motor::filesystem::create_directory( checkout );
        test_status( checkout );
        test_changes( root / "commit fixture" );
        test_switch();
        check(
            motor::filesystem::current_path() == cwd, "Git changed the process working directory" );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }

    motor::filesystem::remove_all( root );
    return status;
}
