// CRT-Meldungen (assert, Iteratorprüfung und /RTC1 im Leck-Build, abort, Absturz) gehen nach stderr statt in ein
// Fenster: ein Dialog hielte den unbeaufsichtigten Lauf an und käme in den Vordergrund (HANDBUCH.md Abschnitt 18).
#include <windows.h>

#include <crtdbg.h>

#include <cstdlib>

namespace {

const struct QuietCrt {
    QuietCrt() {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        _set_error_mode(_OUT_TO_STDERR);
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#ifdef _DEBUG
        _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
        _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif
    }
} g_quiet_crt;

}  // namespace
