# Bàn giao: xem file glTF đạt tiêu chuẩn của Khronos

Cập nhật: 2026-12-22. Code được đối chiếu ở commit `398ad19`, nhánh `claude/animation-normal-map`.

Đọc trước: `CLAUDE.md` (luật làm việc), [BAN-GIAO.md](BAN-GIAO.md) (tình trạng các nhánh, cách build), [docs/02-KIEN-TRUC-MA-NGUON.md](docs/02-KIEN-TRUC-MA-NGUON.md) (kiến trúc).

## 1. Mục tiêu

Editor mở một file glTF 2.0 và hiển thị đúng như trình xem tham chiếu của Khronos. "Đạt" được đo bằng hai mức:

- **Mức A, hình ảnh:** tự chụp 21 ảnh của bộ kiểm 3D Commerce Viewer Certification và đạt ngưỡng ở mục 2.
- **Mức B, phần lõi glTF 2.0:** hiển thị đúng các file mẫu của Khronos liệt kê ở mục 5, gồm cả skin, morph target, animation, camera, điểm và đường.

Tài liệu của Khronos nói trình xem muốn được chứng nhận cần hiển thị mọi khả năng nêu trong đặc tả glTF 2.0, nên mức B cũng thuộc tiêu chuẩn, không phải phần thêm.

**Ngoài phạm vi:**

- Nộp hồ sơ chứng nhận thật. Việc đó cần công ty ký thỏa thuận với Khronos và trả phí hằng năm. Vì vậy chỉ được ghi "đạt bộ kiểm công khai khi tự kiểm", không được ghi "đã được Khronos chứng nhận".
- Phần mở rộng ngoài `KHR_texture_transform`: Draco, KTX2, WebP, clearcoat, transmission, sheen và các phần khác.
- Lưu cảnh, undo, Play mode, vật lý.

## 2. Tiêu chí của Khronos

Nguồn: kho [KhronosGroup/3DC-Certification](https://github.com/KhronosGroup/3DC-Certification) (tài liệu V1.1.1) và [đặc tả glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html). Nội dung dưới đây do công cụ đọc trang web tóm tắt lại; đọc bản gốc trước khi chốt ngưỡng hay viết test.

**Khả năng bắt buộc**

- Vật liệu PBR metallic-roughness theo shader chuẩn của glTF hoặc rất gần nó.
- Chiếu sáng bằng ảnh môi trường (IBL) đọc từ file `.hdr`.
- Trong suốt (`BLEND`), sắp xếp theo chiều sâu đúng.
- Nhiều hơn một bộ UV.
- `KHR_texture_transform`.
- Camera lấy vị trí, hướng và góc nhìn từ file glTF; chỉnh được độ phơi sáng.
- Dựng hình thời gian thực (rasterization), không dùng path tracing.

**Cách chụp**

- Ảnh PNG 1024 × 1024, RGB 24 bit, nền trắng `0xFFFFFF`. Ảnh môi trường chỉ chiếu sáng, không hiện làm nền.
- IBL mặc định là `Neutral.hdr`, quay sao cho khe hẹp giữa hai tấm lụa nằm ở hướng trước của trình xem (nhiều trình xem phải quay 92 hoặc -92 độ).
- Hiệu chỉnh theo thứ tự: vật thang xám trước, sau đó tới khối lập phương và quả cầu.

| Model | Số ảnh | Kiểm cái gì |
|---|---|---|
| AnalyticalCubes | 1 | Bảng màu sRGB, các hàng metallic và roughness |
| AnalyticalGrayscale | 1 | Thang xám, dùng để chỉnh độ sáng đầu ra |
| AnalyticalSpheres | 4 | Như khối lập phương, dưới bốn IBL (Neutral, Cannon, Street, Studio) |
| GreenChair | 3 | `KHR_texture_transform`, normal map trên vải |
| Mixer | 3 | Kim loại và nhựa, phản chiếu |
| Shoe | 3 | Normal map, thay đổi metallic và roughness |
| TennisRacquet | 3 | Alpha blend của dây vợt; normal, occlusion, metallic-roughness |
| WickerChair | 3 | Alpha `BLEND`, thứ tự chiều sâu, tangent của đệm; riêng camera2 có phơi sáng +1 |

**Ngưỡng**

- Vật phân tích (cubes, grayscale, spheres): giá trị sRGB lệch tối đa 5% so với ảnh tham chiếu.
- Mọi ảnh: SSIM từ 0.7 và PSNR từ 20 trở lên (`evaluation/thresholds.csv`). Ảnh dưới ngưỡng bị đánh dấu để người xem lại.
- Ảnh tham chiếu là `models/<Model>/rr-*.png`; công cụ so sánh là `evaluation/evaluation.py` (Python 3, cần `scikit-image`, `numpy`, `sewar`, `reportlab`).

**Điểm tài liệu không nêu hoặc tự mâu thuẫn**

- Không nêu tone mapping, khử răng cưa, có tắt đèn thường hay không, và cách tính camera cho ba vật phân tích. Phải suy ra từ ảnh tham chiếu và cấu hình của [trình xem mẫu 3D Commerce](https://github.khronos.org/3DC-Sample-Viewer).
- Phần chữ ghi 18 ảnh, bảng liệt kê 21. Dùng bảng.

**Điểm đáng nhớ trong đặc tả glTF 2.0**

- `baseColorTexture` và `emissiveTexture` mã hóa sRGB, nên giải mã sang tuyến tính trước khi nội suy. Normal, occlusion và metallic-roughness là dữ liệu tuyến tính.
- Thiếu normal thì bắt buộc tính normal phẳng và bỏ tangent của file. Thiếu tangent thì nên tính bằng MikkTSpace. Project đã làm cả hai.
- Nên hỗ trợ ít nhất hai bộ UV, một bộ màu, một bộ `JOINTS`/`WEIGHTS`; nên hỗ trợ ít nhất tám thuộc tính morph.
- Wrap mode bắt buộc theo file (đã làm); filter nên theo file (chưa làm).

## 3. Hiện trạng

**Đã đạt, phải giữ:** cây node và TRS, `alphaMode` ba kiểu, `doubleSided`, wrap mode, normal map với tangent MikkTSpace, màu đỉnh, texture nhúng và texture ngoài, đèn `KHR_lights_punctual`, bóng đổ.

| Thiếu | Dẫn chứng |
|---|---|
| PBR metallic-roughness | Shader mặc định là Phong: phần specular trong hàm `Shade`, `OpenglDefaultShaders.hpp:254`; `ImportedMaterial` chỉ có specular và shininess |
| sRGB, HDR, tone mapping | `OpenglTexture::Upload` luôn dùng `GL_RGBA8`; không có `GL_SRGB`, gamma hay tone mapping trong `Core/` và `Editor/`; scene vẽ thẳng vào framebuffer mặc định |
| IBL | Skybox chỉ là hình nền; ambient là một màu. Không có `stbi_loadf`, nên file `.hdr` chọn trong Inspector chỉ được đọc ở 8 bit |
| Emissive, occlusion, metallic, roughness | `AssimpSceneImporter::ProcessMaterial` chỉ đọc base color, specular và normal |
| UV thứ hai, texture transform, filter | `ProcessMesh` chỉ đọc `mTextureCoords[0]`; `LoadTexture` bỏ qua `uvIndex`, transform và filter |
| Skin, morph target, animation, camera | Importer không đọc `mBones`, `mAnimMeshes`, `mAnimations`, `mCameras` |
| Điểm và đường | `RenderMode` chỉ có `Triangles` (`RendererPrimitives.hpp:23`); importer bỏ các mặt không có ba đỉnh |
| Khử răng cưa | `wxGLAttributes` ở `WxEditorWindow.cpp:132` và `WxWindow.cpp:423` không bật multisample |

## 4. Bẫy kỹ thuật đã biết

**Texture và màu**

- `OpenglResourceManager::CreateTexture` dùng chung một texture cho mỗi đường dẫn. Một ảnh có thể vừa là màu (sRGB) vừa là dữ liệu (tuyến tính), nên không gian màu phải nằm trong khóa của bộ nhớ đệm. `mSampledTextures` của importer cũng vậy.
- `OpenglShader::SetUniformTexture` cấp đơn vị texture xoay vòng trong khoảng 0–12 và chỉ bind `GL_TEXTURE_2D`. Texture IBL (hai cubemap và một bảng BRDF) cần đơn vị cố định, và vòng cấp phải tránh các đơn vị đó. Đơn vị 13–15 là của bóng đổ.
- Khi chuyển sang tính màu tuyến tính, blending và màu người dùng chọn trong Inspector cũng đổi. Cần chốt màu trong Inspector là sRGB hay tuyến tính.
- Cubemap thuận tay trái, thế giới thuận tay phải: shader skybox lấy mẫu với `-z` (`GetCubeMapDirection` trong `CubeMapImageTypes.hpp`). IBL phải dùng cùng quy ước.

**Shader và bóng**

- `RendererSystem` dùng shader Phong cho mọi vật liệu không có shader riêng, và `CreatePhongShader` chèn hàm lọc bóng vào đó. Shader PBR cần đi qua cùng bước này.
- Skin và morph phải áp dụng cả trong shader bóng (`ShadowDepth`, `PointShadowDepth`), nếu không bóng đứng yên khi nhân vật cử động.
- Khung bao và chọn vật bằng chuột tính từ đỉnh gốc, chưa tính skin hay morph.

**Assimp 6.0.6**

- Khóa cần dùng: `aiTextureType_METALNESS` và `aiTextureType_DIFFUSE_ROUGHNESS` (cùng một ảnh), `aiTextureType_LIGHTMAP` (occlusion), `aiTextureType_EMISSIVE`, `AI_MATKEY_METALLIC_FACTOR`, `AI_MATKEY_ROUGHNESS_FACTOR`, `AI_MATKEY_COLOR_EMISSIVE`, `AI_MATKEY_GLTF_TEXTURE_STRENGTH`, `AI_MATKEY_UVWSRC`, `AI_MATKEY_UVTRANSFORM`, `AI_MATKEY_GLTF_MAPPINGFILTER_MAG` và `_MIN`.
- `KHR_texture_transform` bị Assimp đổi sang quy ước của nó: xoay quanh tâm ảnh, dịch trước khi co giãn, trục V đảo. Không dùng thẳng các số đó như số trong file glTF.
- Animation `CUBICSPLINE` được giữ thành bộ ba khóa (tangent vào, giá trị, tangent ra), theo mã nguồn Assimp đã đọc. Chưa xác nhận mã nguồn đó trùng bản 6.0.6 do vcpkg cài.
- `KeyInterpolationSpec` có Step và Linear, chưa có cubic spline.

**Test sẽ bị ảnh hưởng**

- `test_wx_integration` so màu điểm ảnh trong `ShadowApplication`, `GltfMaterialApplication`, `NormalMapApplication`; đổi cách tính màu sẽ làm chúng đổi kết quả.
- `SceneImportMixedPrimitives` và `SceneImportWithoutTriangles` khẳng định điểm và đường bị bỏ.
- Khi sửa phải theo quy trình `_temp_` trong `CLAUDE.md`.

## 5. Thứ tự làm đề xuất

Mỗi bước là một commit riêng, có test, và Editor vẫn chạy được sau từng bước.

| Bước | Nội dung | Xong khi |
|---|---|---|
| 0 | Nghiên cứu, thiết kế, xin duyệt (mục 6) | Chủ repo đồng ý phương án |
| 1 | Màu tuyến tính: texture sRGB theo vai trò, vẽ vào framebuffer HDR, đổi sang sRGB ở bước cuối | `TextureEncodingTest`, `TextureLinearInterpolationTest`, `VertexColorTest` đúng |
| 2 | PBR metallic-roughness, emissive, occlusion | `MetalRoughSpheres`, `MetalRoughSpheresNoTextures`, các file `Compare*` tương ứng, `DamagedHelmet` đúng |
| 3 | UV thứ hai, `KHR_texture_transform`, filter | `MultiUVTest`, `TextureTransformTest`, `TextureTransformMultiTest`, `TextureSettingsTest` đúng |
| 4 | IBL từ `.hdr`, phơi sáng, nền một màu | `EnvironmentTest` đúng |
| 5 | Đọc camera trong file, chụp ảnh 1024 × 1024, chạy bộ kiểm 21 ảnh | Đạt ngưỡng ở mục 2: hết mức A |
| 6 | Animation của node, skin, morph target, `CUBICSPLINE` | `BoxAnimated`, `InterpolationTest`, `SimpleSkin`, `RiggedFigure`, `RecursiveSkeletons`, `CesiumMan`, `Fox`, `SimpleMorph`, `MorphPrimitivesTest`, `MorphStressTest` đúng |
| 7 | Điểm và đường | `MeshPrimitiveModes`, `PrimitiveModeNormalsTest` đúng: hết mức B |

Kiểm thêm để tránh hỏng phần cũ: `AlphaBlendModeTest`, `CompareAlphaCoverage`, `NormalTangentTest`, `NormalTangentMirrorTest`, `NegativeScaleTest`, `OrientationTest`, `SimpleSparseAccessor`, và ít nhất một model FBX, một model OBJ.

**Gợi ý thiết kế, chưa được duyệt:** thêm vật liệu PBR (một lớp `IMaterialData` mới và một `DefaultShaderType` mới) bên cạnh Phong. File glTF dùng PBR; FBX, OBJ và vật liệu tạo trong Editor vẫn dùng Phong, nên các cảnh cũ ít đổi nhất.

## 6. Cần chủ repo quyết định trước khi viết code

1. **Phương án thiết kế.** `CLAUDE.md` yêu cầu nói trước khi đổi thiết kế renderer, và `CLAUDE.md` chung yêu cầu tìm hiểu 2–3 cách làm có sẵn (kèm giấy phép) rồi chờ đồng ý. Trình một lần ở bước 0, gồm cả lựa chọn PBR bên cạnh hay thay Phong.
2. **Tải bộ kiểm 3DC-Certification.** Chưa có trên máy. Năm model bán lẻ ghi giấy phép CC BY 4.0; ba vật phân tích và các file `.hdr` chưa thấy ghi giấy phép, nên không đưa vào repo khi chưa rõ.
3. **Gói Python cho `evaluation.py`.** Cài các gói đó, hoặc tự tính SSIM và PSNR trong test C++.

## 7. File có sẵn trên máy

- `D:\InputProcessor\tests\assets\features\khronos`: năm file mẫu của Khronos do chủ repo đặt (AlphaBlendModeTest, BoxTextured, Fox, NormalTangentTest, TextureSettingsTest). Chưa được git theo dõi, nên không có trong worktree khác.
- `C:\Users\kotex\AppData\Local\Temp\claude\s\232716366448\scratchpad\khronos-assets\Models`: 113 model của [glTF-Sample-Assets](https://github.com/KhronosGroup/glTF-Sample-Assets), commit `6927e3f720516e33929f0361d564a2c075f4b3d2`, khoảng 293 MB. Có đủ các file nêu ở mục 5. Đây là thư mục tạm, có thể bị dọn.
- `C:\Users\kotex\AppData\Local\Temp\claude\s\232716366448\scratchpad\harness\khronos_check.cpp`: chương trình tạm nạp model qua `ModelImport`, đối chiếu số mesh, đỉnh, tam giác rồi chụp ảnh. `build_run.ps1` cạnh đó cho thấy cách biên dịch. Có thể lấy làm mẫu cho chương trình chụp 21 ảnh.

## 8. Build, test, git

- Build và test theo mục 5 của [BAN-GIAO.md](BAN-GIAO.md): x64 Developer PowerShell, `VCPKG_ROOT` là `D:\Visual Studio\18\Community\VC\vcpkg` (thư mục `D:\vcpkg` có trên máy nhưng không dùng được). Để khỏi build lại thư viện, thêm khi configure: `-DVCPKG_INSTALLED_DIR=D:/InputProcessor/.claude/worktrees/merge-perf-2252013-cc23c6/build/vcpkg-debug/vcpkg_installed -DVCPKG_MANIFEST_INSTALL=OFF`. Ở `398ad19`, 5/5 bộ test đạt trên bản MSVC Debug; bản Release và bản Linux chưa build.
- Làm trên nhánh riêng cắt từ `claude/animation-normal-map`, không commit vào nhánh đó.
- Trước mỗi commit: chạy clang-format cho file trong `Core/` và clang-tidy cho phần sắp commit.
- Không push và không mở PR khi chủ repo chưa yêu cầu.
- Mỗi lỗi tìm ra phải báo kèm nguyên nhân và dẫn chứng (`file:dòng`, số liệu).
- Đổi luật trong `CLAUDE.md` là một commit riêng, đi cùng `claude-changelog.md`.
