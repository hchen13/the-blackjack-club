[CmdletBinding()]
param(
    # The unqualified package is also used by install.ps1 for the local playtest.
    [switch]$Player
)

$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath (Join-Path $PSScriptRoot '..\..')).FullName
$build = Join-Path $root 'build'
$binary = Join-Path $build 'Release\TheBlackjackClub.asi'
$metadata = (Get-Item -LiteralPath $binary).VersionInfo
$version = $metadata.ProductVersion
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'Missing ASI product version' }
if ($metadata.IsPreRelease -or $metadata.IsDebug -or $metadata.FileVersion -ne $version) {
    throw 'Rebuild the Release ASI and version resources'
}
$project = [System.IO.File]::ReadAllText((Join-Path $root 'CMakeLists.txt'))
if (!$project.Contains("project(TheBlackjackClub VERSION $version ")) { throw 'CMake and ASI versions differ' }
$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source
if (-not $cmake) { $cmake = 'C:\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' }
$ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
# Work in a new staging tree so an older package can never add extra files.
$stage = Join-Path $build ('package-' + [guid]::NewGuid().ToString('N'))
[void][System.IO.Directory]::CreateDirectory($stage)
Write-Output "Evidence $stage"
function Invoke-ClubTests {
    param([string]$Name, [string]$Payload)
    $report = Join-Path $stage "$Name.xml"
    $previous = $env:BJ_TEST_PAYLOAD
    try {
        $env:BJ_TEST_PAYLOAD = $Payload
        & $ctest --test-dir $build -C Release --output-on-failure --no-tests=error --output-junit $report
        if ($LASTEXITCODE -ne 0) { throw "$Name tests failed" }
    } finally {
        $env:BJ_TEST_PAYLOAD = $previous
    }
    $suite = ([xml][System.IO.File]::ReadAllText($report)).testsuite
    if ($suite.failures -ne '0' -or $suite.disabled -ne '0' -or $suite.skipped -ne '0') {
        throw "Incomplete CTest run in $report"
    }
    $cases = @($suite.testcase)
    $pairs = @($cases | Where-Object { $_.name -like 'asi_*_trace' })
    if ($pairs.Count -lt 10) { throw 'Missing diagnostic replay tests. Reconfigure and rebuild.' }
    foreach ($pair in $pairs) {
        if (($pair.name -replace '_trace$','') -notin $cases.name) { throw "Unpaired replay $($pair.name)" }
    }
    if ($Payload) {
        foreach ($case in $cases) {
            if ($case.name -match '^(asi_|blackwater_)' -and
                $case.'system-out' -notmatch 'Extracted player payload ') {
                throw "Extracted ASI not exercised in $($case.name)"
            }
        }
    }
}
Invoke-ClubTests -Name build
$source = Join-Path $stage 'payload'
& $cmake --install $build --config Release --prefix $source
if ($LASTEXITCODE -ne 0) { throw 'Staging failed' }
$expected = @('TheBlackjackClub.asi','TheBlackjackClub/config/TheBlackjackClub.ini','TheBlackjackClub/docs/README.md')
$all = @(Get-ChildItem -LiteralPath $source -File -Force -Recurse)
if ($all.Count -ne $expected.Count) { throw 'Unexpected package contents' }
foreach ($name in $expected) {
    if (-not (Test-Path -LiteralPath (Join-Path $source $name) -PathType Leaf)) { throw "Missing file $name" }
}
# Refuse stale or ambiguous defaults, including duplicate keys and mismatched guides.
$iniPath = 'TheBlackjackClub/config/TheBlackjackClub.ini'
$guidePath = 'TheBlackjackClub/docs/README.md'
function Assert-ClubProfile {
    param([string]$Directory, [int]$Hands, [int]$Trace)
    $ini = [System.IO.File]::ReadAllLines((Join-Path $Directory $iniPath))
    $guide = [System.IO.File]::ReadAllLines((Join-Path $Directory $guidePath))
    if (!$guide[2].StartsWith("**$version ") -or ($guide -match 'Private playtest')) {
        throw 'README must describe the current release'
    }
    $settings = @{HandHistoryHands=$Hands; Diagnostics=$Trace}
    foreach ($key in $settings.Keys) {
        $values = @($ini -match "^\s*$key\s*=")
        $rows = @($guide -match "^\| $key \|")
        if ($values.Count -ne 1 -or $values[0] -ne "$key=$($settings[$key])" -or
            $rows.Count -ne 1 -or !$rows[0].StartsWith("| $key | $($settings[$key]) |")) {
            throw "Profile mismatch in $key"
        }
    }
}
Assert-ClubProfile $source 10 0
if (!$Player) {
    . (Join-Path $PSScriptRoot 'development-profile.ps1')
    Write-ClubDevelopmentProfile -Repository $root -OutputDirectory $source
}
$archive = Join-Path $stage "TheBlackjackClub-$version.zip"
$check = Join-Path $stage 'installed'
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($source, $archive)
$zip = [System.IO.Compression.ZipFile]::OpenRead($archive)
try {
    if ($zip.Entries.Count -ne 3) { throw 'Unexpected ZIP size' }
    foreach ($item in $zip.Entries) {
        if ($item.FullName.Replace('\','/') -cnotin $expected) { throw "Unexpected entry $($item.FullName)" }
    }
} finally { $zip.Dispose() }
[System.IO.Compression.ZipFile]::ExtractToDirectory($archive, $check)
foreach ($name in $expected) {
    $before = (Get-FileHash -LiteralPath (Join-Path $source $name)).Hash
    $after = (Get-FileHash -LiteralPath (Join-Path $check $name)).Hash
    if ($before -ne $after) { throw "Archive mismatch for $name" }
}
if ($Player) {
    Assert-ClubProfile $check 10 0
    Invoke-ClubTests -Name extracted -Payload $check
} else {
    Assert-ClubProfile $check 1000 1
}
$dist = Join-Path $root 'dist'
if ($Player) { $dist = Join-Path $dist 'player' }
[System.IO.Directory]::CreateDirectory($dist) | Out-Null
$destination = Join-Path $dist "TheBlackjackClub-$version.zip"
Copy-Item -LiteralPath $archive -Destination $destination -Force
if ((Get-FileHash -LiteralPath $archive).Hash -ne (Get-FileHash -LiteralPath $destination).Hash) {
    throw "Destination hash does not match $archive"
}
Get-FileHash -LiteralPath $destination | Format-List Path, Hash
