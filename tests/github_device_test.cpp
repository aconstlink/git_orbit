#include <orbit/core/github_device.h>

#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const message )
{
    if( !passed ) throw std::runtime_error( message );
}

orbit::core::github_response_t json( std::string_view const body, uint_t const status = 200 )
{
    return { status, motor::string_t( body ), {}, {}, {} };
}

orbit::core::github_response_t challenge( uint_t const expires = 30, uint_t const interval = 1 )
{
    return json( R"({"user_code":"ABCD-1234","device_code":"test_device",)"
                 R"("verification_uri":"https://github.com/login/device","expires_in":)" +
                 motor::to_string( expires ) + R"(,"interval":)" + motor::to_string( interval ) +
                 "}" );
}

orbit::core::github_response_t success()
{
    return json(
        R"({"access_token":"test_access","token_type":"bearer","scope":"","refresh_token":"test_rotated"})" );
}

void_t test_poll()
{
    uint_t requests = 0;
    uint_t shown = 0;
    auto last = std::chrono::steady_clock::now();
    auto const result = orbit::core::authorize_github( "Iv1.demo",
        [ & ]( std::string_view const path, std::string_view const form, std::stop_token const & )
    {
        if( ++requests == 1 )
        {
            check( path == "/login/device/code" && form == "client_id=Iv1.demo",
                "Request a device code with only the client ID" );
            return challenge();
        }
        check( shown == 1 && path == "/login/oauth/access_token" &&
                   form == "client_id=Iv1.demo&grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%"
                           "3Adevice_code&device_code=test_device",
            "Poll with the device code and no scope or secret" );
        auto const now = std::chrono::steady_clock::now();
        check( now - last >= std::chrono::seconds( requests == 4 ? 6 : 1 ),
            "Respect the polling interval and back off after slow_down" );
        last = now;
        if( requests == 2 ) return json( R"({"error":"authorization_pending"})", 400 );
        if( requests == 3 ) return json( R"({"error":"slow_down","interval":6})" );
        return success();
    }, [ & ]( orbit::core::github_challenge_in_t prompt )
    {
        check( prompt.user_code == "ABCD-1234" && prompt.expires > last,
            "Display the one-time user code" );
        ++shown;
    }, {} );
    check( requests == 4 && shown == 1 && result.token == "test_access" &&
               result.refresh_token == "test_rotated" && result.error.empty(),
        "Complete authorization" );
}

void_t test_failures()
{
    uint_t shown = 0;
    auto const show = [ & ]( orbit::core::github_challenge_in_t )
    {
        ++shown;
    };
    for( auto const & response :
        { orbit::core::github_response_t{}, json( "not JSON" ),
            json( R"({"error":"device_flow_disabled","error_description":"test_private"})", 400 ),
            json( R"({"error":"incorrect_client_credentials"})" ), challenge( 0 ),
            challenge( 10, 0 ),
            json(
                R"({"user_code":"ABCD-1234","device_code":"test_private&scope=repo","verification_uri":"https://github.com/login/device","expires_in":3})" ),
            json(
                R"({"user_code":"ABCD-1234","device_code":"test_private","verification_uri":"https://example.com","expires_in":3})" ) } )
    {
        auto const result = orbit::core::authorize_github( "demo",
            [ & ]( std::string_view, std::string_view, std::stop_token const & )
        { return response; }, show, {} );
        check( shown == 0 && result.token.empty() && !result.error.empty() &&
                   result.error.find( "test_private" ) == result.error.npos,
            "Do not forward invalid challenges or server errors" );
    }

    auto const unverified = orbit::core::authorize_github( "demo",
        []( std::string_view, std::string_view, std::stop_token const & )
    { return json( R"({"error":"unverified_user_email"})", 400 ); }, show, {} );
    check(
        unverified.error.find( "email" ) != motor::string_t::npos, "Explain email verification" );

    auto const failed = [ & ]( orbit::core::github_response_in_t response, uint_t const expires )
    {
        return orbit::core::authorize_github( "demo",
            [ & ]( std::string_view const path, std::string_view, std::stop_token const & )
        { return path == "/login/device/code" ? challenge( expires ) : response; }, show, {} );
    };
    check( failed( success(), 1 ).error.find( "expired" ) != motor::string_t::npos,
        "Stop at the local deadline" );
    check( failed( json( R"({"error":"expired_token"})" ), 30 ).error.find( "expired" ) !=
               motor::string_t::npos,
        "Report expired codes" );
    check( failed( json( R"({"error":"access_denied"})", 400 ), 30 ).error.find( "denied" ) !=
               motor::string_t::npos,
        "Report denied access" );
}

void_t test_cancel()
{
    std::stop_source source;
    std::promise< void_t > ready;
    uint_t requests = 0;
    auto worker = std::async( std::launch::async, [ & ]
    {
        return orbit::core::authorize_github( "demo",
            [ & ]( std::string_view, std::string_view, std::stop_token const & )
        {
            ++requests;
            return challenge( 30, 20 );
        }, [ & ]( orbit::core::github_challenge_in_t ) { ready.set_value(); }, source.get_token() );
    } );
    check( ready.get_future().wait_for( std::chrono::seconds( 5 ) ) == std::future_status::ready,
        "Show code" );
    std::this_thread::sleep_for( std::chrono::milliseconds( 30 ) );
    source.request_stop();
    check( worker.wait_for( std::chrono::seconds( 2 ) ) == std::future_status::ready,
        "Cancel immediately during the polling interval" );
    auto const result = worker.get();
    check( result.token.empty() && result.error.empty() && requests == 1,
        "Do not poll after cancellation" );
}

void_t test_refresh()
{
    auto const refresh = []( orbit::core::github_response_in_t response )
    {
        return orbit::core::refresh_github( "demo", "test_old",
            [ & ](
                std::string_view const path, std::string_view const form, std::stop_token const & )
        {
            check( path == "/login/oauth/access_token" &&
                       form == "client_id=demo&grant_type=refresh_token&refresh_token=test_old",
                "Refresh without a secret" );
            return response;
        },
            {} );
    };

    auto const updated = refresh( success() );
    check( updated.token == "test_access" && updated.refresh_token == "test_rotated" &&
               !updated.revoked,
        "Rotate both tokens" );
    auto const rejected =
        refresh( json( R"({"error":"bad_refresh_token","error_description":"test_old"})", 400 ) );
    check( rejected.revoked && rejected.token.empty() &&
               rejected.error.find( "test_old" ) == rejected.error.npos,
        "Require reauthorization after revocation" );
    for( auto const & response :
        { orbit::core::github_response_t{}, json( R"({"error":"bad_refresh_token"})", 503 ),
            json( R"({"access_token":"bad\nvalue","token_type":"bearer"})" ),
            json( R"({"access_token":"test_access","token_type":"bearer","scope":"repo"})" ) } )
    {
        auto const result = refresh( response );
        check( result.token.empty() && !result.revoked && !result.error.empty(),
            "Invalid responses and transient errors do not revoke the saved session" );
    }

    std::stop_source source;
    auto const cancelled = orbit::core::refresh_github( "demo", "test_old",
        [ & ]( std::string_view, std::string_view, std::stop_token const & )
    {
        source.request_stop();
        return success();
    }, source.get_token() );
    check( cancelled.token.empty() && cancelled.refresh_token.empty(),
        "Discard a late refresh after cancellation" );
}
} // namespace

int_t main()
{
    try
    {
        test_refresh();
        test_cancel();
        test_failures();
        test_poll();
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
