#pragma once

#include <orbit/core/api.h>
#include <orbit/core/typedefs.h>

#include <motor/std/map>

#include <stop_token>

namespace orbit::core
{
struct status
{
    motor::vector< motor::string_t > staged;
    motor::vector< motor::string_t > unstaged;
    motor::vector< motor::string_t > untracked;
    motor::string_t error;

    // Identity of the reviewed HEAD and staged entries. Worktree edits are independent.
    motor::string_t index_state;
    motor::string_t branch;
    motor::string_t head;
    motor::string_t upstream;
    motor::map< motor::string_t, motor::string_t > renames;
    bool_t detached = false;
    bool_t conflicted = false;

    bool_t clean() const noexcept
    {
        return error.empty() && staged.empty() && unstaged.empty() && untracked.empty();
    }
};
motor_typedef( status );

ORBIT_CORE_API orbit::core::status_t read_status(
    orbit::core::path_in_t root, std::stop_token const & stop = {} );
} // namespace orbit::core
