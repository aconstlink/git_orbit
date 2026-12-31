#include <orbit/core/history.h>

#include <limits>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

bool_t full_object_id( std::string_view const id )
{
    return ( id.size() == 40 || id.size() == 64 ) &&
           id.find_first_not_of( "0123456789abcdef" ) == id.npos;
}

std::string_view take( std::string_view & input, std::string_view const separator )
{
    auto const end = input.find( separator );
    auto const part = input.substr( 0, end );
    input.remove_prefix( end == input.npos ? input.size() : end + separator.size() );
    return part;
}

void_t read_refs( orbit::core::history_entry_ref_t entry, std::string_view names )
{
    // Full decorations distinguish a branch and tag with the same name. The space in
    // Git's separator cannot occur in a ref name, whereas a comma alone is valid.
    constexpr std::string_view arrow = "HEAD -> ";
    constexpr std::string_view local = "refs/heads/";
    constexpr std::string_view remote = "refs/remotes/";
    constexpr std::string_view tag = "tag: refs/tags/";
    while( !names.empty() )
    {
        auto ref = take( names, ", " );
        bool_t const current = ref.starts_with( arrow );
        if( current || ref == "HEAD" ) entry.head = true;
        if( current ) ref.remove_prefix( arrow.size() );

        if( ref.starts_with( local ) )
            entry.refs.push_back( { orbit::core::ref_kind::local,
                motor::string_t( ref.substr( local.size() ) ), current } );
        else if( ref.starts_with( remote ) )
            entry.refs.push_back(
                { orbit::core::ref_kind::remote, motor::string_t( ref.substr( remote.size() ) ) } );
        else if( ref.starts_with( tag ) )
            entry.refs.push_back(
                { orbit::core::ref_kind::tag, motor::string_t( ref.substr( tag.size() ) ) } );
    }
}
} // namespace

orbit::core::history_t orbit::core::read_history( orbit::core::path_in_t root,
    std::stop_token const & stop, orbit::core::history_scope const scope, std::size_t const limit )
{
    if( limit >= std::size_t( ( std::numeric_limits< int_t >::max )() ) )
        return { {}, "Requested too many commits." };

    // Ask for one extra commit to distinguish the real end from a page boundary.
    // Explicit namespaces intentionally exclude stash, notes and other internal refs.
    auto const read = [ & ]( bool_t const include_head )
    {
        motor::vector< motor::string_t > args{ "--no-optional-locks", "--git-dir=.git",
            "--work-tree=.", "log", "--date-order", "--max-count=" + motor::to_string( limit + 1 ),
            "--no-patch", "--no-show-signature", "--decorate=full", "--decorate-refs=HEAD",
            "--decorate-refs=refs/heads", "--decorate-refs=refs/remotes",
            "--decorate-refs=refs/tags", "--no-notes", "--no-color", "--encoding=UTF-8", "-z",
            "--format=%H%x00%an%x00%as%x00%s%x00%P%x00%D" };
        if( include_head ) args.emplace_back( "HEAD" );
        if( scope == orbit::core::history_scope::all_branches )
            args.insert( args.end(), { "--branches", "--remotes", "--tags" } );
        args.emplace_back( "--" );
        return orbit::core::run_git( root, args, stop, 2 * 1024 * 1024 );
    };

    auto log = read( true );
    if( log.exit_code > 0 && !stop.stop_requested() )
    {
        // An unborn HEAD has no history of its own. Other branches may still exist.
        auto const head = orbit::core::run_git( root,
            { "--no-optional-locks", "--git-dir=.git", "--work-tree=.", "rev-parse", "--verify",
                "--quiet", "HEAD" },
            stop );
        if( head.exit_code == 1 )
        {
            if( scope == orbit::core::history_scope::current_branch ) return {};
            log = read( false );
        }
    }
    if( log.exit_code != 0 )
    {
        if( log.error.empty() ) log.error = "Unable to read commit history.";
        return { {}, std::move( log.error ) };
    }
    if( log.truncated ) return { {}, "Commit summaries exceed the 2 MiB preview limit." };

    orbit::core::history_t result;
    std::string_view remaining( log.output );
    while( !remaining.empty() && result.entries.size() < limit )
    {
        if( stop.stop_requested() ) return { {}, "History read cancelled." };
        // One NUL-delimited record per commit. Keep parent IDs in Git's order.
        std::string_view fields[ 6 ];
        for( auto & field : fields )
        {
            auto const end = remaining.find( '\0' );
            if( end == remaining.npos ) return { {}, "Incomplete Git history record." };
            field = remaining.substr( 0, end );
            remaining.remove_prefix( end + 1 );
        }
        auto [ id, author, date, subject, parents, refs ] = fields;
        if( !full_object_id( id ) ) return { {}, "Invalid commit ID." };
        auto & entry = result.entries.emplace_back();
        entry.id = id;
        entry.author = author;
        entry.date = date;
        entry.subject = subject;
        while( !parents.empty() )
        {
            auto const parent = take( parents, " " );
            if( !full_object_id( parent ) ) return { {}, "Invalid parent ID." };
            entry.parents.emplace_back( parent );
        }
        read_refs( entry, refs );
    }
    result.has_more = !remaining.empty();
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
