# Starts the original Sacred.exe 2.28 invisibly for an oracle run (Windows only): a copy of the game on a hidden
# desktop, hook.dll injected (hook.cpp lists the commands), job object with a memory limit, a time limit, and a
# watchdog that ends the run if a window of the game shows up on the visible desktop or takes the foreground.
#   uv run --no-project python -I tools/oracle/native/run.py <game copy> <output dir> [--seconds 600]
#       [--scenario file] [--from <installed GOG game>] [--movies] [--put <file> <path in the game>]
#       [--no-heroes]
# Pictures are written as BMP and turned into PNG when the run ends. Record into .local/oracle-native/<name> and compare
# as docs/slice.md says.
# The game copy must be a throwaway one: the game writes settings and save games into it.
# Commands go to <output dir>/cmd.txt (the scenario is copied there; more lines can be appended while it runs),
# answers to <output dir>/log.txt. Build hook.dll first: build.py in this folder.
import argparse
import ctypes as C
import ctypes.wintypes as W
import os
import re
import shutil
import struct
import sys
import time
import zlib

k32 = C.WinDLL("kernel32", use_last_error=True)
u32 = C.WinDLL("user32", use_last_error=True)


class STARTUPINFO(C.Structure):
    _fields_ = [("cb", W.DWORD), ("lpReserved", W.LPWSTR), ("lpDesktop", W.LPWSTR), ("lpTitle", W.LPWSTR)] + \
        [(n, W.DWORD) for n in ("dwX", "dwY", "dwXSize", "dwYSize", "dwXCountChars", "dwYCountChars",
                                "dwFillAttribute", "dwFlags")] + \
        [("wShowWindow", W.WORD), ("cbReserved2", W.WORD), ("lpReserved2", C.c_void_p)] + \
        [(n, W.HANDLE) for n in ("hStdInput", "hStdOutput", "hStdError")]


class PROCESS_INFORMATION(C.Structure):
    _fields_ = [("hProcess", W.HANDLE), ("hThread", W.HANDLE), ("dwProcessId", W.DWORD), ("dwThreadId", W.DWORD)]


class BASIC_LIMIT(C.Structure):
    _fields_ = [("PerProcessUserTimeLimit", C.c_int64), ("PerJobUserTimeLimit", C.c_int64), ("LimitFlags", W.DWORD),
                ("MinimumWorkingSetSize", C.c_size_t), ("MaximumWorkingSetSize", C.c_size_t),
                ("ActiveProcessLimit", W.DWORD), ("Affinity", C.c_size_t), ("PriorityClass", W.DWORD),
                ("SchedulingClass", W.DWORD)]


class EXTENDED_LIMIT(C.Structure):
    _fields_ = [("BasicLimitInformation", BASIC_LIMIT), ("IoInfo", C.c_uint64 * 6),
                ("ProcessMemoryLimit", C.c_size_t), ("JobMemoryLimit", C.c_size_t),
                ("PeakProcessMemoryUsed", C.c_size_t), ("PeakJobMemoryUsed", C.c_size_t)]


k32.CreateProcessW.argtypes = [W.LPCWSTR, W.LPWSTR, C.c_void_p, C.c_void_p, W.BOOL, W.DWORD, C.c_void_p, W.LPCWSTR,
                               C.c_void_p, C.c_void_p]
k32.VirtualAllocEx.restype = C.c_void_p
k32.VirtualAllocEx.argtypes = [W.HANDLE, C.c_void_p, C.c_size_t, W.DWORD, W.DWORD]
k32.WriteProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p]
k32.CreateRemoteThread.restype = W.HANDLE
k32.CreateRemoteThread.argtypes = [W.HANDLE, C.c_void_p, C.c_size_t, C.c_void_p, C.c_void_p, W.DWORD, C.c_void_p]
k32.GetProcAddress.restype = C.c_void_p
k32.GetProcAddress.argtypes = [W.HMODULE, C.c_char_p]
k32.GetModuleHandleW.restype = W.HMODULE
k32.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]
k32.CreateJobObjectW.restype = W.HANDLE
k32.SetInformationJobObject.argtypes = [W.HANDLE, C.c_int, C.c_void_p, W.DWORD]
k32.AssignProcessToJobObject.argtypes = [W.HANDLE, W.HANDLE]
k32.TerminateJobObject.argtypes = [W.HANDLE, W.UINT]
u32.CreateDesktopW.restype = W.HANDLE
u32.CreateDesktopW.argtypes = [W.LPCWSTR, W.LPCWSTR, C.c_void_p, W.DWORD, W.DWORD, C.c_void_p]
u32.GetForegroundWindow.restype = W.HWND
u32.GetWindowThreadProcessId.argtypes = [W.HWND, C.POINTER(W.DWORD)]
u32.IsWindowVisible.argtypes = [W.HWND]
ENUM = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)


def check(ok, what):
    if not ok:
        raise OSError(C.get_last_error(), what)
    return ok


def pid_of(hwnd):
    pid = W.DWORD()
    u32.GetWindowThreadProcessId(hwnd, C.byref(pid))
    return pid.value


def visible_window(pid):
    """A visible window of the process on the desktop of this thread (the one the user sees)."""
    found = []

    @ENUM
    def each(hwnd, _):
        if pid_of(hwnd) == pid and u32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    u32.EnumWindows(each, 0)
    return bool(found) or pid_of(u32.GetForegroundWindow()) == pid


def to_png(bmp):
    """The hook's BMP (32 bit, top down, 54 byte header) as <name>.png next to it."""
    with open(bmp, "rb") as f:
        data = f.read()
    w, h = struct.unpack_from("<ii", data, 18)
    h = -h
    if len(data) != 54 + w * h * 4:
        print("picture cut off: %s" % bmp)
        return
    rows = bytearray()
    for y in range(h):
        row = data[54 + y * w * 4:54 + (y + 1) * w * 4]
        rgb = bytearray(w * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = row[2::4], row[1::4], row[0::4]
        rows += b"\0" + rgb
    with open(bmp[:-4] + ".png", "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        for tag, chunk in ((b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)),
                           (b"IDAT", zlib.compress(bytes(rows), 6)), (b"IEND", b"")):
            f.write(struct.pack(">I", len(chunk)) + tag + chunk + struct.pack(">I", zlib.crc32(tag + chunk)))
    os.remove(bmp)


def prepare(source, game, heroes=True):
    """A throwaway copy of an installed game: large read only folders as hard links, the GOG hero templates as
    Underworld heroes, settings for a window without sound and films."""
    for root, _, files in os.walk(source):
        rel = os.path.relpath(root, source)
        os.makedirs(os.path.join(game, rel), exist_ok=True)
        for name in files:
            a, b = os.path.join(root, name), os.path.join(game, rel, name)
            if rel.split(os.sep)[0].lower() in ("pak", "movie", "mp3", "font"):
                try:
                    os.link(a, b)
                except OSError:  # another drive
                    shutil.copy2(a, b)
            else:
                shutil.copy2(a, b)
    # An unpacked setup keeps templates and settings below __support, an installed game has them in place.
    templates = os.path.join(game, "__support", "save", "save")
    if heroes and os.path.isdir(templates):
        shutil.copytree(templates, os.path.join(game, "save"), dirs_exist_ok=True)
    settings = os.path.join(game, "__support", "app", "Settings.cfg")
    if not os.path.isfile(settings):
        settings = os.path.join(game, "Settings.cfg")
    with open(settings, encoding="latin-1") as f:
        text = f.read()
    for key, value in (("FULLSCREEN", 0), ("SOUND", 0), ("SHOWMOVIE", 0)):
        text = re.sub(r"(?m)^%s : .*$" % key, "%s : %d" % (key, value), text)
    with open(os.path.join(game, "Settings.cfg"), "w", encoding="latin-1", newline="\r\n") as f:
        f.write(text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("game")
    ap.add_argument("out")
    ap.add_argument("--seconds", type=int, default=600)
    ap.add_argument("--memory-mb", type=int, default=1536)
    ap.add_argument("--scenario")
    ap.add_argument("--from", dest="source", help="installed game to copy into <game copy> if that does not exist")
    ap.add_argument("--movies", action="store_true", help="play the logo and intro films as a normal start does")
    ap.add_argument("--put", nargs=2, action="append", default=[], metavar=("FILE", "PATH"),
                    help="copy a file into the game copy before the start, e.g. a save game to Save/GAME01.PAK")
    ap.add_argument("--no-heroes", action="store_true", help="a new game copy without the GOG hero templates")
    args = ap.parse_args()
    game, out = os.path.abspath(args.game), os.path.abspath(args.out)
    if args.source and not os.path.exists(game):
        prepare(args.source, game, not args.no_heroes)
    exe = os.path.join(game, "Sacred.exe")
    settings = os.path.join(game, "Settings.cfg")
    with open(settings, encoding="latin-1", newline="") as f:
        text = f.read()
    with open(settings, "w", encoding="latin-1", newline="") as f:
        text = re.sub(r"(?m)^SHOWMOVIE : \d+", "SHOWMOVIE : %d" % args.movies, text)
        # With a COMPAT_VIDEO entry the films go to a surface of their own that the hook does not see; without it
        # they are drawn as a textured quad into the back buffer like everything else (Movie_PlayLoop 0x6A0EA0).
        f.write(re.sub(r"(?m)^COMPAT_VIDEO : .*\n", "", text) if args.movies else text)
    for file, target in args.put:
        target = os.path.join(game, target)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(file, target)
    dll = os.path.join(os.path.dirname(os.path.abspath(__file__)), "hook.dll")
    if not os.path.isfile(dll):  # the game would run its whole time without a hook
        sys.exit("hook.dll is missing: run tools/oracle/native/build.py first")
    os.makedirs(out, exist_ok=True)
    cmd_file = os.path.join(out, "cmd.txt")
    if args.scenario:
        shutil.copyfile(args.scenario, cmd_file)
    else:
        open(cmd_file, "w").close()
    log = os.path.join(out, "log.txt")
    open(log, "w").close()
    os.environ.update(ORIG_LOG=log, ORIG_CMD=cmd_file, ORIG_OUT=out)

    desk_name = "re-sacredgold-orig-%d" % os.getpid()
    check(u32.CreateDesktopW(desk_name, None, None, 0, 0x10000000, None), "CreateDesktop")
    job = check(k32.CreateJobObjectW(None, None), "CreateJobObject")
    limit = EXTENDED_LIMIT()
    # process and job memory, kill on close, one process, die on unhandled exception
    limit.BasicLimitInformation.LimitFlags = 0x100 | 0x200 | 0x2000 | 0x8 | 0x400
    limit.BasicLimitInformation.ActiveProcessLimit = 1
    limit.ProcessMemoryLimit = limit.JobMemoryLimit = args.memory_mb << 20
    check(k32.SetInformationJobObject(job, 9, C.byref(limit), C.sizeof(limit)), "job limits")
    # no display change, no desktop switch, no system parameters, no exit windows
    ui = W.DWORD(0x10 | 0x40 | 0x08 | 0x80)
    check(k32.SetInformationJobObject(job, 4, C.byref(ui), C.sizeof(ui)), "job UI limits")

    k32.SetErrorMode(0x0001 | 0x0002 | 0x8000)
    si = STARTUPINFO()
    si.cb = C.sizeof(si)
    si.lpDesktop = "WinSta0\\" + desk_name
    pi = PROCESS_INFORMATION()
    line = C.create_unicode_buffer('"%s" win nosound%s' % (exe, "" if args.movies else " nomovie"))
    # suspended, below normal priority
    check(k32.CreateProcessW(exe, line, None, None, False, 0x4 | 0x4000, None, game, C.byref(si), C.byref(pi)),
          "CreateProcess")
    code = "setup failed"
    try:
        check(k32.AssignProcessToJobObject(job, pi.hProcess), "AssignProcessToJobObject")
        path = dll.encode("mbcs") + b"\0"
        remote = check(k32.VirtualAllocEx(pi.hProcess, None, len(path), 0x3000, 4), "VirtualAllocEx")
        check(k32.WriteProcessMemory(pi.hProcess, remote, path, len(path), None), "WriteProcessMemory")
        load = load_library_32()
        thread = check(k32.CreateRemoteThread(pi.hProcess, None, 0, load, remote, 0, None), "CreateRemoteThread")
        check(k32.WaitForSingleObject(thread, 30000) == 0, "injection timed out")
        print("pid %d, limit %d s, log %s" % (pi.dwProcessId, args.seconds, log), flush=True)
        k32.ResumeThread(pi.hThread)
        end = time.time() + args.seconds
        code = "time limit"
        while time.time() < end:
            if k32.WaitForSingleObject(pi.hProcess, 100) == 0:
                got = W.DWORD()
                k32.GetExitCodeProcess(pi.hProcess, C.byref(got))
                code = "game exited with 0x%x" % got.value
                break
            if visible_window(pi.dwProcessId):
                code = "VIOLATION: window on the visible desktop or in the foreground"
                break
    finally:
        k32.TerminateJobObject(job, 0)
        gone = k32.WaitForSingleObject(pi.hProcess, 10000) == 0
        check(k32.QueryInformationJobObject(job, 9, C.byref(limit), C.sizeof(limit), None), "job query")
        print("%s; process %d gone=%s, peak memory %d MB" %
              (code, pi.dwProcessId, gone, limit.PeakProcessMemoryUsed >> 20))
        with open(log, encoding="mbcs", errors="replace") as f:
            for bmp in re.findall(r" shot (.+\.bmp) \d+x\d+", f.read()):
                if os.path.exists(bmp):
                    to_png(bmp)


def load_library_32():
    """Address of LoadLibraryA in the 32 bit kernel32. The suspended target has no module list yet, so a short lived
    32 bit system process tells it: the base is the same in all 32 bit processes until the next boot."""
    import subprocess
    ps = os.path.join(os.environ["SystemRoot"], "SysWOW64", "WindowsPowerShell", "v1.0", "powershell.exe")
    script = ("Add-Type -Name K -Namespace W -MemberDefinition '"
              "[DllImport(\"kernel32\")] public static extern System.IntPtr GetModuleHandle(string n);"
              "[DllImport(\"kernel32\",CharSet=CharSet.Ansi)] public static extern System.IntPtr "
              "GetProcAddress(System.IntPtr m,string n);';"
              "[W.K]::GetProcAddress([W.K]::GetModuleHandle('kernel32.dll'),'LoadLibraryA').ToInt64()")
    out = subprocess.run([ps, "-NoProfile", "-NonInteractive", "-Command", script], capture_output=True, text=True,
                         timeout=60, creationflags=0x08000000)
    return int(out.stdout.strip())


if __name__ == "__main__":
    sys.exit(main())
