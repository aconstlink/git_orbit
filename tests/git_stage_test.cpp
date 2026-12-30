#include <orbit/core/changes.hpp>

#include <algorithm>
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

void_t commit_fixture( orbit::core::path_in_t root )
{
    git( root, { "-c", "user.name=gitOrbit Test", "-c", "user.email=fixture@example.invalid", "-c",
                   "core.hooksPath=.git/no-hooks", "commit", "--quiet", "--no-gpg-sign", "-m",
                   "Stage fixture" } );
}

void_t expect_rejection( auto const operation, orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, motor::vector< orbit::core::stage_entry_t > const & files,
    char_cptr_t const description )
{
    // Compare every index mode, object ID and path, including pre-existing partial staging.
    auto const before = git( root, { "ls-files", "--stage", "-z" } );
    auto const result = operation( root, reviewed, files );
    check( result.exit_code != 0 && !result.error.empty() &&
               git( root, { "ls-files", "--stage", "-z" } ) == before,
        description );
}

void_t test_selection( orbit::core::path_in_t root )
{
    git( root, { "init", "--quiet", "--template=" } );
    write_file( root / "changed.txt", "old content\n" );
    write_file( root / "deleted.txt", "old deletion\n" );
    write_file( root / "partial.txt", "original partial\n" );
    write_file( root / "untouched.txt", "baseline\n" );
    git( root, { "add", "--all" } );
    commit_fixture( root );
    auto const head = git( root, { "rev-parse", "HEAD" } );

    write_file( root / "existing.txt", "already staged\n" );
    write_file( root / "partial.txt", "index version\n" );
    git( root, { "add", "--", "existing.txt", "partial.txt" } );
    write_file( root / "partial.txt", "working version\n" );
    write_file( root / "untouched.txt", "other edit\n" );
    write_file( root / "changed.txt", "edited\n" );
    check( motor::filesystem::remove( root / "deleted.txt" ), "Cannot remove fixture file" );

    // A non-literal pathspec for [ab] could include the unselected sibling.
    motor::string_t const name = "new folder/gr\xc3\xbcn [ab].txt";
    motor::string_t const sibling = "new folder/gr\xc3\xbcn a.txt";
    auto const added = root / u8"new folder/gr\u00fcn [ab].txt";
    write_file( added, "new file\n" );
    write_file( root / u8"new folder/gr\u00fcn a.txt", "other untracked\n" );

    motor::vector< orbit::core::stage_entry_t > const selected{
        { orbit::core::change_kind::unstaged, "changed.txt" },
        { orbit::core::change_kind::unstaged, "deleted.txt" },
        { orbit::core::change_kind::untracked, name } };
    auto const reviewed = orbit::core::read_status( root );
    check( reviewed.error.empty() && reviewed.staged.size() == 2 && reviewed.unstaged.size() == 4 &&
               reviewed.untracked.size() == 2,
        "Expected staged, modified, deleted and untracked paths" );

    expect_rejection( orbit::core::stage_files, root, reviewed, {},
        "An empty selection must leave the index intact" );
    expect_rejection( orbit::core::stage_files, root, reviewed,
        { selected.front(), { orbit::core::change_kind::staged, "partial.txt" } },
        "Reject the whole selection when a staged row is included" );
    check( motor::filesystem::remove( added ), "Cannot remove selected fixture file" );
    expect_rejection( orbit::core::stage_files, root, reviewed, selected,
        "A missing final path must not stage the preceding valid files" );
    write_file( added, "new file\n" );

    // A different client replaces an index blob, leaving the same set of staged paths.
    write_file( root / "existing.txt", "external update\n" );
    git( root, { "add", "--", "existing.txt" } );
    expect_rejection( orbit::core::stage_files, root, reviewed, selected,
        "External index changes must invalidate the review" );

    auto const current = orbit::core::read_status( root );
    check( current.error.empty() && current.staged == reviewed.staged,
        "The external edit should change content without changing staged filenames" );
    auto const result = orbit::core::stage_files( root, current, selected );
    check( result.exit_code == 0, result.error.c_str() );

    auto const after = orbit::core::read_status( root );
    motor::vector< motor::string_t > const staged{
        "changed.txt", "deleted.txt", name, "existing.txt", "partial.txt" };
    check(
        after.error.empty() && std::ranges::is_permutation( after.staged, staged ) &&
            after.unstaged == motor::vector< motor::string_t >{ "partial.txt", "untouched.txt" } &&
            after.untracked == motor::vector< motor::string_t >{ sibling },
        "Stage exactly the selected paths while retaining unrelated changes" );
    check( git( root, { "show", ":changed.txt" } ) == "edited\n" &&
               git( root, { "show", ":" + name } ) == "new file\n" &&
               git( root, { "ls-files", "--", "deleted.txt" } ).empty(),
        "Index contains the modification, literal new file and deletion" );
    check( git( root, { "show", ":existing.txt" } ) == "external update\n" &&
               git( root, { "show", ":partial.txt" } ) == "index version\n" &&
               git( root, { "diff", "--", "partial.txt" } ).find( "+working version" ) !=
                   motor::string_t::npos &&
               git( root, { "rev-parse", "HEAD" } ) == head,
        "Preserve unrelated staged bytes, partial worktree edits and HEAD" );
}

void_t test_unstage_selection( orbit::core::path_in_t root )
{
    git( root, { "init", "--quiet", "--template=" } );
    write_file( root / "old name.txt", "rename me\n" );
    write_file( root / "file [ab].txt", "original\n" );
    write_file( root / "file a.txt", "other file\n" );
    git( root, { "add", "--all" } );

    // A literal pathspec must spare the sibling that matches the bracket expression.
    orbit::core::stage_entry_t const partial{ orbit::core::change_kind::staged, "file [ab].txt" };
    auto const initial = orbit::core::unstage_files( root, orbit::core::read_status( root ),
        { partial, { orbit::core::change_kind::staged, "old name.txt" } } );
    check( initial.exit_code == 0, initial.error.c_str() );
    auto const unborn = orbit::core::read_status( root );
    check( unborn.error.empty() &&
               unborn.staged == motor::vector< motor::string_t >{ "file a.txt" } &&
               unborn.untracked == motor::vector< motor::string_t >{ partial.path, "old name.txt" },
        "Unstage just the selected files before the first commit" );

    git( root, { "add", "--all" } );
    commit_fixture( root );
    auto const head = git( root, { "rev-parse", "HEAD" } );
    git( root, { "mv", "--", "old name.txt", "new name.txt" } );
    write_file( root / partial.path, "index version\n" );
    write_file( root / "file a.txt", "keep staged\n" );
    git( root, { "add", "--all" } );
    write_file( root / partial.path, "working version\n" );

    auto const reviewed = orbit::core::read_status( root );
    check( reviewed.error.empty() && reviewed.renames.at( "new name.txt" ) == "old name.txt" &&
               reviewed.unstaged == motor::vector< motor::string_t >{ partial.path },
        "Expected a staged rename and a partially staged file" );
    orbit::core::stage_entry_t const renamed{ orbit::core::change_kind::staged, "new name.txt" };
    motor::vector< orbit::core::stage_entry_t > const selection{ partial, renamed };
    expect_rejection( orbit::core::unstage_files, root, reviewed, {},
        "An empty selection must never reset the entire index" );
    expect_rejection( orbit::core::unstage_files, root, reviewed,
        { renamed, { orbit::core::change_kind::unstaged, partial.path } },
        "A worktree row must invalidate the entire unstage request" );
    expect_rejection( orbit::core::unstage_files, root, reviewed,
        { partial, { orbit::core::change_kind::staged, "missing.txt" } },
        "Reject missing staged paths before unstaging any file" );

    write_file( root / "file a.txt", "external update\n" );
    git( root, { "add", "--", "file a.txt" } );
    expect_rejection( orbit::core::unstage_files, root, reviewed, selection,
        "An external index update must invalidate the unstage selection" );

    auto const result =
        orbit::core::unstage_files( root, orbit::core::read_status( root ), selection );
    check( result.exit_code == 0, result.error.c_str() );
    auto const after = orbit::core::read_status( root );
    check( after.error.empty() &&
               after.staged == motor::vector< motor::string_t >{ "file a.txt" } &&
               after.unstaged == motor::vector< motor::string_t >{ partial.path, "old name.txt" } &&
               after.untracked == motor::vector< motor::string_t >{ renamed.path },
        "Unstage the partial change and both sides of the rename" );
    check( git( root, { "show", ":file a.txt" } ) == "external update\n" &&
               git( root, { "show", ":" + partial.path } ) == "original\n" &&
               git( root, { "diff", "--", partial.path } ).find( "+working version" ) !=
                   motor::string_t::npos &&
               git( root, { "rev-parse", "HEAD" } ) == head,
        "Preserve unrelated staged bytes, local edits and HEAD when unstaging" );
}

void_t test_directory_replacement( orbit::core::path_in_t root )
{
    git( root, { "init", "--quiet", "--template=" } );
    write_file( root / "node", "original file\n" );
    git( root, { "add", "--all" } );
    commit_fixture( root );

    check( motor::filesystem::remove( root / "node" ), "Cannot remove fixture file" );
    write_file( root / "node/one", "first child\n" );
    write_file( root / "node/sub/two", "nested child\n" );
    write_file( root / "node.txt", "keep staged\n" );
    git( root, { "add", "--all" } );

    auto const reviewed = orbit::core::read_status( root );
    check( reviewed.error.empty() && reviewed.staged.size() == 4 && reviewed.renames.empty(),
        "Expected a staged file deletion, two children and an unrelated sibling" );
    orbit::core::stage_entry_t const parent{ orbit::core::change_kind::staged, "node" };
    orbit::core::stage_entry_t const child{ orbit::core::change_kind::staged, "node/one" };
    expect_rejection( orbit::core::unstage_files, root, reviewed, { parent, child },
        "Unstaging the parent must not reset an unselected descendant" );

    auto const result = orbit::core::unstage_files(
        root, reviewed, { parent, child, { orbit::core::change_kind::staged, "node/sub/two" } } );
    check( result.exit_code == 0, result.error.c_str() );
    check( git( root, { "ls-files" } ) == "node\nnode.txt\n" &&
               git( root, { "show", ":node" } ) == "original file\n" &&
               motor::filesystem::is_regular_file( root / "node/one" ) &&
               motor::filesystem::is_regular_file( root / "node/sub/two" ),
        "Restore the original index file and retain the working directory and staged sibling" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-stage-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        motor::filesystem::create_directory( root / "stage" );
        motor::filesystem::create_directory( root / "unstage" );
        test_selection( root / "stage" );
        test_unstage_selection( root / "unstage" );
        motor::filesystem::create_directory( root / "replacement" );
        test_directory_replacement( root / "replacement" );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    motor::filesystem::remove_all( root );
    return status;
}
