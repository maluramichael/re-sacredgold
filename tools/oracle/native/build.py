"""Builds hook.dll (32 bit, like Sacred.exe) next to its source. Needs Visual Studio 2022 with C++.

    uv run --no-project python -I tools/oracle/native/build.py
"""
from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

FOLDER = Path(__file__).resolve().parent
COMMAND = "cl /nologo /W3 /O2 /MT /LD /EHsc /std:c++17 hook.cpp user32.lib gdi32.lib winmm.lib dxguid.lib && del hook.obj hook.exp hook.lib"


def main() -> None:
    if sys.platform != "win32":
        sys.exit("hook.dll is built on Windows with Visual Studio 2022, the original runs there")
    # The Build Tools without the editor install below the x86 folder.
    found = [bat for folder in ("ProgramFiles", "ProgramFiles(x86)")
             for bat in Path(os.environ[folder]).glob("Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/vcvars32.bat")]
    if not found:
        sys.exit("vcvars32.bat not found")
    # One string for cmd: it has its own rules for quotes, a list would be quoted the C way.
    if subprocess.run(f'cmd /c ""{found[0]}" >nul && {COMMAND}"', cwd=FOLDER).returncode:
        sys.exit("build failed")


if __name__ == "__main__":
    main()
