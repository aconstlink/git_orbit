#pragma once

#include <orbit/core/api.h>
#include <orbit/core/typedefs.h>

#include <functional>
#include <stop_token>
#include <string_view>

namespace orbit::core
{
struct github_repository
{
    motor::string_t full_name;
    motor::string_t visibility;
    motor::string_t url;
};
motor_typedef( github_repository );

enum class github_failure
{
    none,
    authentication,
    rate_limit,
    access,
    offline,
    invalid_response,
    cancelled,
    service
};

struct github_catalog
{
    motor::string_t login;
    motor::vector< orbit::core::github_repository_t > repositories;
    motor::string_t error;
    orbit::core::github_failure failure = orbit::core::github_failure::none;
};
motor_typedef( github_catalog );

// Keep authentication and transport details outside the catalog and its parser.
struct github_response
{
    uint_t status = 0;
    motor::string_t body;
    motor::string_t link;
    motor::string_t remaining;
    motor::string_t retry_after;
};
motor_typedef( github_response );

using github_get_t =
    std::function< orbit::core::github_response_t( std::string_view, std::stop_token const & ) >;

ORBIT_CORE_API orbit::core::github_catalog_t read_github(
    orbit::core::github_get_t const & get, std::stop_token const & stop = {} );

ORBIT_CORE_API bool_t github_matches_filter(
    orbit::core::github_repository_in_t repo, std::string_view const query );
} // namespace orbit::core
