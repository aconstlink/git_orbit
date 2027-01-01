#include <github_http.h>

#include <windows.h>
#include <winhttp.h>

#include <array>
#include <chrono>
#include <memory>
#include <string>

namespace
{
using namespace motor::core::types;

struct close_internet
{
    void_t operator()( HINTERNET const handle ) const noexcept
    {
        WinHttpCloseHandle( handle );
    }
};
using internet_handle_t = std::unique_ptr< void_t, close_internet >;

motor::string_t response_header( HINTERNET const request, LPCWSTR const name )
{
    DWORD bytes = 0;
    WinHttpQueryHeaders( request, WINHTTP_QUERY_CUSTOM, name, nullptr, &bytes, nullptr );
    if( bytes == 0 || bytes > 65536 ) return {};

    std::wstring value( bytes / sizeof( wchar_t ), L'\0' );
    if( !WinHttpQueryHeaders( request, WINHTTP_QUERY_CUSTOM, name, value.data(), &bytes, nullptr ) )
        return {};

    // The pagination and rate-limit fields contain ASCII only.
    motor::string_t result;
    result.reserve( bytes / sizeof( wchar_t ) );
    for( auto const c : std::wstring_view( value.data(), bytes / sizeof( wchar_t ) ) )
    {
        if( c > 127 ) return {};
        result.push_back( char_t( c ) );
    }
    return result;
}

orbit::core::github_response_t send_request( std::string_view const path,
    motor::string_t const * const token, std::string_view const form, std::stop_token const & stop )
{
    if( stop.stop_requested() || !path.starts_with( '/' ) ) return {};
    bool_t const login = token == nullptr;

    internet_handle_t const session( WinHttpOpen( L"gitOrbit", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 ) );
    if( !session || !WinHttpSetTimeouts( session.get(), 5000, 5000, 10000, 10000 ) ) return {};

    internet_handle_t const connection( WinHttpConnect( session.get(),
        login ? L"github.com" : L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0 ) );
    if( !connection || stop.stop_requested() ) return {};

    std::wstring const target( path.begin(), path.end() );
    internet_handle_t const request(
        WinHttpOpenRequest( connection.get(), login ? L"POST" : L"GET", target.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE ) );
    if( !request ) return {};

    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
    if( !WinHttpSetOption(
            request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof( disabled ) ) )
        return {};

    std::wstring headers;
    if( login )
    {
        headers = L"Accept: application/json\r\n"
                  L"Content-Type: application/x-www-form-urlencoded\r\n";
    }
    else
    {
        headers = L"Accept: application/vnd.github+json\r\n"
                  L"X-GitHub-Api-Version: 2026-03-10\r\n"
                  L"Authorization: Bearer ";
        headers.reserve( headers.size() + token->size() + 2 );
        for( auto const c : *token ) headers.push_back( wchar_t( c ) );
        headers += L"\r\n";
    }

    // WinHTTP takes a non-const input buffer for the duration of this synchronous request.
    auto const sent = WinHttpSendRequest( request.get(), headers.c_str(), DWORD( headers.size() ),
        const_cast< char_ptr_t >( form.data() ), DWORD( form.size() ), DWORD( form.size() ), 0 );
    SecureZeroMemory( headers.data(), headers.size() * sizeof( wchar_t ) );
    if( !sent || stop.stop_requested() || !WinHttpReceiveResponse( request.get(), nullptr ) )
        return {};

    DWORD status = 0;
    DWORD size = sizeof( status );
    if( !WinHttpQueryHeaders( request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            nullptr, &status, &size, nullptr ) )
        return {};

    orbit::core::github_response_t result;
    result.status = status;
    result.link = response_header( request.get(), L"Link" );
    result.remaining = response_header( request.get(), L"X-RateLimit-Remaining" );
    result.retry_after = response_header( request.get(), L"Retry-After" );

    auto const limit = login ? orbit::github_http::login_limit : orbit::github_http::body_limit;
    if( login ) result.body.reserve( limit );
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds( 30 );
    std::array< char_t, 32768 > buffer;
    while( !stop.stop_requested() && std::chrono::steady_clock::now() < deadline )
    {
        DWORD count = 0;
        if( !WinHttpReadData( request.get(), buffer.data(), DWORD( buffer.size() ), &count ) )
            break;
        if( count == 0 ) return result;
        if( count > limit - result.body.size() ) break;
        result.body.append( buffer.data(), count );
        if( login ) SecureZeroMemory( buffer.data(), count );
    }
    if( login )
    {
        SecureZeroMemory( buffer.data(), buffer.size() );
        SecureZeroMemory( result.body.data(), result.body.size() );
    }
    return {};
}
} // namespace

orbit::core::github_response_t orbit::github_http::get(
    std::string_view const path, motor::string_in_t token, std::stop_token const & stop )
{
    return send_request( path, &token, {}, stop );
}

orbit::core::github_response_t orbit::github_http::post(
    std::string_view const path, std::string_view const form, std::stop_token const & stop )
{
    if( !orbit::github_http::valid_login_post( path, form ) ) return {};
    return send_request( path, nullptr, form, stop );
}
