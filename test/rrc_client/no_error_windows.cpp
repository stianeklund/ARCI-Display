// Linked into every test program. A failed assertion, abort() or a crash is written to stderr and ends the program:
// a test run never opens a window and never waits for somebody to close one.
#ifdef _WIN32
#include <crtdbg.h>
#include <stdlib.h>
#include <windows.h>

#include <initializer_list>

namespace {

struct NoErrorWindows {
    NoErrorWindows()
    {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        _set_error_mode(_OUT_TO_STDERR);
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        for (const int report : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
            (void)report;  // The two calls are nothing in a build without the debug runtime
            _CrtSetReportMode(report, _CRTDBG_MODE_FILE);
            _CrtSetReportFile(report, _CRTDBG_FILE_STDERR);
        }
    }
} const no_error_windows;

}  // namespace
#endif
