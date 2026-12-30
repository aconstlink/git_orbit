#pragma once

#include <orbit/core/api.h>
#include <orbit/core/typedefs.h>

#include <string_view>

namespace orbit::core
{
struct console_command
{
    motor::vector< motor::string_t > arguments;
    motor::string_t error;
};
motor_typedef( console_command );

// Pass the parsed arguments directly to Git. The optional Git prefix is removed.
ORBIT_CORE_API orbit::core::console_command_t parse_console_command( std::string_view const line );

// Check a complete line before storing it in the transcript or input history.
ORBIT_CORE_API motor::string_t safe_console_text( std::string_view const line );
} // namespace orbit::core
