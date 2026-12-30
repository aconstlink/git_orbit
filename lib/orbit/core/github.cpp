#include <orbit/core/github.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <exception>
#include <utility>

namespace
{
using namespace motor::core::types;

std::string_view field( nlohmann::json const & data, char_cptr_t const key )
{
    auto const entry = data.find( key );
    if( entry == data.end() || !entry->is_string() ) return {};
    return entry->get_ref< nlohmann::json::string_t const & >();
}

bool_t valid_component( std::string_view const text )
{
    constexpr std::string_view allowed =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.";
    return !text.empty() && text != "." && text != ".." &&
           text.find_first_not_of( allowed ) == text.npos;
}

bool_t parse_repository( nlohmann::json const & item, orbit::core::github_repository_ref_t repo )
{
    auto const name = field( item, "full_name" );
    auto const slash = name.find( '/' );
    if( slash == name.npos || !valid_component( name.substr( 0, slash ) ) ||
        !valid_component( name.substr( slash + 1 ) ) )
        return false;

    auto visibility = field( item, "visibility" );
    if( visibility.empty() )
    {
        auto const privacy = item.find( "private" );
        if( privacy == item.end() || !privacy->is_boolean() ) return false;
        visibility = privacy->get< bool_t >() ? "private" : "public";
    }
    if( visibility != "public" && visibility != "private" && visibility != "internal" )
        return false;

    // Build the clickable link from validated components on a fixed host.
    repo.full_name = name;
    repo.visibility = visibility;
    repo.url = "https://github.com/" + repo.full_name;
    return true;
}

orbit::core::github_catalog_t problem( orbit::core::github_failure const kind,
    char_cptr_t const description, motor::string_in_t login = {} )
{
    return { login, {}, description, kind };
}

orbit::core::github_catalog_t failure(
    orbit::core::github_response_in_t response, motor::string_in_t login )
{
    if( response.status == 401 )
        return problem( orbit::core::github_failure::authentication,
            "GitHub rejected the token. Sign in with a valid, unexpired token." );

    bool_t const limited = response.remaining == "0" || !response.retry_after.empty() ||
                           response.body.find( "rate limit" ) != response.body.npos;
    if( response.status == 429 || ( response.status == 403 && limited ) )
        return problem( orbit::core::github_failure::rate_limit,
            "GitHub rate limit reached. Wait before refreshing the list.", login );
    if( response.status == 403 )
        return problem( orbit::core::github_failure::access,
            "GitHub denied access. Check token permissions and organization approval.", login );
    if( response.status == 0 )
        return problem( orbit::core::github_failure::offline,
            "Could not reach GitHub. Check your connection or browse local checkouts.", login );

    return problem( orbit::core::github_failure::service,
        "GitHub could not load the account or repositories. Try again later.", login );
}

enum class pagination
{
    last,
    next,
    invalid
};

// Only accept the next page number. Never forward a token to a URL supplied
// by a response, even if it is labelled as the next page.
pagination next_page( std::string_view links, std::size_t const page )
{
    while( !links.empty() )
    {
        auto const end = links.find( ',' );
        auto const entry = links.substr( 0, end );
        links.remove_prefix( end == links.npos ? links.size() : end + 1 );
        if( entry.find( "rel=\"next\"" ) == entry.npos ) continue;

        auto const begin = entry.find( '<' );
        auto const close = entry.find( '>' );
        if( begin == entry.npos || close == entry.npos || close <= begin )
            return pagination::invalid;
        auto url = entry.substr( begin + 1, close - begin - 1 );
        constexpr std::string_view prefix = "https://api.github.com/user/repos?";
        if( !url.starts_with( prefix ) ) return pagination::invalid;
        url.remove_prefix( prefix.size() );
        while( !url.empty() )
        {
            auto const sep = url.find( '&' );
            auto const param = url.substr( 0, sep );
            url.remove_prefix( sep == url.npos ? url.size() : sep + 1 );
            if( !param.starts_with( "page=" ) ) continue;
            std::size_t index = 0;
            auto const last = param.data() + param.size();
            auto const parsed = std::from_chars( param.data() + 5, last, index );
            if( parsed.ec == std::errc{} && parsed.ptr == last && index == page + 1 )
                return pagination::next;
            break;
        }
        return pagination::invalid;
    }
    return pagination::last;
}

orbit::core::github_catalog_t fetch(
    orbit::core::github_get_t const & get, std::stop_token const & stop )
{
    auto const cancelled = []()
    {
        return problem( orbit::core::github_failure::cancelled, "GitHub request cancelled." );
    };
    if( stop.stop_requested() ) return cancelled();
    if( !get ) return problem( orbit::core::github_failure::authentication, "Sign in to GitHub." );

    auto const account = get( "/user", stop );
    if( stop.stop_requested() ) return cancelled();
    if( account.status != 200 ) return failure( account, {} );

    auto const profile = nlohmann::json::parse( account.body, nullptr, false );
    auto const login = field( profile, "login" );
    if( !valid_component( login ) )
        return problem(
            orbit::core::github_failure::invalid_response, "Invalid GitHub account response." );

    orbit::core::github_catalog_t result;
    result.login = login;
    auto const invalid = [ & ]()
    {
        return problem( orbit::core::github_failure::invalid_response,
            "GitHub returned an incomplete repository list. Refresh to try again.", result.login );
    };

    for( std::size_t page = 1;; ++page )
    {
        if( stop.stop_requested() ) return cancelled();
        auto const path = "/user/repos?per_page=100&sort=full_name&direction=asc&page=" +
                          motor::to_string( page );
        auto const response = get( path, stop );
        if( stop.stop_requested() ) return cancelled();
        if( response.status != 200 ) return failure( response, result.login );

        auto const entries = nlohmann::json::parse( response.body, nullptr, false );
        if( !entries.is_array() ) return invalid();
        for( auto const & entry : entries )
        {
            if( !parse_repository( entry, result.repositories.emplace_back() ) ) return invalid();
        }

        auto const more = next_page( response.link, page );
        if( more == pagination::last ) break;
        if( more == pagination::invalid || entries.empty() ) return invalid();
    }
    return result;
}
} // namespace

orbit::core::github_catalog_t orbit::core::read_github(
    orbit::core::github_get_t const & get, std::stop_token const & stop )
{
    try
    {
        return fetch( get, stop );
    } catch( std::exception const & )
    {
        // Transport exceptions and JSON diagnostics may contain sensitive data.
        return problem( orbit::core::github_failure::service, "Failed to read GitHub data." );
    }
}

bool_t orbit::core::github_matches_filter(
    orbit::core::github_repository_in_t repo, std::string_view const query )
{
    auto const lower = []( char_t const c )
    {
        return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : int_t( c );
    };
    return query.empty() || !std::ranges::search( repo.full_name, query, {}, lower, lower ).empty();
}
