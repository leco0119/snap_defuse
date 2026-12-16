@echo off
"%~dp0..\..\..\.codex-runs\host-cc\ziglang\zig.exe" cc -target x86_64-windows-gnu -Wl,--export-all-symbols %* -Wno-error=misleading-indentation
