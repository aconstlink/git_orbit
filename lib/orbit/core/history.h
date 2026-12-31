#pragma once

#include <orbit/core/git.h>

namespace orbit::core
{
struct history_entry
{
    motor::string_t id;
    motor::string_t author;
    motor::string_t date;
    motor::string_t subject;
};
motor_typedef( history_entry );

struct history
{
    motor::vector< orbit::core::history_entry_t > entries;
    motor::string_t error;
};
motor_typedef( history );

// Latest commits reachable from HEAD, newest first. An unborn branch is empty.
ORBIT_CORE_API orbit::core::history_t read_history(
    orbit::core::path_in_t root, std::stop_token const & stop = {} );

// Show the committed changes against the first parent, independent of the index.
ORBIT_CORE_API orbit::core::git_result_t read_commit_diff(
    orbit::core::path_in_t root, motor::string_in_t id, std::stop_token const & stop = {} );
} // namespace orbit::core
