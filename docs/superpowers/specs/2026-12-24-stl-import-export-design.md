# STL importer và exporter của engine

Ngày: 2026-12-24. Trạng thái: đã duyệt, kèm yêu cầu file xuất ra phải dùng đúng được trong thực tế.

## Mục đích

Assimp đang phải lo quá nhiều định dạng. Engine sẽ tự đọc và ghi các định dạng phổ biến, Assimp chỉ còn là fallback. Lộ trình: STL, PLY, OBJ, rồi FBX (`ufbx` và `ufbx-write`), mỗi định dạng một đợt riêng. Spec này chỉ cho STL. Đợt này cũng dựng phần dùng chung cho các exporter sau.

## Phạm vi

Làm:

- Đọc STL ASCII và binary bằng mã của engine; `.stl` không còn qua Assimp.
- Ghi STL binary từ cảnh hoặc từ node đang chọn trong Editor, cho in 3D (mm, trục Z lên) hoặc theo engine (m, trục Y lên).
- Đọc màu theo hai quy ước phổ biến (VisCAM/SolidView, Materialise Magics).

Không làm:

- Ghi STL ASCII, ghi màu vào STL.
- Chọn đơn vị hoặc trục khi mở file của chương trình khác. STL không ghi đơn vị; như hiện nay, 1 đơn vị là 1 m và trục được giữ nguyên.
- Gộp đỉnh, sửa mesh hở, kiểm tra mesh kín. File xuất ra đúng định dạng, nhưng mesh có in được hay không (kín, manifold) phụ thuộc mô hình.

Không được xảy ra:

- File STL đang mở được nay không mở được, trừ file hỏng nêu ở mục "Đọc".
- Ghi lỗi làm mất file cũ.
- Một thứ trong cảnh bị bỏ khi ghi mà không có cảnh báo.

## Khảo sát

| Nguồn | License | Ghi chú |
|---|---|---|
| [Assimp `STLLoader`](https://github.com/assimp/assimp/blob/v6.0.6/code/AssetLib/STL/STLLoader.cpp) | BSD-3 | Đường đang dùng. Chỉ nhận binary đúng cỡ `84 + 50n`. Có đọc màu |
| [microstl](https://github.com/cry-inc/microstl) | MIT | Header-only, đọc và ghi, commit cuối 02/2023, 22 star |
| [stl_reader](https://github.com/sreiter/stl_reader) | BSD-2 | Một header, commit cuối 04/2026, 140 star |

Trong repo, `src/FormatChecker.cpp` (mã cũ, không được build) đã gặp lỗi file binary có header bắt đầu bằng `solid`.

Tài liệu:

- [Library of Congress: STL binary](https://www.loc.gov/preservation/digital/formats/fdd/fdd000505.shtml), [STL ASCII](https://www.loc.gov/preservation/digital/formats/fdd/fdd000506.shtml)
- [The StL Format (fabbers.com)](https://www.fabbers.com/tech/STL_Format)
- [Wikipedia: STL (file format)](https://en.wikipedia.org/wiki/STL_(file_format)), mục về màu và facet normal
- *Real-Time Rendering* ấn bản 4, chương 16 (Polygonal Techniques)

Một điểm Assimp 6.0.6 khác tài liệu: với file Materialise, bit 15 của thuộc tính tam giác bằng 0 nghĩa là tam giác có màu riêng, còn Assimp lại lấy màu riêng khi bit này bằng 1. Bộ đọc mới theo tài liệu.

## Các hướng đã xét

1. **Tự viết (chọn).** STL đơn giản; mã theo cùng khuôn với bộ đọc glTF, kiểm được mọi cỡ và chỉ số, cảnh báo theo cách của dự án.
2. **microstl.** Bớt mã phân tích, nhưng thêm dependency ít được cập nhật, và vẫn phải viết phần màu, cảnh báo, chuyển sang `ImportedScene`.
3. **stl_reader.** Chỉ đọc, nên exporter vẫn phải tự viết.

## Tổ chức mã

| Tệp | Nội dung |
|---|---|
| `Domain/Model/Formats/Stl/StlDocument.hpp` | dữ liệu thô của file: các solid, tam giác, màu header |
| `Domain/Model/Formats/Stl/StlError.hpp` | lỗi nội bộ, như `GltfError` |
| `Domain/Model/Formats/Stl/StlReader.{hpp,cpp}` | byte → `StlDocument`; không biết gì về engine |
| `Domain/Model/Formats/Stl/StlWriter.{hpp,cpp}` | `StlDocument` → byte binary |
| `Domain/Model/Formats/Stl/StlSceneImporter.{hpp,cpp}` | `ISceneImporter` |
| `Domain/Model/Formats/Stl/StlSceneExporter.{hpp,cpp}` | `ISceneExporter` |
| `Domain/Model/Formats/PendingFiles.{hpp,cpp}` | tách từ `GltfSceneExporter.cpp`: ghi file tạm rồi mới thay file cũ; ném `FileError` |
| `Domain/Model/Exporters/SceneExporterFactory.{hpp,cpp}` | chọn exporter theo đuôi file |

Sửa:

- `SceneImporterFactory`: thêm `SceneImporterSpec::Stl` cho `.stl`. File STL bị bộ đọc từ chối thì không thử lại bằng Assimp, như glTF.
- `GltfSceneExporter.cpp`: dùng `PendingFiles` chung.
- `Editor/Scene/ModelExport`: lấy exporter từ factory; `AddExtension` giữ nguyên đường dẫn có đuôi `.gltf`, `.glb`, `.stl`.
- `WxEditorWindow`: `ExportWildcard` thêm hai mục `STL for 3D printing, mm, Z up (*.stl)` và `STL, m, Y up (*.stl)`; đuôi và tùy chọn theo bộ lọc đang chọn.
- `Utf8Path.hpp`: thêm `NameToUtf8` cho tên solid: UTF-8 hợp lệ thì giữ nguyên, không thì đọc theo Latin-1.
- `ISceneExporter`: thêm `FindDropped(scene)` để exporter báo những thứ định dạng của nó không giữ được.
- `CMakeLists.txt`, `msvc/generate.py`: thêm thư mục mới.

## Đọc

### Nhận dạng ASCII hay binary

Gọi `n` là số 4 byte ở offset 80. Xét theo thứ tự:

1. Cỡ file đúng `84 + 50n`: binary.
2. Bắt đầu bằng `solid` (bỏ khoảng trắng đầu) và có một dòng sau đó mở đầu bằng `facet` hoặc `endsolid`: ASCII.
3. Cỡ file lớn hơn `84 + 50n` và `n > 0`: binary, cảnh báo có byte thừa. Assimp hiện từ chối file này.
4. Còn lại: từ chối.

### ASCII

- Từ khóa không phân biệt hoa thường; chấp nhận CRLF, tab, ký hiệu mũ, dấu `+`.
- Số đọc bằng `std::from_chars`, không phụ thuộc locale. Số ngoài khoảng của `float` thành 0 hoặc vô cực; dấu phẩy thập phân được nhận.
- Xuống dòng bằng CR cũng được. Dòng lạ giữa các facet (color, chú thích) bị bỏ, có cảnh báo. Thiếu `endsolid` trước `solid` kế tiếp: cảnh báo, vẫn đọc.
- Tên solid là phần còn lại của dòng `solid`. File được có nhiều solid.
- Thiếu `endsolid` ở cuối file: cảnh báo, vẫn đọc.
- Facet không đủ đúng 3 đỉnh, hoặc hết file giữa một facet: từ chối.

### Chung

- File không có tam giác nào: từ chối.
- Tam giác có tọa độ NaN hoặc vô cực: bỏ, cảnh báo. Bỏ hết thì từ chối.
- `n` được so với cỡ file trước khi cấp phát bộ nhớ. Hơn `UINT32_MAX / 3` tam giác thì từ chối.

### Thành `ImportedScene`

- Mỗi tam giác 3 đỉnh riêng, không gộp: giữ cạnh sắc, số đỉnh như hiện nay.
- Normal lấy từ file khi hữu hạn và khác 0 (chuẩn hóa lại), nếu không thì tính từ thứ tự đỉnh. Tam giác suy biến mà không có normal nhận `(0, 0, 1)`.
- Header bắt đầu bằng `InputProcessor binary STL` và ghi `unit=mm` hoặc `up=Z`: đổi về mét, trục Y lên. Đây là file khai báo đơn vị của nó, nên xuất rồi mở lại giữ đúng cỡ và hướng. File của chương trình khác không bị đổi.
- Không có UV nên không có tangent.
- Một solid: **một node** chứa mesh. Nhiều solid: node gốc và một node con cho mỗi solid, tên theo solid (rỗng thì `solid N`). Solid rỗng bị bỏ, có cảnh báo.
- Cần nhiều entity hơn `maxEntities`: gộp mọi tam giác vào một mesh, đặt `Flattened`, cảnh báo.
- Vật liệu là Phong mặc định, giống kết quả hiện nay.

### Màu

- Header có `COLOR=` (Materialise): 4 byte sau nó là màu chung, thành `BaseColor` (alpha bỏ qua). Tam giác có bit 15 bằng 0 có màu riêng: đỏ ở bit 0–4, lục 5–9, lam 10–14.
- Không có `COLOR=` (VisCAM/SolidView): tam giác có bit 15 bằng 1 có màu riêng: lam ở bit 0–4, lục 5–9, đỏ 10–14.
- Có ít nhất một tam giác mang màu riêng thì mesh có vertex color; tam giác không có màu riêng nhận màu chung (Materialise) hoặc trắng (VisCAM). `BaseColor` khi đó là trắng.
- `MATERIAL=` của Materialise không được đọc, có cảnh báo.

## Ghi

STL chỉ có một đám tam giác, nên exporter gộp mọi mesh đang hiện. Node bị ẩn thì cả cây con của nó bị bỏ. Đầu vào là `ImportedScene` do `NodeTreeReader` đọc, như exporter glTF.

- Đỉnh được đưa về tọa độ cảnh bằng tích ma trận của node và các node cha. Định thức âm thì đảo thứ tự đỉnh.
- Mesh có skin được ghi ở tư thế của các khớp hiện tại: đỉnh bằng tổng có trọng số của `world(khớp) × inverseBind × đỉnh`, như thứ người dùng nhìn thấy.
- Facet normal tính từ ba đỉnh sau biến đổi; normal theo đỉnh của mesh không dùng.
- Tùy chọn đơn vị (`m`, `mm`) và trục lên (`Y`, `Z`). Trục Z lên: `(x, y, z)` thành `(x, −z, y)`, một phép quay nên không đổi thứ tự đỉnh. Nhân 1000 cho mm bằng `double` rồi mới đổi về `float`.
- File binary little-endian, header `InputProcessor binary STL unit=<m|mm> up=<Y|Z>` (không bắt đầu bằng `solid`, không chứa `COLOR=`), thuộc tính tam giác bằng 0.
- Ghi qua `PendingFiles`.

Thất bại (file cũ còn nguyên):

- Không có mesh nào đang hiện.
- Một đỉnh sau biến đổi không hữu hạn (nêu tên node).
- Hơn `UINT32_MAX` tam giác, hoặc không ghi được file.

Cảnh báo, mỗi loại một lần: mesh và node bị ẩn; vật liệu khác mặc định hoặc có texture; vertex color; đèn; camera; animation; skin (ghi ở tư thế hiện tại); toạ độ texture; normal mượt; cây node và tên node.

Xuất STL không được tính là đã lưu cảnh.

## Test

Theo quy tắc của repo: test mới ở `tests/engine_logic/StlImportTests.cpp` và `StlExportTests.cpp`, file mẫu tạo trong bộ nhớ (`StlTestFiles.hpp`).

### `StlImport*`

- Một tam giác, binary và ASCII: vị trí, normal, thứ tự đỉnh.
- Nhiều solid: tên node; solid rỗng; vượt `maxEntities`.
- Nhận dạng: binary có header `solid`; binary thừa byte; binary thiếu byte; file rỗng; 83 byte; `n = 0`; `n = 0xFFFFFFFF`.
- ASCII: chữ hoa, CRLF, tab, `1.5e-3`, `+1.0`; tên có khoảng trắng; tên Latin-1; thiếu `endsolid`; facet 2 và 4 đỉnh; hết file giữa facet; `solid` không có facet.
- Số: NaN, vô cực, normal bằng 0, tam giác suy biến.
- Màu: VisCAM; Materialise có và không có màu riêng; đúng thứ tự kênh và nghĩa của bit 15.
- Đường dẫn có chữ tiếng Việt.
- `Spider_binary.stl` cho cùng vị trí và normal như `AssimpSceneImporter`.

### `StlExport*`

- Ghi rồi đọc lại: vị trí, thứ tự đỉnh.
- Transform của node cha; scale âm; scale không đều dưới phép quay (shear).
- Node ẩn; mesh skin ở tư thế đã xoay khớp.
- Cảnh không có mesh; đích là thư mục; tọa độ vô cực: thất bại, không còn file tạm, file cũ nguyên.
- Đủ cảnh báo cho vật liệu, texture, màu, đèn, camera, animation.
- Cỡ file đúng `84 + 50n`; đường dẫn có chữ tiếng Việt.
- mm và Z lên: tọa độ, hướng normal, thứ tự đỉnh; đọc lại bằng bộ đọc của engine thì về đúng cỡ và hướng.
- **Kiểm độc lập:** file xuất ra được đọc bằng Assimp, cho cùng tam giác và normal. Đọc lại bằng chính bộ đọc của mình không bắt được lỗi mà cả hai cùng mắc.

### Editor và test cũ

- `test_editor`: `AddExtension` với `.stl`; ghi STL từ `ModelExport` rồi mở lại bằng `ModelImport`.
- Bảng mẫu của `ModelImportTests.cpp` đang ghi `Spider_binary.stl` có 2 node; thiết kế mới là 1. Làm theo quy tắc `_temp_` của `CLAUDE.md`.
- `SceneImportMaterialTests.cpp` còn dùng `Spider_binary.stl`: phải vẫn đạt.
- `Gltf*` vẫn đạt sau khi tách `PendingFiles`.

### Kiểm bằng mắt

Trong Editor: mở `Spider_binary.stl`; xuất một cảnh có nhiều mesh ra STL; mở lại và so hình. Mở file xuất cho in 3D trong một phần mềm in (PrusaSlicer hoặc Cura): đúng kích thước mm, đứng thẳng, không báo normal ngược.

## Luật cần cập nhật (commit riêng, sau mã)

- "Model importers": `.stl` do `StlSceneImporter` đọc, không qua Assimp.
- Mục Editor: File > Export ghi được glTF và STL, qua `SceneExporterFactory`.
- Thêm luật cho STL: các test `StlImport*`, `StlExport*` phải đạt khi đổi bộ đọc hoặc ghi.
- `docs/02-KIEN-TRUC-MA-NGUON.md` và `README.md` cập nhật cùng commit mã.

## Các quyết định đã chốt

1. File một solid thành 1 node, thay vì 2 node như Assimp hiện nay.
2. Chỉ ghi STL binary.
3. Ghi được cả hai: cho in 3D (mm, Z lên) và theo engine (m, Y lên). Header ghi lựa chọn để mở lại đúng.
4. Vertex color không được ghi.
