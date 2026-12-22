# Bàn giao: importer và exporter glTF

Cập nhật: 2026-12-22. Code và số dòng được đối chiếu ở commit `7bda84d`, nhánh `claude/merge-importer-exporter-clang-389bab`.

Đọc trước: `CLAUDE.md` (luật làm việc), [docs/02](docs/02-KIEN-TRUC-MA-NGUON.md) (mục "Importer glTF riêng" và "Exporter glTF"), [thiết kế importer và exporter](docs/superpowers/specs/2026-12-22-gltf-importer-exporter-design.md). Việc cần renderer dựa trên [BAN-GIAO-GLTF.md](BAN-GIAO-GLTF.md).

## 1. Tóm tắt

- **Nhóm A (A1 đến A7) đã xong**, mỗi việc một commit, năm bộ test đạt.
- **Đã bấm thử trong Editor**, mọi việc ở mục 3 đều đạt. Lỗi `aspectRatio` tìm ra khi đó đã sửa ở `7bda84d`.
- **Việc tiếp theo: B1, vật liệu PBR.** Chủ repo giao việc này cho một phiên mới, độc lập (2026-12-22), nên phiên đó được sửa `Core/Systems/Renderer/`. Phiên mới đọc mục 5 (B1) và mục 8 trước.
- **Phiên mới phải làm trên code của nhánh này, không phải `master`:** hơn 80 commit ở đây chưa có trong `master`. Cách lấy ở mục 8.
- **Chưa push, chưa có PR**, theo quyết định của chủ repo. Nhánh có đủ mọi commit của `master` (`5b94656`), nên gộp vào `master` là fast-forward, không có xung đột.
- Nhánh này đã gồm `claude/gltf-importer-exporter-16622f` và `claude/strange-torvalds-be9d51` (cấu hình clang-tidy, clang-format).

## 2. Đã làm

Đọc và ghi `.gltf`, `.glb` không qua Assimp: cây node, hình học, normal, tangent, màu đỉnh, vật liệu Phong, texture, ba kiểu alpha, đèn, animation của node, camera, node ẩn.

| Mã | Việc | Commit | Test chính |
|---|---|---|---|
| A1 | Xuất không ghi lặp dữ liệu dùng chung | `18ceef8` | `GltfExportSharedData` |
| A2 | Nhập animation của node | `bd5f2bd` | `GltfImportAnimation*` |
| A3 | Xuất animation của node | `b33f27b` | `NodeTreeAnimation*`, `GltfExportAnimationProblems` |
| A4 | Nhập và xuất camera | `c9d9a12` | `GltfImportCameras`, `NodeTreeCameras` |
| A5 | Node ẩn (`KHR_node_visibility`) | `5e2c903` | `GltfImportNodeVisibility`, `NodeTreeVisibility` |
| A6 | Xuất riêng node đang chọn | `0a59192` | `NodeTreeSingleNode`, `ModelExportNode`, `ModelExportFileName` |
| A7 | Chọn scene khi file có nhiều scene | `242d0f0` | `GltfImportChooseScene`, `ModelImportChooseScene` |
| Sửa | Camera không nêu `aspectRatio` không còn bị xuất thành 1 | `7bda84d` | `GltfImportCameras`, `NodeTreeCameras` |
| Luật | `CLAUDE.md` và `claude-changelog.md` | `6c8106e`, `bb414cc` | |

`ModelExport*` và `ModelImport*` nằm trong `test_editor`, các test còn lại trong `test_engine_logic`.

**Đã kiểm:**

- Năm bộ test đạt; clang-tidy 0 lỗi trên các dòng đã sửa.
- Đọc được cả 113 file mẫu của Khronos. Xuất lại có kèm texture ra 208 file: glTF Validator 2.0.0-dev.3.10 báo 0 lỗi, 8 cảnh báo ở `AntiqueCamera`, `DamagedHelmet` và `TextureEncodingTest`. Đây là tự kiểm, không phải chứng nhận của Khronos.
- 113 file đi hết vòng file, cây `Node`, file, cây `Node`: node, component và ma trận thế giới giữ nguyên, kể cả ở 21 thời điểm của mỗi clip.
- Xuất riêng 344 node, với model bị dời, xoay và co giãn không đều: mesh mở lại nằm đúng chỗ cũ.

- Bấm thử trong Editor ngày 2026-12-22: xem mục 3.

**Chưa kiểm:** build trên Linux với gói `rapidjson-dev`.

## 3. Bấm thử trong Editor

Thử ngày 2026-12-22 với bản `vcpkg-debug` của code ở `242d0f0`. File nằm trong `tests/assets/features/gltf/`, trừ khi ghi khác.

| Việc | Cách làm | Phải thấy | Kết quả |
|---|---|---|---|
| Animation | Mở `animation.gltf`, chọn node gốc của model, mở View > Animation, bấm Play | Trước khi bấm Play không có gì chuyển động. Play phát clip `Move`: một tam giác lên xuống, một tam giác đổi cỡ. Stop đưa về đầu clip | Đạt |
| Clip `Turn` | Như trên, bấm đúp state `Turn` để mở clip ở tab Animation, bấm Preview | Track có 33 key tuyến tính trong 2 giây (lấy mẫu từ `CUBICSPLINE`), cả model xoay 90°. Stop đưa về đầu clip | Đạt |
| Node ẩn | Mở `NodeVisibilityTest` của bộ mẫu Khronos (mục 8) | Chỉ có hai dòng chữ, đều có dấu ✓, không có dấu ✗ nào; Hierarchy vẫn có các node bị ẩn | Đạt |
| Camera | Mở `cameras.gltf`, chọn từng node camera, xem Inspector | `wide` và `endless` là phối cảnh, góc nhìn khoảng 40° và 57°; `flat` là trực giao, cao 3 m. Thanh trạng thái báo một cảnh báo, vì camera của node `broken` cố ý sai | Đạt |
| Chọn scene | Mở `scenes.gltf` | Hộp thoại có ba tên `one`, `Scene 1`, `three`, với `Scene 1` được chọn sẵn. Chúng có lần lượt 1, 2 và 3 tam giác. Bấm Cancel thì không mở gì và không báo lỗi | Đạt với Cancel và `three` |
| Xuất riêng node | Đặt một vật dưới node cha đã dời và xoay, chọn vật đó, bấm File > Export Selected Node (Ctrl+Shift+E), rồi mở file vừa xuất | Vật mở lại nằm trùng chỗ cũ. Tên file gợi ý là tên node, ký tự Windows cấm đổi thành `_`. Khi chưa chọn node, thanh trạng thái nhắc chọn | Đạt |
| Xuất cả cảnh | Mở nhiều file ở trên vào một cảnh, bấm File > Export Scene (Ctrl+E), rồi mở file vừa xuất trong cảnh mới | Clip, camera và vật bị ẩn vẫn còn | Đạt: 31 node, 14 mesh, 2 clip; validator 0 lỗi, 0 cảnh báo |

## 4. Cần biết khi sửa tiếp

- **Model mở ra không tự phát.** Đang phát thì animator ghi đè transform, nên không sửa tay được.
- **Track tìm node theo đường dẫn tên.** `ModelNodeBuilder` đổi tên node chuyển động nếu trùng tên anh em hoặc có dấu `/`. Thêm chỗ nào sinh node con mới thì phải tính vào việc chống trùng này.
- **`AnimationTrack::AddKey` gộp hai key cách nhau không quá 0,0001 giây.**
- **Nội suy được lấy mẫu thành key tuyến tính** khi bên kia không có kiểu đó: `CUBICSPLINE` lúc nhập; `Ease*`, góc Euler và track trộn nhiều kiểu lúc xuất.
- **Chỉ xuất được track vị trí, góc xoay và tỉ lệ.** Máy trạng thái, tham số và track khác bị bỏ kèm cảnh báo. Cảnh có hai animator thì mở lại chỉ còn một.
- **File có skin vẫn có clip nhưng hình không đổi**, ví dụ `Fox.gltf`: khớp xương chuyển động, mesh thì chưa theo (B3).
- **`Node` không có trạng thái ẩn.** `visible: false` thành mesh và đèn bị tắt ở cả cây con. Lúc xuất, cây con còn thứ đang hiện thì phần bị tắt ra một node con tên `<tên node> (hidden)`.
- **Exporter gộp ảnh trùng nội dung**, nên số texture có thể giảm sau khi xuất rồi mở lại. `NodeVisibilityTest` có 8 ảnh nhưng chỉ 6 ảnh khác nhau.
- **`ImportedCamera::AspectRatio` bằng 0 nghĩa là file không nêu tỉ lệ**, và exporter không ghi `aspectRatio`. `CameraComponent` không nhớ điều này, nên `NodeTreeReader` coi camera phối cảnh theo khung nhìn còn tỉ lệ ban đầu (1) là không nêu. File nêu đúng `aspectRatio: 1` vì thế mất trường này khi mở rồi xuất lại (trong các file mẫu chỉ có `Cameras.gltf` của Khronos).
- **ECS chứa được 10 048 `TransformComponent`.** Mở hai bản `NodePerformanceTest` (10 001 node) cùng lúc trong một chương trình kiểm là quá giới hạn.
- **Model quá nhiều node bị gộp thành một node.** Khi đó animation, camera và phần ẩn bị bỏ kèm cảnh báo.

## 5. Nhóm B: cần renderer

Cột "File mẫu" là số file có dùng tính năng đó, trên 113 file mẫu của Khronos.

| Mã | Việc | File mẫu | Ưu tiên |
|---|---|---|---|
| B1 | Vật liệu PBR | 38 metallic-roughness, 33 emissive, 20 occlusion | Cao nhất |
| B2 | Bộ UV thứ hai, `KHR_texture_transform` | 3 và 6 | Cao |
| B3 | Skin | 7 | Vừa |
| B4 | Morph target | 4 | Vừa |
| B5 | Điểm và đường | 2 | Thấp |
| B6 | Giữ tên vật liệu | 89 | Thấp |

Tới 2026-12-22, chưa nhánh hay worktree nào trên máy có code PBR trong `Core/`. B1 đã giao cho phiên mới. Các việc khác trong nhóm cũng sửa `Core/Systems/Renderer/`, nên hỏi chủ repo trước khi làm.

### B1. Vật liệu PBR

Thiết kế gốc ở [BAN-GIAO-GLTF.md](BAN-GIAO-GLTF.md), mục 4 (bẫy) và mục 6 (phương án). Số dòng trong file đó đã cũ; dùng số dòng dưới đây.

**Phạm vi:** bước 1 và 2 của mục 5 trong file đó, thêm `KHR_materials_unlit`. Không gồm ánh sáng từ ảnh môi trường (IBL, bước 4), bộ UV thứ hai và `KHR_texture_transform` (B2).

**Hỏi chủ repo trước khi viết code.** Bốn điều này chưa được duyệt:

| # | Câu hỏi | Đề nghị |
|---|---|---|
| 1 | PBR đứng cạnh Phong hay thay Phong? | Đứng cạnh: file glTF dùng PBR; FBX, OBJ và vật liệu tạo trong Editor vẫn dùng Phong. Cảnh cũ không đổi màu |
| 2 | Mã hóa màu ở đâu? | Cuối shader PBR, vẽ vào framebuffer hiện có (phương án B, mục 6.2). Phong, gizmo, lưới, skybox giữ nguyên |
| 3 | Có chuyển thể GLSL của [glTF-Sample-Renderer](https://github.com/KhronosGroup/glTF-Sample-Renderer) (Apache-2.0) không? | Có, ghi nguồn và giấy phép trong chú thích. Không thêm thư viện |
| 4 | Đèn chiếu vật PBR có chia cho π không? | Cần chủ repo chọn. BRDF trong đặc tả glTF có 1/π, còn `Shade` của Phong thì không. Theo đặc tả thì cùng một đèn, phần khuếch tán của vật PBR nhận ít sáng hơn vật Phong π lần. Không chia thì hai loại sáng gần nhau, nhưng lệch với trình xem khác |

**Hiện nay.** `GltfDocument`, `GltfReader` và `GltfWriter` đã đọc và ghi đủ metallic, roughness, occlusion, emissive. Dữ liệu mất ở `GltfSceneImporter::ReadMaterial` (`GltfSceneImporter.cpp:412`), vì `ImportedMaterial` (`ImportedScene.hpp:32`) không có chỗ chứa. Việc mất này không có cảnh báo, đúng theo luật trong `CLAUDE.md`. `KHR_materials_unlit` chưa được đọc ở đâu cả.

**Các bước, mỗi bước một commit có test:**

1. **Texture theo vai trò.** Màu nền và emissive là sRGB; normal, occlusion và metallic-roughness là tuyến tính. `OpenglTexture::Upload` luôn dùng `GL_RGBA8` (`OpenglTexture.cpp:96`). Vai trò phải nằm trong khóa của cả hai bộ nhớ đệm: `mTexturePathCache` (`OpenglResourceManager.cpp:190`) và `mTextures` của importer (`GltfSceneImporter.cpp:545`), vì một ảnh có thể giữ cả hai vai. `TextureLibrary` của Editor cũng tìm texture theo đường dẫn. Texture của Phong giữ nguyên `GL_RGBA8`.
2. **Shader và `PbrMaterialData`.** Thêm `DefaultShaderType::Pbr` (`IRendererPlatform.hpp:12`). Phần GLSL về đèn và bóng tách ra dùng chung với Phong.
3. **Importer và exporter.** `ImportedMaterial` thêm loại vật liệu, `MetallicFactor`, `RoughnessFactor`, `EmissiveFactor`, `OcclusionStrength` và ba texture. Nối ở `GltfSceneImporter::ReadMaterial`, `ModelNodeBuilder::AddMesh` (`ModelNodeBuilder.cpp:26`), `NodeTreeReader::ReadMaterial` (`NodeTreeReader.cpp:338`) và `GltfSceneExporter::ToMaterial` (`GltfSceneExporter.cpp:308`).
4. **`KHR_materials_unlit`**, đọc và ghi: 4 file mẫu, 2 file bắt buộc. Trong shader đây là một nhánh trả về màu nền.
5. **Editor.** `MaterialInspector` chỉ hiện "Not a Phong material" cho dữ liệu khác Phong (`MaterialInspector.cpp:24`). Cần ô cho vật liệu PBR. Màu của PBR lưu tuyến tính, ô chọn màu hiện sRGB.
6. **Luật và tài liệu**, commit riêng sau khi code đã test: `CLAUDE.md` (đoạn Renderer, Model importers, Material alpha, Normal maps) kèm `claude-changelog.md`; `docs/02` và `docs/03`.

**Bẫy trong renderer:**

- `RendererSystem.cpp:137` chọn `mPhongShader` cho mọi vật liệu không có shader riêng. Vật liệu phải tự cho biết nó dùng shader dựng sẵn nào.
- `RendererSystem.cpp:368` chỉ cấu hình lọc bóng khi `shader == mPhongShader`. Quên chỗ này thì vật PBR có bóng sai mà không báo lỗi.
- Phong được biên dịch riêng cho từng kiểu lọc bóng (`mPhongShaders`, `RendererSystem.cpp:409-417`). PBR phải đi cùng cách: `CreatePhongShader` (`:429`) thay hai dấu `@SAMPLE_SHADOW` trong mã nguồn.
- `PbrMaterialData` phải có `ApplyShadowMaterial`, nếu không vật kiểu `MASK` đổ bóng đặc.
- Kim loại không có phần khuếch tán, nên không có IBL thì gần như đen. Đề nghị: coi ambient của cảnh là môi trường một màu.
- `ToDisplay` của Phong chiếu sáng trên màu đã mã hóa và mặc định không đổi màu. PBR tính tuyến tính nên luôn phải mã hóa ở cuối, kể cả khi phơi sáng là 0 EV và không có tone mapping.
- Vật liệu dùng tối đa 5 texture, bóng dùng đơn vị 14 và 15, nên vòng cấp 0–13 của `SetUniformTexture` vẫn đủ.

**Bẫy trong importer và exporter:**

- **File do engine xuất từ vật liệu Phong phải mở lại thành Phong.** Dấu hiệu là `extras.InputProcessor` của vật liệu (`GltfReader.cpp:369`), nhưng exporter chỉ ghi nó khi giá trị Phong khác mặc định. Vật liệu Phong mặc định vì thế sẽ mở lại thành PBR. Cần luôn ghi dấu này; file cũ không có dấu thì không phân biệt được.
- `ToMaterial` đặt `metallicFactor` bằng 0 và suy `roughnessFactor` từ shininess: chỉ giữ cho vật liệu Phong.
- File chỉ có `KHR_materials_pbrSpecularGlossiness` thì đề nghị vẫn dùng Phong như hiện nay.
- Mở rồi xuất lại không được mất map nào. Ảnh giữ hai vai thành hai texture trong engine, và exporter gộp lại thành một ảnh vì so theo nội dung.

**Test bị ảnh hưởng** (theo quy trình `_temp_` trong `CLAUDE.md`):

- `test_engine_logic`: các test `Gltf*` và `NodeTree*` có đọc vật liệu; dòng 2155 đang khẳng định `KHR_materials_unlit` bị bỏ qua.
- `test_wx_integration`: `GltfMaterialApplication` (`:846`) và `NormalMapApplication` (`:931`) so màu điểm ảnh của file glTF và lấy `PhongMaterialData`. `ShadowApplication` và `LightApplication` dùng Phong nên phải giữ nguyên kết quả, kể cả `CheckLightUnits`.
- `test_editor` dòng 1103 lấy `PhongMaterialData` từ model đã nhập.
- `test_core.cpp:635` có một `IRendererPlatform` giả.

**Xong khi:**

- `MetalRoughSpheres`, `MetalRoughSpheresNoTextures`, `DamagedHelmet`, `CompareBaseColor`, `CompareMetallic`, `CompareRoughness`, `CompareAmbientOcclusion`, `TextureEncodingTest`, `TextureLinearInterpolationTest`, `VertexColorTest` và `UnlitTest` hiện đúng. Bộ mẫu trên máy không có ảnh tham chiếu; cần ảnh để so thì hỏi chủ repo trước khi tải.
- 113 file mẫu mở, xuất và mở lại mà không mất map nào; validator không có lỗi mới.
- Một model FBX và một model OBJ hiện như trước.
- Năm bộ test đạt, clang-tidy 0 lỗi.

### B2. Bộ UV thứ hai và `KHR_texture_transform`

**Hiện nay.** `GltfMeshReader` chỉ đọc `TEXCOORD_0` (`GltfMeshReader.cpp:182`); importer cảnh báo rồi vẽ bằng UV gốc (`GltfSceneImporter.cpp:445`, `:447`). `GltfTextureInfo` đã giữ đủ `TexCoord` và `Transform`.

**Cần làm.** Thêm bộ UV thứ hai vào `MeshData`, thêm số bộ UV và transform cho từng texture của vật liệu, rồi ghi lại khi xuất.

**Bẫy.** Engine dùng V ngược với file (`1 - V`), nên offset, góc xoay và tỉ lệ phải đổi theo. Test đang khẳng định hai cảnh báo này ở `test_engine_logic.cpp:2240-2242`.

**Xong khi.** `MultiUVTest`, `TextureTransformTest`, `TextureTransformMultiTest` đúng.

### B3. Skin

**Hiện nay.** Chỉ đếm và cảnh báo (`GltfReader.cpp:559`, `GltfSceneImporter.cpp:190`). Animation của khớp xương đã đọc được nhờ A2.

**Cần làm ở importer.** Đọc `skins`, `inverseBindMatrices`, `JOINTS_0`, `WEIGHTS_0`; xuất ngược lại. Phần skinning trong shader, kể cả shader bóng, cần thiết kế riêng.

**Bẫy.**

- `DuplicateVertex` (`MeshTangentGenerator.cpp:51`) nhân đôi đỉnh nhưng chỉ chép vị trí, UV, màu và normal. Thêm thuộc tính mới vào `MeshData` mà quên chỗ này thì mảng khớp xương lệch với đỉnh.
- `GltfMeshReader` bỏ đỉnh không dùng và tách đỉnh khi file thiếu normal: thuộc tính mới phải đi cùng.

**Xong khi.** `SimpleSkin`, `RiggedSimple`, `RiggedFigure`, `CesiumMan`, `Fox`, `BrainStem`, `RecursiveSkeletons` đúng.

### B4. Morph target

**Hiện nay.** Chỉ ghi nhận là có (`GltfReader.cpp:281`) rồi cảnh báo (`GltfSceneImporter.cpp:387`).

**Cần làm.** Đọc các mảng chênh lệch, `weights` của mesh và node, và channel `weights` của animation. Engine cần một thuộc tính animate được cho trọng số. Bẫy nhân đôi đỉnh giống B3.

**Xong khi.** `SimpleMorph`, `AnimatedMorphCube`, `MorphPrimitivesTest`, `MorphStressTest` đúng.

### B5. Điểm và đường

Importer bỏ và cảnh báo (`GltfSceneImporter.cpp:388`), vì renderer chỉ vẽ tam giác. `SceneImportMixedPrimitives` và `SceneImportWithoutTriangles` đang khẳng định việc bỏ này. Xong khi `MeshPrimitiveModes` và `PrimitiveModeNormalsTest` đúng.

### B6. Giữ tên vật liệu

`ImportedMaterial` không có tên, và component vật liệu cũng không, nên file xuất ra không còn tên vật liệu. Cần một trường tên ở `MeshMaterialComponent` hoặc `IMaterialData`, rồi nối ở cả hai importer, `ModelNodeBuilder`, `NodeTreeReader` và exporter.

### Thứ tự đề xuất

B1, rồi B2; sau đó B3, B4 (cần một thiết kế riêng), rồi B5, B6.

## 6. Nhóm C: cần thêm thư viện

Phải có chủ repo đồng ý trước khi thêm. Giấy phép đã xem trên GitHub ngày 2026-12-22.

| Tính năng | Hiện nay | Thư viện | Giấy phép |
|---|---|---|---|
| Draco (`KHR_draco_mesh_compression`) | Từ chối file nếu bắt buộc | [google/draco](https://github.com/google/draco) | Apache-2.0 |
| Meshopt (`EXT_meshopt_compression`, `KHR_meshopt_compression`) | Từ chối file nếu bắt buộc | [zeux/meshoptimizer](https://github.com/zeux/meshoptimizer) | MIT |
| Ảnh WebP (`EXT_texture_webp`) | Từ chối file nếu bắt buộc; nếu không thì dùng ảnh PNG/JPEG dự phòng, không có thì bỏ texture và cảnh báo | [libwebp](https://github.com/webmproject/libwebp) | BSD-3-Clause |
| Ảnh KTX2 (`KHR_texture_basisu`) | Như WebP | [basis_universal](https://github.com/BinomialLLC/basis_universal) | Apache-2.0 |

Bộ mẫu đang có trên máy không có file nào bắt buộc dùng bốn thứ này, nên muốn làm phải tìm thêm file để kiểm.

**Giới hạn đã chấp nhận, không làm:**

- **Vật liệu mở rộng** (transmission, volume, clearcoat, sheen, iridescence, anisotropy...): ngoài phạm vi của `BAN-GIAO-GLTF.md`. File vẫn mở được.
- **Skybox và script:** glTF không có chỗ chứa. Muốn lưu trọn cảnh thì cần định dạng dự án riêng.
- **`KHR_animation_pointer`** không được đọc, nên `CubeVisibility` và `LightVisibility` chỉ đúng ở thời điểm đầu.
- **Ambient, specular, specular map của Phong** nằm trong `extras.InputProcessor`, nên chương trình khác không thấy.
- **Tầm đèn** từ 1000 m trở lên được ghi là không giới hạn.
- **Mesh không có normal** được vẽ không chiếu sáng trong engine, nhưng được chiếu sáng sau khi xuất rồi mở lại.
- **`.bin` và ảnh cũ** của một cảnh cùng tên bị thay mà không hỏi riêng; hộp thoại chỉ hỏi về file chính.

## 7. Quyết định

**Đang chờ chủ repo:**

| # | Câu hỏi | Đề nghị |
|---|---|---|
| 1 | Bốn câu hỏi của B1 | Xem bảng ở mục B1 |
| 2 | Có thêm thư viện nào ở mục 6 không? | Chưa, cho tới khi gặp file thật cần |

**Đã áp dụng:** model mở ra không tự phát; `CUBICSPLINE` lấy mẫu thành key tuyến tính; node xuất riêng giữ vị trí trong cảnh. Ở A7, vì chưa có đặc tả, người làm tự chọn: mỗi lần mở một scene, scene mặc định được chọn sẵn, bấm Cancel thì không mở file. Chủ repo có thể đổi.

## 8. Luật và cách kiểm

**Lấy code cho phiên mới.** Phiên mới có worktree và nhánh riêng. Kiểm xem nhánh đó đã có code này chưa:

```powershell
git merge-base --is-ancestor 7bda84d HEAD; $LASTEXITCODE
```

Kết quả 0 là đã có. Kết quả 1 thường là nhánh cắt từ `master`; khi đó fast-forward nhánh của phiên mới (không có xung đột, không đụng `master`):

```powershell
git merge --ff-only claude/merge-importer-exporter-clang-389bab
```

Worktree mới chưa có thư mục build. Configure với thư viện đã build sẵn trên máy, để khỏi build lại wxWidgets và Assimp:

```powershell
cmake --preset vcpkg-debug -DVCPKG_INSTALLED_DIR=D:/InputProcessor/.claude/worktrees/merge-perf-2252013-cc23c6/build/vcpkg-debug/vcpkg_installed -DVCPKG_MANIFEST_INSTALL=OFF
```

`VCPKG_ROOT` là `D:\Visual Studio\18\Community\VC\vcpkg`. Đừng xóa worktree `merge-perf-2252013-cc23c6`: các bản build đang dùng thư viện của nó.

**Luật riêng của việc này** (ngoài `CLAUDE.md`):

- Không push, không mở PR, không đổi nhánh, không tải file, không thêm thư viện khi chủ repo chưa đồng ý.
- Mỗi việc một commit riêng. Kiểm xong thì xóa file sinh ra khi kiểm, rồi mới làm việc tiếp theo.
- Làm xong B3, B4 hoặc B5 thì sửa câu liệt kê thứ bị bỏ trong `CLAUDE.md`, kèm `claude-changelog.md`, ở commit riêng.

**Lệnh** (x64 Developer PowerShell, đã đặt `VCPKG_ROOT`). Build đủ mọi target trước khi commit: phần cửa sổ của Editor không nằm trong bộ test nào.

```powershell
cmake --build --preset vcpkg-debug
```

```powershell
ctest --preset vcpkg-debug
```

```powershell
pwsh tools/tidy.ps1
```

Nếu link báo `LNK1235` thì thường là máy thiếu bộ nhớ: cho link lần lượt từng file bằng lệnh sau rồi build lại.

```powershell
cmake build/vcpkg-debug "-DCMAKE_JOB_POOLS=link=1" -DCMAKE_JOB_POOL_LINK=link
```

**Test liên quan:** `Gltf*`, `NodeTree*`, `SceneImport*` trong `test_engine_logic`; `ModelImport*`, `ModelExport*` trong `test_editor`.

**Công cụ tạm trên máy.** Các file này nằm trong thư mục tạm, có thể bị dọn, và không thuộc repo:

- 113 model mẫu: `C:\Users\kotex\AppData\Local\Temp\claude\s\232716366448\scratchpad\khronos-assets\Models`. Nguồn và commit ghi ở mục 7 của `BAN-GIAO-GLTF.md`.
- glTF Validator: `C:\Users\kotex\AppData\Local\Temp\claude\s\741373021630\scratchpad\validator-dl\unpacked\gltf_validator.exe`.
- Kiểm cả bộ mẫu: `C:\Users\kotex\AppData\Local\Temp\claude\s\761684213361\scratchpad\khronos`. `run.ps1 -Name <tên>` xuất và đọc lại có kèm texture; `run-files.ps1 -Name tree` đi hết vòng qua cây `Node`; `validate.ps1 <thư mục>` chạy validator. Các script này ghi cứng đường dẫn worktree `merge-importer-exporter-clang-389bab` (biến `$w`): đổi sang worktree của phiên mới, nếu không sẽ kiểm nhầm code cũ. `tree.cpp` chưa so vật liệu, nên B1 phải thêm phần đó.
- Chụp ảnh model qua renderer: `C:\Users\kotex\AppData\Local\Temp\claude\s\232716366448\scratchpad\harness\khronos_check.cpp`, `build_run.ps1` cạnh đó cho thấy cách biên dịch (cũng ghi cứng đường dẫn).
- So với Assimp: `C:\Users\kotex\AppData\Local\Temp\claude\s\741373021630\scratchpad\khronos\check.cpp`.
