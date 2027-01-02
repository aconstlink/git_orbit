#include <orbit/core/changes.h>

#include <motor/std/map>

#include <algorithm>
#include <utility>

namespace
{
using namespace motor::core::types;

orbit::core::git_result_t failure( motor::string_t message )
{
    return { -1, {}, std::move( message ) };
}

bool_t contains(
    orbit::core::status_in_t status, orbit::core::change_kind const kind, motor::string_in_t path )
{
    auto const & paths = kind == orbit::core::change_kind::staged     ? status.staged
                         : kind == orbit::core::change_kind::unstaged ? status.unstaged
                                                                      : status.untracked;
    return std::ranges::find( paths, path ) != paths.end();
}

// Check the blob IDs as well as the names. Another client may have staged
// different content for a path that is still marked as modified.
motor::string_t check_review( orbit::core::status_in_t current, orbit::core::status_in_t reviewed,
    motor::vector< orbit::core::stage_entry_t > const & files = {} )
{
    if( !current.error.empty() ) return current.error;

    if( current.index_state != reviewed.index_state || current.conflicted != reviewed.conflicted )
    {
        return "The branch or index changed outside gitOrbit. Refresh and review it again.";
    }

    for( auto const & file : files )
    {
        if( !contains( reviewed, file.kind, file.path ) ||
            !contains( current, file.kind, file.path ) )
        {
            return "A selected file changed state. Refresh and review the selection again.";
        }
    }
    return {};
}

void_t append_paths( motor::vector< motor::string_t > & args, orbit::core::status_in_t reviewed,
    orbit::core::change_kind const kind, motor::string_in_t path )
{
    args.push_back( path );

    // A staged rename represents both an addition and a deletion in the index.
    if( kind != orbit::core::change_kind::staged ) return;
    auto const source = reviewed.renames.find( path );
    if( source != reviewed.renames.end() ) args.push_back( source->second );
}

// Even a literal pathspec for "item" can reset "item/child". Restoring a child
// can also displace a file at its parent. Require the complete replacement.
bool_t splits_replacement(
    orbit::core::status_in_t current, motor::vector< orbit::core::stage_entry_t > const & files )
{
    motor::map< std::string_view, bool_t > selected;
    for( auto const & path : current.staged ) selected.emplace( path, false );
    if( current.conflicted )
    {
        // Unmerged entries appear on the worktree side of the list.
        for( auto const & path : current.unstaged ) selected.emplace( path, false );
    }
    for( auto const & file : files ) selected[ file.path ] = true;
    for( auto const & [ destination, source ] : current.renames )
        selected[ source ] = selected.at( destination );

    for( auto const & [ path, included ] : selected )
    {
        for( auto slash = path.find( '/' ); slash != path.npos;
            slash = path.find( '/', slash + 1 ) )
        {
            auto const parent = selected.find( path.substr( 0, slash ) );
            if( parent != selected.end() && parent->second != included ) return true;
        }
    }
    return false;
}
} // namespace

orbit::core::git_result_t orbit::core::read_diff( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, orbit::core::change_kind const kind, motor::string_in_t path,
    std::stop_token const & stop )
{
    if( path.empty() ) return failure( "Select a file to review." );
    // A preview reads the selected side directly. A whole-checkout status here
    // would visit every submodule on each click. Writes still validate the index.
    if( !reviewed.error.empty() ) return failure( reviewed.error );
    if( !contains( reviewed, kind, path ) || path.ends_with( '/' ) )
        return failure( "Select a file from the current change list." );

    motor::vector< motor::string_t > args{ "--git-dir=.git", "--work-tree=.", "--literal-pathspecs",
        "--no-optional-locks", "-c", "core.quotePath=false", "diff", "--no-color", "--no-ext-diff",
        "--no-textconv" };

    if( kind == orbit::core::change_kind::untracked )
    {
        // --no-index accepts arbitrary filesystem paths. Check the exact name
        // first, in case the entry became tracked, ignored or a directory.
        auto const other = orbit::core::run_git( root,
            { "--git-dir=.git", "--work-tree=.", "--literal-pathspecs", "--no-optional-locks", "-c",
                "core.fsmonitor=false", "ls-files", "-z", "--others", "--exclude-standard", "--",
                path },
            stop );
        if( other.exit_code != 0 ) return other;
        if( other.output != path + '\0' )
            return failure( "The file is no longer untracked. Refresh the change list." );

        args.emplace_back( "--no-index" );
        args.emplace_back( "--" );
        args.emplace_back( "/dev/null" );
        args.push_back( path );
    }
    else
    {
        if( kind == orbit::core::change_kind::staged )
        {
            args.emplace_back( "--cached" );
            args.emplace_back( "--find-renames" );
        }
        args.emplace_back( "--" );
        append_paths( args, reviewed, kind, path );
    }

    auto result = orbit::core::run_git( root, args, stop );
    // --no-index returns 1 for a successful comparison with differences.
    if( kind == orbit::core::change_kind::untracked && result.exit_code == 1 &&
        !result.output.empty() )
    {
        result.exit_code = 0;
    }
    if( result.exit_code == 0 && result.output.empty() )
        return failure( "No diff remains for this entry. Refresh the change list." );
    return result;
}

orbit::core::git_result_t orbit::core::stage_files( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, motor::vector< orbit::core::stage_entry_t > const & files )
{
    if( files.empty() ) return failure( "Select files to stage." );

    bool_t tracked_only = true;
    for( auto const & file : files )
    {
        if( file.path.empty() || file.path.ends_with( '/' ) ||
            ( file.kind != orbit::core::change_kind::unstaged &&
                file.kind != orbit::core::change_kind::untracked ) )
        {
            return failure( "Only unstaged or untracked files can be staged." );
        }
        if( file.kind == orbit::core::change_kind::untracked ) tracked_only = false;
    }

    auto const error = check_review( orbit::core::read_status( root ), reviewed, files );
    if( !error.empty() ) return failure( error );

    motor::vector< motor::string_t > args{
        "--git-dir=.git", "--work-tree=.", "--literal-pathspecs", "add" };
    if( tracked_only ) args.emplace_back( "--update" );
    args.emplace_back( "--" );
    for( auto const & file : files )
    {
        // A deleted file may now be a directory. A mixed add must never pick
        // up unselected descendants through a directory pathspec.
        if( !tracked_only && file.kind == orbit::core::change_kind::unstaged )
        {
            auto const path =
                root / orbit::core::path_t( std::u8string( file.path.begin(), file.path.end() ) );
            std::error_code ec;
            if( motor::filesystem::is_directory( motor::filesystem::symlink_status( path, ec ) ) )
                return failure(
                    "Stage directory replacements and submodules separately from new files." );
        }
        args.push_back( file.path );
    }
    return orbit::core::run_git( root, args );
}

orbit::core::git_result_t orbit::core::unstage_files( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, motor::vector< orbit::core::stage_entry_t > const & files )
{
    if( files.empty() ) return failure( "Select files to unstage." );
    for( auto const & file : files )
    {
        if( file.kind != orbit::core::change_kind::staged || file.path.empty() ||
            file.path.ends_with( '/' ) )
        {
            return failure( "Only staged files can be unstaged." );
        }
    }

    auto const current = orbit::core::read_status( root );
    auto const error = check_review( current, reviewed, files );
    if( !error.empty() ) return failure( error );
    if( splits_replacement( current, files ) )
        return failure( "Select all paths in the file/directory replacement to unstage it." );

    // One path-limited reset leaves the files in the working tree unchanged.
    motor::vector< motor::string_t > args{
        "--git-dir=.git", "--work-tree=.", "--literal-pathspecs", "reset", "--quiet", "--" };
    for( auto const & file : files ) append_paths( args, current, file.kind, file.path );
    return orbit::core::run_git( root, args );
}

orbit::core::git_result_t orbit::core::set_staged( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, orbit::core::change_kind const kind,
    motor::string_in_t path )
{
    if( kind == orbit::core::change_kind::staged )
        return orbit::core::unstage_files( root, reviewed, { { kind, path } } );
    return orbit::core::stage_files( root, reviewed, { { kind, path } } );
}

bool_t orbit::core::can_commit( orbit::core::status_in_t reviewed, std::string_view const message )
{
    return reviewed.error.empty() && !reviewed.conflicted && !reviewed.staged.empty() &&
           message.find_first_not_of( " \t\r\n\v\f" ) != message.npos;
}

orbit::core::git_result_t orbit::core::commit_index( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, motor::string_in_t message, bool_t const allow_detached )
{
    if( reviewed.detached && !allow_detached )
        return failure( "Choose a branch or explicitly confirm a detached commit." );
    if( !orbit::core::can_commit( reviewed, message ) )
    {
        return failure( "Resolve conflicts, stage changes and enter a commit message first." );
    }
    auto const error = check_review( orbit::core::read_status( root ), reviewed );
    if( !error.empty() ) return failure( error );

    // No pathspec and no -a. Git consumes the index, preserving worktree-only edits.
    return orbit::core::run_git(
        root, { "--git-dir=.git", "--work-tree=.", "commit", "-m", message } );
}
