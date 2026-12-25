# Builds hook.dll (32 bit, like Sacred.exe) next to its source. Needs Visual Studio 2022 with C++.
$ErrorActionPreference = 'Stop'
$vc = Get-ChildItem "$env:ProgramFiles\Microsoft Visual Studio\2022\*\VC\Auxiliary\Build\vcvars32.bat" | Select-Object -First 1
if (-not $vc) { throw 'vcvars32.bat not found' }
cmd /c "`"$($vc.FullName)`" >nul && cd /d `"$PSScriptRoot`" && cl /nologo /W3 /O2 /MT /LD /EHsc hook.cpp user32.lib gdi32.lib winmm.lib dxguid.lib && del hook.obj hook.exp hook.lib"
if ($LASTEXITCODE -ne 0) { throw 'build failed' }
