#pragma once

#include <orbit/core/api.h>
#include <orbit/core/typedefs.h>

#include <functional>
#include <stop_token>
#include <string_view>

namespace orbit::core
{
struct git_result
{
    int_t exit_code = -1;
    motor::string_t output;
    motor::string_t error;
    bool_t truncated = false;
};
motor_typedef( git_result );

// The callback runs on the caller's thread. True identifies stderr. A chunk
// may split a line or UTF-8 character, and the view expires on return.
using git_stream_t = std::function< void_t( bool_t, std::string_view ) >;

// Deliver raw bytes as they arrive. Only the exit code and runner diagnostics
// are retained in the result. An empty callback discards both streams.
ORBIT_CORE_API orbit::core::git_result_t stream_git( orbit::core::path_in_t working_directory,
    motor::vector< motor::string_t > const & arguments, orbit::core::git_stream_t const & stream,
    std::stop_token const & stop = {} );

// Captures stdout (including NUL bytes) and stderr separately. Cap retained
// stdout for previews, but still drain both pipes and record Git's exit code.
// A negative exit code denotes a launch, cancellation or I/O failure in the runner.
ORBIT_CORE_API orbit::core::git_result_t run_git( orbit::core::path_in_t working_directory,
    motor::vector< motor::string_t > const & arguments, std::stop_token const & stop = {},
    std::size_t const output_limit = std::string_view::npos );
} // namespace orbit::core
