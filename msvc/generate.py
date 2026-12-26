"""Regenerates msvc/*.vcxproj, engine.vcxproj.filters and InputProcessor.slnx from the same source
lists as CMakeLists.txt. Run it after adding/removing files: python msvc/generate.py
Shared compiler/linker settings live in msvc/InputProcessor.props (not generated)."""
import glob, os, uuid
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'msvc')
os.makedirs(OUT, exist_ok=True)
os.chdir(ROOT)


def g(*pats):
    r = []
    for p in pats:
        r += glob.glob(p, recursive=True)
    return sorted(set(x.replace('/', '\\') for x in r))


# Keep in sync with CMakeLists.txt: same lists as (ENGINE_SOURCES + the explicit files).
src = g('Core/Application/*.cpp', 'Core/Input/Wx/*.cpp', 'Core/Window/Wx/*.cpp',
        'Core/Systems/Renderer/Opengl/*.cpp', 'Core/Systems/Renderer/Components/*.cpp',
        'Core/Systems/Renderer/Environment/*.cpp', 'Core/Systems/Renderer/Material/*.cpp', 'Core/Systems/Renderer/Resource/CubeMapLayout/*.cpp', 'Core/Systems/Renderer/Shadow/*.cpp', 'Core/Systems/Renderer/Shadow/Opengl/*.cpp', 'Core/Systems/Renderer/Skinning/*.cpp', 'Core/Systems/Transform/*.cpp', 'Core/Systems/Script/*.cpp',
        'Core/Systems/Animation/*.cpp', 'Core/Systems/Animation/Interpolation/*.cpp', 'Core/Systems/Animation/Property/*.cpp',
        'Core/Systems/Animation/StateMachine/*.cpp', 'Core/Systems/Animation/StateMachine/Condition/*.cpp',
        'Core/Logger/*.cpp', 'Core/Logger/SpdLog/*.cpp', 'Core/Memory/*.cpp', 'Core/ECS/*.cpp', 'Core/Scene/*.cpp',
        'Domain/Camera/OrbitCamera/*.cpp', 'Domain/Camera/OrbitCamera/States/*.cpp',
        'Domain/Model/Formats/*.cpp', 'Domain/Model/Formats/Gltf/*.cpp', 'Domain/Model/Formats/Stl/*.cpp', 'Domain/Model/Formats/Ply/*.cpp', 'Domain/Model/Formats/Obj/*.cpp', 'Domain/Model/Importers/*.cpp', 'Domain/Model/Exporters/*.cpp', 'Domain/Model/Fallback/Assimp/*.cpp',
        'Core/Window/WindowPlatformFactory.cpp', 'Core/Systems/Renderer/RendererPlatformFactory.cpp',
        'Core/Systems/Renderer/RendererSystem.cpp', 'Core/Systems/Renderer/CameraManager.cpp',
        'Core/Systems/Renderer/LightManager.cpp', 'Domain/Model/RenderModel.cpp', 'Domain/Model/AdsMaterial.cpp', 'Domain/Model/AnimationTrackReader.cpp', 'Domain/Model/ModelNodeBuilder.cpp', 'Domain/Model/NodeTreeReader.cpp',
        'Library/Glad/src/glad.c')
excluded = ('Core\\Input\\GLFW', 'Core\\Window\\GLFW', 'Core\\UI')
hdr = [h for h in g('Core/**/*.hpp', 'Core/**/*.h', 'Domain/**/*.hpp', 'Domain/**/*.h', 'Library/Glad/include/**/*.h')
       if not h.startswith(excluded)]


def guid(name):
    return '{' + str(uuid.uuid5(uuid.NAMESPACE_URL, 'InputProcessor/' + name)).upper() + '}'


def project(name, kind, sources, headers=(), refs=(), extra=''):
    configs = ''.join(f'''    <ProjectConfiguration Include="{c}|x64">
      <Configuration>{c}</Configuration>
      <Platform>x64</Platform>
    </ProjectConfiguration>
''' for c in ('Debug', 'Release'))
    cfgprops = ''
    for c in ('Debug', 'Release'):
        wpo = '\n    <WholeProgramOptimization>true</WholeProgramOptimization>' if c == 'Release' else ''
        cfgprops += f'''  <PropertyGroup Condition="'$(Configuration)'=='{c}'" Label="Configuration">
    <ConfigurationType>{kind}</ConfigurationType>
    <UseDebugLibraries>{'true' if c == 'Debug' else 'false'}</UseDebugLibraries>
    <PlatformToolset>v145</PlatformToolset>
    <CharacterSet>Unicode</CharacterSet>{wpo}
  </PropertyGroup>
'''

    def items(tag, files):
        return ''.join(f'    <{tag} Include="$(IPRoot){f}" />\n' for f in files)

    refitems = ''.join(f'''    <ProjectReference Include="{r}.vcxproj">
      <Project>{guid(r)}</Project>
    </ProjectReference>
''' for r in refs)
    groups = ''
    if sources:
        groups += '  <ItemGroup>\n' + items('ClCompile', sources) + '  </ItemGroup>\n'
    if headers:
        groups += '  <ItemGroup>\n' + items('ClInclude', headers) + '  </ItemGroup>\n'
    if refitems:
        groups += '  <ItemGroup>\n' + refitems + '  </ItemGroup>\n'
    return f'''<?xml version="1.0" encoding="utf-8"?>
<!-- Mirrors the "{name}" target of CMakeLists.txt. Shared settings: InputProcessor.props. -->
<Project DefaultTargets="Build" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup Label="ProjectConfigurations">
{configs}  </ItemGroup>
  <PropertyGroup Label="Globals">
    <VCProjectVersion>18.0</VCProjectVersion>
    <Keyword>Win32Proj</Keyword>
    <ProjectGuid>{guid(name)}</ProjectGuid>
    <RootNamespace>{name}</RootNamespace>
    <ProjectName>{name}</ProjectName>
    <WindowsTargetPlatformVersion>10.0</WindowsTargetPlatformVersion>
  </PropertyGroup>
  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.Default.props" />
{cfgprops}  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.props" />
  <ImportGroup Label="PropertySheets">
    <Import Project="$(UserRootDir)\\Microsoft.Cpp.$(Platform).user.props" Condition="exists('$(UserRootDir)\\Microsoft.Cpp.$(Platform).user.props')" Label="LocalAppDataPlatform" />
    <Import Project="InputProcessor.props" />
  </ImportGroup>
{extra}{groups}  <Import Project="$(VCTargetsPath)\\Microsoft.Cpp.targets" />
</Project>
'''


def filters(files_by_tag):
    folders = set()
    entries = ''
    for tag, files in files_by_tag:
        entries += '  <ItemGroup>\n'
        for f in files:
            d = os.path.dirname(f)
            parts = d.split('\\')
            for i in range(1, len(parts) + 1):
                folders.add('\\'.join(parts[:i]))
            entries += f'''    <{tag} Include="$(IPRoot){f}">
      <Filter>{d}</Filter>
    </{tag}>
'''
        entries += '  </ItemGroup>\n'
    fl = ''.join(f'''    <Filter Include="{d}">
      <UniqueIdentifier>{guid('filter/' + d)}</UniqueIdentifier>
    </Filter>
''' for d in sorted(folders))
    return f'''<?xml version="1.0" encoding="utf-8"?>
<Project ToolsVersion="4.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup>
{fl}  </ItemGroup>
{entries}</Project>
'''


def write(path, text):
    with open(path, 'w', encoding='utf-8', newline='\r\n') as f:
        f.write(text)


write(os.path.join(OUT, 'engine.vcxproj'), project('engine', 'StaticLibrary', src, hdr))
write(os.path.join(OUT, 'engine.vcxproj.filters'), filters([('ClCompile', src), ('ClInclude', hdr)]))

demo_extra = '''  <PropertyGroup>
    <LocalDebuggerWorkingDirectory>$(IPRoot)</LocalDebuggerWorkingDirectory>
  </PropertyGroup>
'''
write(os.path.join(OUT, 'DomainDemo.vcxproj'), project('DomainDemo', 'Application', ['main.cpp'], refs=['engine'], extra=demo_extra))

test_extra = demo_extra + '''  <ItemDefinitionGroup>
    <ClCompile>
      <!-- Tests use assert: NDEBUG is removed in every configuration (/UNDEBUG in CMake). -->
      <PreprocessorDefinitions>TEST_ASSET_DIR="$(IPRoot.Replace('\\','/'))tests/assets";%(PreprocessorDefinitions)</PreprocessorDefinitions>
      <UndefinePreprocessorDefinitions>NDEBUG;%(UndefinePreprocessorDefinitions)</UndefinePreprocessorDefinitions>
    </ClCompile>
  </ItemDefinitionGroup>
'''
tests = ['test_core', 'test_animation', 'test_engine_logic', 'test_wx_integration']
# Every test is one file, plus the folder of its tests (same list as CMakeLists.txt).
test_src = {t: [f'tests\\{t}.cpp'] for t in tests}
for folder in ['core', 'animation', 'engine_logic']:
    test_src[f'test_{folder}'] += g(f'tests/{folder}/**/*.cpp')
# test_wx_integration also runs the Editor with its real window, built from its sources without its main().
test_src['test_wx_integration'] += [f for f in g('Editor/**/*.cpp') if f != 'Editor\\main.cpp']
test_extras = {t: test_extra for t in tests}
test_extras['test_wx_integration'] += '''  <ItemDefinitionGroup>
    <ClCompile>
      <!-- Editor headers are included as <Editor/...>. -->
      <AdditionalIncludeDirectories>$(IPRoot);%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
      <PreprocessorDefinitions>INPUTPROCESSOR_BUILD_EDITOR;%(PreprocessorDefinitions)</PreprocessorDefinitions>
    </ClCompile>
  </ItemDefinitionGroup>
'''
for t in tests:
    write(os.path.join(OUT, f'{t}.vcxproj'), project(t, 'Application', test_src[t], refs=['engine'], extra=test_extras[t]))

# test_editor: Editor logic without a window or GL, built from these Editor sources (same list as CMakeLists.txt).
editor_test_src = ['tests\\test_editor.cpp'] + g('tests/editor/**/*.cpp') + [
    'Editor\\Animation\\AnimationEditing.cpp', 'Editor\\Animation\\AnimatorGraphLayout.cpp', 'Editor\\Animation\\AnimatorSelection.cpp', 'Editor\\Animation\\TrackTargets.cpp', 'Editor\\Assets\\TextureLibrary.cpp', 'Editor\\Gizmo\\GizmoMeshes.cpp', 'Editor\\Gizmo\\LightGizmo.cpp',
    'Editor\\Gizmo\\SelectionBoundsGizmo.cpp', 'Editor\\Gizmo\\TransformGizmo.cpp', 'Editor\\History\\ComponentRecorders.cpp', 'Editor\\History\\ControllerRecord.cpp', 'Editor\\History\\HistoryStack.cpp',
    'Editor\\History\\SceneHistory.cpp', 'Editor\\History\\SceneNodeIds.cpp', 'Editor\\History\\SceneRecord.cpp', 'Editor\\History\\SceneStep.cpp',
    'Editor\\Scene\\MeshPrimitives.cpp',
    'Editor\\Scene\\ModelExport.cpp', 'Editor\\Scene\\ModelImport.cpp', 'Editor\\Scene\\NodeBounds.cpp', 'Editor\\Scene\\NodePresets.cpp', 'Editor\\Viewport\\FrameStatistics.cpp', 'Editor\\Viewport\\ViewportPicker.cpp']
test_editor_extra = test_extra + '''  <ItemDefinitionGroup>
    <ClCompile>
      <!-- Editor headers are included as <Editor/...>. -->
      <AdditionalIncludeDirectories>$(IPRoot);%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
  </ItemDefinitionGroup>
'''
write(os.path.join(OUT, 'test_editor.vcxproj'), project('test_editor', 'Application', editor_test_src, refs=['engine'], extra=test_editor_extra))

# Editor: its own project in InputProcessor.slnx.
editor_src = g('Editor/**/*.cpp')
editor_hdr = g('Editor/**/*.hpp')
editor_extra = demo_extra + '''  <ItemDefinitionGroup>
    <ClCompile>
      <!-- Editor headers are included as <Editor/...>. -->
      <AdditionalIncludeDirectories>$(IPRoot);%(AdditionalIncludeDirectories)</AdditionalIncludeDirectories>
    </ClCompile>
  </ItemDefinitionGroup>
'''
write(os.path.join(OUT, 'Editor.vcxproj'), project('Editor', 'Application', editor_src, editor_hdr, refs=['engine'], extra=editor_extra))
write(os.path.join(OUT, 'Editor.vcxproj.filters'), filters([('ClCompile', editor_src), ('ClInclude', editor_hdr)]))

sln = '<Solution>\n  <Configurations>\n    <Platform Name="x64" />\n  </Configurations>\n'
sln += f'  <Project Path="msvc/DomainDemo.vcxproj" Id="{guid("DomainDemo")[1:-1].lower()}" />\n'
sln += f'  <Project Path="msvc/Editor.vcxproj" Id="{guid("Editor")[1:-1].lower()}" />\n'
sln += f'  <Project Path="msvc/engine.vcxproj" Id="{guid("engine")[1:-1].lower()}" />\n'
sln += '  <Folder Name="/tests/">\n'
for t in tests + ['test_editor']:
    sln += f'    <Project Path="msvc/{t}.vcxproj" Id="{guid(t)[1:-1].lower()}" />\n'
sln += '  </Folder>\n</Solution>\n'
write(os.path.join(ROOT, 'InputProcessor.slnx'), sln)
print(len(src), 'sources,', len(hdr), 'headers')
