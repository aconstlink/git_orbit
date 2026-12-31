#include <typography.h>

#include <motor/std/filesystem>

#include <cmath>

#if defined( _WIN32 )
#include <windows.h>
#endif

namespace
{
using namespace motor::core::types;

ImFont * load_font( ImFontAtlas & atlas, motor::filesystem::path const & file, float_t const scale )
{
    auto const path = file.u8string();
    ImFontConfig config;
    config.Flags |= ImFontFlags_NoLoadError;
    // Match the apparent height of the embedded code font at the same line height.
    // Motor supplies the display density separately for each monitor.
    config.ExtraSizeScale = scale;
    return atlas.AddFontFromFileTTF(
        reinterpret_cast< char_cptr_t >( path.c_str() ), 16.f, &config );
}
} // namespace

void_t orbit::typography::load( ImFontAtlas & atlas )
{
    mono_ = atlas.AddFontDefaultVector();

#if defined( _WIN32 )
    wchar_t directory[ MAX_PATH ];
    auto const length = GetWindowsDirectoryW( directory, MAX_PATH );
    if( length == 0 || length >= MAX_PATH ) return;
    auto const fonts = motor::filesystem::path( directory ) / "Fonts";
    regular_ = load_font( atlas, fonts / "segoeui.ttf", 1.18f );
    if( regular_ ) semibold_ = load_font( atlas, fonts / "seguisb.ttf", 1.18f );
#elif defined( __APPLE__ )
    motor::filesystem::path const fonts = "/System/Library/Fonts/Supplemental";
    regular_ = load_font( atlas, fonts / "Arial.ttf", 1.07f );
    if( regular_ ) semibold_ = load_font( atlas, fonts / "Arial Bold.ttf", 1.07f );
#else
    motor::filesystem::path const fonts = "/usr/share/fonts/truetype/dejavu";
    regular_ = load_font( atlas, fonts / "DejaVuSans.ttf", 1.05f );
    if( regular_ ) semibold_ = load_font( atlas, fonts / "DejaVuSans-Bold.ttf", 1.05f );
#endif
}

motor::string_t orbit::fit_name( motor::string_in_t name, float_t const width )
{
    if( ImGui::CalcTextSize( name.c_str() ).x <= width ) return name;
    auto * const font = ImGui::GetFont();
    char_cptr_t const dots = font->IsGlyphInFont( 0x2026 ) ? "\xe2\x80\xa6" : "...";
    float_t remaining = std::floor( width ) - ImGui::CalcTextSize( dots ).x;
    if( remaining < 0.f ) return {};

    // Walk back over complete UTF-8 characters. Only measure the visible suffix.
    auto const first = name.c_str();
    auto begin = first + name.size();
    while( begin > first )
    {
        auto prev = begin - 1;
        while( prev > first && ( *prev & 0xc0 ) == 0x80 ) --prev;
        remaining -= font->CalcTextSizeA( ImGui::GetFontSize(), FLT_MAX, 0.f, prev, begin ).x;
        if( remaining < 0.f ) break;
        begin = prev;
    }
    return motor::string_t( dots ) + begin;
}
