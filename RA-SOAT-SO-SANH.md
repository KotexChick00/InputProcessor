# Rà soát phép so sánh số thực

Ngày 2026-12-23, ở commit `1047297`; số dòng đã tính cả các chỗ sửa sau lần kiểm cuối của nhánh Undo/Redo. Phạm vi: `Core/`, `Domain/`, `Editor/`, `main.cpp`, GLSL trong mã, và `tests/`; không gồm `Library/`, `examples/`. Đợt rà chỉ ghi lại phát hiện; mục nào đã sửa sau đó thì ghi **Đã sửa** ở đầu mục.

**Cách tìm.** clang-tidy 22 với truy vấn riêng, chạy trên cả 172 file nguồn: mọi `==`, `!=` có số thực, kiểu của glm, kiểu của engine và container (cả trong `operator==` mặc định), mọi phép so với một ngưỡng. GLSL và các hàm như `std::equal` thì tìm bằng `grep`. So sánh để kiểm khoảng hợp lệ (`x > 0`, `x <= 0`, số lớn quá tầm của `float`) và để chia trường hợp (dấu của định thức, vật nằm ngoài vùng nhìn) không liệt kê, vì đó không phải so bằng.

**Đánh giá:** ✔ hợp; ⚠ nên sửa; ○ có giới hạn, chưa thấy gây hại.

## Chỗ nên sửa

### S1. Ngưỡng nhận ra shear không theo tỉ lệ của node

**Đã sửa.**

- **Chỗ cũ:** `GltfSceneImporter.cpp:129`, `AssimpSceneImporter.cpp:208` (commit `1047297`).
- **Phép so cũ:** `|a - b| <= 1e-4 * max(1, |b|)` cho từng phần tử của ma trận.
- **Nguyên nhân:** phần tử nhỏ hơn 1 được so với một ngưỡng cố định `1e-4`. Node có tỉ lệ 0,01 (cm sang m) có mọi phần tử cỡ 0,01, nên ngưỡng đó bằng 1 % của chúng. Ở đầu kia, node có tỉ lệ 1000 thì phần tử gần 0 cũng chỉ được lệch `1e-4`, nhỏ hơn sai số làm tròn.
- **Đã đo trước khi sửa** (2000 phép xoay ngẫu nhiên không shear; 200 cho mỗi góc trong 0,01°, 0,1°, 1°, 10°, 45°; importer Assimp đọc file COLLADA):

| Tỉ lệ của node | glTF: báo nhầm | glTF: góc nhỏ nhất luôn được cảnh báo | Assimp: báo nhầm | Assimp: góc nhỏ nhất luôn được cảnh báo |
|---|---|---|---|---|
| 0,0001 | 0 % | không có | 0 % | không có (45°: 2/200) |
| 0,001 | 0 % | 10° | 0 % | 45° |
| 0,01 | 0 % | 1° | 0 % | 10° |
| 0,1 | 0 % | 0,1° | 0 % | 1° |
| 1 | 0 % | 0,01° | 0 % | 0,1° |
| 100 | 0 % | 0,01° | 0 % | 0,01° |
| 1000 | 0,1 % | 0,01° | 0,05 % | 0,01° |
| 10 000 | 0,15 % | 0,01° | 0,65 % | 0,01° |

- **Hậu quả:** shear bị bỏ mà không báo, trái với luật "thứ gì importer bỏ thì có một mục trong `Warnings`".
- **Cách sửa:** hai importer dùng chung `Model::IsShearDropped` ([ImportedScene.hpp:96](Domain/Model/ImportedScene.hpp#L96)). Mỗi cột của phần 3×3 được so theo độ dài của chính nó, `1e-4 * độ dài cột + 1e-6 * độ dài cột dài nhất`; số hạng thứ hai để cột gần bằng 0 (node bị ép dẹt, chỉ còn nhiễu làm tròn) không bị báo nhầm. Vị trí được chép nguyên nên không so.
- **Test:** `GltfImportShearScale`, `SceneImportShearScale` (tỉ lệ 0,0001 đến 10 000: không báo nhầm trong 2000, 200/200 shear 1° được cảnh báo). Trong 30 model của `tests/assets`, chỉ `shear.gltf` có cảnh báo.

### S2. Đèn lệch tới 0,81° được coi là thẳng hàng với node

**Đã sửa.**

- **Chỗ:** [ImportedLight.hpp:40](Domain/Model/ImportedLight.hpp#L40) (`IsAlignedWithNode`), dùng ở `ModelNodeBuilder.cpp:122` và `GltfSceneExporter.cpp:520`.
- **Phép so cũ:** `dot(hướng, -Z) > 1 - 1e-4`.
- **Nguyên nhân:** gần 0° thì cos gần như phẳng, nên ngưỡng `1e-4` của tích vô hướng ứng với một góc lớn: acos(0,9999) = 0,81°. Đã đo: 0,810° còn được coi là thẳng.
- **Hậu quả:** đèn lệch dưới 0,81° mất phần lệch đó. Cách 10 m, vệt sáng lệch 14 cm.
- **Cách sửa:** `length(hướng - (-Z)) < 1e-4` (0,006°).
- **Test:** `ModelNodeBuilderTiltedLight`: đèn lệch 0,8°, 0,1° và 0,01° giữ hướng trên một node con; nhiễu làm tròn `1e-7` vẫn gắn vào node.

### S3. `SameRotation` trong test bỏ qua sai số tới 1,6°

**Đã sửa.**

- **Chỗ cũ:** `test_editor.cpp:116` (`|dot| > 0.9999`, dùng cho gizmo xoay), cùng ngưỡng ở `test_animation.cpp:775`.
- **Nguyên nhân:** như S2, nhưng góc xoay gấp đôi góc của quaternion: 2·acos(0,9999) = 1,62°.
- **Hậu quả:** gizmo xoay lệch 1,5° thì test vẫn đạt.
- **Cách sửa:** `SameRotation` so từng thành phần, ngưỡng `1e-4` (khoảng 0,01°), coi `q` và `-q` là một; `test_animation` dùng `IsSameTurn`.
- **Test:** `SameRotation` (`test_editor`): lệch 0,5° và 1,5° không được coi là một phép xoay. Gizmo xoay vẫn đạt với ngưỡng mới, không lộ lỗi.

### S4. Điều kiện `Equals`, `NotEqual` của animator dùng ngưỡng cố định 1e-5

**Đã sửa phần `Int`, cả `Greater` và `Less`.**

- **Chỗ:** [EqualsCondition.cpp:8](Core/Systems/Animation/StateMachine/Condition/EqualsCondition.cpp#L8), [NotEqualCondition.cpp:8](Core/Systems/Animation/StateMachine/Condition/NotEqualCondition.cpp#L8).
- **Với Float:** từ 128 trở lên, hai số `float` liền nhau đã cách nhau 1,5e-5, nên phép so thành so tuyệt đối. Cộng 0,1 một nghìn lần được 99,99905, không bằng 100. Giữ nguyên, vì parameter thường là số nhỏ.
- **Nguyên nhân với Int:** giá trị được đổi sang `float` trước khi so (`AnimatorParameterValue::AsNumber`), nên 16 777 217 bằng 16 777 216.
- **`Greater`, `Less`:** cùng nguyên nhân (16 777 217 không lớn hơn 16 777 216), lần rà đầu không nêu.
- **Cách sửa:** `AsNumber()` trả `double`, giữ đủ mọi `int` và `float`, nên cả bốn phép so dùng đúng giá trị; `Equals`, `NotEqual` so `Int` không có ngưỡng (ngưỡng không nguyên thì không `Int` nào bằng).
- **Test:** `AnimatorIntComparisons` (`test_animation`).

## So sánh xấp xỉ: hai giá trị có bằng nhau không

| Chỗ | Phép so | Ngưỡng | Đánh giá |
|---|---|---|---|
| `Core/.../AnimationTrack.hpp:108` (`FindKey`, `AddKey`) | thời điểm của key | 0,0001 s | ✔ Khoảng cách key khi nhập và xuất (0,0002 s, `AnimationTrackReader.cpp:19`, `ModelNodeBuilder.cpp:201`) lớn hơn ngưỡng này |
| `Core/.../EqualsCondition.cpp`, `NotEqualCondition.cpp` | parameter `Float` với mốc (`Int` so đúng bằng) | 1e-5 | ○ Đã sửa phần `Int` (S4); `Float` giữ nguyên |
| `Core/.../EquirectangularLayoutHandler.cpp:31` | tỉ lệ ảnh 2:1 (số nguyên) | 2 px | ✔ |
| `Core/.../HorizontalCrossLayoutHandler.cpp:16`, `VerticalCrossLayoutHandler.cpp:16` | tỉ lệ ảnh 4:3, 3:4 (số nguyên) | 4 px | ✔ |
| `Domain/Model/ImportedLight.hpp:41` | đèn nằm ở gốc node | 0,1 mm | ✔ |
| `Domain/Model/ImportedLight.hpp:44` | đèn chiếu theo -Z | 1e-4 (0,006°) | ✔ Đã sửa (S2) |
| `Domain/Model/ImportedScene.hpp:96` (`IsShearDropped`) | ma trận ghép lại với ma trận gốc | 1e-4 theo độ dài cột | ✔ Đã sửa (S1) |
| `Domain/.../AssimpSceneImporter.cpp:393` | opacity có là 1 không | 0,999 | ✔ Một nấc màu 8 bit là 0,0039. `CLAUDE.md` ghi "opacity < 1" |
| `Editor/History/ComponentRecorders.cpp:113` | phép quay của Transform | 1e-6 mỗi thành phần | ✔ Khoảng 0,0002°, nhỏ hơn nấc 0,001° của Inspector |
| `Domain/Camera/InputMap.hpp:59` | bánh xe có quay không | 0,0001 | ✔ Thư viện camera cũ |

## So sánh với ngưỡng để tránh chia cho 0 hoặc suy biến

| Chỗ | Ngưỡng | Đánh giá |
|---|---|---|
| `Core/.../TransformComponent.cpp:71` | `dot(right, right) < 1e-8`: up lệch dưới 0,006° so với hướng nhìn | ✔ |
| `Core/.../TransformComponent.cpp:73`, `ShadowRenderer.cpp:46`; `Domain/.../ImportedLight.hpp:50`; `Editor/.../TransformGizmo.cpp:210`, `SelectionBoundsGizmo.cpp:64`; `GltfSceneImporter.cpp:90`; `AssimpBoundingBox.h:181` (đường cũ) | 0,5 đến 0,999: chọn trục phụ không song song | ✔ Giá trị nào trong khoảng này cũng được |
| `Domain/Model/ImportedLight.hpp:48` | `dot <= 1e-8`: đèn không có hướng | ✔ |
| `Domain/.../GltfSceneImporter.cpp:101` | sin góc giữa hai cột `> 1e-6` | ✔ |
| `Editor/Gizmo/SelectionBoundsGizmo.cpp:59` | cạnh ngắn hơn 1 µm | ✔ |
| `Editor/Gizmo/TransformGizmo.cpp:264`, `:282` | tia gần song song với trục (0,18°) hoặc mặt phẳng (0,006°) | ✔ |
| `Editor/Gizmo/TransformGizmo.cpp:288`, `:315` | bấm quá gần tâm: 0,01 mm và 0,1 mm | ○ Tính bằng mét cố định, trong khi gizmo co theo khoảng cách camera |
| `Editor/Viewport/ViewportPicker.cpp:80`, `:95` | `w <= 1e-5`; tia song song với mặt hộp `< 1e-8` | ✔ |
| `Editor/Viewport/ViewportPicker.cpp:40` | hộp chọn dày thêm 0,001 theo đơn vị của mesh | ○ Mesh rất nhỏ được phóng to (0,001 đơn vị, tỉ lệ 1000) thì hộp chọn dày thêm 1 m mỗi phía |
| `OpenglDefaultShaders.hpp:414`, `:584` (GLSL) | `dot(vNormal, vNormal) < 1e-8`: mesh không có pháp tuyến | ✔ |
| `OpenglDefaultShaders.hpp:193`–`488`, `OpenglPcfShadowStrategy.cpp:50` (GLSL) | mẫu số `max(x, 1e-6 … 1e-3)` | ✔ |
| `Domain/Camera/OrbitCamera/OrbitCamera.cpp:15` | cách cực 0,01 rad | ✔ Thư viện camera cũ |

## So sánh với ngưỡng của thao tác

| Chỗ | Ngưỡng | Đánh giá |
|---|---|---|
| `Editor/EditorApplication.cpp:216` | di chuột quá 4 px là kéo | ✔ |
| `Editor/Gizmo/TransformGizmo.cpp:197`, `:235` | 12 px quanh tâm; trục ngắn hơn 8 px thì không bắt | ✔ |
| `Editor/Panels/TimelineCtrl.cpp:77`, `:83`; `AnimatorGraphCtrl.cpp:181` | 6 px quanh key, quanh mũi tên | ✔ |
| `Editor/History/HistoryStack.cpp:10` | các lần sửa cách nhau không quá 1 s gộp thành một bước | ✔ |
| `Editor/Gizmo/GridShader.hpp:82` (GLSL) | bỏ pixel có alpha dưới 0,003 | ✔ |

## So sánh bằng tuyệt đối

| Lý do dùng | Chỗ | Đánh giá |
|---|---|---|
| Giá trị có bị sửa không. Hai bên là cùng một giá trị được chép nguyên, nên sai khác nào cũng là sửa thật | `Keyframe.hpp:16`, `AnimationTrack.hpp:84`, `AnimatorParameter.hpp:24`, `:78`, `RendererPrimitives.hpp:68`–`214`, `BaseLitMaterialData.cpp:51`, `PbrMaterialData.hpp:39`, `PhongMaterialData.hpp:24`; `ComponentRecorders.cpp:104`–`411` (mọi trường trừ phép quay), `ControllerRecord.cpp:58`, `ControllerRecord.hpp:43`–`77` | ✔ |
| Giá trị có đổi không, để bỏ qua việc thừa | `CameraComponent.cpp:62`, `EditorApplication.cpp:197`, `AnimationPanel.cpp:332`, `AnimatorPanel.cpp:351` | ✔ |
| Bằng đúng giá trị mặc định thì không ghi hoặc không báo. Lệch một chút vẫn phải ghi, để mở lại không mất gì | `GltfWriter.cpp:124`–`348` (15 dòng), `GltfSceneImporter.cpp:468`, `GltfMeshReader.cpp:192`, `NodeTreeReader.cpp:52`, `:59`, `:102`, `AssimpSceneImporter.cpp:37` | ✔ |
| Hai mục của file giống hệt nhau thì dùng chung | `GltfDocument.hpp` (22 `operator==` mặc định), `GltfSceneExporter.cpp:58`, `:389`, `ITexture.hpp:59` | ✔ |
| Giá trị quy ước (0 là "không giới hạn", "không nêu") | `ImportedCamera.hpp:32`, `:35`, `NodeTreeReader.cpp:255`, `:260`, `GltfSceneImporter.cpp:369`, `OpenglDefaultShaders.hpp:380` (`uExposure == 1.0`) | ✔ Giá trị được gán thẳng, không qua phép tính nào làm nó lệch |
| Chia cho 0 | `TransformComponent.cpp:134`, `GltfSceneExporter.cpp:456`, `GltfSceneImporter.cpp:99`, `:105`, `GltfMeshReader.cpp:70` | ✔ Số khác 0 thì chia được; số quá nhỏ đã thành 0 khi tính độ dài |
| Có nhập liệu không | `EditorCameraScript.cpp:93`, `:121`, `main.cpp:581`; `OrbitCameraController.cpp:83`, `DollyingState.cpp:36`, `OrbitingState.cpp:36`, `PanningState.cpp:36` (thư viện cũ) | ✔ |
| Bật hay tắt | `IfCondition.cpp:7`, `IfNotCondition.cpp:7` | ✔ |
| Có là số nguyên không | `GltfReader.cpp:193` | ✔ |
| Góc của các tam giác có chung tangent không | `MeshTangentGenerator.cpp:90` | ✔ Đã đo trên 11 model của `tests/assets/models`: 6 đỉnh thừa trong 4104 ở `spider.fbx` và `spider.obj`, 0 ở chín model kia |

## Trong test

| Chỗ | Ngưỡng | Đánh giá |
|---|---|---|
| `NearlyEqual`, `Vec3Near` (`test_core`, `test_animation`), `FloatEqual` (`TestHelpers.hpp:22`) | 1e-4 | ✔ |
| `NearlyEqual` (`test_editor.cpp:103`, `:108`), `Vec3Equal` (`TestHelpers.hpp:27`) | 1e-3 | ○ Rộng gấp 10 lần các hàm cùng tên ở bộ test khác |
| `IsSameTurn` (`test_animation.cpp:65`, `test_editor.cpp:1120`) | 1e-6 mỗi thành phần | ✔ Hai bản giống nhau |
| `SameRotation` (`test_editor.cpp`) | 1e-4 mỗi thành phần | ✔ Đã sửa (S3) |
| `NodeTreeTests.cpp:453` | `IsSameRotation`, 1e-4 mỗi thành phần | ✔ Đã sửa (cũ `dot > 0.99999`: 0,5°); đo được lệch 1,5e-5 |
| `GltfExportTests.cpp:42` | `IsSameRotation`, 1e-6 | ✔ Đã sửa (cũ `dot > 1 - 1e-6`: 0,16°); đo được lệch 6e-8 |
| `GltfImportTests.cpp`, `CUBICSPLINE` | `IsSameRotation`, 3e-4 | ✔ Đã sửa (cũ `dot > 0.999999`: 0,16°); đo được lệch 1,8e-4 do lấy mẫu |
| `NormalMapTests.cpp:52`, `:64`, `:167`; `SceneImportTests.cpp:218`, `:283` | 1e-3, hai chỗ sau nhân với cỡ model | ✔ |
| Màu pixel ở `wx_integration` | 2 đến 10 nấc trên 255 | ✔ |
| 265 phép so tuyệt đối | | ✔ Gần hết so giá trị được chép nguyên; không dòng nào so tuyệt đối với kết quả của phép tính lượng giác |
