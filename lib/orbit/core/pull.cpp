#include <orbit/core/pull.h>

#include <string_view>

namespace
{
using namespace motor::core::types;

motor::string_t pull_error( std::string_view const error )
{
    auto const contains = [ error ]( std::string_view const part )
    {
        return error.find( part ) != error.npos;
    };
    if( contains( "Not possible to fast-forward" ) || contains( "Diverging branches" ) )
        return "Branches have diverged. Review the history and choose how to integrate the "
               "changes.";
    if( contains( "would be overwritten" ) || contains( "not uptodate" ) )
        return "Local changes would be overwritten. Commit, stash or move the affected files "
               "first.";
    if( contains( "Authentication" ) || contains( "Permission denied" ) ||
        contains( "could not read Username" ) || contains( "403" ) || contains( "401" ) )
        return "Pull failed. Check your Git credentials and read access.";
    if( contains( "no such ref" ) || contains( "couldn't find remote ref" ) )
        return "Git could not find the upstream branch. Check the tracking configuration.";
    return "Pull failed. Check the remote, connection and working tree, then try again.";
}
} // namespace

char_cptr_t orbit::core::pull_unavailable( orbit::core::status_in_t status )
{
    if( !status.error.empty() ) return "Refresh the checkout to read Git status before pulling.";
    if( status.detached ) return "HEAD is detached. Check out a branch to pull.";
    if( status.branch.empty() || status.head.empty() )
        return "Check out a branch with commits to pull.";
    if( status.conflicted ) return "Resolve the current conflicts before pulling.";
    if( status.upstream.empty() ) return "Set an upstream for the current branch before pulling.";
    return nullptr;
}

orbit::core::git_result_t orbit::core::pull_branch(
    orbit::core::path_in_t root, orbit::core::status_in_t reviewed )
{
    if( auto const reason = orbit::core::pull_unavailable( reviewed ) ) return { -1, {}, reason };

    auto const current = orbit::core::read_status( root );
    if( auto const reason = orbit::core::pull_unavailable( current ) ) return { -1, {}, reason };
    if( current.branch != reviewed.branch || current.head != reviewed.head ||
        current.upstream != reviewed.upstream )
        return { -1, {}, "The branch, HEAD or upstream changed. Review History and retry." };

    // Let Git resolve the configured upstream and protect local edits. Override
    // pull preferences that could rewrite commits or silently stash changes.
    auto const result = orbit::core::run_git(
        root, { "--git-dir=.git", "--work-tree=.", "pull", "--ff-only", "--no-rebase",
                  "--no-autostash", "--no-squash", "--no-recurse-submodules", "--no-stat" } );
    if( result.exit_code != 0 ) return { result.exit_code, {}, pull_error( result.error ) };

    auto const head = orbit::core::run_git(
        root, { "--git-dir=.git", "--work-tree=.", "rev-parse", "--verify", "HEAD" } );
    if( head.exit_code != 0 ) return { 0, "Pull complete.", {} };
    if( head.output.starts_with( current.head ) ) return { 0, "Already up to date.", {} };
    return { 0, "Updated to " + head.output.substr( 0, 8 ), {} };
}
