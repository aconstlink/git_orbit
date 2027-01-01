#pragma once

#include <panel_reader.hpp>
#include <theme.h>

#include <orbit/core/branches.h>

#include <array>
#include <future>
#include <memory>

namespace orbit
{
using namespace motor::core::types;

class branches_panel
{
  public:

    void_t select( orbit::core::path_in_t root );
    void_t refresh();
    bool_t busy() const noexcept
    {
        return writing_.valid();
    }
    // A write may change the checkout even when Git reports a partial failure.
    bool_t draw( orbit::theme_in_t theme );

  private:

    void_t filter();
    bool_t draw_group( orbit::theme_in_t theme, bool_t const remote );
    void_t actions( orbit::theme_in_t theme, bool_t const open, bool_t const create );
    void_t confirm( orbit::theme_in_t theme, bool_t const opening );
    void_t start();

    orbit::core::path_t root_;
    orbit::panel_reader< orbit::core::branch_list_t > reading_;
    std::shared_ptr< orbit::core::branch_list_t const > list_;
    std::future< orbit::core::git_result_t > writing_;
    std::array< char_t, 256 > query_{};
    motor::vector< std::size_t > local_, remote_;
    std::size_t selected_ = 0;
    orbit::core::branch_request_t request_{};
    std::array< char_t, 1024 > name_{};
    motor::string_t notice_;
    bool_t failed_ = false;
};
motor_typedef( branches_panel );
} // namespace orbit
