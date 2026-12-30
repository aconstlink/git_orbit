#pragma once

#include <orbit/core/git.hpp>

#include <atomic>
#include <cstddef>

namespace orbit::core
{
struct outgoing_commit
{
    motor::string_t id;
    motor::string_t subject;
};
motor_typedef( outgoing_commit );

struct push_preview
{
    motor::string_t branch;
    motor::string_t head;
    motor::vector< motor::string_t > remotes;
    motor::string_t remote;
    motor::string_t destination;
    motor::string_t tracking_head;
    motor::string_t error;
    motor::vector< orbit::core::outgoing_commit_t > outgoing;
    std::size_t outgoing_count = 0;
    std::size_t offset = 0;
    uint_t behind = 0;

    // Compare the effective push URL without keeping it or displaying it.
    std::size_t endpoint_id = 0;
    bool_t has_upstream = false;
    bool_t known_destination = false;
    bool_t detached = false;
};
motor_typedef( push_preview );

enum class push_phase
{
    verifying,
    publishing
};

inline constexpr std::size_t push_page_size = 100;

// Local refs only. An unknown destination is not proof of a new remote branch.
ORBIT_CORE_API orbit::core::push_preview_t read_push( orbit::core::path_in_t root,
    motor::string_in_t remote = {}, motor::string_in_t destination = {},
    std::stop_token const & stop = {}, std::size_t const offset = 0 );

ORBIT_CORE_API bool_t can_push( orbit::core::push_preview_in_t preview, bool_t const set_upstream );

// Always recheck the selected branch and target before publishing a single ref.
ORBIT_CORE_API orbit::core::git_result_t push_branch( orbit::core::path_in_t root,
    orbit::core::push_preview_in_t reviewed, bool_t const set_upstream,
    std::atomic< orbit::core::push_phase > * const phase = nullptr );
} // namespace orbit::core
