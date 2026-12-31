# Building The Blackjack Club

Use Windows x64, Visual Studio 2022 C++ build tools with MASM, the Windows SDK, CMake 3.22 or later and PowerShell. Run these commands from the repository root in a shell with CMake on PATH. Keep the build outside your game installation.

Download Alexander Blade's [Script Hook RDR2 SDK](https://www.dev-c.com/rdr2/scripthookrdr2/) separately. The SDK folder must contain `inc/main.h`, `inc/natives.h` and `lib/ScriptHookRDR2.lib`. Set the following path to your own SDK folder.

```powershell
$env:SCRIPHOOK_SDK_ROOT = 'D:\SDK\ScriptHookRDR2'
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure --no-tests=error
.\tools\release\package.ps1 -Player
```

The CMake cache variable is named `SCRIPHOOK_SDK_ROOT`. To change it after the initial configure, pass `"-DSCRIPHOOK_SDK_ROOT=$env:SCRIPHOOK_SDK_ROOT"` to CMake.

## Tests and distribution

The standard suite contains 33 tests. Four additional compatibility tests are registered if the published The Poker Club 0.12.1 binary is available at configure time. Use `-DPOKER_CLUB_TEST_ASI=<path-to-ThePokerClub.asi>` for a local copy. CMake checks its SHA-256 before enabling those tests. Neither the SDK nor the companion is distributed with this source.

The tests simulate the game VM and ScriptHook interface in an isolated process. They exercise the Release plugin, including skip replays with detailed logging both off and on. The tests cannot check rendered faces, actual input hardware or a live mod load order.

The player package is written to `dist/player` after verification against both the build and the extracted ZIP. It contains the ASI, INI and player guide. Keep the default 10-hand history and diagnostics off for distribution. The unqualified packaging command creates a separate developer configuration for testing. Never install the test libraries from `build/tests/host` in the game.
