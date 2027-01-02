#pragma once

#include <orbit/core/repositories.h>

namespace orbit
{
using namespace motor::core::types;

struct named_workspace
{
    orbit::core::path_t project;
    orbit::core::path_t path;
    motor::string_t name;
};
motor_typedef( named_workspace );

// Only names and absolute paths are preferences. Read branches from Git.
class workspace_catalog
{
  public:

    workspace_catalog();
    motor::vector< orbit::named_workspace_t > const & entries() const noexcept
    {
        return entries_;
    }
    orbit::named_workspace_cptr_t find( orbit::core::path_in_t path ) const noexcept;
    motor::string_t validate( orbit::named_workspace_in_t item ) const;
    motor::string_t add( orbit::named_workspace_in_t item );
    motor::string_t forget( orbit::core::path_in_t path );

  private:

    motor::string_t save( motor::vector< orbit::named_workspace_t > next );
    motor::vector< orbit::named_workspace_t > entries_;
    motor::sstring_t original_;
};
motor_typedef( workspace_catalog );

motor::string_t workspace_text( orbit::core::path_in_t path );
orbit::core::path_t workspace_path( motor::string_in_t text );
} // namespace orbit
