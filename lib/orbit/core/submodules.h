#pragma once

#include <orbit/core/repositories.h>

#include <stop_token>

namespace orbit::core
{
// Only direct gitlinks with a local checkout. Names are relative to the parent
// repository so that two modules with the same leaf name remain distinct.
ORBIT_CORE_API orbit::core::scan_result_t read_submodules(
    orbit::core::path_in_t root, std::stop_token const & stop = {} );
} // namespace orbit::core
