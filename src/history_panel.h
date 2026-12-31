#pragma once

#include <panel_reader.hpp>
#include <patch_preview.h>

#include <orbit/core/history.h>

#include <optional>

namespace orbit
{
using namespace motor::core::types;

class history_panel
{
  public:

    void_t select( orbit::core::path_in_t root );
    void_t refresh();
    void_t draw( orbit::theme_in_t theme, bool_ref_t pretty );

  private:

    void_t read_patch( motor::string_in_t id );
    void_t draw_list( orbit::theme_in_t theme );
    void_t draw_patch( orbit::theme_in_t theme, bool_ref_t pretty );

    orbit::core::path_t root_;
    orbit::panel_reader< orbit::core::history_t > log_reader_;
    orbit::panel_reader< orbit::patch_preview_t > patch_reader_;
    std::optional< orbit::core::history_t > history_;
    motor::string_t selected_;
    orbit::patch_preview_t preview_;
};
motor_typedef( history_panel );
} // namespace orbit
