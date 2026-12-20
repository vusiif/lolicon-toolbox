# Run in an initialized MSVC x64 environment (or auto-initializes via vcvars64.bat), using PowerShell 7.
# The Qt kit and the version come from the configured build, so the
# package always deploys the same Qt that compiled it. Pass -QtBin only to
# override windeployqt's kit deliberately.
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')][string]$Configuration = 'Release',
    [string]$CMakePath = 'cmake',
    [string]$QtBin,
    [int]$Jobs = 6,
    [switch]$SkipBuild,
    [switch]$SkipTest,
    [switch]$SkipArchive,
    [switch]$LocalOnly,
    [int]$KeepLast = 3,
    [switch]$CleanBuildDir
)
$ErrorActionPreference = 'Stop'

if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    $vcvarsCandidates = @(
        'C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat',
        'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat'
    )
    $foundVcvars = $vcvarsCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if ($foundVcvars) {
        Write-Output "Initializing MSVC x64 environment from $foundVcvars..."
        $tempFile = [System.IO.Path]::GetTempFileName()
        cmd.exe /c "call `"$foundVcvars`" >nul 2>&1 && set > `"$tempFile`""
        if (Test-Path $tempFile) {
            Get-Content $tempFile | ForEach-Object {
                if ($_ -match '^(.*?)=(.*)$') {
                    [System.Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process')
                }
            }
            Remove-Item $tempFile -Force
        }
    }
}
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    throw 'Initialize the MSVC x64 environment before packaging.'
}

$projectRoot = Split-Path -Parent $PSScriptRoot

function Invoke-Checked([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}

function Get-CacheValue([string]$Cache, [string]$Name) {
    $line = Select-String -LiteralPath $Cache -Pattern "^$([regex]::Escape($Name)):[A-Z]+=(.*)$" | Select-Object -First 1
    if (-not $line) { throw "$Name is missing from $Cache" }
    $line.Matches[0].Groups[1].Value
}

Push-Location $projectRoot
try {
    $configLower = $Configuration.ToLowerInvariant()
    $preset = if ($Configuration -eq 'Release') { 'release' } else { 'default' }
    $binaryDir = Join-Path $projectRoot "cmake-build-$configLower"
    $cache = Join-Path $binaryDir 'CMakeCache.txt'

    if (-not $SkipBuild) {
        Invoke-Checked $CMakePath @('--preset', $preset)
    }
    if (-not (Test-Path -LiteralPath $cache)) {
        Invoke-Checked $CMakePath @('--preset', $preset)
    }

    $version = Get-CacheValue $cache 'CMAKE_PROJECT_VERSION'
    if (-not $QtBin) {
        # Qt6_DIR is <kit>/lib/cmake/Qt6.
        $QtBin = Join-Path (Split-Path (Split-Path (Split-Path (Get-CacheValue $cache 'Qt6_DIR')))) 'bin'
    }
    $deployTool = Join-Path $QtBin 'windeployqt.exe'
    if (-not (Test-Path -LiteralPath $deployTool)) { throw "Missing $deployTool" }
    $qtVersion = (& (Join-Path $QtBin 'qtpaths.exe') -query QT_VERSION).Trim()
    Write-Output "Packaging Toolbox $version ($Configuration) with Qt $qtVersion from $QtBin"

    if (-not $SkipBuild) {
        Invoke-Checked $CMakePath @('--build', '--preset', $preset, '--parallel', "$Jobs")
    }
    if (-not $SkipTest -and -not $SkipBuild) {
        $ctest = Join-Path (Split-Path (Get-Command $CMakePath).Source) 'ctest.exe'
        Invoke-Checked $ctest @('--preset', $preset)
    }

    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $package = Join-Path $projectRoot "dist/Toolbox-$version-windows-x64-$configLower-$stamp"
    New-Item -ItemType Directory -Path $package -Force | Out-Null

    $exePath = Join-Path $binaryDir 'app/Toolbox.exe'
    if (-not (Test-Path -LiteralPath $exePath)) {
        throw "Missing executable: $exePath"
    }
    Copy-Item -LiteralPath $exePath -Destination $package

    # Copy third-party runtime DLLs placed in app directory by vcpkg/CMake
    Get-ChildItem -Path (Join-Path $binaryDir 'app') -Filter '*.dll' -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $package -Force
    }

    $deployFlag = if ($Configuration -eq 'Release') { '--release' } else { '--debug' }
    Invoke-Checked $deployTool @(
        $deployFlag,
        '--no-compiler-runtime',
        '--no-opengl-sw',
        '--no-system-dxc-compiler',
        '--no-system-d3d-compiler',
        '--no-ffmpeg',
        '--no-svg',
        '--exclude-plugins', 'ffmpegmediaplugin,qsvg,qsvgicon',
        '--translations', 'en,zh_CN,zh_TW',
        (Join-Path $package 'Toolbox.exe')
    )

    if ($Configuration -eq 'Release') {
        $crtDir = $null
        if ($env:VCToolsRedistDir) {
            $crtDir = Get-ChildItem -Path (Join-Path $env:VCToolsRedistDir 'x64') -Directory -Filter 'Microsoft.VC*.CRT' -ErrorAction SilentlyContinue |
                Sort-Object Name -Descending | Select-Object -First 1 -ExpandProperty FullName
        }
        if (-not $crtDir) {
            throw 'Unable to locate MSVC x64 CRT redistributable directory from VCToolsRedistDir.'
        }
        $requiredCrt = @('vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll', 'msvcp140_1.dll', 'msvcp140_2.dll')
        $optionalCrt = @('vcruntime140_threads.dll', 'msvcp140_atomic_wait.dll')
        foreach ($dll in $requiredCrt) {
            $src = Join-Path $crtDir $dll
            if (-not (Test-Path -LiteralPath $src)) {
                throw "Missing required MSVC CRT DLL: $src"
            }
            Copy-Item -LiteralPath $src -Destination $package -Force
        }
        foreach ($dll in $optionalCrt) {
            $src = Join-Path $crtDir $dll
            if (Test-Path -LiteralPath $src) {
                Copy-Item -LiteralPath $src -Destination $package -Force
            }
        }
    }

    Copy-Item -LiteralPath (Join-Path $projectRoot 'README.md') -Destination $package
    $zhReadme = Join-Path $projectRoot 'README.zh-CN.md'
    if (Test-Path -LiteralPath $zhReadme) {
        Copy-Item -LiteralPath $zhReadme -Destination $package
    }
    Copy-Item -LiteralPath (Join-Path $projectRoot 'LICENSE') -Destination (Join-Path $package 'LICENSE.txt')
    $commit = git -C $projectRoot rev-parse HEAD 2>$null
    if (-not $commit) { $commit = 'unknown' }
    $dirtyOut = git -C $projectRoot status --porcelain --untracked-files=no 2>$null
    $dirty = if ($dirtyOut) { ' (uncommitted changes)' } else { '' }
    "Toolbox $version ($Configuration)`ncommit: $commit$dirty`nqt: $qtVersion`nbuilt: $stamp" |
        Set-Content -LiteralPath (Join-Path $package 'VERSION.txt') -Encoding utf8

    $packageDocs = Join-Path $package 'docs'
    New-Item -ItemType Directory -Path $packageDocs -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/File-Recovery-Testing.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Filename-Recovery-Testing.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Clipboard-Testing.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Diagnostic-Testing.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Text-Style-Converter.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Text-Style-Testing.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Text-Style-Restoration-AI-Testing.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Voice-Designer-Testing.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Voice-Designer-Implementation.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Character-Art-Testing.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'third_party/SarasaFixedSC/OFL.txt') -Destination (Join-Path $package 'SarasaFixedSC-OFL.txt')
    Copy-Item -LiteralPath (Join-Path $projectRoot 'third_party/SarasaFixedSC/FONT-NOTICE.md') -Destination (Join-Path $package 'SarasaFixedSC-FONT-NOTICE.md')
    Copy-Item -LiteralPath (Join-Path $projectRoot 'docs/Style-Data-Sources.md') -Destination $packageDocs
    Copy-Item -LiteralPath (Join-Path $projectRoot 'resources/styles/LICENSE.txt') -Destination (Join-Path $package 'Text-Style-Data-LICENSE.txt')
    Copy-Item -LiteralPath (Join-Path $projectRoot 'resources/styles/DATA-NOTICES.txt') -Destination (Join-Path $package 'Text-Style-Data-NOTICES.txt')
    Copy-Item -LiteralPath (Join-Path $projectRoot 'resources/styles/licenses/marspeak-LICENSE.txt') -Destination (Join-Path $package 'marspeak-LICENSE.txt')
    Copy-Item -LiteralPath (Join-Path $projectRoot 'third_party/ElaWidgetTools-main/LICENSE') -Destination (Join-Path $package 'ElaWidgetTools-LICENSE.txt')
    Copy-Item -LiteralPath (Join-Path $projectRoot 'resources/charlm/jieba-LICENSE.txt') -Destination (Join-Path $package 'jieba-LICENSE.txt')
    Copy-Item -LiteralPath (Join-Path $projectRoot 'resources/charlm/NOTICE.txt') -Destination (Join-Path $package 'Word-Model-NOTICE.txt')

    Compress-Archive -LiteralPath $package -DestinationPath "$package.zip"
    Get-FileHash -LiteralPath "$package.zip" -Algorithm SHA256 |
        ForEach-Object { "$($_.Hash)  $([IO.Path]::GetFileName($_.Path))" } |
        Set-Content -LiteralPath "$package.zip.sha256" -Encoding utf8
    Write-Output "Package: $package.zip"

    if ($SkipArchive) {
        Write-Output 'Skipped retention; older builds were left in dist/.'
    } else {
        try {
            $archiveParams = @{ KeepLast = $KeepLast }
            if ($LocalOnly) { $archiveParams['LocalOnly'] = $true }
            & (Join-Path $PSScriptRoot 'Archive-Old-Dist.ps1') @archiveParams
        }
        catch {
            Write-Warning "Package completed, but retention failed: $($_.Exception.Message)"
        }
    }

    if ($CleanBuildDir) {
        Write-Output "Cleaning build directory: $binaryDir"
        if (Test-Path -LiteralPath $binaryDir) {
            Start-Sleep -Milliseconds 300
            try {
                Remove-Item -LiteralPath $binaryDir -Recurse -Force -ErrorAction Stop
            } catch {
                Start-Sleep -Seconds 1
                Remove-Item -LiteralPath $binaryDir -Recurse -Force -ErrorAction SilentlyContinue
            }
            if (-not (Test-Path -LiteralPath $binaryDir)) {
                Write-Output "Cleaned build directory: $binaryDir"
            }
        }
    }
} finally {
    Pop-Location
}
