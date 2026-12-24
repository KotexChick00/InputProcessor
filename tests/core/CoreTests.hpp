#pragma once
#include "../TestHarness.hpp"
#include <vector>

// The tests of test_core, one function per file of this folder. A new test goes into the list at the end of its
// file, and so does a temporary one (_temp_, see CLAUDE.md) until its change is confirmed.
std::vector<TestCase> GetServiceTests();
std::vector<TestCase> GetMemoryTests();
std::vector<TestCase> GetApplicationAndInputTests();
std::vector<TestCase> GetNodeAndTransformTests();
std::vector<TestCase> GetScriptTests();
std::vector<TestCase> GetSkyboxAndEnvironmentTests();
std::vector<TestCase> GetLightAndShadowTests();
std::vector<TestCase> GetSkinningTests();
