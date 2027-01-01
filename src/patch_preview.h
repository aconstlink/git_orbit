#pragma once

#include <pretty_diff.h>
#include <text_preview.h>

#include <optional>

namespace orbit
{
using namespace motor::core::types;

void_t draw_copy_icon( ImVec2 const center, ImU32 const color );

struct patch_preview : orbit::text_preview_t
{
    motor::string_t error;
    bool_t truncated = false;

    void_t index_patch( std::stop_token const & stop );
    void_t draw_patch( orbit::theme_in_t theme, bool_ref_t pretty, char_cptr_t const id,
        char_cptr_t const label = nullptr, char_cptr_t const kind = nullptr );

  private:

    void_t draw_pretty( orbit::theme_in_t theme, bool_t const changes ) const;
    orbit::pretty_diff_t pretty_;
    std::optional< bool_t > last_mode_;
};
motor_typedef( patch_preview );
} // namespace orbit
