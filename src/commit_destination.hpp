#pragma once

#include <typography.h>
#include <orbit/core/status.h>

namespace orbit
{
using namespace motor::core::types;

// Keep a detached ID intact. Unlike a branch name its suffix is not a short ID.
inline motor::string_t fit_commit_destination(
    orbit::core::status_in_t status, float_t const width )
{
    if( status.detached )
    {
        auto const label = "Detached HEAD  " + status.branch;
        if( ImGui::CalcTextSize( label.c_str() ).x <= width ) return label;
        if( ImGui::CalcTextSize( "Detached HEAD" ).x <= width ) return "Detached HEAD";
        return "Detached";
    }

    constexpr char_cptr_t prefix = "Branch  ";
    auto const space = width - ImGui::CalcTextSize( prefix ).x;
    auto const name = orbit::fit_name( status.branch, space );
    return name.empty() ? orbit::fit_name( status.branch, width ) : prefix + name;
}
} // namespace orbit
