#include <github_credentials.h>

#if defined( _WIN32 )
#include <windows.h>
#include <wincred.h>
#endif

#include <iostream>
#include <random>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const description )
{
    if( !passed ) throw std::runtime_error( description );
}

void_t exercise()
{
    std::random_device random;
    motor::string_t id = "test";
    for( uint_t i = 0; i < 4; ++i ) id += "-" + motor::to_string( random() );

    motor::string_t token = "previous";
    motor::string_t refresh = "previous";
    check( orbit::github_credentials::read( "", token, refresh ) ==
                   orbit::github_credentials::result::unavailable &&
               token.empty() && refresh.empty(),
        "An invalid target clears the outputs" );

#if defined( _WIN32 )
    check( orbit::github_credentials::read( id, token, refresh ) ==
               orbit::github_credentials::result::missing,
        "Expected an unused credential target" );
    check( orbit::github_credentials::save( id, "sample", {} ) ==
               orbit::github_credentials::result::success,
        "Save a non-expiring authorization" );
    try
    {
        check( orbit::github_credentials::read( id, token, refresh ) ==
                       orbit::github_credentials::result::success &&
                   token == "sample" && refresh.empty(),
            "Restore a non-expiring authorization" );
        check( orbit::github_credentials::save( id, "rotated", "renew" ) ==
                   orbit::github_credentials::result::success,
            "Replace a credential with a token pair" );
        check(
            orbit::github_credentials::save( id, "", "renew" ) ==
                    orbit::github_credentials::result::unavailable &&
                orbit::github_credentials::save( id, "oversize", motor::string_t( 4096, 'x' ) ) ==
                    orbit::github_credentials::result::unavailable,
            "Reject invalid credentials before writing" );
        check( orbit::github_credentials::read( id, token, refresh ) ==
                       orbit::github_credentials::result::success &&
                   token == "rotated" && refresh == "renew",
            "Restore both tokens from the same credential" );
        check( orbit::github_credentials::read( id + "-other", token, refresh ) ==
                       orbit::github_credentials::result::missing &&
                   token.empty() && refresh.empty(),
            "Credentials must be isolated by client ID" );
        check( orbit::github_credentials::erase( id ) == orbit::github_credentials::result::success,
            "Remove the test credential" );
    } catch( ... )
    {
        orbit::github_credentials::erase( id );
        throw;
    }
    check( orbit::github_credentials::read( id, token, refresh ) ==
                   orbit::github_credentials::result::missing &&
               orbit::github_credentials::erase( id ) == orbit::github_credentials::result::missing,
        "No credential should remain after sign-out" );
#else
    check( orbit::github_credentials::save( id, "sample", {} ) ==
                   orbit::github_credentials::result::unavailable &&
               orbit::github_credentials::read( id, token, refresh ) ==
                   orbit::github_credentials::result::unavailable &&
               orbit::github_credentials::erase( id ) ==
                   orbit::github_credentials::result::unavailable,
        "Session-only platforms must not persist credentials" );
#endif
}
} // namespace

int_t main()
{
#if defined( _WIN32 )
    DWORD persistence[ CRED_TYPE_MAXIMUM ]{};
    if( !CredGetSessionTypes( CRED_TYPE_MAXIMUM, persistence ) ||
        persistence[ CRED_TYPE_GENERIC ] < CRED_PERSIST_LOCAL_MACHINE )
    {
        std::cerr << "No persistent Windows credential store in this session\n";
        return 77;
    }
#endif
    try
    {
        exercise();
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
