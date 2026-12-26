#pragma once
#include "../TestHarness.hpp"
#include <vector>

// The tests of test_editor, one function per file of this folder. A new test goes into the list at the end of its
// file, and so does a temporary one (_temp_, see CLAUDE.md) until its change is confirmed.
std::vector<TestCase> GetHistoryStackTests();
std::vector<TestCase> GetComponentRecordersTests();
std::vector<TestCase> GetControllerRecordTests();
std::vector<TestCase> GetSceneHistoryTests();
std::vector<TestCase> GetSceneHistoryAnimationTests();
std::vector<TestCase> GetScenePrimitivesTests();
std::vector<TestCase> GetAnimationTests();
std::vector<TestCase> GetViewportTests();
std::vector<TestCase> GetGizmoTests();
std::vector<TestCase> GetTextureTests();
std::vector<TestCase> GetModelImportTests();
std::vector<TestCase> GetModelExportTests();
std::vector<TestCase> GetModelExportSkinTests();
