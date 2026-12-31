#pragma once

#include <motor/base/types.hpp>
#include <motor/std/filesystem>
#include <motor/std/string>

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

namespace orbit::preferences
{
using namespace motor::core::types;

inline motor::filesystem::path file_path( char_cptr_t const name )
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
    return base / "gitOrbit" / name;
}

inline motor::sstring_t read( char_cptr_t const name, std::size_t const limit )
{
    auto const file = orbit::preferences::file_path( name );
    std::error_code ec;
    if( file.empty() ||
        !motor::filesystem::is_regular_file( motor::filesystem::symlink_status( file, ec ) ) )
        return {};

    auto const size = motor::filesystem::file_size( file, ec );
    if( ec || size > limit ) return {};
    motor::sstring_t data( std::size_t( size ), '\0' );
    std::ifstream input( file, std::ios::binary );
    if( !input.read( data.data(), std::streamsize( size ) ) ||
        input.peek() != std::ifstream::traits_type::eof() )
        return {};
    return data;
}

inline bool_t write( char_cptr_t const name, std::string_view const data )
{
    auto const file = orbit::preferences::file_path( name );
    if( file.empty() ) return false;

    std::error_code ec;
    motor::filesystem::create_directories( file.parent_path(), ec );
    if( ec ) return false;

    auto const status = motor::filesystem::symlink_status( file, ec );
    if( status.type() != motor::filesystem::file_type::not_found &&
        !motor::filesystem::is_regular_file( status ) )
        return false;

    // Keep the previous settings if writing or replacing the file fails.
    auto temporary = file;
    temporary +=
        ".tmp-" + std::to_string( std::chrono::steady_clock::now().time_since_epoch().count() );
    if( motor::filesystem::symlink_status( temporary, ec ).type() !=
        motor::filesystem::file_type::not_found )
        return false;

    std::ofstream output( temporary, std::ios::binary );
    if( !output ) return false;
    output << data;
    output.close();
    if( output.good() )
    {
        motor::filesystem::rename( temporary, file, ec );
        if( !ec ) return true;
    }
    motor::filesystem::remove( temporary, ec );
    return false;
}
} // namespace orbit::preferences
