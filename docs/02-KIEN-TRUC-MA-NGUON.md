# 02 — Kiến trúc và luồng mã nguồn

Tài liệu này mô tả **cái gì nằm ở đâu** và **chạy theo thứ tự nào**. Lý thuyết đằng sau (vì sao thiết kế như vậy) nằm ở [01-LY-THUYET-NEN-TANG.md](01-LY-THUYET-NEN-TANG.md). Các sơ đồ viết bằng [Mermaid](https://mermaid.js.org/); GitHub, VS Code (có extension Markdown Mermaid) và nhiều trình xem khác hiển thị trực tiếp.

## Mục lục

1. [Bức tranh tổng thể](#1-bức-tranh-tổng-thể)
2. [Bản đồ thư mục](#2-bản-đồ-thư-mục)
3. [Vòng đời ứng dụng](#3-vòng-đời-ứng-dụng)
4. [Một frame](#4-một-frame)
5. [ECS](#5-ecs)
6. [Cây cảnh và Script](#6-cây-cảnh-và-script)
7. [Renderer](#7-renderer)
8. [Cửa sổ, nhập liệu và sự kiện](#8-cửa-sổ-nhập-liệu-và-sự-kiện)
9. [Bộ nhớ](#9-bộ-nhớ)
10. [Domain: nhập và xuất model](#10-domain-nhập-và-xuất-model)
11. [Editor](#11-editor)
12. [Test](#12-test)
13. [Công thức mở rộng](#13-công-thức-mở-rộng)
14. [Quy ước và điểm cần lưu ý](#14-quy-ước-và-điểm-cần-lưu-ý)

---

## 1. Bức tranh tổng thể

Repo gồm một thư viện tĩnh `engine` và hai chương trình chạy trên nó, cộng năm bộ test.

```mermaid
flowchart TB
    subgraph Apps["Chương trình"]
        Editor["Editor<br/>trình xem/sửa cảnh"]
        Demo["DomainDemo<br/>cảnh mẫu main.cpp"]
    end
    subgraph Tests["Test"]
        T1["test_core"]
        T5["test_animation"]
        T2["test_engine_logic"]
        T3["test_editor"]
        T4["test_wx_integration"]
    end
    subgraph Domain["Domain/ (đọc model, camera cũ)"]
        Model["Model: ImportedScene,<br/>GltfSceneImporter,<br/>AssimpSceneImporter,<br/>ModelNodeBuilder,<br/>NodeTreeReader,<br/>GltfSceneExporter,<br/>StlSceneImporter,<br/>StlSceneExporter,<br/>PlySceneImporter,<br/>PlySceneExporter,<br/>ObjSceneImporter,<br/>ObjSceneExporter"]
        Cam["Camera: OrbitCamera,<br/>InputMap"]
    end
    subgraph Core["Core/ (thư viện engine, namespace CoreEngine)"]
        App["Application"]
        ECS["ECS + SystemManager"]
        Scene["Scene: Node"]
        Sys["Systems: Script, Animation,<br/>Transform, Renderer"]
        Plat["Window, Input, Event"]
        Misc["Memory, Logger, Time"]
    end
    Editor --> Domain
    Editor --> Core
    Demo --> Core
    Domain --> Core
    Tests --> Core
    Tests --> Domain
    Tests --> Editor
```

**Quy tắc phân tầng** (chi tiết trong CLAUDE.md): `Core/` ← `Domain/` ← `Editor/`. `Core/` không biết `Domain/` hay `Editor/`; `Domain/` không biết `Editor/`; Editor chỉ dùng `Domain/` để nhập model, qua `Editor/Scene/ModelImport`.

Ba nguyên tắc dựng nên toàn bộ thiết kế:

1. **Nội dung cảnh là `Node` có component**, logic là `Script`, vẽ qua `RendererSystem`.
2. **Client không bao giờ thấy các system**: `Application` không có accessor tới chúng; `Application::SetupSystems` đăng ký, `Application::Run` điều khiển vòng đời.
3. **Mọi thứ phụ thuộc API (OpenGL, wx) nằm sau interface** (`IRendererPlatform`, `IWindow`) và được tạo qua factory.

## 2. Bản đồ thư mục

| Thư mục | Nội dung | Namespace |
|---|---|---|
| `Core/Application/` | `Application`, `ApplicationConfiguration`, `GlobalMemoryManager` | `CoreEngine` |
| `Core/ECS/` | `Actor`, `EntityManager`, `ComponentManager`, `ComponentContainer`, `SystemManager`, `IComponent`, `ISystem`, `ECS.hpp` | `CoreEngine::ECS` |
| `Core/Scene/` | `Node` (cây cảnh), `NodeComponent` | `CoreEngine` |
| `Core/Systems/Transform/` | `TransformComponent` | `CoreEngine` |
| `Core/Systems/Script/` | `Script`, `ScriptComponent`, `ScriptSystem` | `CoreEngine` |
| `Core/Systems/Animation/` | `AnimationSystem`, `AnimatorComponent`, `AnimationClip`, `AnimationTrack`; `Property/` (thuộc tính animate được), `Interpolation/` (kiểu nội suy), `StateMachine/` (`AnimatorController`, state, transition, điều kiện). Chi tiết: [tài liệu 04](04-ANIMATION.md) | `CoreEngine` |
| `Core/Systems/Renderer/` | `RendererSystem`, `IRendererPlatform`, `CameraManager`, `LightManager`, `LightData`, `ShaderUniforms`, `ViewFrustum` | `CoreEngine` |
| `.../Renderer/Components/` | `MeshComponent`, `MeshData`, `MeshMaterialComponent`, `MeshConfigComponent`, `CameraComponent`, 3 loại đèn, `SkyboxComponent` | `CoreEngine` |
| `.../Renderer/Material/` | `IMaterialData`, `BaseLitMaterialData` (phần chung), `PhongMaterialData`, `PbrMaterialData`, tên uniform | `CoreEngine` |
| `.../Renderer/Resource/` | interface tài nguyên: `IShader`, `ITexture`, `IVertexBuffer`, `IIndexBuffer`, `IUniformBuffer`, `ICubeMap`, framebuffer (`IFrameBuffer` và `IFrameColorBuffer`, `IFrameDepthBuffer`, `IFrameDepthCubeBuffer`, `IFrameMultisampleBuffer`, `IFrameTextureAttachment`), `BaseResourceManager`, `BaseFrameBufferManager` | `CoreEngine` |
| `.../Renderer/Resource/CubeMapLayout/` | nhận dạng bố cục cubemap từ một ảnh (chuỗi trách nhiệm): chữ thập ngang 4:3, chữ thập dọc 3:4, panorama 2:1 | `CoreEngine` |
| `.../Renderer/Shadow/` | `ShadowRenderer`, `ShadowCaster`, `ShadowCascades`, `ShadowSettings`, `ISoftShadowStrategy`; `Opengl/` (lọc Hard, PCF) | `CoreEngine` |
| `.../Renderer/Opengl/` | cài đặt OpenGL: `OpenglRendererPlatform`, `OpenglResourceManager`, `OpenglShader`, `OpenglTexture`, ..., `OpenglDefaultShaders.hpp` | `CoreEngine` |
| `Core/Window/` | `IWindow`, `IWindowVisitor`, `WindowPlatformFactory`; `Wx/WxWindow` | `CoreEngine` |
| `Core/Input/` | `KeyboardInput`, `MouseInput`, `InputState`, `InputCodes`; `Wx/` | `CoreEngine` |
| `Core/Event/` | `EventDispatcher`, `EventContext`, `EventAction` | `CoreEngine` |
| `Core/Memory/` | `LinearAllocator`, `StackAllocator`, `PoolAllocator`, `MemoryManager`, `MemoryChunkManager` | `CoreEngine` |
| `Core/Logger/`, `Core/Time/`, `Core/UI/` | log (spdlog), thời gian, ImGui | `CoreEngine` |
| `Domain/Model/` | `ImportedScene`, `ModelNodeBuilder` (→ cây `Node`), `NodeTreeReader` (chiều ngược lại), `AnimationTrackReader`, importer; `RenderModel`, `AdsMaterial` (đường cũ) | `Model` |
| `Domain/Model/Formats/Gltf/` | đọc và ghi glTF/GLB không qua Assimp: `GltfReader` (file → `GltfDocument`), `GltfAccessorReader`, `GltfMeshReader`, `GltfAnimationReader`, `GltfSceneImporter` (→ `ImportedScene`); `GltfSceneExporter` (`ImportedScene` →), `GltfWriter` (`GltfDocument` → file); `GltfUri`, `GltfError` | `Model` |
| `Domain/Model/Formats/Stl/` | đọc và ghi STL không qua Assimp: `StlReader` (byte → `StlDocument`), `StlSceneImporter` (→ `ImportedScene`); `StlSceneExporter` (`ImportedScene` →), `StlWriter` (`StlDocument` → byte); `StlError` | `Model` |
| `Domain/Model/Formats/Ply/` | đọc và ghi PLY không qua Assimp: `PlyReader` (byte → `PlyDocument`), `PlySceneImporter` (→ `ImportedScene`); `PlySceneExporter` (`ImportedScene` →), `PlyWriter` (`PlyDocument` → byte); `PlyError` | `Model` |
| `Domain/Model/Formats/Obj/` | đọc và ghi OBJ cùng MTL không qua Assimp: `ObjReader` (byte → `ObjDocument`), `MtlReader` (byte → `ObjMaterial`), `ObjSceneImporter` (→ `ImportedScene`, vật liệu qua `ObjMaterialBuilder`); `ObjSceneExporter` (`ImportedScene` →), `ObjWriter` (`ObjDocument` và vật liệu → chữ của `.obj`, `.mtl`); `ObjText`, `ObjError` | `Model` |
| `Domain/Model/Formats/` | phần các định dạng dùng chung: `PendingFiles` (ghi file qua tên tạm rồi mới thay file cũ; glTF, STL, PLY, OBJ), `MeshFlattener` (gộp mesh theo toạ độ cảnh; STL, PLY, OBJ) và `MeshExportOptions` (đơn vị và trục; STL, PLY), `ImageFile` (đọc ảnh của texture thành PNG hoặc JPEG để ghi ra; glTF, OBJ), `MetallicRoughnessPacker` (ghép và tách ảnh metallic-roughness; OBJ và Assimp), `PolygonTriangulator` (PLY, OBJ), `AsciiNumber` và `ReadFileBytes` (STL, PLY, OBJ), `MeshWarnings` (câu cảnh báo chung của PLY và OBJ) | `Model` |
| `Domain/Model/Exporters/` | `SceneExporterFactory`: chọn exporter theo đuôi file | `Model` |
| `Domain/Model/Fallback/Assimp/` | fallback cho định dạng engine không tự đọc: `AssimpSceneImporter` cùng các bộ đọc vật liệu, skin, animation, camera của nó; `AssimpModelImporter` (đường cũ) | `Model` |
| `Domain/Camera/` | `OrbitCamera` + máy trạng thái, `FreeCamera` (thư viện cũ) | `Domain::Camera` |
| `Editor/` | `EditorApplication`, `main.cpp` | `Editor` |
| `Editor/Window/` | `WxEditorWindow`, `WxEditorViewportCanvas`, input của editor | `Editor` |
| `Editor/Panels/`, `Editor/Inspectors/` | `HierarchyPanel`, `InspectorPanel`, `LightingPanel`, `AnimatorPanel` (đồ thị `AnimatorGraphCtrl`), `AnimationPanel` (thanh thời gian `TimelineCtrl`), các `*Inspector` | `Editor` |
| `Editor/Animation/` | phần không cần wx của hai panel animation: `AnimationEditing`, `AnimatorSelection`, `AnimatorGraphLayout`; `TrackTargets` (track đi theo node khi đổi tên, đổi cha) | `Editor` |
| `Editor/History/` | Undo và Redo, không cần wx hay GL: `SceneHistory`, `HistoryStack`, `SceneRecord`, `ComponentRecorders`, `ControllerRecord`, `SceneNodeIds` ([mục 11](#undo-và-redo)) | `Editor` |
| `Editor/Gizmo/`, `Editor/Viewport/` | tay cầm di chuyển/xoay/tỉ lệ, khung chọn, lưới, đèn; chọn bằng tia, `FrameStatistics` (FPS) | `Editor` |
| `Editor/Scene/`, `Editor/Assets/`, `Editor/Camera/` | primitive, preset, nhập model, xuất cảnh, thư viện texture, camera editor | `Editor` |
| `main.cpp` | `DomainDemo`: cảnh mẫu bằng component | |
| `tests/` | 5 bộ test (`test_*.cpp`, `engine_logic/`, `wx_integration/`) + `assets/` | |
| `msvc/` | project Visual Studio sinh bởi `msvc/generate.py` | |
| `Library/Glad/` | loader OpenGL | |
| `src/`, `examples/` | mã cũ ngoài build (`examples/gltf_viewer.cpp` không còn được build) | |

Mọi thứ trong `Core/` nằm trong **một namespace `CoreEngine`**; cài đặt cụ thể phân biệt bằng **tiền tố tên lớp** (`Opengl*`, `Wx*`, `SpdLog*`).

## 3. Vòng đời ứng dụng

Client kế thừa `Application`, ghi đè `OnInitClient`/`OnLoopClient`/`OnShutdownClient`, rồi gọi `Run()`.

```mermaid
sequenceDiagram
    participant M as main
    participant A as Application
    participant W as IWindow
    participant R as IRendererPlatform
    participant S as SystemManager
    participant C as Client

    M->>A: Run()
    A->>A: Init(): kiểm tra cấu hình, SetupLogger, SetupMemory
    A->>W: SetupWindow() (tạo qua factory hoặc InjectedWindow)
    A->>R: SetupRenderer() (tạo qua RendererPlatformFactory)
    A->>S: SetupSystems(): AddSystem ScriptSystem, AnimationSystem, RendererSystem rồi Init()
    A->>A: SetupEvents() nối callback cửa sổ
    A->>C: OnInitClient() dựng cảnh
    loop mỗi frame cho tới khi đóng cửa sổ
        A->>A: BeginLoop()
        A->>S: FixedUpdate(FixedDeltaTime), 0..n lần
        A->>C: OnLoopClient()
        A->>S: Update(dt)
        A->>A: EndLoop()
    end
    A->>C: OnShutdownClient()
    A->>A: Shutdown()
```

Nếu `Init` thất bại (không mở được cửa sổ, renderer không có, đồ thị system có chu trình), `Run` gọi `Shutdown` để dọn những gì đã dựng rồi **ném** `std::runtime_error`. Nếu có ngoại lệ giữa vòng lặp, `OnShutdownClient` và `Shutdown` vẫn được gọi trước khi ném tiếp.

### Thứ tự tắt máy (quan trọng)

Tài nguyên GPU phải được giải phóng khi context OpenGL còn sống.

```mermaid
flowchart TD
    A["OnShutdownClient: client thả Node,<br/>script, texture"] --> B["SystemManager::Shutdown<br/>(hủy system theo thứ tự ngược:<br/>ScriptSystem gọi OnDestroy của script,<br/>RendererSystem bị hủy)"]
    B --> C["ComponentManager::Clear<br/>(MeshComponent giải phóng buffer GPU)"]
    C --> D["EntityManager::Clear,<br/>CameraManager::Clear, LightManager::Clear"]
    D --> E["Reset IRendererPlatform<br/>(tài nguyên còn lại)"]
    E --> F["Đóng và hủy cửa sổ"]
    F --> G["GlobalMemoryManager::Shutdown<br/>(báo rò rỉ stack khi logger còn sống)"]
```

`ECS::Shutdown()` làm phần dọn ECS tương đương cho test không có `Application`.

## 4. Một frame

```mermaid
flowchart TD
    BL["BeginLoop<br/>chờ tới hạn FPS, cập nhật Time,<br/>xóa bộ nhớ per-frame, PollEvents"]
    FU["RunFixedUpdates<br/>SystemManager::FixedUpdate(FixedDeltaTime)<br/>0..n lần (Time::StepFixed)"]
    OL["OnLoopClient<br/>(client)"]
    SU["SystemManager::Update(dt)"]
    SC["ScriptSystem (Medium)<br/>OnCreate lần đầu, rồi OnUpdate<br/>(OnFixedUpdate chạy ở bước FU)"]
    AN["AnimationSystem (Medium, sau ScriptSystem)<br/>lấy mẫu clip, ghi vào component<br/>(máy trạng thái chạy ở bước FU)"]
    RS["RendererSystem (Last)<br/>xóa màn hình rồi vẽ"]
    EL["EndLoop<br/>EndFrame: xóa trạng thái input theo frame<br/>SwapBuffers"]
    BL --> FU --> OL --> SU --> SC --> AN --> RS --> EL
    EL -->|"lặp"| BL
```

**Bước cố định (FixedUpdate)**: `Time::StepFixed` chạy `SystemManager::FixedUpdate(FixedDeltaTime)` mỗi khi thời gian thật đi trước `fixedTime` một bước (`ApplicationConfiguration::FixedDeltaTime`, mặc định 0,02 s, phải > 0), tối đa `MaxFrameDeltaTime` (0,3333 s) được bù mỗi frame. Mọi `ISystem` có `OnFixedUpdate` cạnh `OnUpdate`; `Script` cũng có `OnFixedUpdate`.

**`dt` của `Update`** là thời gian thật của frame (từ frame trước tới frame này, tối đa `MaxFrameDeltaTime`); `Script::OnUpdate` nhận đúng giá trị đó. Phần thời gian còn lại sau các bước cố định là `Time::GetFixedRemainder()` (0 ≤ r < `FixedDeltaTime`); `GetFixedRemainder() / GetFixedDeltaTime()` dùng để nội suy giữa hai trạng thái cố định. (Trước `61fb49d`, `dt` bị gán nhầm bằng phần dư này.)

`PollEvents` là lúc các sự kiện cửa sổ đến: callback được gọi, trạng thái input cập nhật, và (với Editor) các panel wx chạy. Vì vậy mọi thay đổi cảnh từ panel diễn ra **giữa hai frame**, không bao giờ trong lúc đang vẽ.

## 5. ECS

```mermaid
classDiagram
    class Actor {
        -EntityID mEntityID
        -uint32_t mGeneration
        +IsValid() bool
        +AddComponent~T~()
        +GetComponent~T~()
        +HasComponent~T~()
        +RemoveComponent~T~()
        +Destroy()
    }
    class EntityManager {
        +Create() EntityID
        +Destroy(id)
        +IsAlive(id)
        -queue mRecycledIDs
    }
    class ComponentManager {
        +AddComponent~T~(id)
        +GetComponentByEntityID~T~(id)
        +GetEnabledComponents~T~() ComponentView
        -map mContainers
    }
    class IComponentContainer {
        <<interface>>
        +Has(id)
        +Remove(id)
        +Clear()
    }
    class ComponentContainer~T~ {
        -MemoryChunkManager mMemory
        -vector mComponents
        -map mEntityToIndex
        +Add(id)
        +Get(id)
        +GetView(enabledOnly)
    }
    class IComponent {
        <<interface>>
        +GetOwner() EntityID
        +IsEnabled()
        +SetEnabled(bool)
    }
    class ISystem {
        <<interface>>
        +OnCreate()
        +OnUpdate(dt)*
        +OnDestroy()
    }
    class SystemManager {
        +AddSystem~T~()
        +AddDependency()
        +Init() bool
        +Update(dt)
        +Shutdown()
        -BuildExecutionOrder()
    }
    Actor --> EntityManager : tạo/hủy id
    Actor --> ComponentManager : chuyển lời gọi
    ComponentManager o-- IComponentContainer
    IComponentContainer <|-- ComponentContainer~T~
    ComponentContainer~T~ o-- IComponent : chứa
    SystemManager o-- ISystem
```

Điểm cần nhớ:

- **`Actor` là một `EntityID` kèm số thế hệ**, copy thoải mái; mọi bản sao trỏ cùng một entity. `EntityID` được dùng lại sau khi entity bị hủy, số thế hệ thì không: `IsValid()` của một actor đã hủy sai mãi mãi, kể cả khi entity mới nhận đúng id đó, và actor không hợp lệ thì không có component nào. Vì vậy ai cần giữ một entity để dùng sau thì giữ `Actor`, không giữ `EntityID` trần.
- Mỗi kiểu component có **một `ComponentContainer<T>`**, tạo lười ở lần `AddComponent` đầu tiên.
- Thêm một component đã có vào cùng entity **không** tạo bản thứ hai: nó cảnh báo và trả về bản hiện có.
- `GetEnabledComponents<T>()` bỏ qua component đã `Disable()`. Disable một component **không** hủy nó. Đang duyệt `ComponentView<T>` thì bật/tắt được, nhưng **không** được thêm/xóa component loại `T`.
- Giới hạn: mỗi loại component tối đa `COMPONENT_COUNT_PER_CHUNK × MAX_COMPONENT_CHUNK_COUNT` = 64 × 64 = **4096**. Editor tính trước giới hạn này khi nhập model (`EntityCapacity`), nên model quá lớn được gộp thành một node.

### Thứ tự chạy của system

```mermaid
flowchart LR
    subgraph Khai_bao["Đăng ký trong Application::SetupSystems"]
        SS["ScriptSystem<br/>priority Medium = 200"]
        AS["AnimationSystem<br/>priority Medium = 200"]
        RS["RendererSystem<br/>priority Last = 1000"]
    end
    SS -- "AddDependency" --> AS
    AS -- "priority" --> RS
```

Muốn một system mới chạy trước/sau, hoặc dùng `ESystemPriority`, hoặc `AddDependency`. Hệ thống mới phải được **đăng ký trong `Application::SetupSystems`** (không thêm accessor vào `Application`).

## 6. Cây cảnh và Script

### Node

```mermaid
flowchart TD
    Root["Node 'Scene'<br/>(mSceneRoot của Editor)"]
    Root --> Ground["Node 'Ground'<br/>Transform + Mesh + Material"]
    Root --> Model["Node 'wolf' (gốc model nhập)<br/>Transform"]
    Model --> Body["Node 'Body'<br/>Transform + Mesh + Material"]
    Model --> Fur["Node 'Fur'<br/>Transform + Mesh + Material<br/>+ MeshConfig nếu Blend"]
    Model --> Sun["Node 'Sun'<br/>Transform + DirectionalLight"]
```

- Mỗi `Node` **sở hữu** một `Actor` và các node con (`vector<Unique<Node>>`); con giữ con trỏ thô tới cha (mượn).
- Mỗi Node tự thêm `NodeComponent` vào actor để `Node::FromEntity(id)` tìm ngược được node từ entity; `TransformComponent` dùng nó để lên tới transform của cha.
- Hủy node **hủy cả cây con**. Không hủy actor của node bằng tay: hủy node.
- Node gốc từ `Node::Create(...)` thuộc về người gọi. Phải thả node **trước** khi ECS bị tắt (trong `OnShutdownClient`).

### Script

```mermaid
stateDiagram-v2
    [*] --> Added : AddTo / AddScript
    Added --> Created : lần cập nhật đầu tiên được bật → OnCreate
    Created --> Created : mỗi frame → OnFixedUpdate (0..n lần), OnUpdate
    Created --> Destroyed : RemoveScript / hủy actor → OnDestroy
    Added --> Destroyed : bị gỡ trước khi tạo (không gọi OnDestroy)
    Destroyed --> [*]
```

- Script gắn qua `ScriptComponent::AddTo<T>(actor, args...)`. Một actor có **một** `ScriptComponent` chứa nhiều script, chạy theo thứ tự thêm.
- `OnCreate` chạy ở lần cập nhật đầu tiên script được bật, lúc đó các component khác của actor đã có. Script thêm trong lúc cập nhật thì bắt đầu ở frame sau.
- Vô hiệu `ScriptComponent` tạm dừng mọi script của nó.
- **Script không được hủy actor/Node của chính nó** từ callback (component đang chạy sẽ bị giải phóng giữa chừng).
- Mẫu quen: script **chỉ sửa dữ liệu** (vd `TransformComponent`), system đọc dữ liệu đó. `EditorCameraScript` điều khiển camera như vậy.

## 7. Renderer

### Cấu trúc lớp

```mermaid
classDiagram
    class RendererSystem {
        +OnUpdate(dt)
        +Config(RendererConfiguration)
        -DrawMesh()
        -UploadLights()
        -mPlatform IRendererPlatform*
    }
    class IRendererPlatform {
        <<interface>>
        +GetRendererCommand()
        +GetResourceManager()
        +GetFrameBufferManager()
        +ApplyConfiguration()
        +ApplyRenderStates()
        +GetDefaultShaderSources()
        +CreateSoftShadowStrategy(spec)
    }
    class OpenglRendererPlatform
    class BaseRendererCommand {
        <<abstract>>
        +ClearBuffers()
        +DrawIndex()
    }
    class BaseResourceManager {
        <<abstract>>
        +CreateShader()
        +CreateTexture(file, colorSpace, sampler)
        +CreateCubeMapFromFile(file)
        +CreateVertexBuffer()
        +CreateUniformBuffer()
    }
    class CameraManager {
        +GetMainCamera()
        +SetMainCamera(id)
    }
    class LightManager {
        +BuildLightBlock()
        +SetAmbient()
        +SetShadowSettings()
    }
    class ShadowRenderer {
        +Render()
        +BindForShader(shader)
    }
    class ISoftShadowStrategy {
        <<interface>>
        +GetSampleShadowSource()
        +ApplyUniforms(shader)
    }
    class SkyboxComponent
    class MeshComponent
    class MeshMaterialComponent
    class MeshConfigComponent
    class CameraComponent
    class IMaterialData {
        <<interface>>
        +GetDefaultShaderType()
        +ApplyMaterial(shader)
        +ApplyShadowMaterial(shader)
    }
    class BaseLitMaterialData {
        <<abstract>>
        +AlphaCutoff, DoubleSided, UseVertexColor
        +NormalTexture, NormalScale
    }
    class PhongMaterialData
    class PbrMaterialData
    RendererSystem --> IRendererPlatform : mượn
    IRendererPlatform <|.. OpenglRendererPlatform
    IRendererPlatform --> BaseRendererCommand
    IRendererPlatform --> BaseResourceManager
    RendererSystem ..> CameraManager
    RendererSystem ..> LightManager
    RendererSystem *-- ShadowRenderer : sở hữu
    RendererSystem --> ISoftShadowStrategy
    RendererSystem ..> SkyboxComponent : vẽ skybox của Node gốc
    RendererSystem ..> MeshComponent : vẽ
    MeshMaterialComponent o-- IMaterialData
    IMaterialData <|.. BaseLitMaterialData
    BaseLitMaterialData <|-- PhongMaterialData
    BaseLitMaterialData <|-- PbrMaterialData
    CameraManager ..> CameraComponent
```

Vai trò:

| Lớp | Việc |
|---|---|
| `RendererSystem` | mặt tiền độc lập API: duyệt `MeshComponent`, kết hợp transform/material/config/camera/đèn, vẽ |
| `IRendererPlatform` | mọi thứ phụ thuộc API: trạng thái render, clear/viewport, mã nguồn shader dựng sẵn, các manager |
| `BaseResourceManager` | tạo và **sở hữu** buffer/shader/texture/cubemap; tra theo id; chia sẻ texture theo đường dẫn, **không gian màu và cách lấy mẫu** (`TextureConfiguration`) |
| `CameraManager` | camera chính (đặt tường minh, hoặc camera bật đầu tiên) |
| `LightManager` | gom đèn thành `LightBlockData`; đèn mặc định chỉ khi cảnh không có component đèn nào, đèn đang tắt cũng tính (vật liệu PBR được bầu trời chiếu thì bỏ qua đèn này); cấp ô bóng; giữ ambient và `ShadowSettings` (cấu hình **chung cho cả cảnh**) |
| `BaseFrameBufferManager` | tạo framebuffer: `IFrameColorBuffer` (texture màu), `IFrameDepthBuffer` (texture độ sâu, **mặc định không stencil**: atlas bóng; `CreateDepthFrameBuffer(w, h, true)` tạo một texture `DEPTH24_STENCIL8` gộp cả hai, `HasStencil()` báo có hay không), `IFrameDepthCubeBuffer` (mảng cubemap độ sâu, vẽ từng mặt: bóng đèn Point), `IFrameMultisampleBuffer` (renderbuffer màu và độ sâu/stencil đa mẫu, `Resolve()` ra framebuffer cửa sổ: MSAA) |
| `ShadowRenderer` | vẽ bóng trước cảnh (không phải system; `RendererSystem` sở hữu) |
| `ISoftShadowStrategy` | cách lọc bóng (Hard, PCF): hàm GLSL chèn vào shader Phong và PBR |
| `SkyboxComponent` | cubemap của bầu trời; chỉ skybox của Node **gốc** được vẽ |
| `MeshComponent` | `MeshData` phía CPU + vertex/index buffer phía GPU; cờ bẩn để nạp lại |
| `MeshMaterialComponent` | shader (null = shader dựng sẵn mà dữ liệu vật liệu yêu cầu: Phong hoặc PBR) + `IMaterialData` |
| `MeshConfigComponent` | trạng thái render **riêng của mesh này** (depth, stencil, blend, cull) + `RenderOrder` + `CastShadows`; tạo không kèm cấu hình của renderer thì vẫn kiểm tra và ghi độ sâu |

Quy ước thuộc tính đỉnh (`MeshData.hpp`): vị trí = location 0, pháp tuyến 1, UV 2, màu 3, tangent 4 (`xyz` theo chiều U, `w` là phía của bitangent), chỉ số khớp 5, trọng số khớp 6. Tất cả shader dùng chung quy ước này. Mesh tự dựng có UV gọi `MeshTangentGenerator::Generate` để dùng được normal map; mesh không có tangent thì shader bỏ qua normal map.

Các đối tượng OpenGL (`OpenglVertexBuffer`, `OpenglShader`, ...) được cấp từ `MemoryChunkManager` của `OpenglResourceManager` thông qua `operator new/delete` riêng của lớp, nên `delete` thường vẫn giải phóng đúng.

### Một lần vẽ

```mermaid
flowchart TD
    Start["RendererSystem::OnUpdate"] --> Any{"Có MeshComponent được bật<br/>hoặc skybox?"}
    Any -- không --> Clear["Clear màu + độ sâu"]
    Clear --> End["xong frame"]
    Any -- có --> Res["CreateDefaultResources<br/>(UBO đèn, shader VertexColor, Phong, PBR,<br/>skybox, ShadowRenderer)"]
    Res --> Cam["Lấy camera chính,<br/>đặt aspect theo viewport"]
    Cam --> Env["Skybox chưa gặp: chuẩn bị<br/>ánh sáng môi trường (một lần)"]
    Env --> SS["Chọn chiến lược lọc bóng<br/>(Phong và PBR biên dịch sẵn cho Hard / PCF)"]
    SS --> UL["UploadLights: LightManager dựng LightBlock,<br/>ShadowRenderer vẽ atlas + cubemap bóng,<br/>khôi phục framebuffer, viewport, trạng thái;<br/>LightBlock lên UBO"]
    UL --> Ms["Bind framebuffer đa mẫu<br/>(SampleCount > 1), clear"]
    Ms --> Sky["Skybox của Node gốc<br/>(không depth, không cull)"]
    Sky --> Loop["Duyệt từng MeshComponent"]
    Loop --> Seen{"Camera thấy<br/>hộp bao?"}
    Seen -- không --> Loop
    Seen -- có --> Cfg{"Có MeshConfig<br/>bật blending?"}
    Cfg -- không --> Draw["DrawMesh ngay"]
    Cfg -- có --> Hold["Để sang bên kèm khoảng cách tới camera<br/>(camera trực giao: độ sâu)"]
    Draw --> Loop
    Hold --> Loop
    Loop -->|"hết mesh"| Sort["Sắp xếp phần để sang bên:<br/>RenderOrder tăng, rồi xa → gần"]
    Sort --> Draw2["DrawMesh từng cái"]
    Draw2 --> Res2["Resolve ra framebuffer cửa sổ"]
    Res2 --> End
```

`DrawMesh` làm theo thứ tự:

1. Nạp lại GPU nếu `mesh.IsDirty()`.
2. Chọn shader: không có material → shader màu đỉnh; có material → shader của nó, không có thì shader dựng sẵn theo `IMaterialData::GetDefaultShaderType()` (Phong hoặc PBR).
3. `BindShader`: đổi shader chỉ khi cần; camera và khối đèn nạp **một lần mỗi frame mỗi shader**.
4. `IMaterialData::ApplyMaterial(shader)` (mỗi mesh có material riêng dù chung shader).
5. `uModel`/`uNormalMatrix` từ `TransformComponent` (đơn vị nếu không có).
6. Nếu có `MeshConfigComponent`: áp trạng thái riêng (blending thì độ sâu **chỉ đọc**), vẽ, rồi **khôi phục** trạng thái của renderer.
7. Bind buffer, `DrawIndex(Triangles, indexCount)`.

Mesh lật gương (định thức của ma trận model âm) đảo chiều các tam giác. Khi đang cắt mặt, bằng `MeshConfigComponent` hay bằng trạng thái chung của renderer, `DrawMesh` đảo chiều mặt trước cho riêng lần vẽ đó.

### Skinning

Mesh có khung xương được biến dạng trong vertex shader. Dữ liệu nằm ở ba chỗ:

- `Skin` (dùng chung, không sửa): tên và một ma trận bind nghịch đảo cho mỗi khớp.
- `JointComponent` trên node khớp: node này là khớp số mấy của skin nào. `SkinnedMeshComponent` trên node mesh: mesh đi theo skin nào.
- `MeshData::JointIndices` (location 5) và `JointWeights` (location 6): tối đa bốn khớp cho một đỉnh.

`SkinPose::Collect()` đọc transform thế giới của mọi khớp một lần, rồi cho ra bảng ma trận (`khớp × bind nghịch đảo`) và hộp bao theo tư thế của từng mesh. Renderer và Editor (chọn bằng chuột, khung chọn, Focus) cùng dùng nó, nên nơi vẽ và nơi chọn không lệch nhau. `SkinBuffers` đưa bảng ma trận vào UBO `JointBlock` (binding 1, tối đa `MAX_SKIN_JOINTS = 256` khớp) cho shader chính và shader bóng.

Transform của chính node mesh bị bỏ qua khi mesh đang đi theo khớp, như đặc tả glTF. Mesh được vẽ như mesh thường ở tư thế bind khi: thiếu mảng khớp, skin quá 256 khớp, `SkinnedMeshComponent` bị tắt, hoặc vật liệu có shader riêng.

Chiều mặt trước của mesh skin theo dấu định thức của node thấp nhất nằm trên mọi khớp.

Khi xuất glTF, skin chỉ được ghi khi mọi khớp của nó nằm trong phần được xuất; nếu không, mesh được ghi không có skin, kèm cảnh báo. Khớp của một skin không có chung node cha (một khớp bị kéo ra gốc cảnh) thì exporter viết thêm một node rỗng bên trên, vì glTF bắt buộc, kèm cảnh báo.

### Frustum culling

Mesh có hộp bao nằm hẳn ngoài khung nhìn của camera chính thì không được vẽ (*Real-Time Rendering* ấn bản 4, mục 19.4).

- Phép thử là `ViewFrustum` (`Systems/Renderer/`), dùng chung với bóng đổ: sáu mặt phẳng lấy từ `projection * view` (mục 22.14.1), mỗi mặt chỉ thử góc hộp nằm xa nhất về phía trong (mục 22.10.1). Hộp bao theo `TransformComponent`, kể cả khi xoay, co giãn, lật gương hay xô lệch (`WorldBox::FromMesh`). Mesh ở gần góc khung nhìn có thể được giữ dù không thấy, không bao giờ bị bỏ khi thấy được.
- Không có camera thì khung nhìn là khối clip `-1..1`, đúng với ma trận đơn vị mà shader nhận.
- **Mesh có shader riêng** (`MeshMaterialComponent::GetShader()` khác null) không bao giờ bị loại: shader có thể đặt đỉnh ở chỗ không liên quan tới hộp bao. Lưới nền của Editor là một trường hợp.
- Chỉ áp cho lượt vẽ cảnh. Lượt vẽ bóng có phép loại riêng theo khung nhìn của đèn, nên vật camera không thấy vẫn đổ bóng vào khung hình.
- Danh sách phẳng: mỗi mesh thử một lần mỗi frame, chưa có cây phân cấp. Với 2000 khối hộp (bản Release, cửa sổ 1280×720, MSAA 4, không bóng), khi 1560 khối ở ngoài khung thì một frame từ khoảng 4,4 ms còn 1,45 ms; khi tất cả ở trong khung thì tăng khoảng 0,1 ms.
- `RendererSystem::GetDrawnMeshCount()` và `GetCulledMeshCount()` cho biết số mesh đã vẽ và đã bỏ của frame trước. Kiểm bằng `ViewFrustum` (`test_core`) và `CullingApplication` (`test_wx_integration`).

### Hai loại vật liệu

| | `PhongMaterialData` | `PbrMaterialData` |
|---|---|---|
| Dùng cho | FBX, OBJ và định dạng khác, vật liệu tạo trong Editor, glTF do engine xuất từ Phong | vật liệu của file glTF; FBX, OBJ và định dạng khác khi có hệ số metallic hoặc map metalness/roughness |
| Số trong màu | đã mã hóa gamma, như hiện trên màn hình | tuyến tính |
| Texture | mọi texture nạp `Linear` (giữ nguyên số trong ảnh) | màu nền và emissive nạp `Srgb`; normal, metallic-roughness, occlusion nạp `Linear` |
| Cuối shader | màu đi thẳng ra, trừ khi có phơi sáng hoặc tone mapping | luôn mã hóa `^1/2,2` |
| Ambient của cảnh | nhân thẳng | giải mã `^2,2`, coi như môi trường một màu; cảnh có skybox thì ánh sáng của bầu trời thay nó |

- Lớp cha `BaseLitMaterialData` giữ các trường cả hai cùng có (alpha cutoff, hai mặt, màu đỉnh, normal map), gửi chúng cho shader bằng cùng uniform (`LitShaderUniforms.hpp`) và khoét bóng theo alpha cho cả hai. Lớp con chỉ thêm phần của riêng nó (`ApplyOwnMaterial`) và cho biết alpha, texture của màu nền.
- Phần GLSL về đèn, hình nón, bóng và normal map là chung (`OpenglDefaultShaders.hpp`); mỗi shader chỉ có phần vật liệu và `main` riêng. Công thức PBR ở [tài liệu 03](03-TOAN-HOC-VA-VAT-LY-NEN-TANG.md), mục 19.
- Không gian màu (`TextureColorSpace`) là tham số khi tạo texture: `Srgb` thì GPU tự giải mã khi lấy mẫu (`GL_SRGB8_ALPHA8`), `Linear` thì giữ nguyên số (`GL_RGBA8`). Nó nằm trong khóa của mọi bộ nhớ đệm, vì một ảnh có thể vừa là màu vừa là số đo.
- `PbrMaterialData::Unlit` (`KHR_materials_unlit`) hiện đúng màu nền: đèn, bóng, emissive, phơi sáng và tone mapping không đổi nó.
- Kiểm bằng `PbrMaterialApplication` (`test_wx_integration`): so điểm ảnh với giá trị tính tay và với BRDF viết lại trong C++.

### Phơi sáng và tone mapping

- Tổng ánh sáng của nhiều đèn vượt quá 1, còn màn hình chỉ hiện tới 1: mặc định phần vượt bị cắt, và bóng nằm trong vùng đó biến mất. Hai cài đặt sau xử lý việc này ở cuối shader Phong và PBR (`ToDisplay`), không cần framebuffer HDR:
  - `CameraComponent::SetExposure(EV)`: phơi sáng của camera, mỗi +1 EV gấp đôi ánh sáng; mặc định 0.
  - `LightManager::SetToneMapping(ToneMappingSpec)`: cài đặt **chung** của cảnh, mặc định `None` (cắt ở 1); `Reinhard` là `x / (1 + x)` từng kênh, không bao giờ chạm 1.
- Shader Phong chiếu sáng trên màu đã mã hóa gamma, nên `ToDisplay` giải mã (`^2,2`), nhân phơi sáng, nén, rồi mã hóa lại (`^1/2,2`). Cả hai để mặc định thì màu đi thẳng ra, không đổi điểm ảnh nào. Shader PBR đã tính tuyến tính, nên chỉ nhân phơi sáng, nén rồi mã hóa.
- Không áp cho skybox ảnh thường (skybox HDR thì có, xem mục Skybox), mesh vẽ bằng màu đỉnh (gizmo, lưới), mesh không có pháp tuyến và vật liệu `Unlit`.
- Trong Editor: panel Lighting, mục Display. `Viewport Exposure` là của camera Editor; camera trong cảnh có ô `Exposure` riêng ở Inspector.
- Kiểm bằng `CheckToneMapping` trong `LightApplication` (`test_wx_integration`).

### MSAA

Cảnh được vẽ với `RendererConfiguration::SampleCount` mẫu mỗi pixel (mặc định 4, đặt 1 là tắt, quá `GL_MAX_SAMPLES` thì lấy tối đa của GPU). Fragment shader vẫn chạy một lần mỗi pixel; độ phủ và độ sâu lưu theo từng mẫu (*Real-Time Rendering* ấn bản 4, mục 5.4.2).

- `RendererSystem` vẽ vào một `IFrameMultisampleBuffer` (renderbuffer `RGBA8` và `DEPTH24_STENCIL8` đa mẫu) rồi `Resolve()` ra framebuffer cửa sổ ở cuối `OnUpdate`. Resolve đi hai bước `glBlitFramebuffer`: lấy trung bình vào một renderbuffer `RGBA8` một mẫu, rồi chép sang cửa sổ. OpenGL chỉ cho resolve giữa hai framebuffer cùng định dạng, còn cửa sổ có thể dùng định dạng khác (ví dụ 10 bit mỗi kênh). Cửa sổ vẫn một mẫu mỗi pixel, kể cả cửa sổ được inject.
- Framebuffer này được bind sau lượt vẽ bóng, và được tạo lại khi viewport hoặc số mẫu đổi. Không tạo được thì vẽ thẳng ra cửa sổ, ghi cảnh báo, không thử lại cho tới lần đổi kế.
- Tone mapping và mã hóa gamma nằm cuối shader lit nên chạy trước khi resolve. Resolve lấy trung bình màu đã mã hóa, nên pixel ở mép hơi tối hơn so với trung bình trong không gian tuyến tính.
- Mép cắt bởi alpha cutoff (vật liệu MASK): `discard` bỏ cả pixel nên MSAA không tự làm mịn. Khi vẽ đa mẫu, `RendererSystem` bật alpha-to-coverage (`BaseRendererCommand::SetAlphaToCoverage`) và `uAlphaToCoverage` cho mesh có `IMaterialData::HasAlphaTest()`, không blend; hai shader lit đổi alpha ra thành phần pixel nằm trên ngưỡng (`AlphaTest` trong `OpenglDefaultShaders.hpp`: `(alpha - cutoff) / fwidth(alpha) + 0.5`), GPU đổi nó thành số mẫu được phủ. Tắt MSAA thì `discard` như cũ. Shader riêng muốn có phải khai `uAlphaToCoverage`.
- Mới chạy trên Windows, và máy đó không có cửa sổ 10 bit để thử riêng bước resolve sang định dạng khác.
- Kiểm bằng `MsaaApplication` và `ShadowMapFailureApplication` (`test_wx_integration`). Cài đặt tham khảo (MIT, không chép mã): three.js `WebGLTextures.js`, Godot `render_scene_buffers_gles3.cpp`.

### Bóng

- Đèn nào trong `LightBlock` bật `CastShadows` cũng có bóng, `LightManager::BuildLightBlock` cấp chỗ theo thứ tự component: đèn Directional mỗi đèn **một ô của atlas độ sâu cho mỗi cascade** (1 đến `MAX_SHADOW_CASCADES = 4`), rồi đèn Spot mỗi đèn một ô (`MAX_SHADOW_MAPS = 24`), đèn Point mỗi đèn **một cubemap trong một mảng cubemap độ sâu** (`MAX_POINT_SHADOW_MAPS = 16`, lưu khoảng cách / range; Spot cũng lưu như vậy).
- Thêm đèn không làm bóng mất chi tiết: mỗi ô rộng `AtlasSize / 2`, atlas nở từ 2×2 sang 4×2, 4×3, 4×4 rồi 6×4 ô khi cần quá 4, 8, 12, 16 ô; chỉ khi `AtlasSize = 8192` và cần hơn 16 ô thì ô nhỏ lại (2730) để atlas không vượt 16384 texel. Mảng cubemap cũng nở theo số đèn. Cả hai chỉ nở, không co lại cho tới khi đổi kích thước trong `ShadowSettings`. Bộ nhớ ở kích thước mặc định: atlas 64 MB (một đèn Directional), 128, 192, 256 hoặc tối đa 384 MB (4 đèn Directional và 8 đèn Spot), thêm 24 MB cho mỗi đèn Point. Mỗi đèn Directional vẽ độ sâu một lượt cho mỗi cascade.
- Mỗi mesh chỉ vẽ vào shadow map nhìn thấy nó: `ViewFrustum` so hộp bao của mesh với sáu mặt phẳng của khối chiếu (từng mặt cubemap với đèn Point), chỉ bỏ mesh nằm hẳn bên ngoài nên ảnh không đổi. Chi phí tăng theo số đèn bật bóng: cảnh 226 mesh (440 nghìn tam giác), GPU tích hợp, bản tối ưu, 16 đèn Point có bóng tốn 31 ms mỗi khung hình, 4 đèn tốn 8,5 ms, không bóng 1,7 ms.
- `ShadowRenderer` vẽ các mesh đục có `CastShadows` (mesh blending không bao giờ đổ bóng) rồi ghi `ShadowMatrices`/`ShadowTiles` vào `LightBlock`. Bias cộng thêm một **normal offset** để bóng không tách khỏi vật (peter-panning): theo độ rộng bộ lọc với atlas, chỉ một texel với đèn point.
- Bộ lọc PCF của đèn point rộng hơn nhiều (mặc định 0,01 rad, khoảng 7 cm ở cách đèn 4 m), nên nếu nhấc điểm tra theo cả độ rộng đó thì mép bóng bị kéo lùi. Thay vào đó mỗi mẫu so với chỗ tia của nó gặp **mặt phẳng của bề mặt** (receiver plane), nên mép bóng đứng yên khi chỉnh độ mờ. Mẫu trúng chỗ thấp sát bề mặt (chân tường, chân vật) chỉ tính theo mức pixel đó nằm trong bóng, nếu không chân tường phía được chiếu sáng sẽ có vệt tối.
- **Cascaded shadow maps** (đèn Directional, `ShadowCascades`; công thức ở tài liệu 03, mục 5): khung nhìn của camera chính được cắt theo độ sâu thành `CascadeCount` lát, mỗi lát một shadow map riêng, nên bóng gần camera và bóng xa đều đủ texel và không mất khi camera lùi xa. Khoảng được cắt chạy từ near tới far của camera, thu lại theo hộp bao các mesh hiện bóng (material dùng shader lit, hoặc shader riêng có `uShadowAtlas`) và chặn bởi `DirectionalDistance` (độ sâu xa nhất có bóng, mặc định 1000 m). Mỗi lát được bao bằng một mặt cầu và dịch theo số nguyên texel để mép bóng không rung; mặt near của đèn kéo lùi tới vật đổ bóng ở phía đèn. Shader lấy cascade đầu tiên chứa điểm và pha sang cascade kế trong dải 10% sát viền. Camera trực giao chia đều; không có camera thì mọi cascade là vùng bán kính 15 m quanh gốc tọa độ.
- `ShadowSettings` (bật/tắt, `SoftShadowSpec` Hard/PCF, bán kính PCF, kích thước atlas và cubemap, `DirectionalDistance`, `CascadeCount`, `CascadeSplitLambda`) là cấu hình **chung** nằm trong `LightManager` như ambient; Editor chỉnh ở panel Lighting. Riêng từng đèn chỉ có `CastShadows` và `ShadowBias`.
- Lọc bóng là một `ISoftShadowStrategy` (tạo qua `IRendererPlatform::CreateSoftShadowStrategy`, hoặc `RendererSystem::SetSoftShadowStrategy`); hàm GLSL của nó thay các marker `// @SAMPLE_SHADOW`, `// @SAMPLE_POINT_SHADOW` trong shader Phong và PBR, mỗi chiến lược một bản biên dịch sẵn của mỗi shader (`RendererSystem::CreateLitShader`).
- Texture unit: mảng cubemap bóng Point 14; atlas 15. Môi trường: cubemap đã lọc 12, bảng BRDF 13. Texture vật liệu xoay vòng trong unit 0..11 (`OpenglShader`), nên không đè chúng.
- Vật `MASK` đổ bóng đúng phần đặc của nó: hai shader độ sâu cũng thử alpha như shader chiếu sáng (alpha = alpha của `Diffuse` hoặc `BaseColor` × alpha màu đỉnh × alpha texture, `discard` khi dưới `uAlphaCutoff`). `ShadowRenderer::DrawCasters` đặt `uAlphaCutoff = 0` trước mỗi mesh rồi gọi `IMaterialData::ApplyShadowMaterial` (`BaseLitMaterialData` ghi các uniform `SHADER_UNIFORM_SHADOW_ALPHA_*` khi `AlphaCutoff > 0`); material kiểu khác không ghi gì thì đổ bóng đầy. Kiểm bằng `ShadowApplication` trong `test_wx_integration` (alpha phẳng và alpha texture, đèn point và directional).

### Skybox

Tia nhìn của camera trực giao song song, nên cùng gặp một điểm của bầu trời ở vô cực. Vì vậy riêng bầu trời được vẽ bằng phép chiếu phối cảnh với `FovY` của camera: nó phủ kín khung hình và giống hệt khi camera là phối cảnh.

- `SkyboxComponent` gắn vào Node nào cũng được, nhưng chỉ skybox của Node **gốc** (`SkyboxComponent::GetSceneSkybox()`) được vẽ, trước mọi mesh, tắt depth.
- Cubemap được lọc liền qua cạnh giữa các mặt (`GL_TEXTURE_CUBE_MAP_SEAMLESS`, bật trong `OpenglRendererPlatform::ApplyConfiguration`): không có nó thì bầu trời lộ một đường dọc mỗi cạnh. Trạng thái này chung cho mọi cubemap, nhưng cubemap bóng lấy mẫu `GL_NEAREST` nên không đổi. Kiểm bằng `SkyboxApplication` (`test_wx_integration`).
- Cubemap từ sáu ảnh (`CreateCubeMap`) hoặc từ **một ảnh** (`CreateCubeMapFromFile`): chuỗi trách nhiệm trong `Resource/CubeMapLayout/` (`ICubeMapLayoutHandler`, mỗi bố cục một handler, dựng trong `CubeMapLayoutChain::CreateDefault`) nhận chữ thập ngang 4:3, chữ thập dọc 3:4 hoặc panorama 2:1; ảnh khác bị từ chối kèm log.
- Ảnh cubemap theo quy ước tay trái của các API đồ họa (nhìn từ trong, Right ở bên phải Front), còn engine dùng tay phải nhìn theo -Z: một hướng trong thế giới được soi gương qua mặt phẳng XY (`GetCubeMapDirection` trong `CubeMapImageTypes.hpp`, đảo Z) trước khi lấy mẫu cubemap. Shader skybox lấy mẫu ở hướng đã soi gương; `EquirectangularLayoutHandler` cũng lấy mẫu panorama ở hướng đã soi gương, nên cả ba đường nạp (chữ thập, sáu ảnh rời, panorama) cho ra cùng một cảnh. Kiểm bằng `CubeMapLayoutsAgree` (`tests/test_core.cpp`, so sáu mặt của panorama và chữ thập dựng từ cùng một bầu trời). Ảnh kiểm có nhãn: `tests/assets/features/skybox/`.
- Ảnh `.hdr` (Radiance) giữ được giá trị trên 1: chỉ nhận panorama 2:1, đọc bằng `stbi_loadf`, dựng sáu mặt số thực (`EquirectangularLayoutHandler::CreateHdrFaces`) rồi `CreateCubeMapFromHdrFaces` tạo cubemap `RGBA16F`. `ICubeMap::IsLinear()` phân biệt nó với ảnh thường: shader skybox chỉ nhân phơi sáng, tone mapping và mã hóa `^1/2,2` cho cubemap tuyến tính; ảnh thường đi thẳng ra như cũ.

### Ánh sáng từ môi trường (IBL)

Khi cảnh có skybox, vật liệu PBR nhận ánh sáng gián tiếp từ bầu trời thay cho ambient. Phong không đổi; cảnh không có skybox dùng ambient như trước. Cách làm là **split-sum** (*Real-Time Rendering* ấn bản 4, mục 10.5.2 và 10.6.1; công thức ở tài liệu 03, mục 19).

- Chuẩn bị **một lần cho mỗi cubemap**, ở khung hình đầu tiên cảnh hiện nó (`RendererSystem::UpdateEnvironment`, nhớ theo `ICubeMap::GetSerial()`):
  - phần khuếch tán: 9 hệ số spherical harmonics, tính trên CPU từ các mặt 64 × 64 (`ICubeMap::ReadFaces`, `Environment/IrradianceSH`);
  - phần phản chiếu: cubemap `RGBA16F` 128 × 128 với 5 mức mip (roughness 0 đến 1), lọc GGX trên GPU bằng 512 mẫu mỗi texel (`BaseResourceManager::CreatePrefilteredCubeMap`, `OpenglCubeMap::CreatePrefiltered`);
  - bảng BRDF 64 × 64 (`Environment/BrdfLut`, dùng chung cho mọi bầu trời).
- Mỗi khung hình shader PBR (`ShadeEnvironment`) chỉ đọc ba thứ trên. Texture occlusion làm tối phần này như làm tối ambient.
- Cảnh không có đèn: `LightManager` đặt một đèn hướng mặc định (0,8 lx) và đánh dấu ở `LightBlockData::Ambient.a`. Vật liệu PBR đang được bầu trời chiếu thì bỏ qua đèn đó, vì bầu trời đã chiếu sáng cảnh; Phong không được bầu trời chiếu nên vẫn nhận.
- Cài đặt **chung** của cảnh: `LightManager::SetEnvironmentSettings` (`Enabled`, `Intensity`); Editor chỉnh ở panel Lighting (`Sky Lighting`, `Sky Intensity`), không phải bước undo.
- Giới hạn: chỉ tính một lần nảy giữa các mặt gương nhỏ (kim loại nhám hơi tối); lọc coi hướng nhìn trùng pháp tuyến nên phản chiếu ở góc sượt không kéo dài; môi trường ở vô cực và không bị vật khác che; ảnh thường chỉ sáng tối đa 1 nên không có "mặt trời".
- Kiểm bằng `IrradianceSH`, `BrdfLut`, `HdrPanoramaFaces` (`test_core`) và `EnvironmentApplication` (`test_wx_integration`). Tài liệu tham khảo, không chép mã: glTF-Sample-Renderer (Apache-2.0), filament (Apache-2.0), three.js (MIT).

Một component bị tắt (`Disable`) được coi như không có: mesh không material vẽ bằng màu đỉnh; transform bị tắt thì dùng ma trận đơn vị.

## 8. Cửa sổ, nhập liệu và sự kiện

```mermaid
flowchart LR
    OS["Hệ điều hành / wxWidgets"] --> WIN["IWindow<br/>(WxWindow hoặc WxEditorWindow)"]
    WIN -->|"callback sự kiện thô<br/>WindowKeyboardKey, ..."| APP["Application::SetupEvents<br/>dịch kiểu"]
    APP -->|"KeyBoardKeyEventContext, ..."| DISP["EventDispatcher::Notify"]
    DISP --> L["Listener của client<br/>(callback trả true = dừng lan truyền)"]
    WIN -->|"GetInput()"| IN["InputState<br/>KeyboardInput*, MouseInput*"]
    IN -->|"polling"| SCR["Script: CheckIsHeld,<br/>CheckIsSinglePressed"]
    APP -->|"resize"| RND["RendererSystem::Config<br/>(viewport theo cửa sổ)"]
```

- **Hai đường** đều xuất phát từ cửa sổ. Polling dùng cho điều khiển liên tục; sự kiện cho hành động rời rạc.
- `IWindow` báo **sự kiện thô** bằng kiểu riêng của nó. `Application` **dịch** sang `KeyboardKey`/`MouseButton` (trong `Input/InputCodes.hpp`) rồi mới phát. Muốn thêm một phím/nút: cập nhật **cả ba** enum — `WindowKeyboardKey` (`IWindow.hpp`), `KeyboardKey` (`InputCodes.hpp`) — và các hàm ánh xạ trong `Application.cpp` cùng từng backend (kể cả `WxEditorViewportCanvas.cpp` của Editor).
- `IWindowVisitor` cho lớp UI/ImGui chạm tới cửa sổ cụ thể mà không ép kiểu.
- `WindowPlatformFactory` tạo cửa sổ theo `WindowPlatformSpec` (`Wx` mặc định, `Injection` để truyền cửa sổ có sẵn qua `InjectedWindow`). Cùng ý tưởng với `RenderAPI::Injection`.
- **Editor có cửa sổ riêng** (`WxEditorWindow`, viết từ đầu: `wxFrame` + `wxAUI` + `WxEditorViewportCanvas`) và input riêng (`WxEditorKeyboardInput`, `WxEditorMouseInput`); nó **không** dùng `WxWindow` hay `Core/Input/Wx`. Trong `PollEvents` của nó, `wxTheApp->ProcessPendingEvents()` chạy các sự kiện wx, nên panel chạy giữa hai frame.

## 9. Bộ nhớ

```mermaid
classDiagram
    class MemoryAllocator {
        <<abstract>>
        +Contains(address) bool
    }
    class LinearAllocator {
        +Allocate()
        +Clear()
    }
    class StackAllocator {
        +Allocate()
        +Free() LIFO
    }
    class PoolAllocator {
        +Allocate()
        +Free() thứ tự bất kỳ
    }
    class MemoryManager {
        -LinearAllocator perFrame
        -StackAllocator stack
        +AllocateOnPerframe()
        +Update()
        +DetectMemoryLeak()
    }
    class MemoryChunkManager {
        -vector chunks
        +Allocate()
        +Free()
    }
    class GlobalMemoryManager {
        <<singleton>>
        +Init()
        +Update()
        +Shutdown()
    }
    MemoryAllocator <|-- LinearAllocator
    MemoryAllocator <|-- StackAllocator
    MemoryAllocator <|-- PoolAllocator
    MemoryManager o-- LinearAllocator
    MemoryManager o-- StackAllocator
    MemoryChunkManager o-- PoolAllocator : mỗi chunk bọc một pool
    GlobalMemoryManager o-- MemoryManager
```

Ai dùng gì: `ComponentContainer<T>` và `OpenglResourceManager` dùng `MemoryChunkManager`; `RendererSystem` lấy bộ nhớ per-frame từ `GlobalMemoryManager`. Mọi bộ cấp phát **không sao chép được**.

## 10. Domain: nhập và xuất model

```mermaid
flowchart LR
    F["file model"] --> FA{"SceneImporterFactory<br/>theo đuôi file"}
    FA -- ".gltf .glb" --> GI["GltfSceneImporter"]
    FA -- ".stl" --> TI["StlSceneImporter"]
    TI --> IS
    FA -- ".ply" --> PI["PlySceneImporter"]
    PI --> IS
    FA -- ".obj" --> OI["ObjSceneImporter"]
    OI --> IS
    FA -- ".fbx .dae .3ds ..." --> SI["Assimp → aiScene →<br/>AssimpSceneImporter"]
    GI --> IS["ImportedScene<br/>ImportedNode: TRS cục bộ,<br/>ImportedMesh, ImportedLight"]
    SI --> IS
    IS --> NB["ModelNodeBuilder::Build<br/>(scene, parent, tên)"]
    NB --> TREE["Cây Node dưới parent"]
    TEX["BaseResourceManager<br/>CreateTexture"] -. "texture mượn" .-> GI
    TEX -. "texture mượn" .-> SI
    TEX -. "texture mượn" .-> PI
    TEX -. "texture mượn" .-> OI
```

Các importer cùng cài đặt `ISceneImporter`; nơi cần đọc một file (`Editor/Scene/ModelImport`) hỏi `SceneImporterFactory`, không gọi thẳng một importer.

`AssimpSceneImporter` (mới) khác `AssimpModelImporter` (cũ): giữ **cây node** với transform cục bộ, trong khi bản cũ nướng transform vào đỉnh và trả `RenderModel`. Nó không đọc morph target, đèn ambient và area, camera của file 3DS, điểm và đường, map độ trong suốt và gồ ghề (bump, kể cả `bump_map` của 3ds Max), map specular của vật liệu PBR, bộ UV thứ hai và phép biến đổi UV; mỗi phần như vậy có trong file, cũng như ảnh không đọc được, có một mục trong `ImportedScene::Warnings`, như importer glTF.

**Vệt sáng của vật liệu Phong** (`ReadHighlight`): `Specular` = màu specular × hệ số của nó (FBX và 3DS), `Shininess` = số mũ trong file. `Ks 0 0 0` cho vật nhám. Giữ mặc định của `ImportedPhong` (0,3 và 32) khi file không có thông tin này: Assimp tự đặt màu trắng cho STL và PLY nhưng không cho số mũ. Vật liệu Lambert của COLLADA không có vệt sáng. `ObjSceneImporter` theo cùng luật với `Ks` và `Ns`.

### Từ vật liệu của file đến trạng thái vẽ

```mermaid
flowchart TD
    M["aiMaterial"] --> Q{"Có khóa<br/>glTF alphaMode?"}
    Q -- "BLEND" --> B["AlphaMode::Blend"]
    Q -- "MASK" --> K["AlphaMode::Mask<br/>+ AlphaCutoff"]
    Q -- "OPAQUE" --> O["AlphaMode::Opaque"]
    Q -- "không có khóa" --> Op{"độ mờ < 0,999?"}
    Op -- có --> B
    Op -- không --> O
    B --> CB["MeshConfigComponent bật blending,<br/>độ sâu chỉ đọc, sắp xếp xa → gần"]
    K --> CK["AlphaCutoff > 0 trong dữ liệu vật liệu<br/>shader Phong, PBR và shader độ sâu của bóng<br/>discard pixel alpha thấp"]
    O --> CO["Vẽ đặc, bỏ qua alpha"]
```

**Alpha nằm trong texture không tự bật blending.** Chỉ `alphaMode` (hoặc độ mờ của vật liệu với định dạng không có khóa này) quyết định. Độ mờ là `AI_MATKEY_OPACITY`; alpha của màu diffuse bị bỏ qua, vì COLLADA để nó bằng 0 ở vật liệu đặc.

**Chỉ tam giác được giữ.** `ProcessMesh` bỏ mặt là điểm hoặc đường cùng các đỉnh chỉ chúng dùng; mesh không có tam giác nào bị bỏ qua kèm cảnh báo `has no triangles (points and lines are not supported), skip`.

Ngoài ra `ModelNodeBuilder`:

- Node có **đúng một mesh**: mesh nằm ngay trên node; nhiều mesh: mỗi mesh là node con.
- Node có đúng một đèn đã thẳng hàng −Z và đặt tại gốc node: đèn nằm trên node; ngược lại mỗi đèn là một node con có vị trí/hướng riêng.
- Màu đèn của file có thể > 1 (đã nhân cường độ): phần vượt 1 tách ra thành `Intensity`, `Color` giữ trong [0, 1]. Cường độ của glTF đã là candela và lux nên giữ nguyên; FBX không ghi đơn vị, 100% của nó coi là 1 cd hoặc 1 lx.
- Tầm (`range`) của đèn điểm/spot lấy từ file glTF. File không cho thì đèn chiếu xa vô hạn theo `KHR_lights_punctual`; engine dùng `UnlimitedLightRange = 1000`, ở cách 100 m vẫn còn 99,9% ánh sáng.
- Góc nón của đèn spot trong engine là **nửa góc** như glTF. FBX ghi cả góc, nên importer chia đôi khi file là FBX.
- **Độ dài ra mét.** Sau khi nhập, 1 đơn vị là 1 m, và node gốc không mang thêm tỉ lệ nào (trừ COLLADA). Kiểm bằng `SceneImportLengthsInMeters`.

  | Định dạng | File ghi gì | Đổi ở đâu |
  |---|---|---|
  | glTF, GLB | luôn là mét | không cần đổi |
  | FBX | `UnitScaleFactor`: 1 đơn vị bằng mấy cm, thường là 1 | `aiProcess_GlobalScale` nhân đỉnh và vị trí node với `UnitScaleFactor / 100` |
  | COLLADA | `<unit meter="...">` | Assimp đặt tỉ lệ vào node gốc |
  | OBJ, STL, PLY, 3DS | không ghi đơn vị | 1 đơn vị của file coi là 1 m |
- `ImportedMaterial` giữ phần chung (màu nền, alpha, hai mặt, normal map); `Shading` là `std::variant<ImportedPhong, ImportedPbr>`, mang các trường chỉ một loại có, và chọn `PhongMaterialData` hay `PbrMaterialData`. Normal map và `normalTexture.scale` có ở cả hai; tangent đã có sẵn trong `MeshData` (của file, hoặc do `MeshTangentGenerator` tính lúc nạp).

### Importer glTF riêng

`GltfSceneImporter` đọc `.gltf` và `.glb` (glTF 2.0) thẳng từ JSON, không qua Assimp, và cho ra cùng `ImportedScene`.

```mermaid
flowchart LR
    F["file .gltf .glb"] --> R["GltfReader<br/>JSON + chunk BIN,<br/>kiểm mọi chỉ số"]
    R --> D["GltfDocument<br/>gần như nguyên văn file"]
    D --> SI["GltfSceneImporter<br/>cây node, đèn, vật liệu, texture"]
    A["GltfAccessorReader<br/>số thực, chỉ số, sparse"] --> M["GltfMeshReader<br/>tam giác, lật V, normal, tangent"]
    M --> SI
    A --> AR["GltfAnimationReader<br/>key theo giây,<br/>CUBICSPLINE → LINEAR"]
    AR --> SI
    SI --> IS["ImportedScene"]
```

- **File hỏng không làm hỏng chương trình.** Mọi lớp trên ném `GltfError` khi dữ liệu sai; `ImportScene` bắt lấy, ghi log và trả null. `GltfImportDamagedFiles` cắt và đổi từng byte của các file mẫu.
- **`extensionsRequired`.** `KHR_lights_punctual`, `KHR_mesh_quantization`, `KHR_node_visibility`, `KHR_materials_emissive_strength`, `KHR_materials_unlit`: đọc được. Các `KHR_materials_*` khác, `KHR_texture_transform`, `KHR_animation_pointer`: mở và cảnh báo, vì bỏ qua chỉ làm hình khác đi. Còn lại (Draco, meshopt, Basis Universal, extension lạ): từ chối, vì không đọc được dữ liệu.
- **Animation của node** (`translation`, `rotation`, `scale`) thành `ImportedScene::Animations`. `ModelNodeBuilder` đặt một `AnimatorComponent` trên node gốc của model: mỗi animation là một clip và một state, state đầu là mặc định, lặp lại trừ khi `extras.InputProcessor.wrapMode` nói khác, và **không tự phát** (người dùng bấm Play). `CUBICSPLINE` được lấy mẫu thành key `LINEAR` (120 mẫu mỗi giây, tối đa 32 mẫu giữa hai key). Hai key cách nhau dưới 0,2 ms là một bước nhảy: key trước lùi lại một chút, vì `AnimationTrack::AddKey` gộp key cách nhau không quá 0,1 ms.
- **Tên node chuyển động.** Track tìm node theo tên, còn glTF theo chỉ số. Node chuyển động (và các node cha của nó) trùng tên với node anh em, kể cả node con mà `ModelNodeBuilder` tự thêm, được thêm ` (1)`, ` (2)`...; dấu `/` trong tên thành `_`. Node khác giữ nguyên tên.
- **Animation hỏng không làm hỏng model.** Thời gian không tăng, thiếu giá trị, số vô hạn: animation đó bị bỏ kèm cảnh báo, model vẫn mở. Chỉ số trỏ ra ngoài file thì từ chối cả file, như mọi phần khác. Animation đổi `weights` hoặc dùng `KHR_animation_pointer`, và mọi animation khi model bị gộp thành một node, cũng bị bỏ kèm cảnh báo.
- **Nhiều scene**: importer chỉ đọc một scene mỗi lần và luôn có cảnh báo về các scene còn lại. `SceneChooser` (tham số của `SceneImporterFactory::Create`) được hỏi khi file có từ hai scene, nhận tên của từng scene và scene mặc định; không có nó thì đọc scene mặc định. Editor truyền vào hộp thoại `WxEditorWindow::AskForScene`; thời gian chờ người dùng không tính vào thời gian nạp model.
- **Node ẩn** (`KHR_node_visibility`) giữ cờ riêng của nó trong `ImportedNode::IsVisible`. `Node` của engine không có trạng thái ẩn, nên `ModelNodeBuilder` tắt `MeshComponent` và component đèn của node đó và của mọi node con. Camera không bị ẩn. Model bị gộp thành một node thì phần ẩn bị bỏ kèm cảnh báo.
- **Camera** thành `ImportedNode::Camera`, rồi `CameraComponent` trên node đó. `ymag` là nửa chiều cao còn `SetOrthographic` nhận cả chiều cao. Camera phối cảnh không có `zfar` thì mặt cắt xa là `UnlimitedFarClip` (100 km). `aspectRatio` chỉ được giữ làm số: khung nhìn quyết định tỉ lệ khi vẽ, trừ khi `extras.InputProcessor.fixedAspectRatio` là `true`; camera không có `aspectRatio` thì `ImportedCamera::AspectRatio` là 0. Camera có số đo không vẽ được (`ImportedCamera::IsValid`), và mọi camera khi model bị gộp thành một node, bị bỏ kèm cảnh báo.
- **Camera chính.** Khi chưa ai gọi `CameraManager::SetMainCamera`, renderer lấy camera đang bật đầu tiên, có thể là camera của model. Editor và `DomainDemo` tự chọn camera chính nên không bị ảnh hưởng.
- **Vật liệu** thành `ImportedPbr`: màu nền, metallic, roughness, normal, occlusion, emissive (kèm `KHR_materials_emissive_strength`) và `KHR_materials_unlit`. Thành `ImportedPhong` chỉ khi có khối vật liệu trong `extras.InputProcessor`, hoặc khi vật liệu chỉ có `KHR_materials_pbrSpecularGlossiness` (vẽ gần đúng bằng diffuse, texture specular và emissive; occlusion của nó bị bỏ).
- **Một ảnh, hai không gian màu.** Ảnh vừa là màu vừa là số đo thành hai texture; exporter gộp lại thành một ảnh vì so theo nội dung.
- **Skin** (`skins`, `JOINTS_0`, `WEIGHTS_0`) thành `ImportedScene::Skins` và `ImportedMesh::Skin`; mỗi lần mở một file có bộ `Skin` riêng. Không đọc, kèm cảnh báo: `JOINTS_1`, skin quá 256 khớp, skin có khớp nằm ngoài scene, và mọi skin khi model bị gộp thành một node.
- **Không đọc**: morph target, điểm và đường, bộ UV thứ hai, `KHR_texture_transform`, các phần mở rộng vật liệu khác (clearcoat, transmission...). Phần nào người dùng cần biết thì có một mục trong `ImportedScene::Warnings`.
- **Normal và tangent theo đặc tả**: thiếu `NORMAL` thì tính normal phẳng và bỏ `TANGENT` của file; thiếu `TANGENT` thì `MeshTangentGenerator` tính.
- **Ảnh.** URI tương đối (kể cả bắt đầu bằng `../`) được tìm bằng `TexturePathResolver`. URI là đường dẫn mạng, đường dẫn tuyệt đối hay `http:` không được mở; importer chỉ tìm tên file của nó cạnh model. Ảnh không đọc được chỉ làm mất texture đó, kèm cảnh báo.
- **Cường độ đèn** nằm riêng ở `ImportedLight::Intensity`. Assimp thì nhân sẵn vào `Color`.
- `ImportedScene::Textures` ghi nguồn, byte gốc của ảnh nhúng và cách lấy mẫu của mỗi texture, đủ để xuất lại. Cả hai importer đều điền.
- **Ảnh ngoài luôn đi qua `CreateTexture`**, kèm không gian màu và cách lấy mẫu: resource manager giữ một texture cho mỗi bộ ba đó, nên importer không tự đọc file và không đổi cách lấy mẫu của texture mà Editor đang dùng. Đường dẫn là UTF-8; `OpenglTexture.cpp` bật `STBI_WINDOWS_UTF8` để `ảnh gỗ.png` mở được cả khi bảng mã của máy không phải UTF-8.

### STL

`StlReader` nhận cả ASCII lẫn binary: file có cỡ đúng `84 + 50 × số tam giác` là binary, kể cả khi header bắt đầu bằng `solid`. `StlSceneImporter` cho mỗi tam giác ba đỉnh riêng, một solid thành một node, nhiều solid thành một node gốc và các node con. Màu theo tam giác (VisCAM/SolidView, Materialise `COLOR=`) thành vertex color. File STL không ghi đơn vị nên số trong file được coi là mét, trừ file do engine ghi: header của nó nói đơn vị và trục lên, và importer đổi ngược lại.

`StlSceneExporter` gộp mọi mesh đang hiện theo toạ độ cảnh (mesh có skin ở tư thế hiện tại), tính facet normal từ ba đỉnh, đảo thứ tự đỉnh khi ma trận lật hình, và ghi binary. Vật liệu, màu, đèn, camera, animation và cây node không vào được STL; `ISceneExporter::FindDropped` nêu từng thứ. Vì STL chỉ giữ hình khối (`ISceneExporter::HoldsScene` trả `false`), xuất STL không được tính là đã lưu cảnh, và `NodeTreeReader` đặt sẵn đỉnh của mesh skin theo khớp, kể cả khớp nằm ngoài phần được xuất. Không có mesh đang hiện, đỉnh không hữu hạn hoặc không ghi được file thì `ExportScene` trả `false` và file cũ còn nguyên.

### PLY

`PlyReader` đọc cả ba dạng `ascii`, `binary_little_endian`, `binary_big_endian` thành `PlyDocument`: các element và thuộc tính đúng như header khai, chưa hiểu nghĩa; giá trị của thuộc tính mà bên gọi không cần thì đọc qua mà không lưu (Gaussian splat có hàng chục thuộc tính mỗi điểm). `PlySceneImporter` lấy element `vertex` (`x y z`; `nx ny nz`; UV `s t`, `u v`, `tx ty` hoặc `texture_u texture_v`; màu `red green blue alpha`, `diffuse_*` hoặc `r g b`), `face` (`vertex_indices`, UV theo mặt `texcoord`, màu theo mặt khi đỉnh không có màu) và `tristrips`, rồi làm một node với một mesh Phong. Mặt nhiều hơn ba đỉnh được `PolygonTriangulator` chia (đúng cả mặt lõm, tới 10000 đỉnh; nhiều hơn thì chia quạt, có cảnh báo). File không có normal thì mỗi tam giác ba đỉnh riêng với normal phẳng. File không có mặt nào (đám mây điểm) thành node không có mesh, kèm cảnh báo. `comment TextureFile <tên>` là texture màu nền. Element và thuộc tính không đọc được nêu trong `Warnings`. File ngắn hơn header khai, chỉ số ngoài khoảng hoặc list âm thì bị từ chối.

`PlySceneExporter` gộp mesh như STL nhưng giữ đỉnh dùng chung, và ghi binary little-endian: `x y z`; `nx ny nz` (ma trận nghịch đảo chuyển vị) khi mọi mesh có normal; `s t` khi có mesh có UV; `uchar red green blue alpha` khi có vertex color hoặc màu nền khác trắng (màu nền nhân màu đỉnh, mã hoá gamma); mặt `vertex_indices` ba đỉnh. PLY không có đơn vị, nên file của engine ghi `comment InputProcessor binary PLY unit=… up=…` và importer đổi ngược lại; file của chương trình khác coi 1 đơn vị là 1 m, trục giữ nguyên. Vật liệu ngoài màu nền, đèn, camera, animation và cây node không vào được PLY (`FindDropped`); `HoldsScene` trả `false` như STL.

### OBJ

`ObjReader` và `MtlReader` chỉ biết byte: ra `ObjDocument` và `ObjMaterial`. `ObjSceneImporter` cho mỗi `o` một node (file không có `o` thì mỗi `g`) dưới node gốc mang tên file, mỗi node một mesh cho mỗi vật liệu; góc trùng vị trí, UV và normal dùng chung đỉnh. Góc không có `vn` lấy normal trung bình của nhóm làm mượt `s`, không có nhóm thì normal phẳng. Đa giác được `PolygonTriangulator` chia; màu đỉnh `v x y z r g b` đọc được; file chỉ có đỉnh mở ra node không có mesh. Cảnh cần nhiều entity hơn giới hạn thì gộp thành một node; gộp rồi vẫn quá (nhiều vật liệu hơn giới hạn) thì bị từ chối. Dòng `v` thiếu số hoặc có chữ vẫn giữ chỗ trong danh sách đỉnh, mặt dùng nó bị bỏ. File chỉ có mặt dưới ba đỉnh mở ra như file không có mặt. File nhị phân (byte NUL ở cuối file thì được bỏ qua), không có đỉnh nào đọc được, chỉ số đỉnh sai, chỉ số không phải số nguyên hay không còn mặt nào dùng được thì bị từ chối, không thử lại bằng Assimp. Góc trỏ tới `vt` hay `vn` mà file không có thì được đọc như không ghi nó, kèm một cảnh báo. Phần không đọc (đường cong, `l`, `p`...) được nêu trong `Warnings`. OBJ không ghi đơn vị: 1 đơn vị là 1 m, trục giữ nguyên.

Vật liệu là Phong, trừ khi file MTL có `Pm`, `map_Pm` hoặc `map_Pr` thì là PBR; hai map metallic, roughness được `MetallicRoughnessPacker` ghép. `norm` và `map_Kn` là normal map. `bump`, `map_Bump` theo đặc tả là độ cao nhưng Blender ghi normal map vào đó, nên ảnh có màu được dùng làm normal map, ảnh xám thì bỏ kèm cảnh báo. Không tìm được thư viện nêu ở `mtllib` thì thử thêm `<tên file obj>.mtl`. Tên trong dấu nháy kép được tìm không nháy khi không có file mang đúng tên đã ghi.

`ObjSceneExporter` ghi `<tên>.obj`, `<tên>.mtl` và ảnh trong `<tên>_textures/`, luôn là mét, trục Y lên. Mỗi node đang hiện có mesh là một `o` ở toạ độ cảnh (tên trùng thêm `.001`), mỗi mesh một `usemtl`, vật liệu giống nhau ghi một lần; ảnh metallic-roughness được tách thành `map_Pm` và `map_Pr` đã nhân hệ số; normal map là ảnh xám được ghi `norm` thay cho `map_Bump`, để mở lại không bị coi là bản đồ độ cao. OBJ không giữ cây node, đèn, camera, animation, tangent...; `FindDropped` nêu từng thứ, và `HoldsScene` trả `false` như STL.

### Exporter glTF

```mermaid
flowchart LR
    T["Cây Node"] --> NR["NodeTreeReader::Read<br/>(root, nguồn của texture)"]
    NR --> IS["ImportedScene"]
    IM["Importer bất kỳ"] -.-> IS
    IS --> SE["GltfSceneExporter<br/>dựng GltfDocument,<br/>ghi file"]
    IMG["ImageFile<br/>byte gốc của ảnh"] --> SE
    SE --> W["GltfWriter"]
    W --> F1[".gltf + .bin +<br/>thư mục _textures"]
    W --> F2[".glb"]
```

- **Đuôi file chọn dạng ghi.** `.glb`: một file chứa tất cả. Đuôi khác: `<tên>.gltf`, `<tên>.bin` và ảnh trong `<tên>_textures/`.
- **Không để lại file dở.** Mọi file được ghi ra tên tạm trước rồi mới thay file cũ. Một file không thay được (chương trình khác đang mở, chỉ đọc) thì các file đã thay trước nó được trả lại từ bản sao. Mọi ảnh được đọc xong trước khi ghi, nên xuất đè lên chính file đang mở vẫn đúng.
- **Từ chối thay vì ghi file sai.** Số không hữu hạn, chỉ số đỉnh sai, ảnh không đọc được: `ExportScene` trả `false`, log nêu tên node hoặc ảnh.
- **Phong → PBR.** Chương trình khác đọc `metallicFactor = 0` và `roughnessFactor = (2 / (shininess + 2))^(1/4)`. Giá trị Phong đúng nằm trong `extras.InputProcessor` (`ambient`, `specular`, `shininess`, `specularTexture`, `emissive`, `emissiveTexture`) và **luôn được ghi**, kể cả khi toàn giá trị mặc định: importer dựa vào khối này để mở lại thành Phong chứ không phải PBR. Emissive còn được ghi vào `emissiveFactor` (đổi sang tuyến tính, phần lớn hơn 1 vào `KHR_materials_emissive_strength`) và `emissiveTexture` cho chương trình khác. File engine xuất trước khi có luật này mà vật liệu toàn giá trị mặc định thì không có khối đó, nên mở ra thành PBR. `castShadows` của mesh và đèn cũng nằm trong `extras.InputProcessor` của node.
- **PBR** ghi thẳng vào chỗ của glTF. `emissiveFactor` không được quá 1, nên phần hơn chuyển sang `KHR_materials_emissive_strength`. `KHR_materials_unlit` được liệt kê ở `extensionsUsed`, không bắt buộc, để chương trình không biết nó vẫn mở được file.
- **Ảnh.** PNG và JPEG giữ nguyên từng byte; loại khác đổi sang PNG vì glTF không nhận. Ảnh giống nhau chỉ ghi một lần; ảnh khác nhau trùng tên thì được thêm số. Ảnh nguồn đã nằm trong `<tên>_textures/` giữ tên của nó và không bị ảnh khác ghi đè, vì lần xuất sau còn đọc nó.
- **Dữ liệu dùng chung chỉ ghi một lần.** Hai mảng giống từng byte, cùng kiểu và cùng vai trò (vị trí, normal, chỉ số...) dùng chung một accessor. Hai mesh giống nhau cả vật liệu và tên thì là một mesh; khác tên thì vẫn là hai mesh, để không mất tên, nhưng trỏ tới cùng accessor.
- **Đèn.** Màu lớn hơn 1 chuyển bớt sang cường độ; `Range` từ `UnlimitedLightRange` trở lên nghĩa là không giới hạn nên không ghi. Đèn lệch với node, hoặc node có nhiều đèn, thành node con.
- **Animation.** `NodeTreeReader` đọc mọi clip của các `AnimatorComponent` đang bật; `AnimationTrackReader` đổi từng track. Chỉ `Transform.Position`, `Transform.Rotation`, `Transform.RotationEuler` (thành quaternion) và `Transform.Scale` có chỗ trong file. Engine đặt cách nội suy cho từng key, glTF cho cả track: track trộn nhiều kiểu, có kiểu `Ease*`, hoặc xoay bằng góc Euler được lấy mẫu thành `LINEAR` (64 đoạn cho một đoạn `Ease*`, một đoạn cho mỗi π/32 góc Euler). Bước nhảy trong track như thế dài 0,5 ms. Key đứng sau `Length` của clip bị cắt. Cách lặp nằm trong `extras.InputProcessor.wrapMode` (`once`, `pingPong`; không ghi khi là `Loop`).
- **Mở lại thì chỉ còn một animator**, trên node gốc của model, với mỗi clip một state. Vì vậy máy trạng thái khác thế (tham số, transition, tốc độ, Play On Start...) và cảnh có từ hai animator đều bị cảnh báo.
- **Camera.** Mặt cắt xa bằng `UnlimitedFarClip` của camera phối cảnh nghĩa là không giới hạn nên không ghi. Camera phối cảnh theo khung nhìn và còn tỉ lệ ban đầu (1) thì không ghi `aspectRatio`, vì glTF hiểu thiếu trường này là theo khung nhìn; `CameraComponent` không nhớ file gốc có nêu tỉ lệ hay không, nên file nêu đúng 1 cũng mất trường này khi đi qua cây `Node`. Độ phơi sáng (`exposure`, EV) và tỉ lệ cố định (`fixedAspectRatio`) nằm trong `extras.InputProcessor` của camera. Camera có số đo mà glTF không cho phép (mặt cắt gần bằng 0, góc nhìn từ π trở lên...) bị bỏ kèm cảnh báo.
- **Mesh và đèn bị tắt** được ghi với `KHR_node_visibility`. `visible: false` ẩn cả node con, còn tắt component thì không. Vì vậy cây con mà mọi mesh và đèn đều bị tắt thì ẩn ở node trên cùng của nó; nếu trong cây con còn thứ đang hiện, mesh và đèn bị tắt của một node ra một node con riêng, tên `<tên node> (hidden)`.
- **Xuất riêng một node**: `NodeTreeReader::Read` nhận một node không phải gốc thì chỉ đọc nó và cây con của nó, ở đúng chỗ của nó trong cảnh. Mỗi node cha có transform khác đơn vị thành một node rỗng ở trên. Không gộp chúng vào transform của node: tỉ lệ không đều của node cha làm xiên node con đã xoay, và một bộ vị trí, góc xoay, tỉ lệ không giữ được phép xiên; track của clip cũng tính theo node cha. Animator của node cha không được xuất cùng, có cảnh báo.
- **Phần `NodeTreeReader` không đọc**: transform, camera, vật liệu và animator bị tắt, skybox, script, máy trạng thái và track khác của animator, shader riêng, texture không rõ nguồn, và các trạng thái vẽ của `MeshConfigComponent` ngoài trong suốt, bỏ mặt sau và đổ bóng (tắt depth, stencil, `RenderOrder`...). Mỗi thứ có một mục trong `ImportedScene::Warnings`.
- **Node gốc của cảnh** không thành node trong file, trừ khi chính nó mang transform, mesh, đèn hoặc camera.
- **Mesh, đèn hoặc camera trên Node không có `TransformComponent`** được renderer đặt ở gốc toạ độ thế giới, không theo Node cha. Khi có Node cha mang transform, nó được xuất thành một node gốc riêng để vẫn ở đúng chỗ đó.
- **Không tròn vòng tuyệt đối**: `FaceSides::Unspecified` đọc lại thành `Double` (glTF chỉ có có/không), `ClampToBorder` thành `ClampToEdge`, mesh trong node có nhiều mesh mất tên riêng.


### Đường cũ còn lại

`AssimpModelImporter` → `RenderModel`/`AdsMaterial` (vẽ riêng) vẫn còn trong `Domain/Model`. **Chỉ còn test (`test_engine_logic`, `test_wx_integration`) và `examples/gltf_viewer.cpp` (không build) dùng nó**; `main.cpp` (`DomainDemo`) và Editor không dùng. Code mới đi qua `SceneImporterFactory` → `ModelNodeBuilder`; đường cũ là để di chuyển rồi gỡ, không mở rộng.

## 11. Editor

Editor là một `Application` vẽ vào cửa sổ **được truyền vào** (`InjectedWindow`).

```mermaid
flowchart TB
    subgraph WIN["WxEditorWindow (implements IWindow)"]
        direction TB
        FR["wxFrame + wxAUI"]
        CV["WxEditorViewportCanvas<br/>wxGLCanvas: nhận chuột/phím,<br/>cấp GL context"]
        HP["HierarchyPanel<br/>wxTreeCtrl"]
        IP["InspectorPanel<br/>wxPropertyGrid + IComponentInspector"]
        LP["LightingPanel<br/>wxPropertyGrid: ambient, tone mapping, bóng"]
        AP["AnimatorPanel, AnimationPanel<br/>wxNotebook: đồ thị state,<br/>thanh thời gian"]
        MN["Menu: File Edit Create Tools View"]
    end
    EA["EditorApplication<br/>(sở hữu cảnh, vùng chọn, camera editor)"]
    subgraph SCENE["Cảnh sửa được"]
        SR["mSceneRoot: Node 'Scene'"]
    end
    subgraph TOOLS["Actor của editor (ngoài cây cảnh)"]
        CAM["Actor camera + EditorCameraScript"]
        GZ["TransformGizmo"]
        LG["LightGizmo"]
        BG["SelectionBoundsGizmo"]
        GR["GridGizmo"]
    end
    TL["TextureLibrary<br/>(chỗ duy nhất cùng GridGizmo<br/>với tới RendererSystem)"]
    HI["SceneHistory<br/>(Undo, Redo, cảnh đã đổi chưa)"]
    HP -- "lệnh giữa hai frame" --> EA
    IP -- "lệnh giữa hai frame" --> EA
    LP -- "Set/GetAmbient, Set/GetShadowSettings" --> EA
    AP -- "GetSelected, NotifyComponentsChanged" --> EA
    MN --> EA
    CV -- "input" --> EA
    EA --> SR
    EA --> TOOLS
    EA --> TL
    EA -- "Commit, Undo, Redo" --> HI
    HI -- "so và ghi lại" --> SR
    EA -- "RefreshScene, SetStatusText" --> WIN
```

### Điều cần nhớ

- **Hai nhóm entity**: *cảnh* (cây `Node` dưới `mSceneRoot`, thứ người dùng chỉnh sửa) và *actor của editor* (camera, gizmo, lưới) nằm ngoài cây, không bao giờ được chọn, lưu hay liệt kê.
- **Lệnh giữa hai frame**: panel và menu chạy trong `PollEvents`, gọi các lệnh của `EditorApplication` (`CreateNode`, `DeleteNode`, `RenameNode`, `ReparentNode`, `ImportModel`, `ExportScene`, `ExportSelected`, `Select`, `FocusSelected`, ...). Sau mỗi lệnh, editor chốt một bước Undo (`CommitEdit`) nếu cảnh có đổi, rồi báo cửa sổ làm tươi những gì nó hiển thị.
- **Node mới nằm ở gốc cảnh**, dù đang chọn node nào (menu Create, nút "+ Add"). Chỉ "Add Child" trong menu chuột phải của Hierarchy tạo node con.
- **Hỏi trước khi bỏ cảnh**: `EditorApplication::IsSceneChanged()` cho biết cảnh có chỗ sửa nào chưa nằm trong file không. File > New Scene, File > Exit và nút đóng cửa sổ chỉ hỏi khi có. Câu trả lời lấy từ lịch sử ([Undo và Redo](#undo-và-redo)): cảnh mới, model mở vào cảnh trống và cảnh vừa xuất trọn mà không có cảnh báo là trạng thái sạch, và Undo hay Redo trở lại đúng trạng thái đó thì cảnh lại là chưa đổi. Nếu file giữ trạng thái sạch bị ghi đè bằng thứ khác (xuất một node, hoặc xuất cả cảnh mà có cảnh báo) thì không còn trạng thái nào là sạch. Ô đang gõ dở được chốt trước khi hỏi, và trước khi xuất. Panel Lighting và việc xem animation không tính. Lưu ý: file xuất là glTF, nên thứ nó không chứa được sẽ thành cảnh báo và cảnh vẫn bị coi là chưa lưu.
- **Editor là công cụ**, nên là nơi duy nhất (cùng `GridGizmo`) được tới `SystemManager::GetSystem<RendererSystem>()`: `Assets/TextureLibrary` lấy `GetResourceManager()` từ đó; phần còn lại của Editor (kể cả nhập model) hỏi `TextureLibrary`.
- **Panel Lighting** chỉnh cấu hình chung của cả cảnh (ambient, `EnvironmentSettings`, `ShadowSettings`) qua `EditorApplication`, rồi tới `LightManager` (singleton của `Core/`, không phải system). Cấu hình này không gắn với Node gốc (khác Skybox) và `NewScene` không đặt lại nó.
- **Không dựng lại grid sau khi một ô combo đổi** (sửa ở `635d042`): xóa wxPropertyGrid (`Clear`) khi control combo của ô vừa đổi còn sống làm nó vẽ danh sách lựa chọn đã bị giải phóng (crash). Vì vậy `IComponentInspector::Apply` không bao giờ trả `true` cho một ô `AddEnum` (Camera hiện cả Field Of View lẫn Size), và panel Lighting cập nhật giá trị tại chỗ (`RefreshShadowValues`) thay vì dựng lại.
- **Hai panel animation** (khung dưới, View > Animation) sửa thẳng `AnimatorController` của node đang chọn hoặc node cha gần nhất có animator, và được gọi mỗi frame qua `WxEditorWindow::TickAnimationPanels`. Ai hủy node phải gọi `WxEditorWindow::NodeRemoving(node)` **trước** (`DeleteNode`, `NewScene`, Undo và Redo đã làm), để panel không giữ node đã giải phóng. Xem animation không sửa cảnh: `Stop` trả lại giá trị cũ, và `StopAnimations` chạy trước khi xuất cảnh, đổi cha của node, Undo hay Redo. Cách dùng: [mục 8 của tài liệu 04](04-ANIMATION.md#8-dùng-trong-editor).
- **Đo hiệu năng**: ô bên phải thanh trạng thái hiện FPS và thời gian một frame (ms), trung bình mỗi 0,5 giây. Phần tính nằm trong `Viewport/FrameStatistics` (không có đồng hồ riêng, nhận `Time::GetDeltaTime()`). Thời gian nạp model hiện sau File > Open Model, đo trong `ModelImport::Load` (`ModelImportResult::LoadMilliseconds`).
- Gizmo là mesh màu đỉnh kèm `MeshConfigComponent`: tay cầm di chuyển/xoay/tỉ lệ và tia đèn vẽ chồng lên cảnh (blending bật, kiểm tra độ sâu tắt); hộp bao vùng chọn đặc, **có** kiểm tra độ sâu và tắt `CastShadows`; lưới dùng `RenderOrder = −1` để nằm dưới các gizmo blending khác.

### Undo và Redo

Edit > Undo (`Ctrl+Z`) và Edit > Redo (`Ctrl+Y`) có tác dụng ở mọi chỗ trong cửa sổ. Menu nêu tên bước sắp hoàn tác hoặc làm lại. Riêng một ô chữ đang gõ dở thì `Ctrl+Z` hoàn tác chữ trong ô đó, và `Ctrl+Y` ngay sau đó trả lại chữ vừa gõ. Ô chữ chỉ nhớ một bước, nên bấm `Ctrl+Z` lần nữa là hoàn tác cảnh.

Không lệnh nào phải tự khai nó đã sửa gì. Editor giữ một bản ghi của cả cảnh ở lần chốt gần nhất (`SceneRecord`). Sửa xong thì gọi `CommitEdit(tên)`: cảnh được so với bản ghi, phần khác nhau thành một bước.

```mermaid
sequenceDiagram
    participant C as Lệnh, panel, gizmo
    participant E as EditorApplication
    participant H as SceneHistory
    participant R as SceneRecord
    participant S as HistoryStack
    C->>C: ghi giá trị mới vào node hoặc clip
    C->>E: CommitEdit("Move Cube")
    E->>H: Commit(tên, khóa gộp, thời điểm)
    H->>R: Update(): so cảnh với bản ghi
    R-->>H: SceneChange (rỗng thì thôi)
    H->>S: Push(SceneStep)
    Note over C,S: Ctrl+Z
    E->>E: chốt ô đang gõ dở; còn bước thì dừng animation
    E->>H: Undo()
    H->>S: Undo()
    S->>R: Apply(change, undo): dựng lại node, ghi lại giá trị
    E->>E: chọn node vừa trở lại, RefreshScene
```

| Phần (`Editor/History/`) | Việc |
|---|---|
| `SceneHistory` | mặt ngoài: `Commit`, `Undo`, `Redo`, `IsChanged` |
| `HistoryStack` | thứ tự các bước, gộp bước, giới hạn 100 bước, trạng thái nào là sạch. Không biết cảnh là gì |
| `SceneRecord` | cảnh ở lần chốt gần nhất: so ra `SceneChange`, và áp một `SceneChange` theo hai chiều |
| `ComponentRecorders` | chụp, so và ghi lại từng loại component |
| `ControllerRecord` | như trên, cho một `AnimatorController` cùng clip, state và transition của nó |
| `SceneNodeIds` | tên riêng của mỗi node trong lịch sử. Node bị xóa rồi được Undo dựng lại thì nhận lại tên cũ |

Điều cần nhớ:

- **Undo không làm vùng chọn nhảy sang mục khác.** Số thứ tự đổi khi một mục đứng trước được trả lại, nên panel Animator nhớ transition theo `AnimatorTransition::Id` (như state theo `AnimatorState::Id`) và panel Animation nhớ track theo (đường dẫn đích, thuộc tính); track vừa bị đổi đường dẫn vẫn ở số thứ tự cũ.
- **Một thao tác là một bước.** Kéo gizmo hay kéo key chỉ được chốt khi thả chuột (hoặc khi mất capture, hay một lệnh khác chen vào). Mở một model là một bước. Sửa liên tiếp cùng một ô, mỗi lần cách nhau không quá 1 giây, cũng là một bước, vì chúng có cùng khóa gộp (`mergeKey`); hộp chọn (checkbox) và ô lựa chọn (enum) không gộp.
- **Không phải bước:** chọn node, camera của Editor, xem animation, vị trí ô trên đồ thị state, giá trị parameter lúc đang chạy, panel Lighting.
- **New Scene xóa lịch sử.** Khi đang kéo gizmo hay key thì Undo bị từ chối, thanh trạng thái báo lý do.
- **Lịch sử không giữ con trỏ node hay `EntityID` trần**: node có thể đã bị hủy và id có thể đã thuộc về node khác. Bước chỉ giữ `SceneNodeId` và bản ghi.
- **Bản ghi dùng chung, không chép thừa.** Phần không đổi giữ bản ghi cũ. Đỉnh của mesh được chia sẻ (`MeshComponent::ShareMeshData`) và chỉ được chép khi có người sửa. Texture vẫn thuộc resource manager.
- **Tư thế của animation không phải là cảnh.** Lúc so, animator tạm trả giá trị của cảnh (`AnimatorComponent::SwapSceneValues`), nên Add Key giữa lúc xem thành một bước mà tư thế đang xem thì không.
- **Animator do Undo dựng lại thì đứng yên**, kể cả khi bật Play On Start, vì animator vừa thêm trong Editor cũng chờ Play.
- **Phép quay so có sai số** 10⁻⁶ cho mỗi thành phần của quaternion (hai quaternion ngược dấu là một), vì chuẩn hóa lại làm lệch chữ số cuối. Góc Euler đã ghi của `Transform` được nhớ và so kèm (sai số 10⁻³ radian): 0° và 360° là một quaternion nhưng là hai lần sửa. Mọi giá trị khác so bằng tuyệt đối.
- **Đổi tên và đổi cha giữ track** ([tài liệu 04](04-ANIMATION.md#track-tìm-node-bằng-đường-dẫn)).

Giới hạn: `ComponentRecorders` phải biết từng trường của component. Thiếu một trường thì sửa trường đó không sinh bước, và không có gì báo thiếu; xem [Thêm một component](#thêm-một-component).

### Mở một model (Ctrl+O hoặc kéo thả file)

```mermaid
sequenceDiagram
    actor U as Người dùng
    participant W as WxEditorWindow
    participant E as EditorApplication
    participant MI as ModelImport
    participant SI as ISceneImporter
    participant B as ModelNodeBuilder
    participant TL as TextureLibrary
    U->>W: Ctrl+O, chọn file
    W->>E: ImportModel(path)
    E->>E: kiểm tra còn chỗ trong ECS (EntityCapacity)
    E->>TL: GetResourceManager()
    E->>MI: Load(path, mSceneRoot, tên duy nhất, resources, maxEntities)
    MI->>MI: SceneImporterFactory chọn importer theo đuôi file
    MI->>SI: ImportScene(path, maxEntities)
    SI-->>MI: ImportedScene (hoặc null)
    MI->>B: Build(scene, parent, tên)
    B-->>MI: Node gốc của model
    MI-->>E: ModelImportResult (node, mesh, đỉnh, tam giác, texture và nguồn của chúng, cảnh báo)
    E->>TL: Register(texture, nguồn) cho từng texture
    E->>E: Select(gốc), RefreshScene, FocusSelected
    E->>W: SetStatusText("Opened ...")
```

Kéo thả file model vào cửa sổ Editor đi đúng đường này (`wxEVT_DROP_FILES` gọi `ImportModel`). Model mới được thêm **dưới gốc cảnh** (`mSceneRoot`), với tên không trùng. Thất bại thì node cha không đổi và thanh trạng thái báo lỗi. File có phần không đọc được (morph target, extension bị bỏ qua...) thì thanh trạng thái thêm `N warnings (see the log)`, nội dung nằm trong log.

Texture của material do importer tự tạo qua resource manager, còn `TextureLibrary` chỉ nhớ nguồn của texture do nó nạp. Vì thế importer ghi thêm nguồn của từng texture vào `ImportedScene::Textures` (`ImportedTexture::Source`: đường dẫn file đã tìm được, hoặc nhãn ảnh nhúng như `embedded image 0`, không chứa ký tự cấm trong tên file vì ô chọn file của property grid từ chối chúng), `ModelImport::Load` trả từng texture cùng `TextureOrigin` của nó trong `ModelImportResult::Textures` (nguồn, byte ảnh nhúng và cách lấy mẫu, để xuất lại), và `ImportModel` đăng ký chúng bằng `TextureLibrary::Register`: nhờ đó ô Diffuse/Specular Texture của Inspector hiện được nguồn của texture model nhập.

### Xuất cảnh (Ctrl+E)

File > Export Scene gọi `EditorApplication::ExportScene` → `ModelExport::Save`: `NodeTreeReader` đọc cây dưới `mSceneRoot`, hỏi `TextureLibrary` (`GetPath`, `GetOrigin`) nguồn của từng texture, rồi exporter mà `SceneExporterFactory` chọn theo đuôi file (`GltfSceneExporter`, `StlSceneExporter`, `PlySceneExporter` hoặc `ObjSceneExporter`) ghi file (xem [mục 10](#10-domain-nhập-và-xuất-model)). Camera, gizmo và lưới của Editor nằm ngoài cây nên không bị xuất. Hộp chọn file chỉ hỏi ghi đè chính file được chọn, nên trước khi xuất `ShowExportDialog` hỏi thêm về các file và thư mục đi kèm đã có (`ModelExport::FindReplaced`, tên lấy từ `ISceneExporter::GetCompanionNames`: `.mtl` của OBJ, `.bin` của `.gltf`, thư mục `_textures`), khi file chính là file mới hoặc tên của chúng không theo tên nó; chọn No thì không xuất gì. File > Export Selected Node (`ExportSelected`) đi cùng đường, nhưng đưa cho `ModelExport::Save` node đang chọn thay cho gốc của cảnh. Ambient, tone mapping và cấu hình bóng là của cả cảnh, không thuộc Node nào, nên cũng không được ghi.

Gõ tên không có đuôi `.glb`, `.gltf`, `.stl`, `.ply` hay `.obj` thì đuôi của bộ lọc đang chọn được thêm vào; gõ đuôi khác với bộ lọc đang chọn thì đơn vị và trục là của bộ lọc đầu tiên mang đuôi đó (`ModelExport::Resolve`). STL và PLY mỗi loại có hai bộ lọc: mm với Z lên (in 3D) và m với Y lên (theo engine); OBJ chỉ có m với Y lên. Có phần không xuất được thì thanh trạng thái thêm `N warnings (see the log)`.

### Điều khiển trong viewport

| Thao tác | Tác dụng |
|---|---|
| Chuột phải (giữ) + di chuột | nhìn quanh (bay) |
| W A S D, Q E (khi giữ chuột phải) | di chuyển, xuống/lên; Shift ×3 tốc độ |
| Con lăn khi giữ chuột phải | đổi tốc độ bay |
| Chuột giữa kéo | xoay quanh điểm trục |
| Shift + chuột giữa | dịch ngang |
| Con lăn | thu phóng về điểm trục |
| Nhấp chuột trái | chọn node dưới con trỏ |
| W / E / R (không bay) | gizmo di chuyển / xoay / tỉ lệ |
| F | căn camera vào node chọn, dù lớn cỡ nào: hai mặt cắt theo khoảng cách |
| Delete / Esc | xóa node, xong không chọn node nào / bỏ chọn |
| Ctrl + Z / Ctrl + Y | hoàn tác / làm lại (phím của menu, viewport không cần có tiêu điểm) |
| Ctrl khi kéo gizmo | làm tròn bước |

Trừ các phím của menu, phím chỉ tới được `EditorApplication` khi viewport đang có tiêu điểm.

### Inspector

`InspectorPanel::SetEditor` đăng ký một `IComponentInspector` cho mỗi loại component: `Transform`, `Mesh` (chỉ đọc: số đỉnh, số chỉ số; thêm Mesh là thêm một khối lập phương), `Material` (ô của Phong hoặc của PBR, tùy dữ liệu vật liệu; màu tuyến tính của PBR hiện dạng đã mã hóa qua `DisplayColor`, ảnh nạp theo không gian màu của ô), `MeshConfig` (hiện tên "Render States", có `Cast Shadows`), `DirectionalLight`, `PointLight`, `SpotLight` (cả ba có `Cast Shadows`, `Shadow Bias`; đèn thêm từ Editor bật sẵn `CastShadows`, đèn đọc từ file thì tắt), `Camera` (luôn hiện cả Field Of View và Size), `Skybox` (một ảnh hoặc sáu mặt, qua `TextureLibrary`), `Animator` (controller, `Speed`, `Play On Start`). Panel tạo cho mỗi component của node đang chọn một hạng mục (kèm hộp Enabled) và gọi `Populate` để điền thuộc tính; mỗi thay đổi gửi về `Apply`, luôn cho node đã điền vào lưới (`mShownNode`): ô đang gõ dở được ghi khi lưới đóng, lúc đó node đang chọn có thể đã là node khác. Menu "thêm component" liệt kê các inspector mà node chưa có (`Has`).

Cột phải của `AnimatorPanel` hiện thứ đang chọn trên đồ thị; mỗi loại có một lớp trong `Inspectors/`: `AnimatorControllerInspector`, `AnimatorStateInspector` (cả Any State), `AnimatorTransitionInspector`. Mỗi ô được gắn ngay lúc tạo với một `PropertyEdit`, tức là việc phải làm khi giá trị của nó đổi, nên không có chỗ nào phải tìm lại ô theo tên. Quy tắc không cần wx (đổi tên state, chọn mode cho condition) nằm trong `AnimationEditing` và có test. `PropertyGridRebuilder` là nơi duy nhất hoãn việc dựng lại lưới cho tới khi ô đang sửa được đóng (`InspectorPanel` và `AnimatorPanel` dùng chung), còn `NoAnimatorPage` là trang trống chung của hai panel animation.

### Preset

`NodePreset`: `Empty`, `Cube`, `Plane`, `Sphere`, `Cylinder`, `DirectionalLight`, `PointLight`, `SpotLight`, `Camera`. Mọi preset có `TransformComponent`; hình khối có thêm `MeshComponent` (lưới từ `MeshPrimitives`) + `MeshMaterialComponent` Phong. Mọi preset có tỉ lệ 1; `Plane` rộng 5 m ngay trong lưới, để node đặt dưới nó không bị kéo giãn. `NewScene(true)` thêm cảnh mẫu (mặt đất, khối lập phương, hình cầu, mặt trời).

## 12. Test

Test **không dùng framework**: mỗi bộ có một `main()` gọi các hàm `TestXxx()` bằng `assert` (`NDEBUG` bị tắt cưỡng bức). Có bộ lọc theo tên: `test_engine_logic.exe <Tên>`.

`tests/test_engine_logic.cpp` chỉ có `main()`; các test nằm trong `tests/engine_logic/`, mỗi file một chủ đề, xếp vào folder con theo nhóm: `gltf/`, `obj/`, `ply/`, `stl/`, `assimp/`, `scene_import/`, `node_tree/`, `materials/`, `camera_input/`, `formats/` (`CameraAndInputTests`, `MaterialTests`, `SceneImportTests`, `SceneImportMaterialTests`, `NormalMapTests`, `GltfFileTests`, `GltfImportTests`, `GltfMaterialTests`, `GltfSkinTests`, `GltfExportTests`, `NodeTreeTests`, `AssimpCameraTests`, `AssimpAnimationTests`, `AssimpSkinTests`, `AssimpPbrTests`, `StlImportTests`, `StlExportTests`, `PlyImportTests`, `PlyExportTests`, `ObjImportTests`, `ObjExportTests`) và có danh sách test của nó ở cuối file. Phần dùng chung ở `TestHelpers.hpp`, `TestResources.hpp` (resource manager giả) `GltfTestFiles.hpp`, `StlTestFiles.hpp` và `PlyTestFiles.hpp` (dựng file glTF, STL, PLY trong bộ nhớ). `tests/test_wx_integration.cpp` chạy lần lượt các ứng dụng trong `tests/wx_integration/` (`application/`, `editor/`, `renderer/`), mỗi lớp `*Application` một file.

| Bộ test | Cần cửa sổ/GL? | Bao phủ |
|---|---|---|
| `test_core` | không | `EventDispatcher`, Logger, Time, các bộ cấp phát (`Linear/Stack/Pool/MemoryManager/MemoryChunkManager`), input wx (máy trạng thái phím/chuột), vòng lặp `Application` (có renderer/cửa sổ giả), `Node` (kể cả số thế hệ của entity, `Actor` của entity đã hủy), `TransformComponent`, `Script` (kể cả `OnFixedUpdate`), `SystemManager` (kể cả `FixedUpdate`), bố cục cubemap, skybox của Node gốc, cấp ô bóng (`LightBlockShadowSlots`), chia và khớp cascade (`ShadowCascadeSplits`, `ShadowSliceSphere`, `ShadowCascadeFit`, `ShadowDepthRange`), spherical harmonics, bảng BRDF và mặt cubemap từ panorama HDR (`IrradianceSH`, `BrdfLut`, `HdrPanoramaFaces`) |
| `test_animation` | không | `Core/Systems/Animation`: nội suy, track, clip, thuộc tính, điều kiện, máy trạng thái, chuyển mượt, thứ tự sau `ScriptSystem`, `Stop` trả lại giá trị cũ, đổi đường dẫn của track, chép và so track |
| `test_engine_logic` | không | camera cũ (`OrbitCamera` và điều khiển), máy trạng thái input wx, nhập model: UV, texture fallback, `alphaMode`, blending, vật liệu PBR và `KHR_materials_unlit` của glTF, wrap mode, `doubleSided`, điểm/đường lẫn trong mesh, alpha màu diffuse của COLLADA, vệt sáng của vật liệu Phong, tangent và normal map, cây node, animation của node, camera, node ẩn, glTF thật; ghi glTF, xuất rồi mở lại (`GltfExport*`), đọc cây `Node` và clip của animator (`NodeTree*`), đọc và ghi STL (`StlImport*`, `StlExport*`), PLY (`PlyImport*`, `PlyExport*`), OBJ (`ObjImport*`, `ObjExport*`) |
| `test_editor` | không | `MeshPrimitives`, `NodePresets`, `NodeBounds`, `ModelImport` (kể cả texture và nguồn của chúng), `ViewportPicker`, các gizmo, `TextureLibrary` (kể cả `Register`), `FrameStatistics`, `AnimationEditing`, `AnimatorSelection`, `TrackTargets`, lịch sử (`HistoryStack*`, `ComponentRecorders*`, `SceneHistory*`, `ControllerRecord*`), công cụ trên model nhập |
| `test_wx_integration` | **có** (màn hình + OpenGL 4.1) | wx + GL thật: shader Phong và PBR, texture nhúng, input wx, framebuffer màu và độ sâu, bóng Directional/Point (Hard, PCF, đổi kích thước map), cascade với camera lùi xa, camera trực giao, vật đổ bóng ở xa và bóng kéo qua nhiều cascade (`CascadedShadowApplication`), skybox không lộ cạnh giữa các mặt, ảnh `.hdr` và ánh sáng từ skybox trên vật liệu PBR (`EnvironmentApplication`), MSAA làm mịn cạnh và theo viewport (`MsaaApplication`); Editor với cửa sổ và panel thật (`EditorWindowApplication`: ô Inspector đang gõ dở, xóa node, căn camera vào model lớn; `EditorSceneApplication`: node mới nằm ở gốc, câu hỏi trước khi bỏ cảnh, xem animation không sửa cảnh, Undo và Redo của từng loại thao tác qua cửa sổ thật; các bước cần menu bật lên chỉ chạy trên Windows) |

Test nhập model dùng fixture trong `tests/assets` (đường dẫn qua `TEST_ASSET_DIR`), chia hai nhóm: `models/<định dạng>/` (model mẫu để xem, mỗi định dạng một thư mục) và `features/` (tệp kiểm tính năng khác, không phải để xem model: `gltf/`, `glb/`, `stl/`, `ply/`, `textures/`, `skybox/`). Nhóm tính năng có `features/gltf/alpha_modes.gltf`/`.bin` (ba quad: hướng UV, nền đặc, đĩa alpha `BLEND`) và bản `MASK` `features/gltf/alpha_modes_mask.gltf` (`alphaCutoff` 0,3), và `features/gltf/animation.gltf` (hai animation: `LINEAR`, `STEP` và `CUBICSPLINE`, có node trùng tên và tên có `/`). `tests/assets/features/skybox/` là bộ ảnh có nhãn để kiểm skybox bằng mắt (chưa test nào đọc).

Chạy nhanh trên Windows (PowerShell, tại thư mục gốc repo):

```powershell
foreach ($t in 'test_core','test_animation','test_engine_logic','test_editor','test_wx_integration') { & ".\x64\Debug\$t.exe" *> $null; "{0}: {1}" -f $t, $LASTEXITCODE }
```

Mã thoát 0 là đạt. Quy trình sửa code đã có test: viết test tạm `TestXxx_temp_<WhatItChecks>` (tên trong bảng `Xxx_temp_<WhatItChecks>`, phần sau `_temp_` nói hành vi mới mà test kiểm) tương đương trước, chạy cả nhóm bằng bộ lọc `_temp_`, thay test thật sau khi người dùng xác nhận, không commit test `_temp_` (xem CLAUDE.md).

## 13. Công thức mở rộng

### Thêm một component

1. Tạo lớp kế thừa `ECS::IComponent` (nơi hợp lý: `Core/Systems/<Tên>/`). Để dữ liệu là chính, logic đặt ở system hoặc script.
2. Gắn bằng `node.AddComponent<T>(...)` hoặc `actor.AddComponent<T>(...)`.
3. Nếu renderer phải biết tới nó: thêm xử lý trong `RendererSystem`, giữ kết quả độc lập API.
4. Nếu Editor phải sửa được nó: viết một `IComponentInspector` và đăng ký trong `InspectorPanel::SetEditor`, rồi thêm một mục trong `ComponentRecorders` (`Editor/History/ComponentRecorders.cpp`), cùng tên với inspector, để Undo biết nó.
5. Thêm **một trường** vào component đã có mục trong `ComponentRecorders` thì thêm trường đó vào mục ấy (đọc, so và ghi) và vào test `ComponentRecordersRoundTrip`. Với vật liệu thì sửa `Clone` và `IsSameAs` của lớp dữ liệu.

### Thêm một system

1. Kế thừa `ISystem`, đặt `ESystemPriority` trong constructor.
2. **Đăng ký trong `Application::SetupSystems`** (`systems.AddSystem<T>(...)`); dùng `AddDependency` nếu cần thứ tự cụ thể.
3. **Không** thêm accessor vào `Application` và không để client đụng tới system. Đây là thay đổi thiết kế: phải nói trước và cập nhật CLAUDE.md cùng code.

### Thêm logic cho client

Kế thừa `Script`, ghi đè `OnCreate`/`OnUpdate`/`OnDestroy`, gắn bằng `ScriptComponent::AddTo<T>(actor, ...)`. Script không được hủy actor/Node của chính nó.

### Thêm animation

Animate một trường mới của component, thêm kiểu nội suy hoặc loại điều kiện: xem [mục 9 của tài liệu 04](04-ANIMATION.md#9-mở-rộng).

### Thêm một phím hay nút chuột

Cập nhật **cả**: `WindowKeyboardKey` (`Core/Window/IWindow.hpp`), `KeyboardKey` (`Core/Input/InputCodes.hpp`), các hàm ánh xạ trong `Application.cpp`, và mỗi backend cửa sổ/input (kể cả `Editor/Window/WxEditorViewportCanvas.cpp`).

### Thêm một backend

- *Renderer*: cài `IRendererPlatform` (cùng `BaseRendererCommand`, `BaseResourceManager`, `BaseFrameBufferManager` và các interface tài nguyên) trong thư mục con đặt theo backend (`Systems/Renderer/<Backend>/`), thêm giá trị `RenderAPI`, thêm nhánh trong `RendererPlatformFactory`.
- *Cửa sổ*: cài `IWindow` (+ input) trong thư mục con (`Window/<Backend>/`), thêm giá trị `WindowPlatformSpec`, thêm nhánh trong `WindowPlatformFactory`.
- Đặt tên `<Backend><Khái niệm>`; **không** tạo namespace con.

### Thêm cách tìm texture hoặc đổi cờ importer

Sửa trong `TexturePathResolver::Resolve` (các importer dùng chung) / danh sách cờ của `AssimpSceneImporter`, **không** ở nơi gọi. Phải giữ `SceneImportTextureCoordinates` và `SceneImportTextureFallback` đạt, và kiểm tra trên một model glTF và một model FBX. Đừng bật `aiProcess_FlipUVs` hay `aiProcess_CalcTangentSpace`.

### Thêm file nguồn

- `CMakeLists.txt` dùng `file(GLOB ...)`: thêm `.cpp` mới chỉ cần **chạy lại configure**. Chỉ nguồn của backend Wx/OpenGL/SpdLog được biên dịch.
- Project Visual Studio trong `msvc/` được sinh ra: sau khi thêm/xóa file (hay đổi các danh sách trong `CMakeLists.txt`, rồi cùng danh sách trong `msvc/generate.py`), chạy `python msvc/generate.py`.

## 14. Quy ước và điểm cần lưu ý

### Quy ước mã (tóm tắt, bản đầy đủ trong CLAUDE.md)

- Tên: `PascalCase` cho lớp, hàm (kể cả private), enum và giá trị enum, trường public của struct; `mPascalCase` cho biến thành viên; `sPascalCase` cho static; `camelCase` cho biến cục bộ và tham số; macro `UPPER_SNAKE` có tiền tố (`CORE_*`, `IP_*`). Interface bắt đầu bằng `I`.
- `Core/` và `Editor/`: 4 dấu cách, ngoặc **Allman**; dòng dài tối đa 120 cột, ngắt gần giống CSharpier. File mới thì chạy `clang-format -i --style=file <file>` (bản 22 trở lên), file cũ ở mọi thư mục chỉ định dạng các dòng vừa sửa bằng `--lines=<đầu>:<cuối>` (clang-format không định dạng thân lambda truyền làm đối số: viết tay theo Allman). `Domain/` có kiểu riêng (tab, ngoặc K&R; riêng `Domain/Camera/` đặt ngoặc ở dòng mới) và namespace riêng (`Model`, `Domain::Camera`). Cấu hình: `.clang-format` ở gốc repo, `Domain/.clang-format`, `Domain/Camera/.clang-format`.
- Một lớp chính mỗi file, `.hpp` + `#pragma once`, tên file = tên lớp.
- Sở hữu: `Unique<T>`/`Shared<T>`; **con trỏ thô nghĩa là mượn**, trừ khi API nói rõ nhận quyền sở hữu (như `InjectedWindow`).
- Log qua macro `IP_ENGINE_*` / `IP_CLIENT_*`, không gọi `Logger` trực tiếp. TRACE/DEBUG biến mất ở bản Release.
- Giữ header wxWidgets/GL/Assimp ra khỏi header dùng chung; khai báo trước (forward declare).

### Điểm cần lưu ý

- **Giới hạn 4096 component mỗi loại** (xem [mục 5](#5-ecs)): model rất lớn bị gộp thành một node (`Flattened`).
- **Hủy theo đúng thứ tự**: buffer GPU phải được giải phóng khi context GL còn sống ([mục 3](#3-vòng-đời-ứng-dụng)).
- **Đường importer cũ** (`AssimpModelImporter`, `RenderModel`): chỉ test và example không build còn dùng; không mở rộng.
- **Tài liệu cũ**: `docs/sua-loi-input-wx.md` là báo cáo lỗi có ngày, giữ nguyên làm lịch sử.
- **Chưa có** morph target, vẽ điểm và đường, opacity texture, build Release và CI (xem [mục 15 của tài liệu 01](01-LY-THUYET-NEN-TANG.md#15-giới-hạn-đã-biết)).
