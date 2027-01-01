#include <github_http.h>

#include <curl/curl.h>

#include <memory>
#include <string_view>

namespace
{
using namespace motor::core::types;

struct curl_runtime
{
    CURLcode const status = curl_global_init( CURL_GLOBAL_DEFAULT );

    ~curl_runtime()
    {
        if( status == CURLE_OK ) curl_global_cleanup();
    }
};

template < std::size_t Limit >
std::size_t read_body( char_ptr_t const data, std::size_t const size, std::size_t const count,
    void_ptr_t const context ) noexcept
{
    auto & body = static_cast< orbit::core::github_response_t * >( context )->body;
    auto const bytes = size * count;
    if( bytes > Limit - body.size() ) return 0;

    try
    {
        body.append( data, bytes );
        return bytes;
    } catch( ... )
    {
        return 0;
    }
}

std::size_t read_header( char_ptr_t const data, std::size_t const size, std::size_t const count,
    void_ptr_t const context ) noexcept
{
    auto & response = *static_cast< orbit::core::github_response_t * >( context );
    std::string_view const line( data, size * count );
    auto const split = line.find( ':' );
    if( split == line.npos ) return line.size();

    auto value = line.substr( split + 1 );
    while( !value.empty() && ( value.front() == ' ' || value.front() == '\t' ) )
        value.remove_prefix( 1 );
    while( !value.empty() && ( value.back() == '\r' || value.back() == '\n' ) )
        value.remove_suffix( 1 );
    try
    {
        motor::string_t const name( line.substr( 0, split ) );
        if( curl_strequal( name.c_str(), "Link" ) ) response.link = value;
        if( curl_strequal( name.c_str(), "X-RateLimit-Remaining" ) ) response.remaining = value;
        if( curl_strequal( name.c_str(), "Retry-After" ) ) response.retry_after = value;
        return line.size();
    } catch( ... )
    {
        return 0;
    }
}

int_t cancelled( void_ptr_t const context, curl_off_t, curl_off_t, curl_off_t, curl_off_t ) noexcept
{
    return static_cast< std::stop_token const * >( context )->stop_requested() ? 1 : 0;
}

orbit::core::github_response_t send_request( std::string_view const path,
    motor::string_t const * const token, std::string_view const form, std::stop_token const & stop )
{
    if( stop.stop_requested() || !path.starts_with( '/' ) ) return {};
    bool_t const login = token == nullptr;

    static curl_runtime const runtime;
    if( runtime.status != CURLE_OK ) return {};

    orbit::core::github_response_t result;
    motor::string_t url = login ? "https://github.com" : "https://api.github.com";
    url.append( path );
    auto const accept = login ? "Accept: application/json" : "Accept: application/vnd.github+json";
    auto const extra = login ? "Content-Type: application/x-www-form-urlencoded"
                             : "X-GitHub-Api-Version: 2026-03-10";
    std::unique_ptr< curl_slist, decltype( &curl_slist_free_all ) > headers(
        curl_slist_append( nullptr, accept ), curl_slist_free_all );
    if( !headers || !curl_slist_append( headers.get(), extra ) ) return {};

    std::unique_ptr< CURL, decltype( &curl_easy_cleanup ) > const request(
        curl_easy_init(), curl_easy_cleanup );
    auto * const handle = request.get();
    if( !handle ) return {};

    if( login )
    {
        result.body.reserve( orbit::github_http::login_limit );
        if( curl_easy_setopt( handle, CURLOPT_POSTFIELDSIZE, long( form.size() ) ) != CURLE_OK ||
            curl_easy_setopt( handle, CURLOPT_POSTFIELDS, form.data() ) != CURLE_OK )
            return {};
    }
    else if( curl_easy_setopt( handle, CURLOPT_HTTPAUTH, long( CURLAUTH_BEARER ) ) != CURLE_OK ||
             curl_easy_setopt( handle, CURLOPT_XOAUTH2_BEARER, token->c_str() ) != CURLE_OK )
        return {};

    auto const receive = login ? read_body< orbit::github_http::login_limit >
                               : read_body< orbit::github_http::body_limit >;
    if( curl_easy_setopt( handle, CURLOPT_URL, url.c_str() ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_FOLLOWLOCATION, 0L ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_USERAGENT, "gitOrbit" ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_HTTPHEADER, headers.get() ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_NOSIGNAL, 1L ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_CONNECTTIMEOUT, 10L ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_TIMEOUT, 30L ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_WRITEFUNCTION, receive ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_WRITEDATA, &result ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_HEADERFUNCTION, read_header ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_HEADERDATA, &result ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_XFERINFOFUNCTION, cancelled ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_XFERINFODATA, &stop ) != CURLE_OK ||
        curl_easy_setopt( handle, CURLOPT_NOPROGRESS, 0L ) != CURLE_OK )
        return {};

    long status = 0;
    if( curl_easy_perform( handle ) != CURLE_OK || stop.stop_requested() ||
        curl_easy_getinfo( handle, CURLINFO_RESPONSE_CODE, &status ) != CURLE_OK )
    {
        if( login )
        {
            volatile char_t * const bytes = result.body.data();
            for( std::size_t i = 0; i < result.body.size(); ++i ) bytes[ i ] = 0;
        }
        return {};
    }

    result.status = uint_t( status );
    return result;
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
