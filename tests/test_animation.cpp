// Headless test program for the animation system (Core/Systems/Animation/): key interpolation, tracks, the
// animatable property registry, clips, the Animator state machine (conditions, transitions, cross fade) and
// the AnimationSystem. No window or OpenGL context is needed.
//
// Usage:
//   test_animation            run every test
//   test_animation <filter>   run only tests whose name contains <filter> (e.g. "CrossFade")
//
// The tests are in tests/animation/, one file per subject; this file only runs them.

#include "ExitOnFailure.hpp"
#include "animation/AnimationTests.hpp"

int main(int argc, char** argv)
{
    ExitOnFailure();
    return RunTests(
        {GetClipTests,
         GetAnimatablePropertyTests,
         GetStateMachineTests,
         GetAnimatorCrossFadeTests,
         GetAnimatorStopTests,
         GetAnimationSystemTests},
        argc,
        argv
    );
}
