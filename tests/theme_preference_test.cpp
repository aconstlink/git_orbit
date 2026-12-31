#include <theme_preference.h>

#include <orbit/core/typedefs.h>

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

void_t set_config_home( orbit::core::path_in_t path )
{
#if defined( _WIN32 )
    check( _wputenv_s( L"LOCALAPPDATA", path.c_str() ) == 0, "Cannot isolate LOCALAPPDATA" );
#else
    check( setenv( "XDG_CONFIG_HOME", path.c_str(), 1 ) == 0, "Cannot isolate XDG_CONFIG_HOME" );
#endif
}

void_t exercise( orbit::core::path_in_t root )
{
    auto const config = root / u8"local \u00fc";
    auto const file = config / "gitOrbit" / "theme.txt";
    auto const typography = config / "gitOrbit" / "typography.txt";
    auto const navigation = config / "gitOrbit" / "navigation.txt";
#if !defined( _WIN32 )
    check( setenv( "HOME", root.c_str(), 1 ) == 0, "Cannot isolate HOME" );
#endif
    set_config_home( config );
    check( orbit::load_theme_preference() == orbit::theme_mode::dark &&
               orbit::load_typography_preference() == orbit::typography_mode::modern &&
               !orbit::load_navigation_collapsed() && !motor::filesystem::exists( config ),
        "Loading missing settings must be read-only" );

    check( orbit::save_theme_preference( orbit::theme_mode::light ) &&
               motor::filesystem::is_regular_file( file ) &&
               orbit::load_theme_preference() == orbit::theme_mode::light,
        "Light theme round trip" );
    check( orbit::load_typography_preference() == orbit::typography_mode::modern &&
               !motor::filesystem::exists( typography ),
        "Existing color settings do not require a typography file" );
    check( orbit::save_typography_preference( orbit::typography_mode::classic ) &&
               motor::filesystem::is_regular_file( typography ) &&
               orbit::load_typography_preference() == orbit::typography_mode::classic &&
               orbit::load_theme_preference() == orbit::theme_mode::light,
        "Classic typography preserves the light theme" );
    check( orbit::save_navigation_collapsed( true ) && orbit::load_navigation_collapsed() &&
               orbit::load_theme_preference() == orbit::theme_mode::light &&
               orbit::load_typography_preference() == orbit::typography_mode::classic,
        "Collapsing navigation preserves color and typography" );
    check( orbit::save_theme_preference( orbit::theme_mode::dark ) &&
               orbit::load_theme_preference() == orbit::theme_mode::dark &&
               orbit::load_typography_preference() == orbit::typography_mode::classic,
        "Switch back to dark without changing typography" );
    check( orbit::save_typography_preference( orbit::typography_mode::modern ) &&
               orbit::load_typography_preference() == orbit::typography_mode::modern,
        "Switch back to modern typography" );
    check( orbit::load_navigation_collapsed(), "Appearance changes preserve navigation" );
    check( orbit::save_navigation_collapsed( false ) && !orbit::load_navigation_collapsed(),
        "Expand the navigation again" );
    std::ofstream( navigation, std::ios::binary ) << "collapsed\r\n";
    check( orbit::load_navigation_collapsed(), "Collapsed navigation with Windows line ending" );
    std::ofstream( navigation, std::ios::binary ) << "collapsed\nextra";
    check( !orbit::load_navigation_collapsed(), "Malformed navigation defaults to expanded" );

    std::ofstream( typography, std::ios::binary ) << "classic\r\n";
    check( orbit::load_typography_preference() == orbit::typography_mode::classic,
        "Classic typography with Windows line ending" );
    std::ofstream( typography, std::ios::binary ) << "classic\nextra";
    check( orbit::load_typography_preference() == orbit::typography_mode::modern,
        "Malformed typography falls back to modern" );

    std::ofstream( file, std::ios::binary ) << "light\r\n";
    check( orbit::load_theme_preference() == orbit::theme_mode::light, "Windows line ending" );
    std::ofstream( file, std::ios::binary ) << "light\nunknown\n";
    check( orbit::load_theme_preference() == orbit::theme_mode::dark, "Malformed preference" );

    set_config_home( file );
    check( !orbit::save_theme_preference( orbit::theme_mode::light ) &&
               orbit::load_theme_preference() == orbit::theme_mode::dark,
        "Unusable config directory" );
    check( !orbit::save_typography_preference( orbit::typography_mode::classic ) &&
               orbit::load_typography_preference() == orbit::typography_mode::modern,
        "Unusable typography directory" );
    check( !orbit::save_navigation_collapsed( true ) && !orbit::load_navigation_collapsed(),
        "Unusable navigation directory" );

    set_config_home( "relative" );
#if !defined( _WIN32 )
    check( orbit::save_theme_preference( orbit::theme_mode::light ) &&
               motor::filesystem::is_regular_file( root / ".config/gitOrbit/theme.txt" ),
        "Fall back to HOME for relative XDG_CONFIG_HOME" );
    check( unsetenv( "HOME" ) == 0, "Cannot clear HOME" );
#endif
    check( !orbit::save_theme_preference( orbit::theme_mode::light ) &&
               orbit::load_theme_preference() == orbit::theme_mode::dark,
        "Never use a relative preference directory" );
}
} // namespace

int_t main()
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root = motor::filesystem::temp_directory_path() /
                      ( "git-orbit-theme-" + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    auto const previous = motor::filesystem::current_path();
    int_t status = 0;
    try
    {
        motor::filesystem::current_path( root );
        exercise( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    motor::filesystem::current_path( previous );
    motor::filesystem::remove_all( root );
    return status;
}
