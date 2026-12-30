#pragma once

#include <orbit/core/repositories.hpp>

#include <cstddef>
#include <stop_token>
#include <string_view>

namespace orbit::core
{
struct github_checkout
{
    motor::string_t full_name;
    orbit::core::path_t path;
};
motor_typedef( github_checkout );

struct github_matches
{
    motor::vector< orbit::core::github_checkout_t > checkouts;
    std::size_t unreadable = 0;
};
motor_typedef( github_matches );

// Return a lowercase owner/name or an empty string. Never retain the remote URL.
ORBIT_CORE_API motor::string_t github_remote_name( std::string_view const url );

// Read local Git configuration only. Distinct worktrees remain separate choices.
ORBIT_CORE_API orbit::core::github_matches_t match_github_remotes(
    orbit::core::scan_result_in_t scan, std::stop_token const & stop = {} );
} // namespace orbit::core
