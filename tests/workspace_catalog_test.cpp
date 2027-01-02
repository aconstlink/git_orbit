#include <workspace_catalog.h>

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

void_t exercise( orbit::core::path_in_t root )
{
#if defined( _WIN32 )
    check( _wputenv_s( L"LOCALAPPDATA", root.c_str() ) == 0, "Isolate local settings" );
#else
    check( setenv( "XDG_CONFIG_HOME", root.c_str(), 1 ) == 0, "Isolate local settings" );
#endif
    orbit::named_workspace_t const a{ root / "project", root / u8"render \u00fc", "Rendering" };
    orbit::named_workspace_t const b{ a.project, root / "work" / "network", "Network" };
    motor::filesystem::create_directories( a.path );
    std::ofstream( a.path / "draft" ) << "unsaved";
    orbit::workspace_catalog_t first;
    orbit::workspace_catalog_t second;
    check( first.add( a ).empty() && first.add( b ).empty(), "Register named checkouts" );
    check( !second.add( b ).empty(), "A stale session cannot overwrite a newer list" );
    check( !first.add( { a.project, root / "another", a.name } ).empty() &&
               !first.add( { a.project, a.path, "another" } ).empty() &&
               !first.add( { a.project, a.project, "same" } ).empty() &&
               !first.add( { a.project, "relative", "bad" } ).empty() &&
               !first.add( { a.project, root / "other", "bad\tlabel" } ).empty(),
        "Reject ambiguous entries and delimiters" );
    orbit::workspace_catalog_t restored;
    check( restored.entries().size() == 2 && restored.find( a.path ) && restored.find( b.path ) &&
               restored.find( a.path )->name == a.name &&
               restored.find( b.path )->project == a.project,
        "Remember independent paths including offline and Unicode folders" );
    check( restored.forget( a.path ).empty() && motor::filesystem::exists( a.path / "draft" ) &&
               !motor::filesystem::exists( b.path ),
        "Only remove a preference" );
    orbit::workspace_catalog_t reopened;
    check( !reopened.find( a.path ) && reopened.find( b.path ) &&
               reopened.forget( b.path ).empty() && orbit::workspace_catalog_t{}.entries().empty(),
        "Forget the last workspace" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-catalog-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;
    int_t status = 0;
    try
    {
        exercise( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    motor::filesystem::remove_all( root );
    return status;
}
