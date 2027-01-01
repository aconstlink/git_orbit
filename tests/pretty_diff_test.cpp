#include <pretty_diff.h>

#include <motor/std/string>

#include <iostream>
#include <stdexcept>

namespace
{
using namespace motor::core::types;

void_t check( bool_t const condition, char_cptr_t const description )
{
    if( !condition ) throw std::runtime_error( description );
}

void_t check_context()
{
    std::string_view const patch =
        "diff --git a/demo file.cpp b/demo file.cpp\r\nindex 000..aaa\r\n"
        "--- a/demo file.cpp\r\n+++ b/demo file.cpp\r\n@@ -5,10 +9,10 @@ run()\r\n"
        " before\r\n first\r\n-count = 10;\r\n+count = 20;\r\n"
        " bridge1\r\n bridge2\r\n bridge3\r\n bridge4\r\n"
        "---value\r\n+++value\r\n last\r\n after\r\n";
    orbit::pretty_diff_t diff;
    diff.index( patch );
    auto const & rows = diff.rows;
    check( diff.supported && diff.files == 1 && diff.additions == 2 && diff.deletions == 2,
        "Incorrect change totals" );
    check( diff.largest_line == 18, "Line number column size" );
    check( rows.size() == 11, "Unexpected context length" );
    auto const text = [ & ]( std::size_t const i )
    {
        return patch.substr( rows[ i ].offset, rows[ i ].length );
    };
    check( rows[ 0 ].kind == orbit::pretty_kind::file && text( 0 ) == "demo file.cpp",
        "File header with spaces" );
    check( rows[ 1 ].kind == orbit::pretty_kind::hunk && text( 1 ) == "run()" &&
               rows[ 1 ].old_line == 5 && rows[ 1 ].new_line == 9,
        "Hunk header" );
    check( text( 2 ) == "first" && text( 10 ) == "last" && rows[ 10 ].old_line == 13 &&
               rows[ 10 ].new_line == 17,
        "Outer context" );
    check( text( 3 ) == "count = 10;" && rows[ 3 ].old_line == 7 && rows[ 3 ].new_line == 0 &&
               text( 4 ) == "count = 20;" && rows[ 4 ].old_line == 0 && rows[ 4 ].new_line == 11,
        "Old and new line offsets" );
    check( rows[ 3 ].highlight_begin == 8 && rows[ 3 ].highlight_end == 9 &&
               rows[ 4 ].highlight_begin == 8 && rows[ 4 ].highlight_end == 9,
        "Changed digit" );
    check( text( 5 ) == "bridge1" && rows[ 6 ].kind == orbit::pretty_kind::gap &&
               rows[ 6 ].old_line == 2 && text( 7 ) == "bridge4",
        "Interior context" );
    check( rows[ 8 ].kind == orbit::pretty_kind::removed && text( 8 ) == "--value" &&
               rows[ 9 ].kind == orbit::pretty_kind::added && text( 9 ) == "++value",
        "Code mistaken for metadata" );
}

void_t check_files()
{
    std::string_view const patch =
        "diff --git a/one b/one\nnew file mode 100644\n@@ -0,0 +1 @@\n+\n"
        "\\ No newline at end of file\ndiff --git a/two b/two\n@@ -1 +0,0 @@\n-\n"
        "diff --git a/old b/new\nsimilarity index 100%\nrename from old\nrename to new\n"
        "diff --git a/data b/data\nBinary files a/data and b/data differ";
    orbit::pretty_diff_t diff;
    diff.index( patch );
    auto const & rows = diff.rows;
    check( diff.supported && diff.files == 4 && diff.additions == 1 && diff.deletions == 1 &&
               rows.size() == 11,
        "Multiple files" );
    check( rows[ 2 ].kind == orbit::pretty_kind::added && rows[ 2 ].length == 0 &&
               rows[ 2 ].new_line == 1 && rows[ 5 ].kind == orbit::pretty_kind::removed &&
               rows[ 5 ].length == 0 && rows[ 5 ].old_line == 1,
        "An empty hunk header should not hide empty lines" );
    for( std::size_t const i : { 1, 3, 7, 8, 10 } )
        check( rows[ i ].kind == orbit::pretty_kind::note && rows[ i ].length,
            "Dropped metadata or missing newline marker" );

    diff.index( "diff --git a/demo b/demo\n@@ -1 +1 @@\n-a\n+b\n@@ -9 +9 @@\n-c\n+d" );
    check( diff.supported && rows.size() == 6 && rows[ 0 ].kind == orbit::pretty_kind::file &&
               rows[ 1 ].kind == orbit::pretty_kind::removed &&
               rows[ 3 ].kind == orbit::pretty_kind::hunk && rows[ 3 ].old_line == 9,
        "Keep the separator between independent hunks" );
}

void_t check_highlights()
{
    orbit::pretty_diff_t diff;
    diff.index( "@@ -1,2 +1,2 @@\n-caf\xc3\xa9();\n-  aaaa\n+caf\xc3\xaa();\n+  bbbb\n"
                "@@ -20 +19 @@\n-foo();\n+foo(42);" );
    auto const & rows = diff.rows;
    check( diff.supported && rows.size() == 8, "Multiple hunks" );
    check( rows[ 1 ].highlight_begin == 3 && rows[ 1 ].highlight_end == 5 &&
               rows[ 3 ].highlight_begin == 3 && rows[ 3 ].highlight_end == 5,
        "Split UTF-8 character" );
    check( rows[ 2 ].highlight_end == 0 && rows[ 4 ].highlight_end == 0, "Unrelated lines" );
    check( rows[ 6 ].highlight_end == 0 && rows[ 7 ].highlight_begin == 4 &&
               rows[ 7 ].highlight_end == 6 && rows[ 7 ].new_line == 19,
        "Insertion in second hunk" );
}

void_t check_fallback()
{
    orbit::pretty_diff_t diff;
    diff.index( "@@ -1 +1 @@\n-a\n+b" );
    for( auto const patch :
        { "", "@@ -1 +1 @@\n unchanged", "diff --git a/test b/test\n", "@@ -1 +1 @@@\n-old\n+new",
            "@@ -1 +1 @@\n-a\n+b\n+++ c", "diff --cc foo\n@@@ -1 -2 +1 @@@\n", "@@ -1 +1 @@\n-old",
            "@@ -1,x +1 @@\n-old\n+new", "@@ -1 +1 @@\n+a\n+b" } )
    {
        diff.index( patch );
        check( !diff.supported && diff.rows.empty() && !diff.additions && !diff.deletions,
            "Malformed input returned partial data" );
    }
    diff.index( "@@ -100001 +99999 @@\n-remove\n+replace" );
    check( diff.supported && diff.largest_line == 100001, "Six-digit line numbers" );
    std::stop_source stop;
    stop.request_stop();
    diff.index( "@@ -0,0 +1 @@\n+new", stop.get_token() );
    check( !diff.supported && diff.rows.empty(), "Cancelled input" );

    motor::string_t large = "@@ -0,0 +1,65536 @@\n";
    for( std::size_t i = 0; i < 65536; ++i ) large += "+\n";
    diff.index( large );
    check( !diff.supported && diff.rows.empty(), "Unbounded row count" );
}
} // namespace

int_t main()
{
    try
    {
        check_context();
        check_files();
        check_highlights();
        check_fallback();
    } catch( std::exception const & error )
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
