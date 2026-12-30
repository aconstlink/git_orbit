#pragma once

#include <orbit/core/api.h>
#include <orbit/core/typedefs.h>

namespace orbit::core
{
struct repository
{
    orbit::core::path_t path;
    motor::string_t name;
    motor::string_t branch;
    bool_t detached = false;
};
motor_typedef( repository );

struct scan_result
{
    motor::vector< orbit::core::repository_t > repositories;
    motor::string_t error;
};
motor_typedef( scan_result );

ORBIT_CORE_API orbit::core::scan_result_t scan_repositories( orbit::core::path_in_t root );
} // namespace orbit::core
