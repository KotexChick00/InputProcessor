// Headless test program for the CoreEngine module (Core/).
//
// Covers: EventDispatcher, Logger, Time, Memory allocators, Wx input state machines
// and the Application loop (driven by an injected fake window + fake renderer platform, so no
// display or OpenGL context is needed).
//
// Usage:
//   test_core            run every test
//   test_core <filter>   run only tests whose name contains <filter> (e.g. "Memory")
//
// The tests are in tests/core/, one file per subject; this file only runs them.

#include "ExitOnFailure.hpp"
#include "core/CoreTests.hpp"

int main(int argc, char** argv)
{
    ExitOnFailure();
    return RunTests(
        {GetServiceTests,
         GetMemoryTests,
         GetApplicationAndInputTests,
         GetNodeAndTransformTests,
         GetScriptTests,
         GetSkyboxAndEnvironmentTests,
         GetLightAndShadowTests,
         GetSkinningTests},
        argc,
        argv
    );
}
