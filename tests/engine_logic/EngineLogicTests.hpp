#pragma once
#include <vector>

struct TestCase
{
    const char* Name;
    void (*Run)();
};

// The tests of test_engine_logic, one function per file of this folder. A new test goes into the list at the end of its
// file, and so does a temporary one (_temp_, see CLAUDE.md) until its change is confirmed.
std::vector<TestCase> GetCameraAndInputTests();
std::vector<TestCase> GetMaterialTests();
std::vector<TestCase> GetSceneImportTests();
std::vector<TestCase> GetSceneImportLightTests();
std::vector<TestCase> GetSceneImportMaterialTests();
std::vector<TestCase> GetSceneImportTextureTests();
std::vector<TestCase> GetAssimpCameraTests();
std::vector<TestCase> GetAssimpAnimationTests();
std::vector<TestCase> GetAssimpSkinTests();
std::vector<TestCase> GetAssimpPbrTests();
std::vector<TestCase> GetAssimpPbrFbxTests();
std::vector<TestCase> GetNormalMapTests();
std::vector<TestCase> GetGltfFileTests();
std::vector<TestCase> GetGltfImportTests();
std::vector<TestCase> GetGltfImportTextureTests();
std::vector<TestCase> GetGltfImportAnimationTests();
std::vector<TestCase> GetGltfSkinTests();
std::vector<TestCase> GetGltfExportSkinTests();
std::vector<TestCase> GetGltfMaterialTests();
std::vector<TestCase> GetGltfExportTests();
std::vector<TestCase> GetGltfExportFileTests();
std::vector<TestCase> GetNodeTreeTests();
std::vector<TestCase> GetNodeTreeAnimationTests();
std::vector<TestCase> GetNodeTreeCameraTests();
std::vector<TestCase> GetStlExportTests();
std::vector<TestCase> GetStlImportTests();
std::vector<TestCase> GetPlyImportTests();
std::vector<TestCase> GetPlyImportSceneTests();
std::vector<TestCase> GetPlyExportTests();
std::vector<TestCase> GetObjImportTests();
std::vector<TestCase> GetObjImportMaterialTests();
std::vector<TestCase> GetObjReaderTests();
std::vector<TestCase> GetObjExportTests();
std::vector<TestCase> GetObjExportMaterialTests();
std::vector<TestCase> GetFormatHelperTests();
