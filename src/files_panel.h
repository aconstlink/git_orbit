#pragma once

#include <panel_reader.hpp>
#include <text_preview.h>
#include <theme.h>

#include <orbit/core/files.h>

namespace orbit
{
using namespace motor::core::types;

class files_panel
{
  public:

    void_t select( orbit::core::path_in_t root );
    void_t refresh();
    void_t draw( orbit::theme_in_t theme );

  private:

    void_t read_selection();
    void_t draw_folder( orbit::core::project_folder_in_t folder, orbit::theme_in_t theme );
    void_t draw_preview( orbit::theme_in_t theme );

    orbit::core::path_t root_;
    orbit::core::project_tree_t tree_;
    orbit::panel_reader< orbit::core::project_tree_t > tree_reader_;
    bool_t reload_ = true;

    motor::string_t selected_;
    orbit::text_preview_t preview_;
    motor::string_t notice_;
    orbit::panel_reader< orbit::core::file_preview_t > file_reader_;
    bool_t reset_scroll_ = true;
};
motor_typedef( files_panel );
} // namespace orbit
