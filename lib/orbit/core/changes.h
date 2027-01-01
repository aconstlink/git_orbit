#pragma once

#include <orbit/core/git.h>
#include <orbit/core/status.h>

#include <string_view>

namespace orbit::core
{
enum class change_kind
{
    staged,
    unstaged,
    untracked
};

ORBIT_CORE_API orbit::core::git_result_t read_diff( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, orbit::core::change_kind const kind, motor::string_in_t path,
    std::stop_token const & stop = {} );

struct stage_entry
{
    orbit::core::change_kind kind;
    motor::string_t path;
};
motor_typedef( stage_entry );

// Validate the complete selection before giving all literal paths to one Git process.
ORBIT_CORE_API orbit::core::git_result_t stage_files( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, motor::vector< orbit::core::stage_entry_t > const & files );

// Reset the selected index entries together, keeping all worktree edits.
ORBIT_CORE_API orbit::core::git_result_t unstage_files( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, motor::vector< orbit::core::stage_entry_t > const & files );

// Toggle just the selected row. An index row is unstaged, a worktree row is staged.
ORBIT_CORE_API orbit::core::git_result_t set_staged( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, orbit::core::change_kind const kind,
    motor::string_in_t path );

ORBIT_CORE_API bool_t can_commit(
    orbit::core::status_in_t reviewed, std::string_view const message );

ORBIT_CORE_API orbit::core::git_result_t commit_index( orbit::core::path_in_t root,
    orbit::core::status_in_t reviewed, motor::string_in_t message,
    bool_t const allow_detached = false );
} // namespace orbit::core
