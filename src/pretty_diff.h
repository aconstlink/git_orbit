#pragma once

#include <motor/base/macros/typedef.h>
#include <motor/base/types.hpp>
#include <motor/std/vector>

#include <stop_token>
#include <string_view>

namespace orbit
{
using namespace motor::core::types;

enum class pretty_kind
{
    file,
    hunk,
    context,
    added,
    removed,
    gap,
    note
};

struct pretty_row
{
    orbit::pretty_kind kind = orbit::pretty_kind::note;
    // Byte range in the original patch, excluding the change marker and line ending.
    std::size_t offset = 0;
    std::size_t length = 0;
    // Missing sides use zero. For a gap, old_line holds the omitted line count.
    std::size_t old_line = 0;
    std::size_t new_line = 0;
    // Half-open byte range relative to the row text.
    std::size_t highlight_begin = 0;
    std::size_t highlight_end = 0;
};
motor_typedef( pretty_row );

struct pretty_diff
{
    motor::vector< orbit::pretty_row_t > rows;
    std::size_t additions = 0;
    std::size_t deletions = 0;
    std::size_t files = 0;
    std::size_t largest_line = 0;
    bool_t supported = false;

    void_t index( std::string_view const patch, std::stop_token const & stop = {} );
};
motor_typedef( pretty_diff );
} // namespace orbit
