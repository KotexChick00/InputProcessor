# Kế hoạch: lịch sử Undo/Redo của Editor

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `Ctrl+Z`, `Ctrl+Y` và menu Edit hoàn tác và làm lại mọi chỗ sửa cảnh trong Editor; sửa luôn L7 và L8 của `RA-SOAT-LOGIC.md`.

**Architecture:** Editor giữ bản ghi của cảnh ở lần chốt gần nhất (`SceneRecord`). Mỗi lệnh sửa kết thúc bằng một lần chốt: so cảnh với bản ghi, phần khác nhau thành một bước trong `HistoryStack`. Bước chỉ giữ `SceneNodeId` và bản ghi, không giữ con trỏ node hay `EntityID` trần.

**Tech Stack:** C++20, wxWidgets (menu, phím), ECS và Animation của `Core/`. Không thêm thư viện, không chép code. Ý tưởng so trước/sau lấy từ O3DE, mốc "đã lưu" và gộp bước lấy từ Godot.

**Spec:** mục "Thiết kế" ngay dưới đây. Trạng thái: chủ repo đã duyệt ngày 23/12/2026.

## Thiết kế

### Mã nguồn nằm ở đâu

```
Core/                                       chỉ thêm thứ engine nào cũng dùng được, không biết "Undo" là gì
  ECS/Actor                                 L7: giữ thêm generation
  Systems/Animation/AnimationClip           đổi đường dẫn track, thay cả danh sách track
  Systems/Animation/IAnimationTrack         Clone, IsSameAs
  Systems/Animation/AnimatedValueBackup     Swap: tạm đổi tư thế animation lấy giá trị của cảnh
  Systems/Renderer/Material/IMaterialData   Clone, IsSameAs
  Systems/Renderer/Components/MeshComponent chia sẻ MeshData, sửa thì mới chép

Editor/History/                             không wx, không GL, build vào test_editor
  IHistoryStep.hpp                          Undo(), Redo()
  HistoryStack                              thứ tự bước, gộp bước, giới hạn, mốc sạch. Không biết cảnh là gì
  SceneNodeIds                              SceneNodeId <-> node đang sống
  ComponentRecorders                        chụp, so, ghi lại từng loại component. Thêm loại component thì sửa ở đây
  ControllerRecord                          chụp, so, ghi lại một AnimatorController
  SceneRecord                               cảnh ở lần chốt gần nhất: so ra SceneChange, áp SceneChange
  SceneStep                                 IHistoryStep của một SceneChange
  SceneHistory                              mặt ngoài: Commit, Undo, Redo, IsChanged

Editor/Animation/TrackTargets               L8: track đi theo node khi đổi tên, đổi cha
Editor/EditorApplication                    giữ một SceneHistory; mọi lệnh sửa kết thúc bằng CommitEdit
Editor/Window, Editor/Panels                menu, phím, tên bước, kết thúc kéo key
```

Phụ thuộc một chiều: `Panels`, `Window` → `EditorApplication` → `History` → `Core`. `History` không include gì của `Panels`, `Window` hay `EditorApplication`.

### Quyết định

| Việc | Chọn | Lý do |
|---|---|---|
| Phạm vi so khi chốt | Cả cảnh, không phải nơi gọi tự khai node nào đã đổi | Nơi gọi khai thiếu thì mất bước mà không ai biết. So tại chỗ, phần không đổi dùng lại bản ghi cũ nên không cấp phát |
| Thứ tự node con | Bản ghi của node cha giữ danh sách id con | Xóa node đầu không làm mọi node em thành "đã đổi"; không cần thêm hàm chèn vào `Node` |
| Áp một bước | Tách các node con của cha có danh sách đổi, rồi gắn lại đúng thứ tự, `keepWorldTransform = false` | Node không bị hủy giữ nguyên con trỏ nên panel và vùng chọn còn dùng được; transform cục bộ lấy từ bản ghi, không qua ma trận |
| Mốc sạch sau export | Chỉ trạng thái vừa export là sạch, các mốc cũ mất | File cũ có thể vừa bị ghi đè; coi mốc cũ là sạch thì mất dữ liệu mà không hỏi |
| Mở model vào cảnh trống còn sạch | Trạng thái mới cũng sạch, mốc cũ còn | Giữ cách làm hiện nay |
| Sửa tay thuộc tính đang bị animation ghi | Không thành bước | `Stop()` trả giá trị cũ nên chỗ sửa đó mất (`docs/04-ANIMATION.md`). Add Key thì thành bước |
| Kéo gizmo, kéo key | Chốt một lần khi thả chuột, mất focus hoặc mất capture | Không cần cơ chế mở/đóng nhóm |
| Giữ nút mũi tên của ô số | Các lần chốt cùng `MergeKey` cách nhau không quá 1 s là một bước | Nếu không, 50 nấc chiếm nửa lịch sử |
| Mục Undo/Redo trong menu | Luôn bật, lịch sử trống thì thanh trạng thái báo | Mục menu bị tắt vẫn nuốt phím tắt, ô chữ sẽ mất `Ctrl+Z` của nó |
| Giới hạn | 100 bước | Đủ dùng, chặn bộ nhớ tăng mãi |

**Không thành bước:** chọn node, camera Editor, preview, vị trí ô trên đồ thị state, giá trị parameter lúc đang chạy, pane Lighting (cấu hình cả chương trình, hôm nay cũng không tính là sửa cảnh), các mặt skybox chưa chọn đủ sáu.

**Thay đổi so với bản trình bày trong phiên:** `Node` ở `Core/` không cần sửa nữa; `ControllerRecord` làm trước khi nối vào Editor, vì nếu nối trước thì có một commit mà sửa animation không được đánh dấu và New Scene không hỏi.

## Global Constraints

- Chỉ làm sau khi chủ repo đồng ý. Hỏi trước mỗi commit. Không push, không mở PR, không đổi nhánh.
- `Editor/`: 4 dấu cách, Allman, `namespace Editor`, hằng số PascalCase. `Core/`: `namespace CoreEngine`, hằng số UPPER_SNAKE_CASE. Dòng tối đa 120 cột.
- clang-format 22+: cả file với file mới, chỉ dòng đã sửa với file cũ. Trước commit chạy `pwsh tools/tidy.ps1`.
- Test cũ bị ảnh hưởng: viết bản `_temp_<ViệcKiểm>` cạnh nó, xác nhận xong mới sửa test gốc và xóa bản tạm. Không commit `_temp_`.
- Mỗi test mới phải được thấy hỏng trước. Mỗi commit code: năm bộ test đạt.
- Lỗi tìm ra trong lúc làm: báo nguyên nhân và dẫn chứng (`file:dòng`, số liệu).
- File `.cpp` mới của `Editor/History/` và `TrackTargets.cpp`: thêm vào danh sách `test_editor` ở `CMakeLists.txt` và `msvc/generate.py`, configure lại, chạy `py msvc/generate.py`.
- Commit message tiếng Việt kiểu `Feat:`, `Fix:`, `Docs:`, kết thúc bằng `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.

**Configure** (x64 Developer PowerShell, đặt `VCPKG_ROOT`; dùng lại thư viện đã build ở checkout chính):

```powershell
cmake --preset vcpkg-debug -DVCPKG_INSTALLED_DIR=D:/InputProcessor/build/vcpkg-debug/vcpkg_installed -DVCPKG_MANIFEST_INSTALL=OFF
```

**Build:** `cmake --build --preset vcpkg-debug`. **Năm bộ test:** `ctest --preset vcpkg-debug`. **Một nhóm:** `build/vcpkg-debug/test_editor <tên>`.

**Trước Task 1:** configure, build và chạy năm bộ test trên code hiện tại, ghi lại kết quả làm mốc. Bộ nào đã hỏng sẵn thì báo trước khi sửa gì.

## Review Focus

1. Gõ dở một ô rồi chọn Undo: giá trị vừa gõ được hoàn tác, các bước trước còn nguyên, không có bước thừa. Test ở Task 7.
2. Có node Camera, đổi cỡ cửa sổ (renderer tự ghi `AspectRatio`): không sinh bước, cảnh không bị coi là đã đổi. Test ở Task 4.
3. Xem animation rồi Stop: phép quay lệch ở chữ số cuối vì chuẩn hóa lại; lần chốt sau không được sinh bước từ sai số này. Test ở Task 5.
4. Xóa model lớn rồi Undo, lặp lại nhiều lần: đỉnh không bị chép thêm, texture và material còn đúng. Test ở Task 4 và Task 5.
5. Undo làm mất thứ panel đang hiện (clip vừa tạo, state đang chọn, node đang chọn): panel chuyển sang thứ còn lại, không dùng con trỏ đã hủy. Test ở Task 7 và Task 8.

---

### Task 1: `Actor` không nhận nhầm entity mới (L7)

**Files:**
- Modify: `Core/ECS/Actor.hpp`, `Core/ECS/Actor.cpp`, `Editor/Inspectors/SkyboxInspector.hpp`, `Editor/Inspectors/SkyboxInspector.cpp`
- Test: `tests/test_core.cpp`, `tests/wx_integration/EditorSceneApplication.hpp`

**Interfaces — Produces:**

```cpp
explicit Actor(EntityID entityID);   // The entity that has this id now
uint32_t GetGeneration() const;
bool IsValid() const;                // Alive, and still the entity this actor was made for
bool operator==(const Actor& other) const; // Id and generation
```

- [ ] **Step 1: Viết test hỏng `ActorOfDestroyedEntity`** (`test_core`)

```cpp
ECS::Shutdown(); // No other id waits to be used again
ECS::Actor destroyed = ECS::CreateActor();
destroyed.AddComponent<TransformComponent>();
ECS::Actor copy = destroyed;
ECS::DestroyActor(destroyed);
ECS::Actor newer = ECS::CreateActor();
newer.AddComponent<TransformComponent>()->SetPosition({7, 7, 7});
CHECK(newer.GetID() == copy.GetID()); // The id is used again
CHECK(newer.IsValid() && !copy.IsValid() && copy != newer);
CHECK(copy.GetComponent<TransformComponent>() == nullptr && !copy.HasComponent<TransformComponent>());
copy.DisableComponent<TransformComponent>();
copy.RemoveComponent<TransformComponent>();
copy.Destroy();
CHECK(newer.IsValid() && newer.IsComponentEnabled<TransformComponent>());
```

- [ ] **Step 2: Chạy, thấy hỏng.** `build/vcpkg-debug/test_core ActorOfDestroyedEntity` → `FAILED` ở dòng `!copy.IsValid()`.
- [ ] **Step 3: Sửa `Actor`.** Giữ `uint32_t mGeneration`; actor cũ đọc thì nhận `nullptr`/`false`, ghi thì không làm gì. `EntityID` giữ nguyên kiểu và giá trị (`test_core.cpp:971` kiểm id được dùng lại).
- [ ] **Step 4: Viết test hỏng `CheckSkyboxFacesOfDeletedNode`** (`EditorSceneApplication`): node A có Skybox, chọn mặt "Right" qua `wxPropertyGrid::ChangePropertyValue`, xóa A, tạo node B có cùng `EntityID`, thêm Skybox bằng `AddComponent<SkyboxComponent>()`, chọn B. Khẳng định ô "Right" của B trống.
- [ ] **Step 5: Sửa.** Khóa của `mPendingFaces` là `std::map<std::pair<EntityID, uint32_t>, CubemapTextureFiles>`, lấy từ `node.GetActor()`.
- [ ] **Step 6: Chạy năm bộ test, format, tidy, hỏi commit.** `Fix: Actor của vật đã hủy không trỏ sang vật mới (L7)`

---

### Task 2: Track đi theo node khi đổi tên, đổi cha (L8)

**Files:**
- Create: `Editor/Animation/TrackTargets.hpp`, `Editor/Animation/TrackTargets.cpp`
- Modify: `Core/Systems/Animation/IAnimationTrack.hpp`, `Core/Systems/Animation/AnimationClip.hpp`, `.cpp`, `Editor/EditorApplication.hpp`, `.cpp`, `Editor/Panels/HierarchyPanel.cpp`, `Editor/Panels/InspectorPanel.cpp`, `CMakeLists.txt`, `msvc/generate.py`
- Test: `tests/test_animation.cpp`, `tests/test_editor.cpp`, `tests/wx_integration/EditorSceneApplication.hpp`

**Interfaces — Produces:**

```cpp
// AnimationClip: points the track to another node, and changes GetVersion(). False, with nothing changed, when the track
// isn't one of this clip or the clip already has a track for that path and property.
bool SetTrackPath(const IAnimationTrack* track, std::string targetPath);

// Editor: keeps the tracks on their nodes when a node gets another name or parent.
class TrackTargets
{
public:
    // Before the change. newParent: null when only the name changes.
    explicit TrackTargets(CoreEngine::Node& node, CoreEngine::Node* newParent = nullptr);
    // After it: gives the tracks the new paths. False, with no path changed, when a node that was found before can't be
    // found any more, or two tracks of a clip would have the same path and property.
    bool Follow();
    // The tracks whose node left the subtree of their animator. They keep their path.
    size_t GetLostCount() const;
};

// EditorApplication: false when the name is empty, the same or refused (the status bar says why).
bool RenameNode(CoreEngine::Node* node, const std::string& name);
```

- [ ] **Step 1: Viết test hỏng `AnimationClipTrackPath`** (`test_animation`): đổi đường dẫn thì `Sample` ghi vào node mới, key còn nguyên, `GetVersion()` khác trước; track của clip khác và đường dẫn đã có track cùng thuộc tính → `false`, không đổi gì.
- [ ] **Step 2: Hiện thực `SetTrackPath`.** `IAnimationTrack` có setter riêng tư, `AnimationClip` là friend.
- [ ] **Step 3: Viết test hỏng** (`test_editor`), cây `Hero(Animator)/Body/Arm`, track `Body/Arm`:

| Test | Thao tác | Khẳng định |
|---|---|---|
| `TrackTargetsRename` | `Body` → `Torso` | track là `Torso/Arm`, `Follow()` đúng, `ResolveTarget` ra node cũ |
| `TrackTargetsRenameRefused` | `Arm` → `L/R`; `Arm` → tên của node anh em đứng trước; node anh em đứng trước không có track → `Arm` | `Follow()` sai, đường dẫn không đổi |
| `TrackTargetsRenameAnimator` | `Hero` → `Boss` | track không đổi, `Follow()` đúng |
| `TrackTargetsRepair` | track trỏ tới `Leg` không tồn tại; `Arm` → `Leg` | `Follow()` đúng (đổi tên để sửa clip hỏng là hợp lệ) |
| `TrackTargetsReparent` | `Arm` sang `Hero/Head` | track là `Head/Arm` |
| `TrackTargetsLeave` | `Arm` ra ngoài `Hero` | `Follow()` đúng, `GetLostCount() == 1`, đường dẫn không đổi |

- [ ] **Step 4: Hiện thực `TrackTargets`.** Xét animator của mọi node tổ tiên của `node` và của `newParent` (không tính chính `node`). Kiểm hết rồi mới ghi.
- [ ] **Step 5: Nối vào lệnh.** `RenameNode`: đổi tên, `Follow()` sai thì trả tên cũ, `RefreshScene()` và báo `Can't rename to 'L/R': an animation finds the node by its name`. `ReparentNode`: trùng tên ở cha mới thì dùng `MakeUniqueChildName`; `GetLostCount() > 0` thì báo `Moved 'Arm': 1 track lost its node`. `HierarchyPanel::OnEndLabelEdit` gọi `event.Veto()` khi bị từ chối; `InspectorPanel::ApplyName` hiện lại tên cũ.
- [ ] **Step 6: Viết test `CheckTracksFollowNodes`** (`EditorSceneApplication`): đổi tên và đổi cha qua lệnh của Editor rồi `PreviewClip`, node vẫn được animate; tên `L/R` bị từ chối và ô Name hiện tên cũ. Thấy hỏng trước bằng cách tạm bỏ lời gọi `Follow()`.
- [ ] **Step 7: Chạy năm bộ test, thử trên Editor thật, format, tidy, hỏi commit.** `Fix: Track đi theo node khi đổi tên hoặc đổi cha (L8)`

---

### Task 3: `HistoryStack`

**Files:**
- Create: `Editor/History/IHistoryStep.hpp`, `Editor/History/HistoryStack.hpp`, `Editor/History/HistoryStack.cpp`
- Modify: `CMakeLists.txt`, `msvc/generate.py`
- Test: `tests/test_editor.cpp`

**Interfaces — Produces:**

```cpp
class IHistoryStep
{
public:
    virtual ~IHistoryStep() = default;
    virtual void Undo() = 0;
    virtual void Redo() = 0;
};

struct HistoryLabel
{
    std::string Name;     // As the Edit menu shows it: "Move Cube"
    std::string MergeKey; // Not empty: a push with the same key within MergeWindow joins the last step
    float Time = 0.0f;    // Seconds (Time::GetTimeNow); the stack has no clock
};

class HistoryStack
{
public:
    static constexpr size_t MaxSteps = 100;
    static constexpr float MergeWindow = 1.0f; // Seconds since the last push

    void Push(Unique<IHistoryStep> step, const HistoryLabel& label); // Already done: Redo isn't called
    bool Undo(); // False when there is nothing to undo
    bool Redo();
    std::string GetUndoName() const; // Empty when there is nothing to undo
    std::string GetRedoName() const;
    void Clear();         // No steps; the state is clean
    bool IsClean() const; // Whether the scene as it is now is in a file, or is a new one
    void MarkClean();     // This state too
    void MarkSaved();     // Only this state
};
```

- [ ] **Step 1: Viết test hỏng**, với một `IHistoryStep` ghi `"undo A"`, `"redo A"` vào vector:

| Test | Khẳng định |
|---|---|
| `HistoryStackOrder` | A, B, `Undo` hai lần → `undo B`, `undo A`; `Redo` → `redo A`; lần `Undo` thứ ba trả `false`; tên đúng ở từng lúc |
| `HistoryStackNewEditDropsRedo` | A, `Undo`, B → `GetRedoName()` rỗng |
| `HistoryStackMerge` | cùng khóa ở 0,0 s, 0,9 s, 1,8 s là một bước, `Undo` chạy ngược thứ tự; cách 1,1 s là hai bước; khóa rỗng không gộp; sau `Undo` rồi `Redo` không gộp |
| `HistoryStackMergeKeepsSavedState` | `MarkSaved()` rồi push cùng khóa: thành bước mới, `Undo` → `IsClean()` |
| `HistoryStackClean` | mới thì sạch; push → không; `Undo` → sạch; `MarkSaved()`, push, `Undo` → sạch, `Undo` nữa → **không** sạch; `MarkClean()` giữ mốc cũ; lưu, `Undo`, push bước khác → không đường nào về lại mốc sạch |
| `HistoryStackLimit` | 101 bước → `Undo` được 100 lần, và trạng thái cũ nhất còn lại không bị coi là sạch |

- [ ] **Step 2: Chạy, thấy hỏng.** `build/vcpkg-debug/test_editor HistoryStack` → không biên dịch được vì thiếu header; tạo header với thân hàm rỗng để thấy `FAILED`.
- [ ] **Step 3: Hiện thực.** Một mục giữ `std::vector<Unique<IHistoryStep>>` (bước gộp nối vào mục cuối), tên và số trạng thái sau mục đó. Số trạng thái tăng dần, không dùng lại; mốc sạch là tập số trạng thái.
- [ ] **Step 4: Chạy lại, đạt. Format, tidy, hỏi commit.** `Feat: Ngăn xếp bước cho lịch sử của Editor`

---

### Task 4: Chụp và ghi lại từng loại component

**Files:**
- Create: `Editor/History/ComponentRecorders.hpp`, `Editor/History/ComponentRecorders.cpp`
- Modify: `Core/Systems/Renderer/RendererPrimitives.hpp`, `Core/Systems/Renderer/Material/IMaterialData.hpp`, `BaseLitMaterialData.hpp`, `PhongMaterialData.hpp`, `PbrMaterialData.hpp`, `Core/Systems/Renderer/Components/MeshComponent.hpp`, `.cpp`, `Editor/Panels/InspectorPanel.cpp`, `CMakeLists.txt`, `msvc/generate.py`
- Test: `tests/test_editor.cpp`

**Interfaces — Produces:**

```cpp
// Core. ColorRGBA, CullFaceOptions, DepthOptions, StencilOptions, BlendOptions and the material structs:
bool operator==(const X&) const = default;
// IMaterialData:
virtual Unique<IMaterialData> Clone() const = 0;
virtual bool IsSameAs(const IMaterialData& other) const = 0; // Same kind and same fields
// MeshComponent:
Shared<const MeshData> ShareMeshData() const; // The next edit of this component copies the data first
void SetSharedMeshData(Shared<const MeshData> meshData, bool hasDefaultIndices);

// Editor. The values of one component at one moment. Never changes, so any number of steps can share it.
class IComponentRecord
{
public:
    virtual ~IComponentRecord() = default;
};

class IComponentRecorder
{
public:
    virtual ~IComponentRecorder() = default;
    virtual const char* GetName() const = 0; // As IComponentInspector::GetName
    virtual Shared<const IComponentRecord> Capture(const CoreEngine::Node& node) const = 0; // Null: no such component
    virtual bool Matches(const CoreEngine::Node& node, const IComponentRecord* record) const = 0;
    // Adds the component when it is missing; a null record removes it.
    virtual void Apply(CoreEngine::Node& node, const IComponentRecord* record) const = 0;
};

class ComponentRecorders
{
public:
    static const std::vector<Unique<IComponentRecorder>>& GetAll();
    static const IComponentRecorder* Find(std::string_view name); // Null when there is none
};
```

Giá trị của từng loại, ngoài `Enabled` mà loại nào cũng có:

| Tên | Giữ |
|---|---|
| `Transform` | `Position`, `Rotation` (quaternion), `Scale` |
| `Mesh` | `Shared<const MeshData>` (so bằng con trỏ), `HasDefaultIndices` |
| `Material` | con trỏ shader, bản sao `IMaterialData` (có thể rỗng) |
| `Render States` | năm trường của `MeshConfigComponent` |
| `Directional Light`, `Point Light`, `Spot Light` | mọi trường công khai |
| `Camera` | phép chiếu, `FovY`, chiều cao trực giao, gần, xa, `Exposure`, `IsAspectRatioFromViewport`; `AspectRatio` chỉ khi không lấy từ viewport |
| `Skybox` | con trỏ cubemap |
| `Animator` | `Shared<AnimatorController>`, tốc độ, `PlayOnStart` |

- [ ] **Step 1: Viết test hỏng:**

| Test | Khẳng định |
|---|---|
| `ComponentRecordersRoundTrip` | với cả 10 loại: đặt mọi trường khác mặc định, tắt component, `Capture`, xóa component, `Apply` → mọi trường và `Enabled` như cũ, `Matches` đúng; đổi từng trường → `Matches` sai |
| `ComponentRecordersRemove` | `Apply(node, nullptr)` gỡ component; `Matches(node, nullptr)` đúng |
| `ComponentRecordersMesh` | `ShareMeshData()` trả cùng một con trỏ trước `Capture` và sau khi xóa component rồi `Apply`; `EditMeshData` sau khi chia sẻ không đổi bản ghi; `HasDefaultIndices()` giữ nguyên |
| `ComponentRecordersMaterial` | Phong ↔ PBR đổi loại được; sửa material sau `Capture` không đổi bản ghi |
| `ComponentRecordersCamera` | `SetViewportSize(1920, 1080)` → `Matches` vẫn đúng; giữ cả `FovY` lẫn chiều cao trực giao ở cả hai phép chiếu |
| `ComponentRecordersRotation` | `SetRotation(GetRotation())` và quaternion trái dấu → `Matches` đúng; quay thêm 0,01° → sai |

- [ ] **Step 2: Hiện thực phần `Core/`,** chạy `test_core`, `test_animation`, `test_engine_logic` để chắc `MeshComponent` và material không đổi hành vi. Chưa ai chia sẻ thì `EditMeshData` không chép.
- [ ] **Step 3: Hiện thực `ComponentRecorders`.** Mẫu `ComponentRecorder<TComponent, TData>` giữ phần chung, mỗi loại chỉ khai `TData` và hai hàm đọc, ghi. Phép quay bằng nhau khi mọi thành phần lệch không quá `1e-6f`, sau khi đồng dấu (chủ repo đã duyệt; bản đầu của kế hoạch ghi `1e-5f`).
- [ ] **Step 4: Chặn sót loại mới.** `InspectorPanel::SetEditor`: `CORE_ASSERT(ComponentRecorders::Find(inspector->GetName()) != nullptr && "...")` cho từng inspector.
- [ ] **Step 5: Chạy năm bộ test, format, tidy, hỏi commit.** `Feat: Chụp và ghi lại component của node`

---

### Task 5: So cảnh, tạo bước, áp bước

**Files:**
- Create: `Editor/History/SceneNodeIds.hpp/.cpp`, `SceneRecord.hpp/.cpp`, `SceneStep.hpp/.cpp`, `SceneHistory.hpp/.cpp`
- Modify: `Core/Systems/Animation/AnimatedValueBackup.hpp`, `.cpp`, `Core/Systems/Animation/AnimatorComponent.hpp`, `.cpp`, `CMakeLists.txt`, `msvc/generate.py`
- Test: `tests/test_animation.cpp`, `tests/test_editor.cpp`

**Interfaces — Consumes:** `Actor::IsValid` (Task 1), `HistoryStack`, `HistoryLabel`, `IHistoryStep` (Task 3), `ComponentRecorders` (Task 4).

**Interfaces — Produces:**

```cpp
// Core. AnimatedValueBackup::Swap and AnimatorComponent::SwapSceneValues:
// Exchanges the values an animation wrote with the ones kept from before. Called twice, everything is as it was.
void Swap();

// Editor
using SceneNodeId = uint64_t; // Given once and never used again, unlike an EntityID
constexpr SceneNodeId NoSceneNode = 0;

struct NodeRecord
{
    std::string Name;
    std::vector<SceneNodeId> Children;                      // In order
    std::vector<Shared<const IComponentRecord>> Components; // In the order of ComponentRecorders::GetAll; null: none
};

struct NodeChange
{
    SceneNodeId Id = NoSceneNode;
    Shared<const NodeRecord> Before; // Null: the node didn't exist
    Shared<const NodeRecord> After;  // Null: it doesn't any more
};

struct SceneChange
{
    std::vector<NodeChange> Nodes;
    bool IsEmpty() const;
};

class SceneRecord
{
public:
    using NodeRemoving = std::function<void(const CoreEngine::Node&)>;

    void Reset(CoreEngine::Node& root);
    void Clear();
    SceneChange Update(); // What differs from the record, which then holds the scene as it is now
    void Apply(const SceneChange& change, bool undo, const NodeRemoving& removing);
    CoreEngine::Node* GetRestoredNode() const; // The topmost node the last Apply made again; null: none
};

class SceneHistory
{
public:
    explicit SceneHistory(SceneRecord::NodeRemoving removing = {});
    void Reset(CoreEngine::Node& root); // A new scene: no steps, clean
    void Clear();                       // Before the scene goes
    bool Commit(const HistoryLabel& label); // False: nothing changed, so no step
    bool Undo(float time);                  // An edit nobody committed becomes a step first, then is undone
    bool Redo(float time);
    std::string GetUndoName() const;
    std::string GetRedoName() const;
    CoreEngine::Node* GetRestoredNode() const;
    bool IsChanged() const;
    void MarkClean();
    void MarkSaved();
};
```

- [ ] **Step 1: Viết test hỏng `AnimatorSwapSceneValues`** (`test_animation`): cảnh x = 100, preview x = 3. `Swap` → 100, `Swap` → 3, `Stop()` → 100. Làm lại với hai track `Transform.Rotation` và `Transform.RotationEuler` trên cùng node.
- [ ] **Step 2: Hiện thực `Swap`.** Đọc hết giá trị hiện tại trước, rồi ghi giá trị đã giữ theo thứ tự ngược như `Restore()`, vì hai thuộc tính có thể cùng một giá trị.
- [ ] **Step 3: Viết test hỏng cho cảnh:**

| Test | Khẳng định |
|---|---|
| `SceneHistoryDelete` | xóa node giữa có con, mesh, material, đèn; `Undo` → đúng thứ tự anh em, tên, con, component, `Enabled`; id cũ trỏ tới node mới; `Redo` xóa lại; làm 3 vòng vẫn đúng |
| `SceneHistoryEntityIdReused` | xóa A, tạo B nhận đúng `EntityID` của A; `Undo` hai lần → B mất, A về, không ghi nhầm vào B |
| `SceneHistoryCreate` | tạo rồi `Undo` → mất; `Redo` → về, rồi `Undo` bước sửa sau đó vẫn tìm ra node |
| `SceneHistoryRename`, `SceneHistoryComponent` | sửa, thêm, gỡ component; `Undo`/`Redo` |
| `SceneHistoryReparent` | cha có tỉ lệ (1, 2, 1) và node quay 45°; `Undo` → vị trí, quay, tỉ lệ cục bộ **bằng đúng** giá trị cũ, đúng chỗ trong danh sách con |
| `SceneHistorySwapParentAndChild` | một bước đổi A/B thành B/A; `Undo` và `Redo` đều được |
| `SceneHistoryKeepsLiveNodes` | node không liên quan giữ nguyên con trỏ qua `Undo` |
| `SceneHistoryNothingChanged` | chốt hai lần liền → lần hai `false`, `IsChanged()` không đổi |
| `SceneHistoryPose` | đang preview, chốt → `false`; sửa node khác rồi chốt → bước chỉ có node đó; preview rồi `Stop` một clip quay, chốt → `false` |
| `SceneHistoryUncommitted` | sửa mà chưa chốt, `Undo` → chỗ sửa đó mất, bước trước còn |
| `SceneHistorySharesRecords` | sửa 1 trong 100 node → bước có 1 `NodeChange`; mesh của mọi bản ghi là cùng một `MeshData` |
| `SceneHistoryRemoving` | `removing` được gọi khi node còn sống, trước khi hủy |

- [ ] **Step 4: Hiện thực.** `SceneNodeIds` giữ `SceneNodeId` → `ECS::Actor`. `Update` đổi mọi animator đang giữ tư thế về giá trị cảnh trong lúc so (RAII, đổi lại cả khi có ngoại lệ); component không đổi thì dùng lại bản ghi cũ. `Apply` theo thứ tự: tạo node thiếu và gắn id cũ; tách mọi con của các cha có danh sách đổi; gắn lại theo danh sách đích; ghi tên và component; báo `removing` rồi hủy node thừa.
- [ ] **Step 5: Đo.** Cảnh 5 000 node (cube dùng chung mesh), bản Release: ghi lại thời gian một lần `Commit` không đổi gì. Quá 16 ms thì dừng và báo số đo trước khi tối ưu.
- [ ] **Step 6: Chạy năm bộ test, format, tidy, hỏi commit.** `Feat: Lịch sử của cảnh: so, tạo bước và áp bước`

---

### Task 6: Bản ghi `AnimatorController`

**Files:**
- Create: `Editor/History/ControllerRecord.hpp`, `Editor/History/ControllerRecord.cpp`
- Modify: `Core/Systems/Animation/IAnimationTrack.hpp`, `AnimationTrack.hpp`, `Keyframe.hpp`, `AnimationClip.hpp`, `.cpp`, `Editor/History/SceneRecord.hpp`, `.cpp`, `CMakeLists.txt`, `msvc/generate.py`
- Test: `tests/test_animation.cpp`, `tests/test_editor.cpp`

**Interfaces — Produces:**

```cpp
// Core. IAnimationTrack:
virtual Unique<IAnimationTrack> Clone() const = 0;
virtual bool IsSameAs(const IAnimationTrack& other) const = 0; // Path, property and keys
// AnimationClip: replaces every track, and changes GetVersion().
void SetTracks(std::vector<Unique<IAnimationTrack>> tracks);

// Editor. Everything of a controller: name, parameters, states with their Id, transitions, conditions, default state, clips.
class ControllerRecord
{
public:
    // previous: the tracks that didn't change are shared with it. May be null.
    static Shared<const ControllerRecord> Capture(
        const CoreEngine::AnimatorController& controller, const ControllerRecord* previous
    );
    bool Matches(const CoreEngine::AnimatorController& controller) const;
    // Into the same controller, clip and state ids: the panels and the graph layout know them by these.
    void Apply(CoreEngine::AnimatorController& controller) const;
};

struct ControllerChange
{
    Shared<CoreEngine::AnimatorController> Controller;
    Shared<const ControllerRecord> Before;
    Shared<const ControllerRecord> After;
};
// SceneChange gets: std::vector<ControllerChange> Controllers;
```

- [ ] **Step 1: Viết test hỏng `AnimationTrackClone`** (`test_animation`): `Clone` của track `vec3`, `quat`, `bool`, `ColorRGBA` là `IsSameAs`; khác nhau khi đổi một key, kiểu nội suy hoặc đường dẫn.
- [ ] **Step 2: Hiện thực phần `Core/`.**
- [ ] **Step 3: Viết test hỏng** (`test_editor`):

| Test | Khẳng định |
|---|---|
| `ControllerRecordRoundTrip` | controller có đủ 4 loại parameter, 3 state, transition có điều kiện, Any State, state mặc định khác 0, 2 clip; sửa hết, `Apply` → như cũ; con trỏ clip và `AnimatorState::Id` không đổi |
| `ControllerRecordEmpty` | về lại controller không có state nào: `GetDefaultState() == NoIndex` |
| `ControllerRecordNewStateId` | xóa state, `Undo`, thêm state mới → `Id` không trùng id nào từng có |
| `ControllerRecordSharesTracks` | sửa một key: bản ghi mới dùng chung mọi track khác với bản cũ |
| `SceneHistoryAnimation` | mỗi loại một bước, `Undo`/`Redo` đúng: thêm, đổi tên, xóa clip (state trỏ tới clip lấy lại được); wrap; độ dài; thêm, xóa track; thêm, sửa, xóa, dời key; state; transition; điều kiện; parameter |
| `SceneHistoryDeleteAnimatedNode` | sửa clip, xóa node có animator, `Undo` hai lần → node về, clip về như trước khi sửa |
| `SceneHistoryRenameAnimatedNode` | đổi tên node có track, `Undo` → tên và đường dẫn track về **cùng một bước** |
| `SceneHistoryAddKeyWhilePosing` | preview, dời node, Add Key, chốt → bước có key mới, không có thay đổi của node |

- [ ] **Step 4: Hiện thực,** chỉ dùng API công khai sẵn có của `AnimatorController`: gỡ hết state, parameter, clip; thêm lại; gán `GetStates()` kèm `Id`; đặt state mặc định; `MarkChanged()`. Controller lần đầu thấy trong cảnh chỉ được ghi nhận, không thành thay đổi (component `Animator` đã giữ nó).
- [ ] **Step 5: Chạy năm bộ test, format, tidy, hỏi commit.** `Feat: Lịch sử giữ cả animator và clip`

---

### Task 7: Nối vào Editor

**Files:**
- Modify: `Editor/EditorApplication.hpp`, `.cpp`, `Editor/Window/WxEditorWindow.hpp`, `.cpp`, `Editor/Panels/InspectorPanel.hpp`, `.cpp`, `Editor/Panels/PropertyGridRebuilder.hpp`, `.cpp`, `Editor/Panels/AnimatorPanel.hpp`, `.cpp`, `Editor/Panels/AnimationPanel.cpp`, `Editor/Panels/NoAnimatorPage.cpp`
- Test: `tests/wx_integration/EditorSceneApplication.hpp`

**Interfaces — Consumes:** `SceneHistory` (Task 5, 6).

**Interfaces — Produces:**

```cpp
// EditorApplication
// Ends an edit of the scene: what changed since the last one becomes a step of Undo. Call it after the change.
void CommitEdit(const std::string& name, const std::string& mergeKey = std::string());
// CommitEdit, and the inspector shows the new values.
void NotifyComponentsChanged(const std::string& name = "Edit Scene", const std::string& mergeKey = std::string());
bool Undo(); // False when there is nothing to undo, or something is being dragged
bool Redo();
bool IsSceneChanged() const; // mHistory.IsChanged()
// MarkSceneChanged() is gone: nothing marks the scene without a step.

// WxEditorWindow
void FinishEditing();         // The property grids hand over the value still being typed
bool IsDraggingKey() const;   // False until Task 8
void ShowHistory(const std::string& undoName, const std::string& redoName); // Edit menu
```

Tên bước: `Create Cube`, `Delete Cube`, `Rename Cube`, `Move Cube` (đổi cha), `Open cat.glb`, `Translate Cube` / `Rotate Cube` / `Scale Cube` (gizmo), `Change Transform Position`, `Add Skybox`, `Remove Skybox`, `Add Animator`.

- [ ] **Step 1: Bản tạm của test cũ.** `EditorSceneApplication.hpp:249` coi `NotifyComponentsChanged()` không kèm thay đổi là một chỗ sửa; điều đó không còn đúng. Thêm bước `CheckWhatChangesTheScene_temp_NotifyWithoutChangeIsNoEdit` với phần còn lại y nguyên.
- [ ] **Step 2: Viết test hỏng,** mỗi mục là một bước của `EditorSceneApplication`, Undo/Redo gửi qua `wxEVT_MENU` với `wxID_UNDO`/`wxID_REDO`:

| Bước | Khẳng định |
|---|---|
| `CheckUndoNodes` | tạo, xóa, đổi tên, đổi cha: `Undo` về cũ, `Redo` làm lại; node vừa về được chọn |
| `CheckUndoGizmoDrag` | một lần kéo nhiều frame là đúng một bước; bấm không kéo thì không có bước; mất focus giữa chừng thì chốt |
| `CheckUndoRefusedWhileDragging` | `Undo()` trong lúc kéo trả `false`, gizmo kéo tiếp được |
| `CheckUndoInspector` | đổi một ô, bật/tắt, Add và Remove Component; đổi cùng một ô 5 lần liền trong 1 s là một bước |
| `CheckUndoHalfTypedValue` | mở ô Position, gõ mà chưa Enter, chọn Undo → giá trị cũ, `GetRedoName()` là chỗ vừa gõ, bước trước còn |
| `CheckUndoImport` | mở model là một bước; `Undo` → cảnh trống, sạch; `Redo` → model về, vẽ được, sạch |
| `CheckUndoToExport` | sửa, export, sửa, `Undo` → New Scene không hỏi; `Undo` thêm → hỏi; `Redo` → không hỏi |
| `CheckUndoWhilePreviewing` | đang preview, `Undo` → preview dừng, node ở giá trị cảnh, bước đúng được hoàn tác |
| `CheckHistoryClearedByNewScene` | New Scene → `Undo()` trả `false`, thanh trạng thái `Nothing to undo` |
| `CheckLookingIsNoStep` | chọn, focus, xoay camera, preview, dời ô state, đổi Lighting → tên Undo không đổi |
| `CheckUndoInTextField` | con trỏ ở ô Name đang gõ dở: `Ctrl+Z` hoàn tác chữ, cảnh không đổi |

- [ ] **Step 3: Nối.** Kéo key và ô độ dài clip tạm dùng `CommitEdit` với `MergeKey`, Task 8 làm cho đúng. `NewScene` → `Reset`; `OnShutdownClient` → `Clear` trước khi hủy cảnh. Gizmo: bỏ đánh dấu mỗi frame, chốt ở nhánh `EndDrag`. Inspector: chốt sau khi ghi, `MergeKey` là `<component>.<ô>@<EntityID>`. Import vào cảnh trống còn sạch → `MarkClean()`. Export cả cảnh, không cảnh báo → `MarkSaved()`.
- [ ] **Step 4: `Undo`/`Redo` theo đúng thứ tự:** từ chối khi đang kéo; `FinishEditing()`; `StopAnimations()`; `mHistory`; chọn `GetRestoredNode()` nếu có, còn không thì giữ vùng chọn cũ; `RefreshScene()`; `ShowHistory`; thanh trạng thái `Undid 'Move Cube'`. Hàm `removing` gọi `WxEditorWindow::NodeRemoving` và bỏ `mSelected` nếu nó nằm trong node sắp hủy.
- [ ] **Step 5: Menu.** Edit: `&Undo\tCtrl+Z`, `&Redo\tCtrl+Y`, vạch ngăn, rồi các mục cũ. Focus đang ở `wxTextEntry` sửa được và `CanUndo()`/`CanRedo()` thì chuyển lệnh cho nó. Kiểm trên Editor thật: khung nhìn 3D đang có focus vẫn nhận phím.
- [ ] **Step 6: Chạy năm bộ test.** Bước tạm đạt, bước gốc ở dòng 249 hỏng đúng chỗ đã đoán → sửa bước gốc, xóa bản tạm, chạy lại.
- [ ] **Step 7: Thử trên Editor thật** với `tests/assets/models/glb` và một file FBX: mở, xóa, Undo, kéo gizmo, sửa ô, Undo tới hết, Redo tới hết. Báo từng thao tác kết quả ra sao.
- [ ] **Step 8: Format, tidy, hỏi commit.** `Feat: Undo và Redo trong Editor (Ctrl+Z, Ctrl+Y)`

---

### Task 8: Undo trong hai panel animation

**Files:**
- Modify: `Editor/Panels/TimelineCtrl.hpp`, `.cpp`, `Editor/Panels/AnimationPanel.hpp`, `.cpp`, `Editor/Panels/AnimatorPanel.hpp`, `.cpp`, `Editor/Panels/AnimatorGraphCtrl.hpp`, `.cpp`, `Editor/Window/WxEditorWindow.cpp`
- Test: `tests/wx_integration/EditorSceneApplication.hpp`

**Interfaces — Produces:**

```cpp
// TimelineCtrl. Called once when a key drag ends (mouse released or capture lost).
void SetMoveKeyEndCallback(std::function<void()> callback);
bool IsDraggingKey() const;
// AnimatorGraphCtrl: name of the step, as the Edit menu shows it.
void SetStructureChangedCallback(std::function<void(const std::string& name)> callback);
// AnimationPanel, AnimatorPanel
void NotifyChanged(const std::string& name);
```

Tên bước: `New Clip`, `Rename Clip`, `Delete Clip`, `Set Clip Wrap Mode`, `Set Clip Length`, `Add Track`, `Remove Track`, `Add Key`, `Delete Key`, `Move Key`, `Set Key Interpolation`, `Create State`, `Delete State`, `Set Default State`, `Create Transition`, `Delete Transition`, `Add Condition`, `Remove Condition`, `Add Parameter`, `Remove Parameter`, `Rename Parameter`, `Change <ô>`.

- [ ] **Step 1: Viết test hỏng:**

| Bước | Khẳng định |
|---|---|
| `CheckUndoKeyDrag` | gửi `wxEVT_LEFT_DOWN`, 5 lần `wxEVT_MOTION`, `wxEVT_LEFT_UP` vào `TimelineCtrl` → một bước `Move Key`; `Undo` → key về chỗ cũ; kéo rồi trả về đúng chỗ cũ → không có bước; mất capture giữa chừng → chốt |
| `CheckUndoClipLength` | 5 nấc liền trong 1 s là một bước |
| `CheckUndoShownClip` | tạo clip mới (đang hiện trong panel), `Undo` → panel hiện clip còn lại, các nút dùng được |
| `CheckUndoSelectedState` | tạo state (đang chọn), `Undo` → không còn vùng chọn; `Redo` → state về đúng chỗ trên đồ thị |
| `CheckUndoAddKey` | chọn key, dời node, Add Key, `Undo` → key về giá trị cũ, node về giá trị cảnh |

- [ ] **Step 2: Nối và đặt tên bước.** Trong lúc kéo key chỉ cập nhật thanh thời gian và preview, không chốt.
- [ ] **Step 3: Chạy năm bộ test. Thử trên Editor thật** với một model có animation: sửa key, state, transition, parameter, Undo tới hết, Redo tới hết, rồi Play.
- [ ] **Step 4: Format, tidy, hỏi commit.** `Feat: Undo cho clip, key và máy trạng thái`

---

### Task 9: Tài liệu và luật

**Files:**
- Modify: `docs/02-KIEN-TRUC-MA-NGUON.md` (mục 11: sơ đồ, "Hỏi trước khi bỏ cảnh", mục mới về lịch sử), `docs/04-ANIMATION.md` (dòng 80: đổi tên không còn làm mất track; dòng 206), `RA-SOAT-LOGIC.md` (L7, L8: đã sửa, commit nào), `BAN-GIAO-GLTF.md` (dòng 22), rồi `CLAUDE.md` và `claude-changelog.md`

- [ ] **Step 1: Commit tài liệu** (hỏi trước): `Docs: Lịch sử Undo/Redo, L7 và L8`
- [ ] **Step 2: Commit luật** (hỏi trước), gồm `CLAUDE.md` và `claude-changelog.md`:
  - Chỗ sửa cảnh kết thúc bằng một lệnh của `EditorApplication`, `NotifyComponentsChanged(name)` hoặc `CommitEdit(name)`, gọi **sau** khi ghi giá trị; thay luật về `MarkSceneChanged()`.
  - Loại component mới có `IComponentInspector` thì có thêm một mục trong `ComponentRecorders`.
  - Lịch sử không giữ con trỏ node hay `EntityID` trần; ai giữ id để dùng sau thì giữ `ECS::Actor`.
  - Đổi tên hoặc đổi cha của node đi qua `TrackTargets`.
  - `Editor/History` không include wx, `Panels`, `Window`.
- [ ] **Step 3: Commit điền hash** vào `claude-changelog.md` (hỏi trước).

## Đối chiếu với yêu cầu

| Yêu cầu | Ở đâu |
|---|---|
| Node: tạo, xóa, đổi tên, đổi cha, kéo gizmo | Task 5, 7 |
| Component: thêm, gỡ, sửa giá trị | Task 4, 5, 7 |
| Animation: clip, track, key, state, transition, parameter | Task 6, 8 |
| Một lần kéo là một bước | Task 7 (gizmo), Task 8 (key) |
| Mở model là một bước; New Scene xóa lịch sử | Task 7 |
| Chọn node, camera, preview không phải bước | Task 7, `CheckLookingIsNoStep` |
| Undo về lúc export thì `IsSceneChanged()` sai | Task 3, 7 |
| Dừng preview trước khi Undo | Task 7 |
| L7, L8 | Task 1, 2 |
| Lịch sử không giữ con trỏ node hay id trần | Task 5, `SceneHistoryEntityIdReused` |
| Tài liệu, `CLAUDE.md`, changelog | Task 9 |
