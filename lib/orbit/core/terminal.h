#pragma once

#include <orbit/core/repositories.h>

#include <memory>
#include <string_view>

namespace orbit::core
{
class terminal
{
  public:

    ORBIT_CORE_API terminal();
    ORBIT_CORE_API ~terminal();
    terminal( orbit::core::terminal const & ) = delete;
    orbit::core::terminal & operator=( orbit::core::terminal const & ) = delete;

    // The desktop opts in to independent command histories and transcripts.
    // Headless consumers can keep observing all Git operations as one stream.
    ORBIT_CORE_API void_t select( orbit::core::path_in_t path );
    ORBIT_CORE_API void_t submit( orbit::core::repository_in_t repo, std::string_view const line );
    ORBIT_CORE_API void_t cancel();
    ORBIT_CORE_API bool_t busy() const;
    // Returns the checkout of a completed command once, even after switching views.
    ORBIT_CORE_API orbit::core::path_t poll();
    ORBIT_CORE_API motor::string_in_t text() const;
    ORBIT_CORE_API motor::vector< motor::string_t > const & history() const;
    ORBIT_CORE_API void_t clear();

  private:

    struct state;
    std::unique_ptr< state > state_;
};
motor_typedef( terminal );
} // namespace orbit::core
