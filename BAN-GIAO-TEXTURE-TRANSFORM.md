# Bàn giao B2: bộ UV thứ hai và `KHR_texture_transform`

Cập nhật: 2026-12-23. Code và số dòng được đối chiếu ở commit `40a6fe8`.

Đọc trước: `CLAUDE.md` (luật làm việc), rồi [BAN-GIAO-IMPORTER-EXPORTER.md](BAN-GIAO-IMPORTER-EXPORTER.md) mục 4 (điều cần biết) và mục 8 (luật, lệnh, công cụ trên máy).

## 1. Mục tiêu

Mỗi texture của vật liệu glTF được chọn bộ UV (`TEXCOORD_0` hoặc `TEXCOORD_1`) và được dời, xoay, co giãn riêng, đúng như file viết. Mở rồi xuất lại không mất các số này.

Hiện nay importer đọc được các số đó nhưng bỏ qua khi vẽ: mọi texture dùng `TEXCOORD_0` không đổi, kèm cảnh báo.

**Ngoài phạm vi:** bộ UV từ `TEXCOORD_2` trở đi (giữ cảnh báo), `KHR_animation_pointer`, các vật liệu mở rộng như clearcoat.

## 2. Lấy code

Mọi thứ B2 cần đã ở `master`: importer, exporter và PBR từ [PR 23](https://github.com/KotexChick00/InputProcessor/pull/23), cấu trúc vật liệu ở mục 5 từ [PR 24](https://github.com/KotexChick00/InputProcessor/pull/24). Cắt nhánh mới từ `origin/master` vừa fetch. Cách kiểm và lệnh configure ở mục 8 của [BAN-GIAO-IMPORTER-EXPORTER.md](BAN-GIAO-IMPORTER-EXPORTER.md).

Khi so ảnh trước và sau, chụp cả hai trên cùng một card đồ họa.

## 3. Hỏi chủ repo trước khi viết code

B2 sửa `Core/Systems/Renderer/`, nên phải được đồng ý trước.

| # | Câu hỏi | Đề nghị |
|---|---|---|
| 1 | Có cho sửa renderer để làm B2 không? | Có |
| 2 | Phong cũng nhận bộ UV thứ hai và transform, hay chỉ PBR? | Cả hai. Hàm đọc normal map (`ReadNormals`) là GLSL dùng chung của hai shader, và file glTF có thể ra vật liệu Phong. Mặc định là không đổi UV, nên FBX, OBJ và vật liệu tạo trong Editor vẫn hiện như cũ |
| 3 | Inspector có ô sửa các số này không? | Chưa. Chỉ giữ chúng khi mở và xuất: năm texture, mỗi texture sáu số, làm Inspector dài thêm nhiều |

## 4. Công thức

### Đoạn GLSL trong đặc tả xoay ngược chiều

Đừng chép đoạn GLSL ở mục Overview của [đặc tả `KHR_texture_transform`](https://github.com/KhronosGroup/glTF/blob/main/extensions/2.0/Khronos/KHR_texture_transform/README.md). Công thức đúng, với UV của file (gốc trên-trái), `c = cos(rotation)`, `s = sin(rotation)`:

```
u' =  c·sx·u + s·sy·v + ox
v' = −s·sx·u + c·sy·v + oy
```

Ba bằng chứng, kiểm ngày 2026-12-22:

- **Ví dụ của chính đặc tả** (offset `[0, 1]`, xoay 90°, scale 0,5) nói là dùng góc phần tư dưới-trái của ảnh. Công thức trên cho `u` trong [0; 0,5], `v` trong [0,5; 1], đúng góc đó. Đoạn GLSL cho `u` trong [−0,5; 0], `v` trong [1; 1,5], là góc trên-phải khi lặp ảnh.
- **`TextureTransformTest`**, ô Rotation: công thức trên đưa đầu mũi tên tới dấu "Correct". Đoạn GLSL đưa nó tới dấu "Error".
- **Trình vẽ của Khronos** (`glTF-Sample-Renderer`, commit `e7d11c9d02`, `material.js`, hàm `updateTextureTransforms`) dùng cùng dấu với công thức trên.

### Đổi sang UV của engine

Engine lưu `w = 1 − v` (gốc dưới-trái, `GltfMeshReader.cpp:184`). Cùng phép biến đổi viết theo `w`:

```
u' = c·sx·u − s·sy·w + (ox + s·sy)
w' = s·sx·u + c·sy·w + (1 − oy − c·sy)
```

Đã so hai dạng trên 2000 bộ số ngẫu nhiên, kể cả scale âm: lệch nhiều nhất 9e-16.

### Tangent của normal map

- **Bộ UV:** đặc tả glTF tính tangent theo bộ UV của normal texture. `MeshTangentGenerator` hiện luôn dùng `TextureCoordinates`, nên mesh thiếu `TANGENT` mà normal map nằm ở `TEXCOORD_1` sẽ sai.
- **Transform:** tangent trong file đi theo UV gốc, chưa biến đổi. Normal map bị xoay hoặc lật thì phải xoay tangent theo, nếu không chỗ lồi lõm nhận sáng sai hướng. Trình vẽ của Khronos cũng làm việc này (`getTangentFrame` trong `material_info.glsl`).

Theo trục của engine (`B` là chiều `w` tăng), suy từ nghịch đảo của ma trận trên:

```
T' = normalize(c/sx · T − s/sy · B)
B' = normalize(s/sx · T + c/sy · B)
```

Hai dòng này suy ra trên giấy, **chưa chạy trong engine**. Scale bằng 0 phải được chặn trước khi chia.

## 5. Chỗ cần sửa

| Phần | Vị trí | Hiện nay |
|---|---|---|
| Dữ liệu mesh | `MeshData.hpp` | Một mảng `TextureCoordinates`; location 0 đến 4 đã dùng, 5 còn trống. `IsValid` và `Clear` cũng phải biết mảng mới |
| Đưa lên GPU | `MeshComponent.cpp:93` | Chỉ gửi bộ UV thứ nhất |
| Nhân đôi đỉnh | `MeshTangentGenerator.cpp`, `DuplicateVertex` | Chép từng mảng một, **quên mảng mới thì mesh hỏng** |
| Bỏ đỉnh thừa, tách đỉnh | `GltfMeshReader.cpp`, `KeepVertices` | Như trên |
| Đọc UV | `GltfMeshReader.cpp:182` | Chỉ `TEXCOORD_0` |
| Vật liệu | `BaseLitMaterialData` (normal map, chung cho hai loại), `PbrMaterialData`, `PhongMaterialData` (các map còn lại) | Chỉ có con trỏ texture |
| Shader có chiếu sáng | `OpenglDefaultShaders.hpp:270`, `:404`, `:423`, `:556`, `:562`, `:569`, `:574` | Bảy lần lấy mẫu, đều ở `vTextureCoordinate` (dòng 270 dùng chung cho normal map của hai shader) |
| Shader bóng | `OpenglDefaultShaders.hpp:638`, `:691`, và `BaseLitMaterialData::ApplyShadowMaterial` (`BaseLitMaterialData.cpp:25`), một hàm cho cả hai loại vật liệu, lấy texture qua `GetBaseTexture()` | Alpha cutoff cũng lấy mẫu ở UV gốc |
| Importer | `GltfSceneImporter.cpp:36` (`IsIgnorable`), `:41` (`IsSupported`), `:466` đến `:470` (hai cảnh báo, trong `LoadTexture`) | Đọc rồi bỏ qua |
| Kiểu trung gian | `ImportedMaterial` (màu nền, normal map), `ImportedPhong`, `ImportedPbr` (các map còn lại) trong `ImportedScene.hpp` | Chưa có chỗ chứa |
| Nối hai chiều | `ModelNodeBuilder.cpp:34` đến `:72` (`CreatePhong`, `CreatePbr`, `CreateMaterial`), `NodeTreeReader.cpp:361` đến `:388` (`ReadPhong`, `ReadPbr`) | Chỉ chuyển con trỏ texture |
| Exporter | `GltfSceneExporter.cpp:198` (UV), `:366` (`GetTexture`) | Chỉ ghi `TEXCOORD_0`, không ghi transform |

`GltfReader.cpp:328` và `GltfWriter.cpp:184` đã đọc và ghi đủ `texCoord` cùng transform, không phải sửa.

## 6. Thiết kế đề xuất

Một struct nhỏ cho mỗi texture, đặt cạnh các lớp vật liệu trong `Core/`, dùng cả trong `ImportedMaterial`:

```cpp
struct TextureMapping
{
    unsigned int CoordinateSet = 0; // 0 or 1
    glm::vec2 Offset{0.f};
    float Rotation = 0.f; // Radians
    glm::vec2 Scale{1.f};
};
```

- **Giữ nguyên số của file** (gốc trên-trái), chỉ đổi sang UV của engine khi đặt uniform. Nhờ vậy mở rồi xuất lại không lệch số, và phép đổi chỉ nằm ở một hàm.
- **Tính trong fragment shader:** gửi cả hai bộ UV, mỗi texture một `mat3` và một số chọn bộ. `IShader` đã có `SetUniformMatrix3fv`.
- **`MeshData::Tangents` luôn theo UV gốc** của bộ mà normal texture dùng; việc xoay theo transform làm trong shader. Tangent xuất ra vì thế vẫn đúng đặc tả.
- **Xuất:** `KHR_texture_transform` chỉ vào `extensionsUsed` (`GltfWriter.cpp:119` đã làm). Transform mặc định thì không ghi.

Mỗi bước một commit, có test:

1. `Core/`: bộ UV thứ hai, `TextureMapping`, hai shader có chiếu sáng, hai shader bóng, tangent.
2. Importer: đọc `TEXCOORD_1` và transform, bỏ hai cảnh báo (giữ cho bộ UV từ 2 trở đi).
3. `NodeTreeReader` và exporter.
4. Tài liệu: `docs/02` (các đoạn "Quy ước thuộc tính đỉnh", "`extensionsRequired`" và "Không đọc"), `docs/03`, `README.md`, các file `BAN-GIAO`.
5. Luật: `CLAUDE.md` và `claude-changelog.md`, commit riêng sau cùng.

## 7. Test

**Test sẽ đổi**, theo quy trình `_temp_` trong `CLAUDE.md`. Đừng sửa test gốc trước:

| Test (`test_engine_logic`) | Đang khẳng định |
|---|---|
| `GltfImportExtensions` (`tests/engine_logic/GltfImportTests.cpp:348`) | File bắt buộc `KHR_texture_transform` mở được nhưng có cảnh báo |
| `GltfImportTextures` (`tests/engine_logic/GltfImportTests.cpp:376`) | `texCoord: 1` và transform đều sinh cảnh báo |

**Phải giữ nguyên kết quả:** `MeshTangents*`, `NormalMapApplication`, `ShadowApplication`, `PbrMaterialApplication`, `GltfMaterialApplication`.

**Test mới nên có:**

- Phép đổi sang UV của engine, với ví dụ của đặc tả ở mục 4.
- Ảnh vẽ qua `test_wx_integration`: dời, xoay, scale âm, bộ UV thứ hai, ở cả PBR lẫn Phong.
- Bóng của vật `MASK` có texture bị dời.
- Mesh có hai bộ UV và UV lật gương: sau khi nhân đôi đỉnh, mọi mảng vẫn dài bằng nhau.
- Mở, xuất, mở lại: từng số của `TextureMapping` giữ nguyên.

**File mẫu của Khronos** (đường dẫn ở mục 8 của `BAN-GIAO-IMPORTER-EXPORTER.md`):

| File | Kiểm cái gì |
|---|---|
| `TextureTransformTest` | Dời, xoay, co giãn; có sẵn dấu Correct, Not Supported và Error |
| `TextureTransformMultiTest` | Từng loại texture, ở cả hai bộ UV, có normal map bị xoay. Các ô clearcoat vẫn sai vì ngoài phạm vi |
| `MultiUVTest` | Base color ở UV 0, emissive ở UV 1 |
| `MorphStressTest` | Occlusion ở UV 1. Hình chưa cử động vì chưa có morph target (B4) |
| `CompareBaseColor`, `CompareAnisotropy`, `ClearCoatCarPaint` | Transform trong file thường; `ClearCoatCarPaint` chỉ có normal map được co giãn |

## 8. Xong khi

- `MultiUVTest`, `TextureTransformTest` đúng cả bảng; `TextureTransformMultiTest` đúng ở mọi ô ngoài clearcoat.
- 113 file mẫu đi hết vòng mở, xuất, mở lại, giữ đủ bộ UV và transform; glTF Validator 0 lỗi. `roundtrip.cpp` chưa so hai thứ này, phải thêm vào.
- Model FBX và OBJ vẽ ra như trước. Ở B1, 2 trong 8 ảnh lệch 1/255 ở một điểm ảnh.
- Mọi bộ test đạt, clang-format và clang-tidy sạch.

Việc sau B2: B3 (skin) và B4 (morph target), cần một thiết kế riêng. Ánh sáng từ ảnh môi trường (IBL) là bước 4 của [BAN-GIAO-GLTF.md](BAN-GIAO-GLTF.md).
