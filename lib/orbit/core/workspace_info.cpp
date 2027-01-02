#include <orbit/core/workspace_info.h>
#include <orbit/core/git.h>

#include <motor/std/map>

#include <initializer_list>
#include <string_view>
#include <utility>

namespace
{
using namespace motor::core::types;

struct checkout
{
    orbit::core::path_in_t root;
    std::stop_token const & stop;

    orbit::core::git_result_t run( std::initializer_list< motor::string_t > const args ) const
    {
        motor::vector< motor::string_t > command{
            "--no-optional-locks", "--git-dir=.git", "-c", "core.fsmonitor=false" };
        command.insert( command.end(), args.begin(), args.end() );
        return orbit::core::run_git( root, command, stop );
    }

    // An empty module folder would otherwise resolve to the enclosing repository.
    // Also reject gitfiles belonging to another checkout and bare repositories.
    motor::string_t describe( motor::string_ref_t branch, motor::string_ref_t head,
        bool_ref_t shared, bool_ptr_t const dirty = nullptr ) const
    {
        std::error_code ec;
        auto const marker = motor::filesystem::symlink_status( root / ".git", ec );
        if( !motor::filesystem::is_regular_file( marker ) &&
            !motor::filesystem::is_directory( marker ) )
            return dirty ? "Submodule is not initialized." : "Choose the root of a Git checkout.";

        auto const location = run( { "rev-parse", "--is-inside-work-tree", "--show-prefix" } );
        if( location.exit_code != 0 || location.output != "true\n\n" )
            return "Cannot verify the Git checkout root.";
        auto const trees = run( { "worktree", "list", "--porcelain", "-z" } );
        if( trees.exit_code != 0 ) return "Cannot inspect shared worktrees.";
        shared = trees.output.find( "\0\0worktree ", 0, 11 ) != trees.output.npos;

        // A broken child must not prevent the parent from listing all gitlinks.
        auto const status = run( { "status", "--porcelain=v2", "--branch", "-z",
            "--no-ahead-behind", dirty ? "--ignore-submodules=none" : "--ignore-submodules=all",
            dirty ? "--untracked-files=normal" : "--untracked-files=no" } );
        if( status.exit_code != 0 ) return "Cannot read Git status. Check the index and HEAD.";
        std::string_view records = status.output;
        while( records.starts_with( "# " ) )
        {
            auto const end = records.find( '\0' );
            if( end == records.npos ) return "Incomplete Git status.";
            auto const field = records.substr( 0, end );
            records.remove_prefix( end + 1 );
            constexpr std::string_view name = "# branch.head ";
            constexpr std::string_view oid = "# branch.oid ";
            if( field.starts_with( name ) ) branch = field.substr( name.size() );
            if( field.starts_with( oid ) ) head = field.substr( oid.size() );
        }
        if( head.empty() || branch.empty() ) return "Git did not identify HEAD.";
        if( branch == "(detached)" ) branch.clear();
        if( head == "(initial)" ) head.clear();
        if( dirty ) *dirty = !records.empty();
        return {};
    }

    bool_t has_object( motor::string_in_t oid ) const
    {
        // Enumerate a full object ID in the local database. cat-file -e could
        // implicitly fetch a missing commit in a partial clone.
        auto const match = run( { "rev-parse", "--disambiguate=" + oid } );
        return match.exit_code == 0 && match.output == oid + "\n";
    }
};

using links_t = motor::map< motor::string_t, orbit::core::module_info_t >;

// Both ls-tree and ls-files put a tab before the raw, NUL-terminated path.
// Take the union so an addition, staged removal or conflict remains visible.
bool_t collect_links( links_t & links, orbit::core::git_result_in_t listing, bool_t const index )
{
    if( listing.exit_code != 0 ) return false;
    std::string_view rows = listing.output;
    while( !rows.empty() )
    {
        auto const end = rows.find( '\0' );
        if( end == rows.npos ) return false;
        auto const row = rows.substr( 0, end );
        rows.remove_prefix( end + 1 );
        if( !row.starts_with( "160000 " ) ) continue;
        auto const tab = row.find( '\t' );
        if( tab == row.npos || tab + 1 == row.size() ) return false;
        auto const metadata = row.substr( 7, tab - 7 );
        auto const split = metadata.find( ' ' );
        if( split == metadata.npos ) return false;
        auto & module = links[ motor::string_t( row.substr( tab + 1 ) ) ];
        if( !index )
            module.recorded = metadata.substr( split + 1 );
        else if( metadata.substr( split + 1 ) == "0" )
            module.staged = metadata.substr( 0, split );
        else
            module.error = "Resolve the submodule conflict in the parent index.";
    }
    return true;
}

void_t inspect_module( checkout const & parent, orbit::core::module_info_ref_t module )
{
    auto path = parent.root;
    std::error_code ec;
    // A symlink in any component could redirect inspection outside this workspace.
    std::string_view name = module.path;
    while( !name.empty() )
    {
        auto const slash = name.find( '/' );
        auto const part = name.substr( 0, slash );
        if( part.empty() || part == "." || part == ".." || part == ".git"
#if defined( _WIN32 )
            || part.find_first_of( "\\:" ) != part.npos
#endif
        )
        {
            module.error = "Invalid submodule path.";
            return;
        }
        path /= std::u8string( part.begin(), part.end() );
        if( !motor::filesystem::is_directory( motor::filesystem::symlink_status( path, ec ) ) )
        {
            if( module.error.empty() && !module.staged.empty() )
                module.error = "Submodule checkout is missing or inaccessible.";
            return;
        }
        if( slash == name.npos ) break;
        name.remove_prefix( slash + 1 );
    }

    checkout const repo{ path, parent.stop };
    auto error = repo.describe( module.branch, module.actual, module.shared, &module.dirty );
    if( !module.error.empty() ) return;
    if( !error.empty() )
        module.error = std::move( error );
    else if( module.actual.empty() )
        module.error = "Submodule has no checked-out commit.";
    else if( !module.staged.empty() && module.staged != module.actual &&
             !repo.has_object( module.staged ) )
        module.error = "Staged submodule commit is missing locally.";
    else if( !module.recorded.empty() && module.recorded != module.actual &&
             module.recorded != module.staged && !repo.has_object( module.recorded ) )
        module.error = "Recorded submodule commit is missing locally.";
}
} // namespace

orbit::core::workspace_info_t orbit::core::inspect_workspace(
    orbit::core::path_in_t root, std::stop_token const & stop )
{
    orbit::core::workspace_info_t result;
    std::error_code ec;
    result.root = motor::filesystem::absolute( root, ec ).lexically_normal();
    if( ec || root.empty() )
    {
        result.error = "Cannot resolve workspace path.";
        return result;
    }
    if( !result.root.has_filename() && result.root != result.root.root_path() )
        result.root = result.root.parent_path();

    checkout const parent{ result.root, stop };
    result.error = parent.describe( result.branch, result.head, result.shared );
    if( !result.error.empty() ) return result;

    links_t links;
    if( ( !result.head.empty() &&
            !collect_links( links, parent.run( { "ls-tree", "-rz", result.head } ), false ) ) ||
        !collect_links( links, parent.run( { "ls-files", "--stage", "-z" } ), true ) )
    {
        result.error = "Cannot read the workspace tree and index.";
        return result;
    }
    for( auto & [ name, module ] : links )
    {
        if( stop.stop_requested() )
        {
            result.error = "Workspace inspection cancelled.";
            break;
        }
        module.path = name;
        inspect_module( parent, module );
        result.modules.push_back( std::move( module ) );
    }
    return result;
}
