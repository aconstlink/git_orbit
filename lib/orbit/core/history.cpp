#include <orbit/core/history.h>

#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

bool_t full_object_id( motor::string_in_t id )
{
    return ( id.size() == 40 || id.size() == 64 ) &&
           id.find_first_not_of( "0123456789abcdef" ) == id.npos;
}
} // namespace

orbit::core::history_t orbit::core::read_history(
    orbit::core::path_in_t root, std::stop_token const & stop )
{
    auto log = orbit::core::run_git( root,
        { "--no-optional-locks", "--git-dir=.git", "--work-tree=.", "log", "--date-order",
            "--max-count=100", "--no-patch", "--no-show-signature", "--no-decorate", "--no-notes",
            "--no-color", "--encoding=UTF-8", "-z", "--format=%H%x00%an%x00%as%x00%s", "HEAD",
            "--" },
        stop, 2 * 1024 * 1024 );
    if( log.exit_code != 0 )
    {
        // Git log fails on a new branch. Check HEAD without parsing localized errors.
        if( log.exit_code > 0 && !stop.stop_requested() )
        {
            auto const head = orbit::core::run_git( root,
                { "--no-optional-locks", "--git-dir=.git", "--work-tree=.", "rev-parse", "--verify",
                    "--quiet", "HEAD" },
                stop );
            if( head.exit_code == 1 ) return {};
        }
        if( log.error.empty() ) log.error = "Unable to read commit history.";
        return { {}, std::move( log.error ) };
    }
    if( log.truncated ) return { {}, "Commit summaries exceed the 2 MiB preview limit." };

    orbit::core::history_t result;
    std::string_view remaining( log.output );
    while( !remaining.empty() )
    {
        auto & entry = result.entries.emplace_back();
        for( auto * const field : { &entry.id, &entry.author, &entry.date, &entry.subject } )
        {
            auto const end = remaining.find( '\0' );
            if( end == remaining.npos ) return { {}, "Incomplete Git history record." };
            *field = remaining.substr( 0, end );
            remaining.remove_prefix( end + 1 );
        }
        if( !full_object_id( entry.id ) ) return { {}, "Invalid commit ID." };
    }
    return result;
}

orbit::core::git_result_t orbit::core::read_commit_diff(
    orbit::core::path_in_t root, motor::string_in_t id, std::stop_token const & stop )
{
    if( !full_object_id( id ) ) return { -1, {}, "Expected a full commit ID." };
    return orbit::core::run_git( root,
        { "--no-optional-locks", "--git-dir=.git", "--work-tree=.", "show",
            "--format=", "--no-show-signature", "--no-notes", "--no-color", "--no-ext-diff",
            "--no-textconv", "--diff-merges=first-parent", "--submodule=short", id, "--" },
        stop, 1024 * 1024 );
}
