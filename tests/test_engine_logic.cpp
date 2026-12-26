#include "ExitOnFailure.hpp"
#include "engine_logic/EngineLogicTests.hpp"
#include <iostream>
#include <string_view>

int main(int argc, char** argv)
{
    ExitOnFailure();

    std::vector<TestCase> tests;
    for (const auto getTests :
         {GetCameraAndInputTests,
          GetMaterialTests,
          GetSceneImportTests,
          GetSceneImportLightTests,
          GetSceneImportMaterialTests,
          GetSceneImportTextureTests,
          GetAssimpCameraTests,
          GetAssimpAnimationTests,
          GetAssimpSkinTests,
          GetAssimpPbrTests,
          GetAssimpPbrFbxTests,
          GetNormalMapTests,
          GetGltfFileTests,
          GetGltfImportTests,
          GetGltfImportTextureTests,
          GetGltfImportAnimationTests,
          GetGltfSkinTests,
          GetGltfExportSkinTests,
          GetGltfMaterialTests,
          GetGltfExportTests,
          GetGltfExportFileTests,
          GetNodeTreeTests,
          GetNodeTreeAnimationTests,
          GetNodeTreeCameraTests,
          GetStlImportTests,
          GetStlExportTests,
          GetPlyImportTests,
          GetPlyImportSceneTests,
          GetPlyExportTests,
          GetObjImportTests,
          GetObjImportMaterialTests,
          GetObjReaderTests,
          GetObjExportTests,
          GetObjExportMaterialTests,
          GetFormatHelperTests})
    {
        const std::vector<TestCase> group = getTests();
        tests.insert(tests.end(), group.begin(), group.end());
    }

    // Optional name filter (substring), like test_core and test_editor: test_engine_logic Geometry
    const std::string_view filter = argc > 1 ? argv[1] : "";
    std::cout << "========================================\n";
    std::cout << "   RUNNING UNIT TESTS FOR TASKS LOGIC   \n";
    std::cout << "========================================\n";

    int ran = 0;
    for (const TestCase& test : tests)
    {
        if (!filter.empty() && std::string_view(test.Name).find(filter) == std::string_view::npos)
        {
            continue;
        }
        test.Run();
        ++ran;
    }
    if (ran == 0)
    {
        std::cerr << "No test matches the filter '" << filter << "'\n";
        return 1;
    }

    std::cout << "========================================\n";
    std::cout << "   " << ran << " LOGIC TEST(S) PASSED SUCCESSFULLY!\n";
    std::cout << "========================================\n";
    return 0;
}
