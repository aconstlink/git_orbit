# Run from a shared, x64 Release build. The CI job publishes only this directory.
[CmdletBinding()]
param([string] $BuildDir = 'build')

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$version = (Get-Content -LiteralPath "$root/VERSION.txt" -Raw).Trim()
$build = (Resolve-Path -LiteralPath $BuildDir).Path
$bin = "$build/bin/Release"
$exe = Get-Item -LiteralPath "$bin/gitOrbit.exe"
if ($exe.VersionInfo.ProductVersion -cne $version -or $exe.VersionInfo.FileVersion -cne $version) {
    throw 'The Windows executable does not match VERSION.txt. Rebuild gitOrbit before packaging.'
}

$external = "$root/motor/externals"
$openal = "$external/kcat/openal-soft"
$revision = git -C $openal rev-parse --short=12 HEAD
if ($LASTEXITCODE -ne 0) { throw 'Cannot identify the OpenAL Soft source revision.' }

$output = (New-Item -ItemType Directory -Force -Path "$build/packages").FullName
$source = "$output/openal-soft-$revision-source.zip"
git -C $openal archive --format=zip --prefix=openal-soft/ --output="$source" HEAD
if ($LASTEXITCODE -ne 0) { throw 'Cannot package OpenAL Soft sources.' }

$files = [ordered]@{
    'gitOrbit.exe'                 = $exe.FullName
    'orbit_core.dll'               = "$bin/orbit_core.dll"
    'imgui.dll'                    = "$bin/imgui.dll"
    'implot.dll'                   = "$bin/implot.dll"
    'OpenAL32.dll'                 = "$bin/OpenAL32.dll"
    'LICENSE'                      = "$root/LICENSE"
    'VERSION.txt'                  = "$root/VERSION.txt"
    'User-guide.md'                = "$root/docs/user-guide.md"
    'licenses/Motor.txt'           = "$root/motor/LICENSE"
    'licenses/Dear-ImGui.txt'      = "$external/ocornut/imgui/LICENSE.txt"
    'licenses/ImPlot.txt'          = "$external/epezent/implot/LICENSE"
    'licenses/JSON.txt'            = "$external/nlohmann/json/LICENSE.MIT"
    'licenses/stb.txt'             = "$external/nothings/stb/LICENSE"
    'licenses/cgltf.txt'           = "$external/jkuhlmann/cgltf/LICENSE"
    'licenses/RapidXML.txt'        = "$external/aconstlink/rapidxml/LICENSE"
    'licenses/Khronos.txt'         = "$external/aconstlink/khronos-header/KHR/khrplatform.h"
    'licenses/OpenAL-Soft.txt'     = "$openal/COPYING"
    'licenses/OpenAL-BSD.txt'      = "$openal/BSD-3Clause"
    'licenses/OpenAL-pffft.txt'    = "$openal/LICENSE-pffft"
}
foreach ($dll in Get-ChildItem -LiteralPath $bin -File -Filter 'motor_*.dll') {
    $files[$dll.Name] = $dll.FullName
}
if (!$files.Contains('motor_platform.dll')) { throw 'Expected a shared Motor build.' }

$package = "$output/gitOrbit-$version-windows-x64.zip"
$archive = [IO.Compression.ZipArchive]::new(
    [IO.File]::Create($package), [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($entry in $files.GetEnumerator()) {
        [void] [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $archive, $entry.Value, "gitOrbit/$($entry.Key)")
    }
} finally {
    $archive.Dispose()
}

$checksums = foreach ($path in $package, $source) {
    $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $([IO.Path]::GetFileName($path))"
}
[IO.File]::WriteAllText("$output/SHA256SUMS.txt", ($checksums -join "`n") + "`n")
$checksums
