#pragma once

#include <orbit/core/git.h>

namespace orbit::core
{
enum class history_scope
{
    all_branches,
    current_branch
};

enum class ref_kind
{
    local,
    remote,
    tag
};

struct commit_ref
{
    orbit::core::ref_kind kind = orbit::core::ref_kind::local;
    motor::string_t name;
    bool_t current = false;
};
motor_typedef( commit_ref );

struct history_entry
{
    motor::string_t id;
    motor::string_t author;
    motor::string_t date;
    motor::string_t subject;
    // Git's parent order is significant even when a parent falls outside the loaded range.
    motor::vector< motor::string_t > parents;
    motor::vector< orbit::core::commit_ref_t > refs;
    bool_t head = false;
};
motor_typedef( history_entry );

struct history
{
    motor::vector< orbit::core::history_entry_t > entries;
    motor::string_t error;
    bool_t has_more = false;
};
motor_typedef( history );

// Return a bounded prefix in child-before-parent order. All branches includes
// locally known remote tips, tags and detached HEAD. No remote is contacted.
ORBIT_CORE_API orbit::core::history_t read_history( orbit::core::path_in_t root,
    std::stop_token const & stop = {},
    orbit::core::history_scope const scope = orbit::core::history_scope::all_branches,
    std::size_t const limit = 100 );

// Show the committed changes against the first parent, independent of the index.
ORBIT_CORE_API orbit::core::git_result_t read_commit_diff(
    orbit::core::path_in_t root, motor::string_in_t id, std::stop_token const & stop = {} );
} // namespace orbit::core
