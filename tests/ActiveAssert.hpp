#pragma once

// assert() that also works in a Release build, where the build system defines NDEBUG: without it every check of the
// tests would do nothing. Include it before any other header.
#ifdef NDEBUG
    #undef NDEBUG
#endif
#include <cassert>
