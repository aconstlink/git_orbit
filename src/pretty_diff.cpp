#include <pretty_diff.h>

#include <algorithm>
#include <charconv>
#include <limits>

namespace
{
using namespace motor::core::types;

struct line_range
{
    std::size_t next = 0;
    std::size_t left = 0;

    bool_t read( std::string_view & input )
    {
        auto const number = [ &input ]( std::size_t & value )
        {
            auto const parsed = std::from_chars( input.data(), input.data() + input.size(), value );
            if( parsed.ec != std::errc{} ) return false;
            input.remove_prefix( parsed.ptr - input.data() );
            return true;
        };
        if( !number( next ) ) return false;
        left = 1;
        if( input.starts_with( ',' ) )
        {
            input.remove_prefix( 1 );
            if( !number( left ) ) return false;
        }
        return !left || ( next && left <= std::numeric_limits< std::size_t >::max() - next );
    }
};

// Git leaves ordinary spaces in paths unquoted. Strip a/ and b/ only when
// the two halves match exactly, otherwise keep the entire path pair.
std::string_view file_name( std::string_view const paths )
{
    if( paths.size() > 5 && paths.starts_with( "a/" ) )
    {
        auto const name = paths.substr( 2, ( paths.size() - 5 ) / 2 );
        auto const rest = paths.substr( name.size() + 2 );
        if( rest.starts_with( " b/" ) && rest.substr( 3 ) == name ) return name;
    }
    return paths;
}

bool_t parse(
    orbit::pretty_diff_ref_t out, std::string_view const patch, std::stop_token const & stop )
{
    line_range old, next;
    bool_t in_hunks = false;
    for( std::size_t pos = 0; pos < patch.size(); )
    {
        // Keep pathological inputs on the ordinary clipped rendering path.
        if( stop.stop_requested() || out.rows.size() >= 65536 ) return false;
        auto const end = patch.find( '\n', pos );
        auto line = patch.substr( pos, end - pos );
        pos = end == patch.npos ? patch.size() : end + 1;
        if( line.ends_with( '\r' ) ) line.remove_suffix( 1 );

        auto const add = [ & ]( orbit::pretty_kind const kind, std::string_view const text,
                             std::size_t const before = 0, std::size_t const after = 0 )
        {
            out.rows.push_back(
                { kind, std::size_t( text.data() - patch.data() ), text.size(), before, after } );
        };

        if( line.starts_with( "\\ " ) )
        {
            if( !in_hunks || out.rows.back().kind == orbit::pretty_kind::hunk ) return false;
            add( orbit::pretty_kind::note, line.substr( 2 ) );
        }
        else if( old.left || next.left )
        {
            if( line.empty() ) return false;
            auto const mark = line.front();
            if( mark != ' ' && mark != '+' && mark != '-' ) return false;
            std::size_t before = 0, after = 0;
            if( mark != '+' )
            {
                if( !old.left ) return false;
                --old.left;
                before = old.next++;
            }
            if( mark != '-' )
            {
                if( !next.left ) return false;
                --next.left;
                after = next.next++;
            }
            auto kind = orbit::pretty_kind::context;
            if( mark == '+' )
            {
                ++out.additions;
                kind = orbit::pretty_kind::added;
            }
            if( mark == '-' )
            {
                ++out.deletions;
                kind = orbit::pretty_kind::removed;
            }
            out.largest_line = std::max( out.largest_line, std::max( before, after ) );
            add( kind, line.substr( 1 ), before, after );
        }
        else if( line.starts_with( "@@ -" ) )
        {
            line.remove_prefix( 4 );
            if( !old.read( line ) || !line.starts_with( " +" ) ) return false;
            line.remove_prefix( 2 );
            if( !next.read( line ) || !line.starts_with( " @@" ) ) return false;
            line.remove_prefix( 3 );
            if( !old.left && !next.left ) return false;
            if( !line.empty() && !line.starts_with( ' ' ) ) return false;
            if( !line.empty() ) line.remove_prefix( 1 );
            in_hunks = true;
            add( orbit::pretty_kind::hunk, line, old.next, next.next );
        }
        else if( line.starts_with( "diff --git " ) )
        {
            if( line.size() == 11 ||
                ( !out.rows.empty() && out.rows.back().kind == orbit::pretty_kind::file ) )
                return false;
            in_hunks = false;
            ++out.files;
            add( orbit::pretty_kind::file, file_name( line.substr( 11 ) ) );
        }
        else if( in_hunks )
            return false;
        else if( line.starts_with( "index " ) || line.starts_with( "--- " ) ||
                 line.starts_with( "+++ " ) || line.starts_with( "similarity index " ) ||
                 line.starts_with( "dissimilarity index " ) || line.empty() )
            continue;
        else if( line.starts_with( "Binary files " ) || line.starts_with( "rename " ) ||
                 line.starts_with( "copy " ) || line.starts_with( "old mode " ) ||
                 line.starts_with( "new mode " ) || line.starts_with( "new file mode " ) ||
                 line.starts_with( "deleted file mode " ) )
            add( orbit::pretty_kind::note, line );
        else
            return false;
    }
    return !old.left && !next.left && !out.rows.empty() &&
           out.rows.back().kind != orbit::pretty_kind::file;
}

// Highlight the changed middle of a replacement without splitting a UTF-8 code point.
void_t highlight(
    std::string_view const patch, orbit::pretty_row_ref_t removed, orbit::pretty_row_ref_t added )
{
    auto const a = patch.substr( removed.offset, removed.length );
    auto const b = patch.substr( added.offset, added.length );
    auto const size = std::min( a.size(), b.size() );
    if( !size || std::max( a.size(), b.size() ) > 4096 ) return;
    auto const continuation = []( char_t const c )
    {
        return ( c & 0xc0 ) == 0x80;
    };
    std::size_t prefix = 0, suffix = 0;
    while( prefix < size && a[ prefix ] == b[ prefix ] ) ++prefix;
    while( prefix && prefix < size && continuation( a[ prefix ] ) ) --prefix;
    while( suffix < size - prefix && a[ a.size() - suffix - 1 ] == b[ b.size() - suffix - 1 ] )
        ++suffix;
    while( suffix && continuation( a[ a.size() - suffix ] ) ) --suffix;
    if( prefix + suffix < size / 3 ||
        ( a.substr( 0, prefix ).find_first_not_of( " \t" ) == a.npos &&
            a.substr( a.size() - suffix ).find_first_not_of( " \t" ) == a.npos ) )
        return;
    for( auto * row : { &removed, &added } )
    {
        if( prefix + suffix == row->length ) continue;
        row->highlight_begin = prefix;
        row->highlight_end = row->length - suffix;
    }
}

void_t focus(
    orbit::pretty_diff_ref_t out, std::string_view const patch, std::stop_token const & stop )
{
    auto & rows = out.rows;
    std::size_t write = 0;
    bool_t first_hunk = false;
    for( std::size_t i = 0; i < rows.size() && !stop.stop_requested(); )
    {
        auto const start = i;
        auto const kind = rows[ i ].kind;
        // File headings already separate the first hunk, including after mode notes.
        // Keep named headings and the dividers between disjoint hunks in the same file.
        if( kind == orbit::pretty_kind::file ) first_hunk = true;
        if( kind == orbit::pretty_kind::hunk && first_hunk )
        {
            first_hunk = false;
            if( !rows[ i ].length )
            {
                ++i;
                continue;
            }
        }
        if( kind == orbit::pretty_kind::context )
        {
            while( i < rows.size() && rows[ i ].kind == kind ) ++i;
            bool_t const left = start && rows[ start - 1 ].kind != orbit::pretty_kind::hunk;
            bool_t const right =
                i < rows.size() && ( rows[ i ].kind == orbit::pretty_kind::added ||
                                       rows[ i ].kind == orbit::pretty_kind::removed );
            if( left ) rows[ write++ ] = rows[ start ];
            if( left && right && i - start > 2 )
                rows[ write++ ] = { orbit::pretty_kind::gap, 0, 0, i - start - 2 };
            if( right && ( !left || i - start > 1 ) ) rows[ write++ ] = rows[ i - 1 ];
            continue;
        }
        if( kind == orbit::pretty_kind::removed )
        {
            while( i < rows.size() && rows[ i ].kind == kind ) ++i;
            for( std::size_t j = 0;
                j < i - start && i + j < rows.size() &&
                rows[ i + j ].kind == orbit::pretty_kind::added && !stop.stop_requested();
                ++j )
                highlight( patch, rows[ start + j ], rows[ i + j ] );
        }
        else
            ++i;
        for( auto j = start; j < i; ++j ) rows[ write++ ] = rows[ j ];
    }
    rows.resize( write );
}
} // namespace

void_t orbit::pretty_diff::index( std::string_view const patch, std::stop_token const & stop )
{
    *this = {};
    if( !parse( *this, patch, stop ) )
    {
        *this = {};
        return;
    }
    focus( *this, patch, stop );
    if( stop.stop_requested() || rows.empty() ||
        ( !additions && !deletions && std::ranges::none_of( rows, []( orbit::pretty_row_in_t row ) {
        return row.kind == orbit::pretty_kind::note;
    } ) ) )
        *this = {};
    else
        supported = true;
}
