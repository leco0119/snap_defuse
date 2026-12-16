# Run the project-local Raylib Lite dual-screen simulator. Never opens a board.
[CmdletBinding()]
param(
    [ValidateSet('play','check','replay')][string]$Mode='play',
    [ValidateRange(1024,65535)][int]$Port=8462
)
$ErrorActionPreference='Stop'
$project = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$workspace = (Resolve-Path -LiteralPath (Join-Path $project '../..')).Path
$env:PYTHONUTF8='1'
$zig = Join-Path $project '.codex-runs/host-cc/ziglang/zig.exe'
if (Test-Path -LiteralPath $zig) {
    $env:ZIG_LOCAL_CACHE_DIR=Join-Path $project '.codex-runs/zig-cache'
    $env:ZIG_GLOBAL_CACHE_DIR=Join-Path $project '.codex-runs/zig-global'
    $env:PATH=(Join-Path $PSScriptRoot 'win')+';'+$env:PATH
}
Push-Location -LiteralPath $workspace
try {
    if ($Mode -eq 'check') {
        python (Join-Path $PSScriptRoot 'verify_pair.py')
    } elseif ($Mode -eq 'replay') {
        python mosaico.py game sim --project projects/snap_defuse --headless --frames 869 --scenario projects/snap_defuse/tools/simulator/walkthrough.json --state-output projects/snap_defuse/build-host/replay.json
    } else {
        python mosaico.py game sim --project projects/snap_defuse --listen 127.0.0.1 --port $Port
    }
    if ($LASTEXITCODE -ne 0) {throw "Game simulator exited with code $LASTEXITCODE"}
    if ($Mode -eq 'replay') {
        $build = Join-Path $project 'build-host'
        $state = Get-Content -LiteralPath (Join-Path $build 'replay.json') -Raw -Encoding UTF8 | ConvertFrom-Json
        if ($state.phase -ne 'result' -or $state.result -ne 1 -or $state.solved -ne 3 -or
            $state.errors -ne 0 -or $state.replica[0] -ne $state.replica[1]) {
            throw 'Walkthrough failed to finish in sync with zero errors.'
        }
        $expected = Join-Path $build 'm3/end.json'
        if (Test-Path -LiteralPath $expected) {
            $live = Get-Content -LiteralPath $expected -Raw -Encoding UTF8 | ConvertFrom-Json
            $actualFrame = Get-FileHash -LiteralPath (Join-Path $build 'frame.png')
            $liveFrame = Get-FileHash -LiteralPath (Join-Path $build 'm3/05-success.png')
            if ($live.state_hash -ne $state.state_hash -or $actualFrame.Hash -ne $liveFrame.Hash) {
                throw 'Replay mismatch. Run -Mode check with the current build before replaying.'
            }
            Write-Output "Verified matching state $($state.state_hash) and frame $($actualFrame.Hash)"
        }
    }
} finally { Pop-Location }
