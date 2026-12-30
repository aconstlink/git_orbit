#include <theme_preference.hpp>

#include <motor/std/filesystem>

#include <array>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

namespace
{
using namespace motor::core::types;

motor::filesystem::path preference_file()
{
    motor::filesystem::path base;
#if defined( _WIN32 )
    std::size_t size = 0;
    if( _wgetenv_s( &size, nullptr, 0, L"LOCALAPPDATA" ) != 0 || size == 0 ) return {};

    std::wstring directory( size, L'\0' );
    if( _wgetenv_s( &size, directory.data(), directory.size(), L"LOCALAPPDATA" ) != 0 ) return {};
    base = directory.c_str();
#else
    if( auto const config = std::getenv( "XDG_CONFIG_HOME" ) ) base = config;
    if( !base.is_absolute() )
    {
        auto const home = std::getenv( "HOME" );
        if( !home ) return {};
        base = motor::filesystem::path( home ) / ".config";
    }
#endif
    // A relative path could put user settings inside a checkout.
    if( !base.is_absolute() ) return {};
    return base / "gitOrbit" / "theme.txt";
}
} // namespace

orbit::theme_mode orbit::load_theme_preference()
{
    auto const file = preference_file();
    std::error_code ec;
    if( file.empty() ||
        !motor::filesystem::is_regular_file( motor::filesystem::symlink_status( file, ec ) ) )
        return orbit::theme_mode::dark;

    // Bound the read even when the file contains unrelated data.
    std::ifstream input( file, std::ios::binary );
    std::array< char_t, 8 > bytes{};
    input.read( bytes.data(), bytes.size() );
    std::string_view const value( bytes.data(), std::size_t( input.gcount() ) );
    if( input.eof() && ( value == "light" || value == "light\n" || value == "light\r\n" ) )
        return orbit::theme_mode::light;
    return orbit::theme_mode::dark;
}

bool_t orbit::save_theme_preference( orbit::theme_mode const mode )
{
    auto const file = preference_file();
    if( file.empty() ) return false;

    std::error_code ec;
    motor::filesystem::create_directories( file.parent_path(), ec );
    if( ec ) return false;

    auto const status = motor::filesystem::symlink_status( file, ec );
    if( status.type() != motor::filesystem::file_type::not_found &&
        !motor::filesystem::is_regular_file( status ) )
        return false;

    std::ofstream output( file, std::ios::binary );
    output << ( mode == orbit::theme_mode::light ? "light\n" : "dark\n" );
    output.close();
    return output.good();
}
