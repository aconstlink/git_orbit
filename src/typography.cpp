#include <typography.h>

#include <motor/std/filesystem>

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
