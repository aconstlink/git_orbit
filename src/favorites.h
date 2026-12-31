#pragma once

#include <orbit/core/repositories.h>

#include <set>

namespace orbit
{
using namespace motor::core::types;

using favorite_paths_t = std::set< orbit::core::path_t >;

// Favorites belong to the user across scans, including offline checkouts.
orbit::favorite_paths_t load_favorites();
bool_t save_favorites( orbit::favorite_paths_t const & paths );
void_t sort_favorites( motor::vector< orbit::core::repository_t > & repositories,
    orbit::favorite_paths_t const & favorites );
} // namespace orbit
