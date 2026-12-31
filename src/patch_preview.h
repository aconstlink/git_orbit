#pragma once

#include <pretty_diff.h>
#include <text_preview.h>

#include <optional>

namespace orbit
{
using namespace motor::core::types;

struct patch_preview : orbit::text_preview_t
{
    motor::string_t error;
    bool_t truncated = false;

    void_t index_patch( std::stop_token const & stop );
    void_t draw_patch( orbit::theme_in_t theme, bool_ref_t pretty, char_cptr_t id,
        char_cptr_t label, ImVec4 const & color, char_cptr_t kind = nullptr );

  private:

    void_t draw_pretty( orbit::theme_in_t theme, bool_t const show_files ) const;
    orbit::pretty_diff_t pretty_;
    std::optional< bool_t > last_mode_;
};
motor_typedef( patch_preview );
} // namespace orbit
