#include <orbit/core/github_device.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <utility>

namespace
{
using namespace motor::core::types;

constexpr std::string_view token_path = "/login/oauth/access_token";
constexpr auto invalid = "GitHub returned an invalid sign-in response. Try again.";
constexpr auto expired = "The GitHub code expired. Sign in again to get a new code.";
constexpr auto unavailable = "Could not reach GitHub. Check your connection and try again.";

template < typename T >
void_t wipe( T & value )
{
    volatile char_t * const bytes = value.data();
    for( std::size_t i = 0; i < value.size(); ++i ) bytes[ i ] = 0;
}

struct request_form
{
    motor::string_t value = "client_id=";

    explicit request_form( std::string_view const client_id )
    {
        value.append( client_id );
    }
    ~request_form()
    {
        wipe( value );
    }
};

// Restrict form values to unreserved characters, matching the GitHub client ID and token formats.
bool_t valid_value( std::string_view const text, std::size_t const limit = 4096 )
{
    constexpr std::string_view allowed =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.";
    return !text.empty() && text.size() <= limit && text.find_first_not_of( allowed ) == text.npos;
}

bool_t valid_user_code( std::string_view const code )
{
    constexpr std::string_view allowed = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    return code.size() == 9 && code[ 4 ] == '-' &&
           code.substr( 0, 4 ).find_first_not_of( allowed ) == code.npos &&
           code.substr( 5 ).find_first_not_of( allowed ) == code.npos;
}

orbit::core::github_authorization_t failure(
    char_cptr_t const description, bool_t const revoked = false )
{
    orbit::core::github_authorization_t result;
    result.error = description;
    result.revoked = revoked;
    return result;
}

struct reply
{
    uint_t const status;
    nlohmann::json data;

    explicit reply( orbit::core::github_response_t raw )
        : status( raw.status ), data( nlohmann::json::parse( raw.body, nullptr, false ) )
    {
        wipe( raw.body );
    }

    ~reply()
    {
        for( auto const key : { "device_code", "access_token", "refresh_token" } )
        {
            auto const it = data.find( key );
            if( it != data.end() && it->is_string() )
                wipe( it->get_ref< nlohmann::json::string_t & >() );
        }
    }

    std::string_view field( char_cptr_t const name ) const
    {
        auto const it = data.find( name );
        if( it == data.end() || !it->is_string() ) return {};
        return it->get_ref< nlohmann::json::string_t const & >();
    }

    std::chrono::seconds duration( char_cptr_t const name, uint_t const fallback = 0 ) const
    {
        auto const it = data.find( name );
        if( it == data.end() ) return std::chrono::seconds( fallback );
        if( !it->is_number_unsigned() || *it > 86400 ) return {};
        return std::chrono::seconds( it->get< uint_t >() );
    }

    orbit::core::github_authorization_t problem() const
    {
        if( status == 0 || status >= 500 ) return failure( unavailable );
        auto const code = field( "error" );
        if( code == "access_denied" ) return failure( "Access was denied on GitHub." );
        if( code == "expired_token" || code == "incorrect_device_code" ||
            code == "bad_verification_code" )
            return failure( expired );
        if( code == "bad_refresh_token" )
            return failure( "Your GitHub session expired. Sign in again.", true );
        if( code == "unverified_user_email" )
            return failure( "Verify your primary email address on GitHub and sign in again." );
        if( code == "device_flow_disabled" )
            return failure( "Enable device flow in the GitHub App settings." );
        if( code == "incorrect_client_credentials" )
            return failure( "Check the GitHub App client ID." );
        if( status == 429 )
            return failure( "Too many GitHub requests. Wait before signing in again." );
        return failure( invalid );
    }

    orbit::core::github_authorization_t authorization() const
    {
        auto const token = field( "access_token" );
        auto const refresh = field( "refresh_token" );
        if( status != 200 || data.contains( "error" ) || field( "token_type" ) != "bearer" ||
            ( data.contains( "scope" ) && data.at( "scope" ) != "" ) || !valid_value( token ) ||
            ( data.contains( "refresh_token" ) && !valid_value( refresh ) ) )
            return problem();

        orbit::core::github_authorization_t result;
        result.token = token;
        result.refresh_token = refresh;
        return result;
    }
};
} // namespace

orbit::core::github_authorization & orbit::core::github_authorization::operator=(
    orbit::core::github_authorization && other ) noexcept
{
    if( this != &other )
    {
        wipe( token );
        wipe( refresh_token );
        token = std::move( other.token );
        refresh_token = std::move( other.refresh_token );
        error = std::move( other.error );
        revoked = other.revoked;
    }
    return *this;
}

orbit::core::github_authorization::~github_authorization()
{
    wipe( token );
    wipe( refresh_token );
}

orbit::core::github_authorization_t orbit::core::authorize_github( std::string_view const client_id,
    orbit::core::github_post_t const & post,
    std::function< void_t( orbit::core::github_challenge_t ) > const & show,
    std::stop_token const & stop )
try
{
    if( stop.stop_requested() ) return {};
    if( !valid_value( client_id, 256 ) || !post || !show )
        return failure( "Check the GitHub App configuration." );

    request_form form( client_id );
    auto const start = std::chrono::steady_clock::now();
    reply const initial( post( "/login/device/code", form.value, stop ) );
    if( stop.stop_requested() ) return {};
    auto const user_code = initial.field( "user_code" );
    auto const device = initial.field( "device_code" );
    auto const lifetime = initial.duration( "expires_in" );
    auto interval = initial.duration( "interval", 5 );
    if( initial.status != 200 || initial.data.contains( "error" ) ||
        initial.field( "verification_uri" ) != "https://github.com/login/device" ||
        !valid_user_code( user_code ) || !valid_value( device, 256 ) ||
        lifetime == std::chrono::seconds::zero() || interval == std::chrono::seconds::zero() )
        return initial.problem();

    auto const expires = start + lifetime;
    if( std::chrono::steady_clock::now() >= expires ) return failure( expired );
    show( { motor::string_t( user_code ), expires } );
    form.value += "&grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code&device_code=";
    form.value.append( device );

    std::mutex mutex;
    std::condition_variable_any wake;
    std::unique_lock lock( mutex );
    while( !stop.stop_requested() )
    {
        auto const next = std::chrono::steady_clock::now() + interval;
        wake.wait_until( lock, stop, std::min( next, expires ), [] { return false; } );
        if( stop.stop_requested() ) return {};
        if( std::chrono::steady_clock::now() >= expires ) return failure( expired );

        reply const answer( post( token_path, form.value, stop ) );
        if( stop.stop_requested() ) return {};
        if( answer.status != 200 && answer.status != 400 && answer.status != 429 )
            return answer.problem();
        auto const code = answer.field( "error" );
        if( code == "authorization_pending" ) continue;
        if( code != "slow_down" ) return answer.authorization();
        interval = std::max( interval + std::chrono::seconds( 5 ), answer.duration( "interval" ) );
    }
    return {};
} catch( std::exception const & )
{
    return failure( unavailable );
}

orbit::core::github_authorization_t orbit::core::refresh_github( std::string_view const client_id,
    std::string_view const refresh_token, orbit::core::github_post_t const & post,
    std::stop_token const & stop )
try
{
    if( stop.stop_requested() ) return {};
    if( !valid_value( client_id, 256 ) || !post )
        return failure( "Check the GitHub App configuration." );
    if( !valid_value( refresh_token ) )
        return failure( "Your GitHub session expired. Sign in again.", true );

    request_form form( client_id );
    form.value += "&grant_type=refresh_token&refresh_token=";
    form.value.append( refresh_token );
    reply const answer( post( token_path, form.value, stop ) );
    if( stop.stop_requested() ) return {};
    return answer.authorization();
} catch( std::exception const & )
{
    return failure( unavailable );
}
