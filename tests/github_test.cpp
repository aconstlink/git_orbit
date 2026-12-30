#include <orbit/core/github.hpp>

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <stop_token>
#include <string_view>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const passed, char_cptr_t const message )
{
    if( !passed ) throw std::runtime_error( message );
}

orbit::core::github_response_t account()
{
    return { 200, R"({"login":"OrbitReader","id":1234})", {}, {}, {} };
}

orbit::core::github_response_t first_page()
{
    // A short page can still have a next link. The last page has links too.
    return { 200, R"([{"id":11,"full_name":"OrbitReader/Garden","private":false,
        "visibility":"public","html_url":"https://github.com/OrbitReader/Garden"}])",
        R"(<https://api.github.com/user/repos?per_page=100&page=2>; rel="next", )"
        R"(<https://api.github.com/user/repos?per_page=100&page=2>; rel="last")",
        {}, {} };
}

bool_t page_request( std::string_view const path, std::string_view const page )
{
    if( !path.starts_with( "/user/repos?" ) ) return false;

    auto params = path.substr( path.find( '?' ) + 1 );
    bool_t matched_page = false;
    bool_t matched_size = false;
    while( !params.empty() )
    {
        auto const end = params.find( '&' );
        auto const value = params.substr( 0, end );
        if( value == page ) matched_page = true;
        if( value == "per_page=100" ) matched_size = true;
        if( end == params.npos ) break;
        params.remove_prefix( end + 1 );
    }
    return matched_page && matched_size;
}

void_t test_pages()
{
    uint_t requests = 0;
    auto const catalog =
        orbit::core::read_github( [ & ]( std::string_view const path,
                                      std::stop_token const & ) -> orbit::core::github_response_t
    {
        ++requests;
        if( requests == 1 && path == "/user" ) return account();
        if( requests == 2 && page_request( path, "page=1" ) ) return first_page();
        if( requests == 3 && page_request( path, "page=2" ) )
        {
            return { 200, R"([{"id":12,"full_name":"Team-Blue/Garden","private":true,
                "visibility":"private","html_url":"https://github.com/Team-Blue/Garden"},
                {"id":13,"full_name":"Team-Blue/Tools","private":true,
                "visibility":"internal","html_url":"https://github.com/Team-Blue/Tools"}])",
                R"(<https://api.github.com/user/repos?per_page=100&page=1>; rel="prev")", {}, {} };
        }
        return {};
    } );

    check( requests == 3 && catalog.failure == orbit::core::github_failure::none &&
               catalog.error.empty() && catalog.login == "OrbitReader",
        "Read the connected account and follow only next links" );

    auto const & repos = catalog.repositories;
    check( repos.size() == 3, "Preserve repositories with the same name under different owners" );
    auto const find = [ & ]( motor::string_in_t name ) -> orbit::core::github_repository_in_t
    {
        auto const entry =
            std::ranges::find( repos, name, &orbit::core::github_repository_t::full_name );
        check( entry != repos.end(), "Missing repository in combined listing" );
        return *entry;
    };

    auto const & garden = find( "Team-Blue/Garden" );
    check( garden.url == "https://github.com/Team-Blue/Garden" && garden.visibility == "private" &&
               find( "OrbitReader/Garden" ).visibility == "public" &&
               find( "Team-Blue/Tools" ).visibility == "internal",
        "Show the correct GitHub link and visibility" );
    check( orbit::core::github_matches_filter( garden, "" ) &&
               orbit::core::github_matches_filter( garden, "TEAM-blue" ) &&
               orbit::core::github_matches_filter( garden, "aRdEn" ) &&
               orbit::core::github_matches_filter( garden, "blue/ga" ) &&
               !orbit::core::github_matches_filter( garden, "OrbitReader" ),
        "Filter by owner, repository or both regardless of case" );
}

void_t test_empty_account()
{
    auto const catalog = orbit::core::read_github(
        []( std::string_view const path, std::stop_token const & ) -> orbit::core::github_response_t
    {
        if( path == "/user" ) return account();
        return { 200, "[]", {}, {}, {} };
    } );
    check( catalog.failure == orbit::core::github_failure::none && catalog.error.empty() &&
               catalog.login == "OrbitReader" && catalog.repositories.empty(),
        "An empty account is a successful sign-in" );
}

void_t test_failures()
{
    auto const expect =
        []( orbit::core::github_response_in_t response, orbit::core::github_failure const reason )
    {
        auto const result = orbit::core::read_github(
            [ & ]( std::string_view const, std::stop_token const & ) { return response; } );
        check( result.failure == reason && !result.error.empty() && result.repositories.empty(),
            "Report the correct failure category" );
        check( result.error.find( "private-marker" ) == result.error.npos,
            "Do not expose GitHub response details" );
    };

    constexpr char_cptr_t body = R"({"message":"private-marker"})";
    expect( { 401, body, {}, {}, {} }, orbit::core::github_failure::authentication );
    expect( { 403, body, {}, "12", {} }, orbit::core::github_failure::access );
    expect( { 403, body, {}, "0", {} }, orbit::core::github_failure::rate_limit );
    expect( { 429, body, {}, {}, "45" }, orbit::core::github_failure::rate_limit );
    expect( { 503, body, {}, {}, {} }, orbit::core::github_failure::service );
    expect( { 200, "{private-marker", {}, {}, {} }, orbit::core::github_failure::invalid_response );
    expect( {}, orbit::core::github_failure::offline );

    uint_t requests = 0;
    auto const partial = orbit::core::read_github(
        [ & ]( std::string_view const, std::stop_token const & ) -> orbit::core::github_response_t
    {
        ++requests;
        if( requests == 1 ) return account();
        if( requests == 2 ) return first_page();
        return { 403, body, {}, "0", {} };
    } );
    check( requests == 3 && partial.failure == orbit::core::github_failure::rate_limit &&
               !partial.error.empty() && partial.repositories.empty(),
        "Do not present a partial listing after a later page fails" );
}

void_t test_links()
{
    for( auto const next : { R"(<https://example.invalid/user/repos?page=2>; rel="next")",
             R"(<https://api.github.com/user/repos?page=1>; rel="next")" } )
    {
        uint_t requests = 0;
        auto const catalog =
            orbit::core::read_github( [ & ]( std::string_view const, std::stop_token const & )
        {
            if( ++requests == 1 ) return account();
            auto page = first_page();
            page.link = requests == 2 ? next : "";
            return page;
        } );
        check( requests == 2 && catalog.repositories.empty() &&
                   catalog.failure == orbit::core::github_failure::invalid_response,
            "Do not follow a foreign or repeated next page" );
    }

    auto const safe = orbit::core::read_github(
        []( std::string_view const path, std::stop_token const & ) -> orbit::core::github_response_t
    {
        if( path == "/user" ) return account();
        return { 200,
            R"([{"full_name":"Team/Tools","private":true,"html_url":"https://example.invalid/"}])",
            {}, {}, {} };
    } );
    check( safe.repositories.size() == 1 &&
               safe.repositories.front().url == "https://github.com/Team/Tools" &&
               safe.repositories.front().visibility == "private",
        "Use the validated owner and name to construct the GitHub link" );
}

void_t test_cancel()
{
    std::stop_source stop;
    uint_t requests = 0;
    auto const cancelled = orbit::core::read_github(
        [ & ]( std::string_view const,
            std::stop_token const & token ) -> orbit::core::github_response_t
    {
        check( token == stop.get_token(), "Forward cancellation to the transport" );
        ++requests;
        if( requests == 1 ) return account();
        stop.request_stop();
        if( requests == 2 ) return first_page();
        return {};
    },
        stop.get_token() );
    check( requests == 2 && cancelled.failure == orbit::core::github_failure::cancelled &&
               cancelled.repositories.empty(),
        "Cancellation prevents further requests and discards partial results" );
}
} // namespace

int_t main()
{
    try
    {
        test_pages();
        test_empty_account();
        test_failures();
        test_links();
        test_cancel();
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
