#include "workspace_fixture.hpp"

#include <orbit/core/workspace_info.h>

#include <fstream>

namespace
{
using namespace motor::core::types;

void_t test_workspace_info( orbit::core::path_in_t root )
{
    auto const parent = root / "main checkout";
    auto const child = parent / "vendor libs" / "module";
    motor::filesystem::create_directories( child );
    git( parent, { "init", "--quiet", "--initial-branch=main", "--template=" } );
    check( !orbit::core::inspect_workspace( root ).error.empty() &&
               !orbit::core::inspect_workspace( child ).error.empty(),
        "Require an exact checkout root, never scan a parent or child" );
    auto const initial = orbit::core::inspect_workspace( parent );
    check( initial.error.empty() && initial.head.empty() && initial.branch == "main" &&
               !initial.shared && initial.modules.empty(),
        "Accept an empty, unborn checkout" );

    git( child, { "init", "--quiet", "--initial-branch=library", "--template=" } );
    std::ofstream( child / "code.txt" ) << "first\n";
    git( child, { "add", "code.txt" } );
    commit( child, "First module version" );
    auto const oid = git( child, { "rev-parse", "HEAD" } );
    git( parent, { "update-index", "--add", "--cacheinfo", "160000", oid, "vendor libs/module" } );
    git( parent, { "update-index", "--add", "--cacheinfo", "160000", oid, "removed" } );
    commit( parent, "Record two gitlinks" );

    git( parent, { "update-index", "--force-remove", "removed" } );
    git( parent, { "update-index", "--add", "--cacheinfo", "160000", oid, "inactive" } );
    motor::filesystem::create_directory( parent / "inactive" );
    motor::string_t const missing( oid.size(), 'a' );
    git( parent, { "update-index", "--cacheinfo", "160000", missing, "vendor libs/module" } );
    git( child, { "switch", "--quiet", "--detach" } );
    std::ofstream( child / "untracked.txt" ) << "local edit\n";
    auto const before = git( parent, { "ls-files", "--stage" } );
    auto const info = orbit::core::inspect_workspace( parent );
    check( info.error.empty() && info.modules.size() == 3, "Show all affected gitlinks" );
    auto const & inactive = info.modules[ 0 ];
    check( inactive.path == "inactive" && inactive.recorded.empty() && inactive.staged == oid &&
               inactive.actual.empty() && !inactive.error.empty(),
        "Report uninitialized checkouts without falling back to the parent" );
    auto const & removed = info.modules[ 1 ];
    check( removed.path == "removed" && removed.recorded == oid && removed.staged.empty() &&
               removed.actual.empty() && removed.error.empty(),
        "A staged removal retains the recorded commit" );
    auto const & module = info.modules[ 2 ];
    check( module.path == "vendor libs/module" && module.recorded == oid &&
               module.staged == missing && module.actual == oid && module.branch.empty() &&
               module.dirty && module.error.find( "missing" ) != module.error.npos,
        "Report a missing index commit and retain the dirty detached module state" );
    check( git( parent, { "ls-files", "--stage" } ) == before &&
               git( child, { "rev-parse", "HEAD" } ) == oid &&
               motor::filesystem::exists( child / "untracked.txt" ),
        "Inspection preserves both HEAD and index and leaves local files untouched" );

    std::stop_source cancelled;
    cancelled.request_stop();
    check( !orbit::core::inspect_workspace( parent, cancelled.get_token() ).error.empty(),
        "Cancelled inspection must not appear successful" );
}
} // namespace

int_t main()
{
    return run_fixture( test_workspace_info );
}
