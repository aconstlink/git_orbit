#pragma once

#include <orbit/core/git.h>
#include <orbit/core/status.h>

namespace orbit::core
{
// Returns nullptr when the checkout has a branch ready to pull.
ORBIT_CORE_API char_cptr_t pull_unavailable( orbit::core::status_in_t status );

// Recheck the selected branch before contacting its configured upstream.
// Only user-facing messages are returned, never raw transport output.
ORBIT_CORE_API orbit::core::git_result_t pull_branch(
    orbit::core::path_in_t root, orbit::core::status_in_t reviewed );
} // namespace orbit::core
