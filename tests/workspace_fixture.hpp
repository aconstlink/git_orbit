#pragma once

#include <orbit/core/git.h>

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

void_t environment( char_cptr_t const name, char_cptr_t const value )
{
#if defined( _WIN32 )
    auto const result = _putenv_s( name, value );
#else
    auto const result = *value ? setenv( name, value, 1 ) : unsetenv( name );
#endif
    check( result == 0, "Cannot isolate Git environment" );
}

void_t isolate_git()
{
    for( auto const key : { "GIT_DIR", "GIT_COMMON_DIR", "GIT_WORK_TREE", "GIT_INDEX_FILE",
             "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES", "GIT_CONFIG",
             "GIT_CONFIG_PARAMETERS", "GIT_CONFIG_COUNT", "GIT_NAMESPACE" } )
        environment( key, "" );
    environment( "GIT_ALLOW_PROTOCOL", "file" );
    environment( "GIT_CONFIG_NOSYSTEM", "1" );
#if defined( _WIN32 )
    environment( "GIT_CONFIG_GLOBAL", "NUL" );
#else
    environment( "GIT_CONFIG_GLOBAL", "/dev/null" );
#endif
}

motor::string_t git( orbit::core::path_in_t root, motor::vector< motor::string_t > const & args )
{
    auto result = orbit::core::run_git( root, args );
    check( result.exit_code == 0, result.error.c_str() );
    while( result.output.ends_with( '\n' ) || result.output.ends_with( '\r' ) )
        result.output.pop_back();
    return result.output;
}

void_t commit( orbit::core::path_in_t root, motor::string_in_t subject )
{
    git( root, { "-c", "user.name=gitOrbit Test", "-c", "user.email=fixture@example.invalid",
                   "commit", "--quiet", "-m", subject } );
}

int_t run_fixture( void_t ( * const test )( orbit::core::path_in_t ) )
{
    auto const stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto const root =
        motor::filesystem::temp_directory_path() / ( "orbit ws " + motor::to_string( stamp ) );
    if( !motor::filesystem::create_directory( root ) ) return 1;

    int_t status = 0;
    try
    {
        isolate_git();
        test( root );
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    motor::filesystem::remove_all( root );
    return status;
}

} // namespace
