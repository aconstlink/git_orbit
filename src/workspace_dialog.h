#pragma once

#include <panel_reader.hpp>
#include <theme.h>
#include <workspace_catalog.h>

#include <orbit/core/workspace_info.h>
#include <orbit/core/workspaces.h>

#include <array>

namespace orbit
{
using namespace motor::core::types;

struct workspace_target
{
    orbit::core::path_t root;
    motor::string_t module;
};
motor_typedef( workspace_target );

// One modal owns an immutable snapshot for each background operation.
// No checkout or submodule update is needed to open an existing workspace.
class workspace_dialog
{
  public:

    void_t show( orbit::core::path_in_t path, orbit::workspace_catalog const & catalog );
    orbit::workspace_target_t draw( orbit::theme_in_t theme, orbit::workspace_catalog & catalog );
    bool_t busy() const noexcept
    {
        return setup_.valid();
    }

  private:

    enum class page
    {
        overview,
        create,
        attach,
        forget
    };
    struct branch_field
    {
        std::array< char_t, 256 > name{};
        bool_t create = false;
    };

    void_t inspect();
    void_t form( orbit::theme_in_t theme, orbit::workspace_catalog & catalog );
    void_t submit( orbit::workspace_catalog & catalog );
    void_t save( orbit::workspace_catalog & catalog );
    void_t poll( orbit::workspace_catalog & catalog );
    void_t overview( orbit::theme_in_t theme );
    void_t open( orbit::core::path_in_t path, motor::string_in_t module = {} );
    static void_t branch_input( branch_field & field, bool_t const module );

    orbit::core::path_t project_, path_, owner_;
    orbit::workspace_target_t target_;
    orbit::named_workspace_t pending_;
    orbit::core::workspace_info_t info_;
    orbit::panel_reader< orbit::core::workspace_info_t > reader_;
    std::future< orbit::core::workspace_result_t > setup_;
    std::array< char_t, 4096 > directory_{};
    std::array< char_t, 128 > name_{};
    branch_field parent_;
    motor::vector< branch_field > modules_;
    motor::string_t error_;
    page page_ = page::overview;
    bool_t linked_ = false, requested_ = false, registering_ = false;
};
motor_typedef( workspace_dialog );
} // namespace orbit
