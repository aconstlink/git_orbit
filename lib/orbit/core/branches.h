#pragma once

#include <orbit/core/git.h>

namespace orbit::core
{
struct branch
{
    // Full reference for selection. Display remote and branch names separately.
    motor::string_t ref;
    motor::string_t name;
    motor::string_t remote;
    motor::string_t oid;
    motor::string_t short_id;
    motor::string_t subject;
    motor::string_t upstream;
    motor::string_t worktree;
    bool_t current = false;
    bool_t is_default = false;
    bool_t merged = false;
    std::size_t endpoint_id = 0;
};
motor_typedef( branch );

struct branch_list
{
    motor::vector< orbit::core::branch_t > branches;
    motor::string_t current;
    motor::string_t head;
    motor::string_t base;
    motor::string_t error;
    bool_t detached = false;
    motor::string_t index_state;
    orbit::core::path_t root;
    bool_t conflicted = false;
};
motor_typedef( branch_list );

enum class branch_action
{
    create,
    checkout,
    track,
    rename,
    delete_local,
    delete_remote
};

struct branch_request
{
    orbit::core::branch_action action;
    motor::string_t ref;
    motor::string_t name;
};
motor_typedef( branch_request );

// Local references only. The merge base for display is the checkout's HEAD.
ORBIT_CORE_API orbit::core::branch_list_t read_branches(
    orbit::core::path_in_t root, std::stop_token const & stop = {} );

ORBIT_CORE_API char_cptr_t branch_unavailable( orbit::core::branch_list_in_t list,
    orbit::core::branch_action const action, orbit::core::branch_in_t target );

ORBIT_CORE_API orbit::core::git_result_t run_branch_action( orbit::core::path_in_t root,
    orbit::core::branch_list_in_t reviewed, orbit::core::branch_request_in_t request );
} // namespace orbit::core
