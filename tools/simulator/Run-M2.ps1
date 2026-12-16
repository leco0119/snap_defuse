# Run the project-local Raylib Lite dual-screen simulator. Never opens a board.
[CmdletBinding()]
param(
    [ValidateSet('play','check','replay')][string]$Mode='play',
    [ValidateRange(1024,65535)][int]$Port=8462
)
# Keep existing simulator shortcuts working with the current scenario.
& (Join-Path $PSScriptRoot 'Run-M3.ps1') @PSBoundParameters
