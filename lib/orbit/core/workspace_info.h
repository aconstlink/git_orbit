#pragma once

#include <orbit/core/api.h>
#include <orbit/core/typedefs.h>

#include <stop_token>

namespace orbit::core
{
struct module_info
{
    motor::string_t path;
    // Full commit IDs in the parent HEAD, parent index and module checkout.
    // Missing values stay empty, including an unresolved index conflict.
    motor::string_t recorded;
    motor::string_t staged;
    motor::string_t actual;
    motor::string_t branch;
    motor::string_t error;
    bool_t dirty = false;
    bool_t shared = false;
};
motor_typedef( module_info );

struct workspace_info
{
    orbit::core::path_t root;
    motor::string_t branch;
    motor::string_t head;
    motor::string_t error;
    bool_t shared = false;
    motor::vector< orbit::core::module_info_t > modules;
};
motor_typedef( workspace_info );

// Inspect an exact checkout root and its direct gitlinks. Never initialize,
// switch, stage or update a submodule. Module errors do not hide other rows.
ORBIT_CORE_API orbit::core::workspace_info_t inspect_workspace(
    orbit::core::path_in_t root, std::stop_token const & stop = {} );
} // namespace orbit::core
