#pragma once

#include <orbit/core/github.h>

#include <chrono>

namespace orbit::core
{
using github_post_t = std::function< orbit::core::github_response_t(
    std::string_view, std::string_view, std::stop_token const & ) >;

// Only the code intended for the user crosses into the UI during authorization.
struct github_challenge
{
    motor::string_t user_code;
    std::chrono::steady_clock::time_point expires;
};
motor_typedef( github_challenge );

struct github_authorization
{
    motor::string_t token;
    motor::string_t refresh_token;
    motor::string_t error;
    bool_t revoked = false;

    github_authorization() = default;
    github_authorization( github_authorization && ) noexcept = default;
    ORBIT_CORE_API github_authorization & operator=( github_authorization && other ) noexcept;
    ORBIT_CORE_API ~github_authorization();
};
motor_typedef( github_authorization );

// Run on a worker. Cancellation interrupts the wait between requests and returns an empty result.
ORBIT_CORE_API orbit::core::github_authorization_t authorize_github(
    std::string_view const client_id, orbit::core::github_post_t const & post,
    std::function< void_t( orbit::core::github_challenge_t ) > const & show,
    std::stop_token const & stop );

ORBIT_CORE_API orbit::core::github_authorization_t refresh_github( std::string_view const client_id,
    std::string_view const refresh_token, orbit::core::github_post_t const & post,
    std::stop_token const & stop );
} // namespace orbit::core
