# Run the project-local Raylib Lite dual-screen simulator. Never opens a board.
[CmdletBinding()]
param(
    [ValidateSet('play','check','replay','firewall','runes','tactile','sync','combo','master','maze','courses','records','progress','operations','campaign','balance','checkpoints','partners')][string]$Mode='play',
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
$previousDemo=$env:SNAP_DEFUSE_DEMO
$env:SNAP_DEFUSE_DEMO=$null
$previousSave=$env:SNAP_DEFUSE_SAVE
if ($Mode -eq 'play') {
    $saveFolder=Join-Path $project '.codex-runs/player'
    New-Item -ItemType Directory -Force -Path $saveFolder | Out-Null
    $env:SNAP_DEFUSE_SAVE=Join-Path $saveFolder 'scores-v1.bin'
} else {
    $env:SNAP_DEFUSE_SAVE=$null
}
Push-Location -LiteralPath $workspace
try {
    if ($Mode -eq 'partners') {
        python (Join-Path $PSScriptRoot 'verify_progress.py')
        if ($LASTEXITCODE -ne 0) {throw 'Progress checks failed'}
        $env:SNAP_DEFUSE_DEMO=Join-Path $project 'build-host/progress/demo.bin'
        Write-Output "http://127.0.0.1:$Port/?play=progress"
        python mosaico.py game sim --project projects/snap_defuse --listen 127.0.0.1 --port $Port
    } elseif ($Mode -eq 'balance') {
        python (Join-Path $PSScriptRoot 'verify_balance.py') --compare
    } elseif ($Mode -in 'records','progress','operations','campaign','checkpoints','courses') {
        python (Join-Path $PSScriptRoot "verify_$Mode.py")
    } elseif ($Mode -eq 'check') {
        python (Join-Path $PSScriptRoot 'verify_pair.py')
    } elseif ($Mode -in 'firewall','runes','tactile','sync','combo','master','maze') {
        $folder = @{firewall='m4';runes='m5';tactile='tactile';sync='sync';combo='combo';master='master';maze='maze'}[$Mode]
        python (Join-Path $PSScriptRoot "verify_$Mode.py")
        if ($LASTEXITCODE -ne 0) {throw "$Mode checks failed with code $LASTEXITCODE"}
        $frames = [int](Get-Content -LiteralPath (Join-Path $project "build-host/$folder/frames.txt"))
        python mosaico.py game sim --project projects/snap_defuse --headless --frames $frames --scenario "projects/snap_defuse/build-host/$folder/walkthrough.json" --state-output "projects/snap_defuse/build-host/$folder/replay.json"
    } elseif ($Mode -eq 'replay') {
        $folder = 'm3'
        python mosaico.py game sim --project projects/snap_defuse --headless --frames 993 --scenario projects/snap_defuse/tools/simulator/walkthrough.json --state-output projects/snap_defuse/build-host/replay.json
    } else {
        python mosaico.py game sim --project projects/snap_defuse --listen 127.0.0.1 --port $Port
    }
    if ($LASTEXITCODE -ne 0) {throw "Game simulator exited with code $LASTEXITCODE"}
    if ($Mode -in 'replay','firewall','runes','tactile','sync','combo','master','maze') {
        $build = Join-Path $project 'build-host'
        $replay = if ($folder -eq 'm3') { 'replay.json' } else { "$folder/replay.json" }
        $success = if ($folder -eq 'm3') { 'm3/05-success.png' } else { "$folder/09-success.png" }
        $state = Get-Content -LiteralPath (Join-Path $build $replay) -Raw -Encoding UTF8 | ConvertFrom-Json
        $expectedMask = if ($folder -in 'master','maze') { 15 } elseif ($folder -eq 'combo') { 7 } else { 3 }
        if ($state.phase -ne 'result' -or $state.result -ne 1 -or $state.solved -ne $expectedMask -or
            $state.vents -ne 2 -or $state.errors -ne 0 -or $state.replica[0] -ne $state.replica[1]) {
            throw 'Walkthrough failed to finish in sync with zero errors.'
        }
        $expected = Join-Path $build "$folder/end.json"
        if (Test-Path -LiteralPath $expected) {
            $live = Get-Content -LiteralPath $expected -Raw -Encoding UTF8 | ConvertFrom-Json
            $actualFrame = Get-FileHash -LiteralPath (Join-Path $build 'frame.png')
            $liveFrame = Get-FileHash -LiteralPath (Join-Path $build $success)
            if ($live.state_hash -ne $state.state_hash -or $actualFrame.Hash -ne $liveFrame.Hash) {
                throw "Replay mismatch for $folder. Regenerate its test frames with the current build."
            }
            Write-Output "Verified matching state $($state.state_hash) and frame $($actualFrame.Hash)"
        }
    }
} finally {
    $env:SNAP_DEFUSE_SAVE=$previousSave
    $env:SNAP_DEFUSE_DEMO=$previousDemo
    Pop-Location
}
