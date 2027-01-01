#include <github_credentials.h>
#include <github_http.h>
#include <github_session.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const ok, char_cptr_t const description )
{
    if( ok ) return;
    std::cerr << description << '\n';
    std::exit( 1 );
}

constexpr std::string_view id = "Iv1.orbit-test";
motor::string_t saved, renewal;
uint_t writes = 0;
bool_t writable = true;
std::atomic_bool offline, expired, revoked;
std::atomic_uint refreshes;

std::optional< orbit::core::github_catalog_t > finish( orbit::github_session_t & session )
{
    auto const end = std::chrono::steady_clock::now() + std::chrono::seconds( 5 );
    while( session.busy() )
    {
        if( auto result = session.poll() ) return result;
        check( std::chrono::steady_clock::now() < end, "Session timed out" );
        std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
    }
    return {};
}

void_t expect_account( orbit::github_session_t & session )
{
    auto const result = finish( session );
    check( result && result->login == "Example" && result->repositories.size() == 1 &&
               session.connected(),
        "Load the authorized account and its repositories" );
}
} // namespace

// Link the production session against isolated substitutes for HTTP and WinCred.
orbit::core::github_response_t orbit::github_http::post(
    std::string_view const path, std::string_view const form, std::stop_token const & )
{
    check( orbit::github_http::valid_login_post( path, form ), "Use only device endpoints" );
    if( path == "/login/device/code" )
        return { 200,
            R"({"verification_uri":"https://github.com/login/device","device_code":"test-device","user_code":"ABCD-1234","interval":1,"expires_in":60})" };
    if( form.find( "grant_type=refresh_token" ) != form.npos )
    {
        ++refreshes;
        if( revoked ) return { 400, R"({"error":"bad_refresh_token"})" };
        check( form.ends_with( "refresh_token=renewal-one" ), "Renew with the saved grant" );
        return { 200,
            R"({"token_type":"bearer","access_token":"access-two","refresh_token":"renewal-two"})" };
    }
    return { 200,
        R"({"token_type":"bearer","access_token":"access-one","refresh_token":"renewal-one"})" };
}

orbit::core::github_response_t orbit::github_http::get(
    std::string_view const path, motor::string_in_t token, std::stop_token const & )
{
    if( offline ) return {};
    if( expired && token != "access-two" ) return { 401 };
    if( path == "/user" ) return { 200, R"({"login":"Example"})" };
    return { 200, R"([{"full_name":"Example/Project","private":true}])" };
}

orbit::github_credentials::result orbit::github_credentials::read(
    std::string_view const client_id, motor::string_out_t token, motor::string_out_t refresh_token )
{
    if( client_id == "Iv23lipJvWDgHGWbXdYA" ) return orbit::github_credentials::result::missing;
    check( client_id == id, "Read only the configured application credential" );
    if( saved.empty() ) return orbit::github_credentials::result::missing;
    token = saved;
    refresh_token = renewal;
    return orbit::github_credentials::result::success;
}

orbit::github_credentials::result orbit::github_credentials::save( std::string_view const client_id,
    std::string_view const token, std::string_view const refresh_token )
{
    check( client_id == id, "Write only the configured application credential" );
    if( !writable ) return orbit::github_credentials::result::unavailable;
    ++writes;
    saved = token;
    renewal = refresh_token;
    return orbit::github_credentials::result::success;
}

orbit::github_credentials::result orbit::github_credentials::erase(
    std::string_view const client_id )
{
    check( client_id == id, "Delete only the configured application credential" );
    if( !writable ) return orbit::github_credentials::result::unavailable;
    saved.clear();
    renewal.clear();
    return orbit::github_credentials::result::success;
}

int_t main()
{
#ifdef _WIN32
    _putenv_s( "GIT_ORBIT_GITHUB_CLIENT_ID", "" );
#else
    unsetenv( "GIT_ORBIT_GITHUB_CLIENT_ID" );
#endif
    {
        orbit::github_session_t session;
        session.restore();
        check( session.configured() && !session.busy(),
            "GitOrbitClient works without a local override" );
    }
#ifdef _WIN32
    _putenv_s( "GIT_ORBIT_GITHUB_CLIENT_ID", "bad&id" );
#else
    setenv( "GIT_ORBIT_GITHUB_CLIENT_ID", "bad&id", 1 );
#endif
    {
        orbit::github_session_t session;
        session.restore();
        session.sign_in( false );
        check( !session.configured() && !session.busy(), "Invalid configuration stays offline" );
    }
#ifdef _WIN32
    _putenv_s( "GIT_ORBIT_GITHUB_CLIENT_ID", id.data() );
#else
    setenv( "GIT_ORBIT_GITHUB_CLIENT_ID", id.data(), 1 );
#endif
    {
        orbit::github_session_t session;
        session.restore();
        session.sign_in( true );
        auto const end = std::chrono::steady_clock::now() + std::chrono::seconds( 3 );
        while( !session.take_challenge() )
        {
            check( std::chrono::steady_clock::now() < end, "Receive a device code" );
            std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
        }
        check( !session.take_challenge(), "Request a single browser launch" );
        session.cancel();
        check( session.stopping(), "Keep a cancelled request separate from a new sign-in" );
        check(
            !finish( session ) && !session.connected() && writes == 0, "Cancel before approval" );
        session.sign_in( false );
        expect_account( session );
        check( saved.empty() && writes == 0, "An in-memory session never writes a credential" );
    }
    {
        orbit::github_session_t session;
        session.restore();
        check( !session.connected(), "Session-only login ends at exit" );
        session.sign_in( true );
        expect_account( session );
    }
#ifdef _WIN32
    check( saved == "access-one" && renewal == "renewal-one" && writes == 1,
        "Remember both parts of the authorization" );
    {
        orbit::github_session_t session;
        offline = true;
        session.restore();
        auto const failed = finish( session );
        check( failed && failed->failure == orbit::core::github_failure::offline &&
                   session.connected() && !saved.empty(),
            "Offline use preserves the saved authorization" );
        offline = false;
        expired = true;
        session.refresh();
        expect_account( session );
        check( saved == "access-two" && renewal == "renewal-two" && refreshes == 1,
            "Rotate the remembered pair and retry the catalog" );
    }
    {
        orbit::github_session_t session;
        session.restore();
        expect_account( session );
        session.refresh();
        session.sign_out();
        check( !finish( session ) && !session.connected() && saved.empty() && renewal.empty(),
            "Signing out during a read discards its result and the saved grant" );
    }
    {
        orbit::github_session_t session;
        session.restore();
        check( !session.connected(), "A signed out account cannot be restored" );
        expired = false;
        session.sign_in( true );
        expect_account( session );
        expired = true;
        revoked = true;
        session.refresh();
        auto const failed = finish( session );
        check( failed && failed->failure == orbit::core::github_failure::authentication &&
                   !session.connected() && saved.empty(),
            "Discard a revoked authorization" );

        expired = false;
        writable = false;
        session.sign_in( true );
        expect_account( session );
        check( !session.remembered() && !session.warning().empty(), "Report failed persistence" );
        session.sign_out();
        check( session.needs_cleanup() && !session.connected(), "Report a failed deletion" );
        writable = true;
        session.sign_out();
        check( !session.needs_cleanup(), "Retry deleting the credential" );
    }
#else
    check( saved.empty() && writes == 0, "Other platforms keep only the in-memory session" );
#endif
    return 0;
}
