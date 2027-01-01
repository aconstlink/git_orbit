#pragma once

#include <motor/std/string>

#include <string_view>

namespace orbit::github_credentials
{
enum class result
{
    success,
    missing,
    unavailable
};

// Only gitOrbit's own authorization for this client ID is ever addressed.
// Both outputs are cleared on failure. A non-expiring token has no refresh token.
orbit::github_credentials::result read( std::string_view const client_id, motor::string_out_t token,
    motor::string_out_t refresh_token );
orbit::github_credentials::result save( std::string_view const client_id,
    std::string_view const token, std::string_view const refresh_token );
orbit::github_credentials::result erase( std::string_view const client_id );
} // namespace orbit::github_credentials
