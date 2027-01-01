#include <github_session.h>
#include <github_credentials.h>
#include <github_http.h>

#include <cstdlib>
#include <utility>

namespace
{
using namespace motor::core::types;

template < typename T >
bool_t ready( std::future< T > const & task )
{
    return task.valid() && task.wait_for( std::chrono::seconds( 0 ) ) == std::future_status::ready;
}

motor::string_t client_id()
{
    std::string_view id;
#ifdef GIT_ORBIT_GITHUB_CLIENT_ID
    id = GIT_ORBIT_GITHUB_CLIENT_ID;
#endif
    // GitOrbitClient's public identifier is shared by desktop and release builds.
    if( id.empty() ) id = "Iv23lipJvWDgHGWbXdYA";
#ifdef _WIN32
    char_t value[ 257 ]{};
    std::size_t length = 0;
    if( getenv_s( &length, value, sizeof( value ), "GIT_ORBIT_GITHUB_CLIENT_ID" ) != 0 ) return {};
    if( length > 1 ) id = value;
#else
    if( auto const value = std::getenv( "GIT_ORBIT_GITHUB_CLIENT_ID" ); value && *value )
        id = value;
#endif
    constexpr std::string_view allowed =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.";
    if( id.size() > 256 || id.find_first_not_of( allowed ) != id.npos ) return {};
    return motor::string_t( id );
}
} // namespace

orbit::github_session::~github_session()
{
    cancel();
}

// Start lazily. Opening a local checkout never needs the vault or the network.
void_t orbit::github_session::restore()
{
    if( initialized_ ) return;
    initialized_ = true;
    client_id_ = client_id();
    if( !configured() ) return;
#ifdef _WIN32
    auto saved = std::make_shared< orbit::core::github_authorization_t >();
    auto const result =
        orbit::github_credentials::read( client_id_, saved->token, saved->refresh_token );
    if( result == orbit::github_credentials::result::missing ) return;
    if( result != orbit::github_credentials::result::success || !orbit::github_client( saved ) )
    {
        warning_ = "Could not read the saved gitOrbit sign-in from Windows Credential Manager.";
        needs_cleanup_ = true;
        return;
    }
    secret_ = std::move( saved );
    remember_ = true;
    refresh();
#endif
}

void_t orbit::github_session::sign_in( bool_t const remember )
{
    if( !configured() || busy() || connected() ) return;
    remember_ = remember;
    renewed_ = false;
    cancel_ = std::stop_source{};
    std::promise< orbit::core::github_challenge_t > code;
    challenge_ = code.get_future();
    authorization_ = std::async( std::launch::async,
        [ id = client_id_, stop = cancel_.get_token(), code = std::move( code ) ]() mutable
    {
        return orbit::core::authorize_github( id, orbit::github_http::post,
            [ &code ]( orbit::core::github_challenge_t value )
        { code.set_value( std::move( value ) ); }, stop );
    } );
}

std::optional< orbit::core::github_challenge_t > orbit::github_session::take_challenge()
{
    if( !ready( challenge_ ) || ready( authorization_ ) ) return {};
    try
    {
        return challenge_.get();
    } catch( std::future_error const & )
    {
        // The first request failed before GitHub issued a code.
        return {};
    }
}

void_t orbit::github_session::cancel()
{
    cancel_.request_stop();
    challenge_ = {};
}

void_t orbit::github_session::forget()
{
#ifdef _WIN32
    needs_cleanup_ = orbit::github_credentials::erase( client_id_ ) ==
                     orbit::github_credentials::result::unavailable;
    if( needs_cleanup_ )
        warning_ = "Could not delete the saved gitOrbit sign-in. Retry or remove it in Windows "
                   "Credential Manager.";
#endif
}

void_t orbit::github_session::sign_out()
{
    cancel();
    secret_.reset();
    warning_.clear();
    if( configured() ) forget();
    remember_ = false;
}

void_t orbit::github_session::read_catalog()
{
    reading_ = std::async( std::launch::async,
        [ get = orbit::github_client( secret_ ), stop = cancel_.get_token() ]()
    { return orbit::core::read_github( get, stop ); } );
}

void_t orbit::github_session::refresh()
{
    if( !connected() || busy() ) return;
    renewed_ = false;
    cancel_ = std::stop_source{};
    read_catalog();
}

std::optional< orbit::core::github_catalog_t > orbit::github_session::poll()
{
    if( ready( authorization_ ) )
    {
        challenge_ = {};
        auto auth = authorization_.get();
        if( cancel_.stop_requested() ) return {};
        if( auth.token.empty() )
        {
            if( auth.revoked ) sign_out();
            return orbit::core::github_catalog_t{ {}, {}, std::move( auth.error ),
                auth.revoked ? orbit::core::github_failure::authentication
                             : orbit::core::github_failure::service };
        }

        secret_ = std::make_shared< orbit::core::github_authorization_t >( std::move( auth ) );
#ifdef _WIN32
        if( remember_ )
        {
            warning_.clear();
            needs_cleanup_ = false;
            if( orbit::github_credentials::save( client_id_, secret_->token,
                    secret_->refresh_token ) != orbit::github_credentials::result::success )
            {
                remember_ = false;
                warning_ =
                    "Windows could not save this sign-in. It will last for this session only.";
                if( renewed_ ) forget();
            }
        }
#endif
        read_catalog();
    }
    if( !ready( reading_ ) ) return {};

    auto result = reading_.get();
    if( cancel_.stop_requested() ) return {};
    if( result.failure == orbit::core::github_failure::authentication )
    {
        // GitHub rotates the pair on refresh. Retry exactly once per catalog load.
        if( !renewed_ && !secret_->refresh_token.empty() )
        {
            renewed_ = true;
            authorization_ = std::async( std::launch::async,
                [ id = client_id_, current = secret_, stop = cancel_.get_token() ]()
            {
                return orbit::core::refresh_github(
                    id, current->refresh_token, orbit::github_http::post, stop );
            } );
            return {};
        }
        sign_out();
    }
    return result;
}
