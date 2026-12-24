# PLY importer và exporter của engine

Ngày: 2026-12-24. Trạng thái: hướng và phạm vi đã duyệt, chờ duyệt spec.

## Mục đích

Đợt thứ hai của lộ trình STL, PLY, OBJ, FBX: engine tự đọc và ghi PLY, Assimp chỉ còn là fallback. PLY giữ được nhiều hơn STL (đỉnh dùng chung, normal, màu, UV), nên là định dạng để trao đổi với MeshLab, Blender và phần mềm quét 3D.

## Phạm vi

Làm:

- Đọc PLY ASCII, binary little-endian và big-endian; `.ply` không còn qua Assimp.
- Đọc màu theo đỉnh và theo mặt.
- Ghi PLY binary little-endian từ cảnh hoặc từ node đang chọn, với hai lựa chọn đơn vị như STL: m, trục Y lên; hoặc mm, trục Z lên.
- Tách phần gộp mesh của `StlSceneExporter` để STL và PLY dùng chung.

Không làm:

- Ghi PLY ASCII; ghi ảnh texture.
- Vẽ đám mây điểm hay Gaussian splat.
- Đọc element `material`, nhiều texture (`texnumber`).
- Chọn đơn vị hoặc trục khi mở file của chương trình khác. PLY không ghi đơn vị: 1 đơn vị là 1 m, trục giữ nguyên.
- Gộp đỉnh, sửa mesh.

Không được xảy ra:

- File PLY đang mở được nay không mở được, trừ file hỏng nêu ở mục "Đọc".
- Ghi lỗi làm mất file cũ.
- Một thứ trong cảnh bị bỏ khi ghi, hoặc một thứ trong file bị bỏ khi đọc, mà không có cảnh báo (trừ `comment` và `obj_info`).

Khác với hiện nay (Assimp):

- Màu của element `material` không còn được đọc, có cảnh báo.
- File không có normal: mỗi tam giác có đỉnh riêng và normal phẳng, nên số đỉnh có thể khác.

## Khảo sát

| Nguồn | License | Ghi chú |
|---|---|---|
| [tinyply](https://github.com/ddiakopoulos/tinyply) | public domain / BSD-2 | Đọc và ghi, một header, 740 star, commit cuối 01/2026 |
| [happly](https://github.com/nmwsharp/happly) | MIT | Đọc và ghi, một header, 413 star, commit cuối 05/2026 |
| [miniply](https://github.com/vilya/miniply) | MIT | Chỉ đọc, 94 star, commit cuối 03/2023 |
| [Assimp `PlyLoader`, `PlyParser`](https://github.com/assimp/assimp/tree/master/code/AssetLib/Ply) | BSD-3 | Đường đang dùng; nguồn cho danh sách tên thuộc tính |

Tài liệu:

- [Paul Bourke: PLY](https://paulbourke.net/dataformats/ply/), bản chép spec của Greg Turk (1994)
- [Bản chép khác của spec](https://people.math.sc.edu/Burkardt/data/ply/ply.txt), dùng tên kiểu `int8` … `float64`
- [Library of Congress: PLY](https://loc.gov/preservation/digital/formats/fdd/fdd000501.shtml)

Không nguồn nào quy định đơn vị, trục, khoảng giá trị của màu hay chiều của mặt.

Ứng dụng đọc gì (không ứng dụng nào bắt buộc gì hơn `x y z` cho mesh):

| Ứng dụng | Đọc | Nguồn |
|---|---|---|
| MeshLab (VCGlib) | normal, màu đỉnh, màu mặt, UV `texture_u texture_v`, `s t` hoặc `texcoord` + `texnumber`, `quality`, `tristrips` | [`import_ply.h`](https://github.com/cnr-isti-vclab/vcglib/blob/main/wrap/io_trimesh/import_ply.h) |
| Blender | normal, `red green blue alpha`, UV chỉ `s t`, cạnh, `tristrips` | [`ply_import_data.cc`](https://github.com/blender/blender/blob/main/source/blender/io/ply/importer/ply_import_data.cc) |
| CloudCompare | normal, màu, scalar field, một texture; hay gặp đám mây điểm | [File I/O](https://www.cloudcompare.org/doc/wiki/index.php/FILE_I/O) |

Chưa xác nhận được slicer nào đọc màu từ PLY, nên bộ lọc xuất không nhắc tới in 3D.

## Các hướng đã xét

1. **Tự viết (chọn).** Cùng khuôn với STL và glTF, kiểm được mọi số đếm và chỉ số, không thêm dependency. Phần khó (tên thuộc tính, UV theo mặt, tristrip, đa giác) thư viện không làm hộ.
2. **tinyply hoặc happly.** Bớt mã phân tích header và nhị phân, nhưng thêm dependency và vẫn phải viết phần còn lại.
3. **miniply.** Chỉ đọc, nên exporter vẫn phải tự viết.

## Tổ chức mã

| Tệp | Nội dung |
|---|---|
| `Domain/Model/Formats/Ply/PlyDocument.hpp` | dữ liệu thô: header, các element với cột giá trị và list |
| `Domain/Model/Formats/Ply/PlyError.hpp` | lỗi nội bộ, như `StlError` |
| `Domain/Model/Formats/Ply/PlyReader.{hpp,cpp}` | byte → `PlyDocument`; không biết gì về engine |
| `Domain/Model/Formats/Ply/PlyWriter.{hpp,cpp}` | `PlyDocument` → byte binary |
| `Domain/Model/Formats/Ply/PlySceneImporter.{hpp,cpp}` | `ISceneImporter`; hiểu tên thuộc tính, chia đa giác |
| `Domain/Model/Formats/Ply/PlySceneExporter.{hpp,cpp}` | `ISceneExporter` |
| `Domain/Model/Formats/MeshFlattener.{hpp,cpp}` | tách từ `StlSceneExporter.cpp`: node đang hiện, ma trận thế giới, skin, đảo mặt khi lật hình |
| `Domain/Model/Formats/MeshExportOptions.hpp` | đơn vị và trục lên, đổi tên từ `StlExportOptions` |

Sửa:

- `SceneImporterFactory`: `SceneImporterSpec::Ply` cho `.ply`; importer nhận `BaseResourceManager` để tạo texture, như các importer khác. File bị từ chối không thử lại bằng Assimp.
- `SceneExporterFactory`: `SceneExporterSpec::Ply`.
- `StlSceneExporter`: dùng `MeshFlattener`.
- `Editor/Scene/ModelExport`: `AddExtension` giữ đuôi `.ply`.
- `WxEditorWindow`: `ExportWildcard` thêm `PLY, m, Y up (*.ply)` và `PLY, mm, Z up (*.ply)`.
- `CMakeLists.txt`, `msvc/generate.py`: thêm thư mục mới.

`PlySceneExporter::HoldsScene` trả `false`, nên mesh skin được đặt theo khớp (`SkinExport::Pose`) và xuất PLY không được tính là đã lưu cảnh.

## Đọc

### Header

- Dòng đầu là `ply`; dòng `format` là `ascii`, `binary_little_endian` hoặc `binary_big_endian`, phiên bản `1.0`.
- Dòng kết thúc bằng LF, CRLF hoặc CR. Kiểu xuống dòng của dòng `ply` quyết định dữ liệu nhị phân bắt đầu ở đâu sau `end_header`.
- Kiểu số nhận cả hai bộ tên: `char`/`int8`, `uchar`/`uint8`, `short`/`int16`, `ushort`/`uint16`, `int`/`int32`, `uint`/`uint32`, `float`/`float32`, `double`/`float64`.
- `comment`, `obj_info`: bỏ qua, trừ hai comment nêu dưới. Dòng lạ khác: bỏ, cảnh báo.

### Dữ liệu

- ASCII: mỗi phần tử một dòng, dòng trống được bỏ qua, giá trị thừa cuối dòng bị bỏ (cảnh báo). Số đọc như STL: `std::from_chars`, không phụ thuộc locale, nhận dấu `+` và dấu phẩy thập phân.
- Element và thuộc tính lạ được đọc qua để giữ đúng vị trí, rồi bỏ, có cảnh báo (`edge`, `material`, `quality`, `flags`).

Từ chối file khi:

- Header hỏng, thiếu `end_header`, kiểu không biết, element có phần tử mà không có thuộc tính.
- Không có element `vertex` với `x`, `y`, `z`, hoặc không có đỉnh nào.
- Dữ liệu hết trước khi đủ số phần tử; dòng ASCII thiếu giá trị.
- Số đếm của list âm; chỉ số đỉnh ngoài khoảng; element `face` hoặc `tristrips` không có list chỉ số đỉnh.
- Hơn `UINT32_MAX` đỉnh hoặc chỉ số.

Số phần tử và số đếm list được so với phần còn lại của file trước khi cấp phát bộ nhớ.

### Thành `ImportedScene`

- Một node, một mesh, vật liệu Phong mặc định. Đỉnh dùng chung được giữ.
- Tên thuộc tính:

| Ý nghĩa | Tên nhận |
|---|---|
| vị trí | `x y z` |
| normal | `nx ny nz` |
| màu | `red green blue alpha`, `diffuse_red diffuse_green diffuse_blue diffuse_alpha`, `r g b` |
| UV theo đỉnh | `s t`, `u v`, `tx ty`, `texture_u texture_v` |
| mặt | `vertex_indices`, `vertex_index` |
| màu theo mặt | `red green blue alpha` của `face` |
| UV theo mặt | list `texcoord`, 2 số cho mỗi đỉnh |

- Màu: kiểu nguyên chia cho giá trị lớn nhất của kiểu (`uchar` 255, `ushort` 65535), số âm thành 0; kiểu thực giữ nguyên và kẹp vào 0..1. Màu là màu đã mã hóa gamma, dùng thẳng cho Phong. `alpha` không tự bật blending.
- Màu theo mặt được dùng khi đỉnh không có màu: đỉnh mang màu khác nhau ở các mặt được tách. Đỉnh đã có màu thì màu đỉnh thắng, màu mặt bị bỏ, có cảnh báo. Đa giác được chia thì mọi tam giác của nó giữ màu đó.
- UV có gốc dưới-trái, như Assimp đang đưa ra. `texcoord` theo mặt thắng UV theo đỉnh; đỉnh mang UV khác nhau ở các mặt được tách. List sai độ dài: bỏ UV của mặt đó, cảnh báo.
- Đa giác hơn 3 đỉnh được chia bằng ear clipping trên mặt phẳng của nó, nên đa giác lõm đúng hình; đa giác tự cắt hoặc suy biến chia hình quạt. Đa giác lõm hơn 10000 đỉnh cũng chia quạt, có cảnh báo, vì ear clipping tốn thời gian theo bình phương số đỉnh. Mặt dưới 3 đỉnh bị bỏ, có cảnh báo.
- Element `tristrips`: chỉ số `-1` bắt đầu dải mới; chiều đảo xen kẽ; tam giác suy biến bị bỏ.
- Normal lấy từ file, chuẩn hóa lại; normal bằng 0 hoặc không hữu hạn được tính từ các mặt của đỉnh. File không có normal: mỗi tam giác đỉnh riêng, normal phẳng.
- Đỉnh có tọa độ NaN hoặc vô cực: bỏ các mặt dùng nó, cảnh báo. Không còn mặt nào thì từ chối.
- File không có mặt nào (đám mây điểm, Gaussian splat): mở được, một node không có mesh, cảnh báo.
- Có UV thì tạo tangent bằng `MeshTangentGenerator`.
- `comment TextureFile <tên>`: thành texture màu nền, tìm bằng `TexturePathResolver::Resolve`, không gian màu `Linear`. Không tìm được: cảnh báo. Có nhiều dòng: dùng dòng đầu, cảnh báo.
- Comment `InputProcessor binary PLY unit=<m|mm> up=<Y|Z>`: đổi về mét, trục Y lên. File của chương trình khác không bị đổi.

## Ghi

Mọi mesh đang hiện được gộp thành một, theo tọa độ cảnh, như STL. Đỉnh dùng chung trong một mesh được giữ.

- Thuộc tính đỉnh: `float x y z`; `float nx ny nz`; `float s t`; `uchar red green blue alpha`. Mặt: `property list uchar uint vertex_indices`, luôn 3 đỉnh.
- Normal biến đổi bằng ma trận nghịch đảo chuyển vị rồi chuẩn hóa; ma trận suy biến cho `(0, 0, 0)`. Chỉ ghi `nx ny nz` khi mọi mesh được ghi đều có normal.
- `s t` được ghi khi có mesh có UV; mesh không có thì `0 0`.
- Màu được ghi khi có mesh có vertex color hoặc màu nền khác trắng: màu nền nhân màu đỉnh, `uchar`, đã mã hóa gamma (màu của vật liệu PBR là tuyến tính nên được mã hóa trước).
- Định thức âm thì đảo thứ tự đỉnh.
- Đơn vị và trục như STL; comment `InputProcessor binary PLY unit=… up=…`.
- Ghi qua `PendingFiles`.

Thất bại (file cũ còn nguyên): không có mesh nào đang hiện; đỉnh sau biến đổi không hữu hạn; chỉ số ngoài khoảng; hơn `UINT32_MAX` đỉnh; không ghi được file.

Cảnh báo, mỗi loại một lần: mesh và node bị ẩn; vật liệu có nhiều hơn màu nền (texture, specular, metallic, emissive, trong suốt, hai mặt); đèn; camera; animation; skin (ghi ở tư thế hiện tại); thiếu normal; cây node và tên node.

## Test

Test mới ở `tests/engine_logic/PlyImportTests.cpp` và `PlyExportTests.cpp`, file mẫu dựng trong bộ nhớ (`PlyTestFiles.hpp`).

### `PlyImport*`

- Một mesh ở ba kiểu mã hóa cho cùng kết quả.
- Mọi tên kiểu của hai bộ; LF, CRLF, CR; thuộc tính đảo thứ tự; element và thuộc tính lạ ở trước và sau `vertex`.
- Màu `uchar`, `ushort`, `float`, `diffuse_*`, `alpha`; màu theo mặt, có và không có màu đỉnh; bốn kiểu tên UV; `texcoord` theo mặt, đỉnh bị tách.
- Đa giác lồi và lõm; `tristrips` có `-1`; đám mây điểm.
- `TextureFile` có và không tìm thấy ảnh.
- Header của exporter: đổi đơn vị và trục.
- Ngoại biên: file rỗng; không phải PLY; thiếu `end_header`; cụt ở mọi vị trí trong dữ liệu; số đếm khổng lồ; element không có thuộc tính; list đếm âm; chỉ số ngoài khoảng; NaN; thiếu `x`; đường dẫn tiếng Việt.
- `cube_uv.ply`: vị trí, normal, UV giống `AssimpSceneImporter`.

### `PlyExport*`

- Ghi rồi đọc lại: vị trí, normal, UV, màu, thứ tự đỉnh.
- Transform của node cha; scale âm; shear; scale 0.
- Node ẩn; mesh skin; nhiều mesh có và không có UV, màu, normal.
- Màu của Phong và PBR.
- Cảnh không có mesh; đích là thư mục; tọa độ vô cực: thất bại, file cũ nguyên, không còn file tạm.
- Đủ cảnh báo; đường dẫn tiếng Việt; Assimp đọc lại được.

### Editor

`ModelExport*`: xuất `.ply` rồi mở lại giữ đúng cỡ và hướng. `ModelImport*`: `cube_uv.ply` vẫn 1 node, 1 mesh, 24 đỉnh, 12 tam giác.

### Kiểm bằng mắt

Mở file xuất ra trong MeshLab hoặc Blender: đúng hình, đúng màu, đứng thẳng, UV đúng. Trong Editor: mở lại và so hình.

Muốn thêm file mẫu của Assimp hay three.js thì xin phép tải trước.

## Luật cần cập nhật (commit riêng, sau mã)

- "Model importers": `.ply` do `PlySceneImporter` đọc.
- Luật mới cho PLY: tên thuộc tính, comment đơn vị, chỉ ghi binary; giữ `PlyImport*`, `PlyExport*`, `ModelExport*`, `ModelImport*` đạt.
- Luật "STL" và "Exporters": phần gộp mesh nằm ở `MeshFlattener`.
