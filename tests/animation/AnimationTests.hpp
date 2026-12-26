#pragma once
#include "../TestHarness.hpp"
#include <vector>

// The tests of test_animation, one function per file of this folder. A new test goes into the list at the end of its
// file, and so does a temporary one (_temp_, see CLAUDE.md) until its change is confirmed.
std::vector<TestCase> GetClipTests();
std::vector<TestCase> GetAnimatablePropertyTests();
std::vector<TestCase> GetStateMachineTests();
std::vector<TestCase> GetAnimatorCrossFadeTests();
std::vector<TestCase> GetAnimatorStopTests();
std::vector<TestCase> GetAnimationSystemTests();
