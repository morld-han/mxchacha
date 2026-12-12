[CmdletBinding()]
param(
    [string]$OutputDirectory = $PSScriptRoot,
    [switch]$Package
)

$ErrorActionPreference = 'Stop'
$outputPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
[void](New-Item -ItemType Directory -Force -Path $outputPath)

$target = & g++ -dumpmachine
if ($LASTEXITCODE -ne 0 -or $target -ne 'x86_64-w64-mingw32') {
    throw 'This build requires an x64 MinGW-w64 g++ on PATH.'
}

$gui = Join-Path $outputPath 'xchacha_v5.exe'
$cli = Join-Path $outputPath 'xchacha_cli.exe'
$resource = Join-Path ([IO.Path]::GetTempPath()) ('xchacha-' + [guid]::NewGuid() + '.o')
$sources = @(
    'xchacha_v5.cpp', 'src/console.cpp', 'src/file_io.cpp',
    'src/file_operation.cpp', 'src/password.cpp', 'src/xch2.cpp'
)
$options = @(
    '-std=c++17', '-O2', '-s', '-DSODIUM_STATIC', '-I./libsodium/include',
    '-static', './libsodium/lib/libsodium.a', '-lws2_32', '-liphlpapi',
    '-ladvapi32', '-lshell32'
)

Push-Location -LiteralPath $PSScriptRoot
try {
    & windres --codepage=65001 src/gui.rc -O coff -o $resource
    if ($LASTEXITCODE -ne 0) { throw 'Failed to build the Windows resources.' }
    & g++ @sources src/gui.cpp src/localization.cpp $resource @options -mwindows -lole32 -luuid -o $gui
    if ($LASTEXITCODE -ne 0) { throw 'Failed to build xchacha_v5.exe.' }
    & g++ @sources @options -mconsole -DXCHACHA_CONSOLE_ONLY -o $cli
    if ($LASTEXITCODE -ne 0) { throw 'Failed to build xchacha_cli.exe.' }

    if ($Package) {
        $zipPath = Join-Path $outputPath 'xchacha-windows-x64.zip'
        $tempZip = Join-Path $outputPath ('xchacha-' + [guid]::NewGuid() + '.zip')
        $files = [ordered]@{
            'xchacha_v5.exe'        = $gui
            'xchacha_cli.exe'       = $cli
            'LICENSE'               = Join-Path $PSScriptRoot 'LICENSE'
            'LICENSE-libsodium.txt' = Join-Path $PSScriptRoot 'libsodium/LICENSE'
        }
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        try {
            $zip = [IO.Compression.ZipFile]::Open($tempZip, [IO.Compression.ZipArchiveMode]::Create)
            try {
                foreach ($file in $files.GetEnumerator()) {
                    [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                        $zip, $file.Value, $file.Key, [IO.Compression.CompressionLevel]::Optimal)
                }
            } finally {
                $zip.Dispose()
            }
            Move-Item -LiteralPath $tempZip -Destination $zipPath -Force
        } finally {
            if (Test-Path -LiteralPath $tempZip) { Remove-Item -LiteralPath $tempZip }
        }
        Write-Output $zipPath
    }
} finally {
    Pop-Location
    if (Test-Path -LiteralPath $resource) { Remove-Item -LiteralPath $resource }
}
