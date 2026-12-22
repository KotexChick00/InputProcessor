#pragma once

// Call it first in main(): a test that fails ends the program by itself, with the message on stderr and an exit code
// other than 0. Without it, the debug C runtime of MSVC reports a failed assert() or an abort() in a dialog and waits
// for someone to close it: the program hangs, and ctest only says "Timeout".
#ifdef _MSC_VER
    #include <crtdbg.h>
    #include <cstdlib>

inline void ExitOnFailure()
{
    _set_error_mode(_OUT_TO_STDERR);                              // assert()
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // abort(), std::terminate()
    // Checks of the C runtime and of the standard library (e.g. a vector index out of range)
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
}
#else
inline void ExitOnFailure() {}
#endif
