#pragma once

#include <panel_reader.hpp>
#include <theme.h>

#include <orbit/core/branches.h>
#include <orbit/core/repositories.h>
#include <orbit/core/status.h>

#include <array>
#include <future>
#include <memory>

namespace orbit
{
using namespace motor::core::types;

// The picker reads branches on demand. A decision is applied by the Changes
// panel so its busy state and draft lifecycle cover branch switches as well.
class head_recovery
{
  public:

    enum class choice
    {
        none,
        attach,
        create,
        open_worktree,
        commit
    };
    void_t open(
        orbit::core::path_in_t root, motor::string_in_t preferred, bool_t const committing );
    choice draw( orbit::theme_in_t theme, orbit::core::status_in_t status );
    std::future< orbit::core::git_result_t > start(
        orbit::head_recovery::choice const decision ) const;
    orbit::core::repository_t const & worktree() const noexcept
    {
        return owner_;
    }

  private:

    void_t pick( orbit::core::branch_list_t && list );
    choice draw_choices( orbit::theme_in_t theme );

    orbit::panel_reader< orbit::core::branch_list_t > reader_;
    std::shared_ptr< orbit::core::branch_list_t const > list_;
    orbit::core::repository_t owner_;
    motor::string_t preferred_;
    bool_t owner_missing_ = false;
    std::size_t selected_ = 0;
    bool_t committing_ = false;
    std::array< char_t, 512 > name_{};
};
motor_typedef( head_recovery );
} // namespace orbit
