#pragma once

#include <orbit/core/api.h>
#include <orbit/core/typedefs.h>

namespace orbit::core
{
enum class workspace_mode
{
    clone,
    linked
};

struct module_choice
{
    // Path relative to the selected parent commit. Leave branch empty for its
    // recorded commit, or create a new branch starting at that same commit.
    motor::string_t path;
    motor::string_t branch;
    bool_t create = false;
};
motor_typedef( module_choice );

struct workspace_request
{
    orbit::core::path_t source;
    orbit::core::path_t destination;
    orbit::core::workspace_mode mode = orbit::core::workspace_mode::clone;
    motor::string_t branch;
    bool_t create = false;
    motor::vector< orbit::core::module_choice_t > modules;
};
motor_typedef( workspace_request );

struct workspace_result
{
    motor::string_t error;
    orbit::core::path_t owner;
    // Creation started. Inspect the reported path before retrying. No forced
    // cleanup is attempted, including for refs created by worktree add.
    bool_t partial = false;
};
motor_typedef( workspace_result );

// Create from committed local objects, without switching the source, fetching
// from a submodule URL, or carrying over staged or uncommitted changes.
ORBIT_CORE_API orbit::core::workspace_result_t create_workspace(
    orbit::core::workspace_request_in_t request );
} // namespace orbit::core
