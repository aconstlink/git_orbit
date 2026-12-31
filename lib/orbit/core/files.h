#pragma once

#include <orbit/core/api.h>
#include <orbit/core/typedefs.h>

#include <motor/std/map>

#include <stop_token>

namespace orbit::core
{
struct project_folder
{
    motor::vector< motor::string_t > directories;
    motor::vector< motor::string_t > files;
};
motor_typedef( project_folder );

// All names are relative to the checkout. The empty key denotes its root.
struct project_tree
{
    motor::map< motor::string_t, orbit::core::project_folder_t > folders;
    motor::string_t error;
};
motor_typedef( project_tree );

struct file_preview
{
    motor::string_t text;
    motor::string_t error;
};
motor_typedef( file_preview );

ORBIT_CORE_API orbit::core::project_tree_t read_project_tree(
    orbit::core::path_in_t root, std::stop_token const & stop = {} );

// Preview the working copy of a path from the tree, including unstaged edits.
ORBIT_CORE_API orbit::core::file_preview_t read_project_file(
    orbit::core::path_in_t root, motor::string_in_t path, std::stop_token const & stop = {} );
} // namespace orbit::core
