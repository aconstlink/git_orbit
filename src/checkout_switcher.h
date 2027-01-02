#pragma once

#include <panel_reader.hpp>
#include <theme.h>

#include <orbit/core/repositories.h>

namespace orbit
{
using namespace motor::core::types;

class checkout_switcher
{
  public:

    enum class action
    {
        none,
        switched,
        refresh,
        push
    };

    void_t select( orbit::core::repository_in_t repo );
    void_t refresh();
    void_t label_root( motor::string_in_t name )
    {
        if( !trail_.empty() ) trail_.front().name = name;
    }
    void_t enter( orbit::core::repository_in_t child );
    orbit::core::repository_t * current() noexcept
    {
        return trail_.empty() ? nullptr : &trail_.back();
    }

    orbit::core::repository_t const * root() const noexcept
    {
        return trail_.empty() ? nullptr : &trail_.front();
    }

    bool_t empty() const noexcept
    {
        return trail_.empty();
    }
    orbit::checkout_switcher::action actions_menu();
    orbit::checkout_switcher::action draw( orbit::theme_in_t theme, float_t const width );

  private:

    void_t ascend( std::size_t const index );
    orbit::checkout_switcher::action menu( orbit::theme_in_t theme );

    motor::vector< orbit::core::repository_t > trail_;
    orbit::core::path_t previous_child_;
    orbit::core::scan_result_t modules_;
    orbit::panel_reader< orbit::core::scan_result_t > reader_;
};
motor_typedef( checkout_switcher );
} // namespace orbit
