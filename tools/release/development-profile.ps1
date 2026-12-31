# The source files are the player defaults. Only local playtest installations
# have a longer journal and tracing, generated outside the source directory.
function Write-ClubDevelopmentProfile {
    param([string]$Repository, [string]$OutputDirectory)
    $utf8 = [System.Text.UTF8Encoding]::new($false)
    $ini = [System.IO.File]::ReadAllText((Join-Path $Repository 'config/TheBlackjackClub.ini'), $utf8)
    $guide = [System.IO.File]::ReadAllText((Join-Path $Repository 'README.md'), $utf8)
    $ini = $ini.Replace('HandHistoryHands=10', 'HandHistoryHands=1000').Replace('Diagnostics=0', 'Diagnostics=1')
    $guide = $guide.Replace('| HandHistoryHands | 10 |', '| HandHistoryHands | 1000 |')
    $guide = $guide.Replace('| Diagnostics | 0 |', '| Diagnostics | 1 |')
    $guide = $guide.Replace('Missing or invalid keys use the defaults above.',
        'This local test configuration enables tracing and stores 1,000 hands. Missing or invalid keys use the player defaults.')
    $cfg = Join-Path $OutputDirectory 'TheBlackjackClub/config'
    $docs = Join-Path $OutputDirectory 'TheBlackjackClub/docs'
    [void][System.IO.Directory]::CreateDirectory($cfg)
    [void][System.IO.Directory]::CreateDirectory($docs)
    [System.IO.File]::WriteAllText((Join-Path $cfg 'TheBlackjackClub.ini'), $ini, $utf8)
    [System.IO.File]::WriteAllText((Join-Path $docs 'README.md'), $guide, $utf8)
}
