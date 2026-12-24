# Rà soát logic nghiệp vụ

Ngày 2026-12-23, ở commit `d7a66dc`. Phạm vi: đọc hết mã của `Core/`, `Domain/`, `Editor/` và `main.cpp`; không gồm `tests/`, `examples/` và thư viện ngoài. Đợt này chỉ ghi lại phát hiện. Sau đó hai mươi lăm lỗi đã được sửa, mỗi lỗi kèm test: năm lỗi ở mục "Sửa trước", rồi N2, N3, N4, rồi L7 và L8, rồi L6, L14, T6, T2, T3, T4 và N8, rồi T5, rồi L4, rồi N7, rồi L9, rồi L11, rồi L10, rồi N6, rồi T8, rồi T7, rồi N9; phần mô tả bên dưới, số dòng và số liệu vẫn là của commit trên.

- **T**: trái lý thuyết đồ họa hoặc animation.
- **N**: trái với cách đa số người dùng làm, hoặc với các phần mềm quen thuộc như Unity và Blender.
- **L**: dễ gây lỗi.

Cột "Kiểm" cho biết mức chắc chắn:

- **Chạy**: đã chạy chương trình thử trên chính mã này và thấy hiện tượng. Phần vẽ hình chạy trên GPU AMD Radeon; phần Editor chạy cửa sổ thật, với thông điệp phím và chuột của Windows.
- **Đọc**: suy ra từ mã, chưa chạy.

Mức **Cao** là làm mất dữ liệu, ghi sai dữ liệu, hoặc cho kết quả sai ngay ở thao tác thường gặp.

## Sửa trước (đã sửa)

1. **L1**: số gõ cho node này ghi vào node khác.
2. **L2**: kéo một key qua key khác thì mất key kia.
3. **N1**: bấm Del hai lần thì xóa cả node cha và mọi node con của nó.
4. **T1**: OBJ, FBX, DAE mất màu specular và độ bóng mà không báo.
5. **L3**: mở model đơn vị milimét thì không thấy gì.

Lúc rà soát Editor chưa có undo, nên L1, L2, N1 và N3 đều không lấy lại được dữ liệu. Đợt sau đã sửa N2, N3 và N4; T2, mục Cao còn lại, cũng đã sửa. Giờ Editor đã có Undo và Redo ([tài liệu 02](docs/02-KIEN-TRUC-MA-NGUON.md#undo-và-redo)).

## Bảng tổng hợp

| Mã | Mức | Hiện tượng | Kiểm |
|---|---|---|---|
| L1 | Cao | (đã sửa) Gõ số trong Inspector rồi bấm sang node khác: số ghi vào node mới | Chạy |
| L2 | Cao | (đã sửa) Kéo key trên timeline qua key khác: key kia mất | Chạy |
| L3 | Cao | (đã sửa) Model lớn, thường là file milimét, không hiện sau khi mở | Chạy |
| L4 | Vừa | (đã sửa) Cú nhấn thứ hai khi bấm nhanh bị mất | Chạy |
| L5 | Vừa | `CheckIsSinglePressed` trong `OnFixedUpdate` bị sót hoặc bị đếm đôi | Chạy |
| L6 | Vừa | (đã sửa) Tỉ lệ bằng 0 sinh NaN và làm hỏng vị trí của node con | Chạy |
| L7 | Vừa | (đã sửa) `Actor` của vật đã hủy trỏ sang vật mới | Chạy |
| L8 | Vừa | (đã sửa) Đổi tên hoặc đổi cha của node làm track animation ngừng chạy | Chạy |
| L9 | Vừa | (đã sửa) Add Track cho chọn thuộc tính Phong trên vật liệu PBR | Chạy |
| L10 | Vừa | (đã sửa) `MeshConfigComponent` mặc định làm mesh vẽ đè lên mọi thứ | Chạy |
| L11 | Vừa | (đã sửa) Sau khi mất focus, độ dời chuột nhảy vọt | Chạy |
| L12 | Vừa | Sửa ảnh trên đĩa rồi nạp lại vẫn thấy ảnh cũ; texture không được giải phóng | Chạy một phần |
| L13 | Thấp | Giới hạn component ghi là 4096, thực tế là 10 048 | Chạy |
| L14 | Thấp | (đã sửa) Mesh lật gương bị cắt nhầm mặt khi không có `MeshConfigComponent` | Chạy |
| L15 | Thấp | `SetTimeScale` không có tác dụng | Chạy |
| L16 | Thấp | API render lạ bị thay âm thầm bằng OpenGL | Đọc |
| L17 | Thấp | `EventDispatcher` không gỡ được listener | Đọc |
| L18 | Thấp | Tốc độ âm làm clip đứng yên | Chạy |
| L19 | Thấp | Hai transition cùng cặp state vẽ chồng nhau, chỉ chọn được cái đầu | Đọc |
| T1 | Cao | (đã sửa) Bỏ qua `Ks`, `Ns`, `Ke` của OBJ, FBX, DAE | Chạy |
| T2 | Cao | (đã sửa) Skybox co thành ô nhỏ với camera trực giao | Chạy |
| T3 | Vừa | (đã sửa) Vệt sáng sai chỗ với camera trực giao | Chạy |
| T4 | Vừa | (đã sửa) Key góc Euler làm vật lộn nhào thay vì xoay một trục | Chạy |
| T5 | Vừa | (đã sửa) Bóng của đèn Directional biến mất khi camera lùi xa | Chạy |
| T6 | Vừa | (đã sửa) Hướng của đèn và camera sai khi node cha có tỉ lệ âm hoặc không đều | Chạy |
| T7 | Vừa | (đã sửa) `CrossFade` giữa lúc đang chuyển làm tư thế nhảy | Chạy |
| T8 | Vừa | (đã sửa) Đổi cha của node không có transform làm node con dịch chỗ | Chạy |
| T9 | Thấp | Exit Time bằng 0 trên clip lặp phải chờ hết một vòng | Chạy |
| T10 | Thấp | Animate FOV biến camera trực giao thành phối cảnh | Chạy |
| T11 | Thấp | Bóng của đèn Spot bị cắt khi nửa góc nón trên 85° | Đọc |
| T12 | Thấp | Đèn vượt giới hạn bị bỏ theo thứ tự lưu, không theo ảnh hưởng | Đọc |
| N1 | Cao | (đã sửa) Bấm Del liên tiếp xóa lên tới node cha | Chạy |
| N2 | Cao | (đã sửa) Vật mới thành con của vật đang chọn và bị kéo giãn | Chạy |
| N3 | Cao | (đã sửa) Preview, Play hoặc bấm vào key ghi đè cảnh; Stop không trả lại | Chạy |
| N4 | Cao | (đã sửa) Đóng cửa sổ bỏ cả cảnh mà không hỏi | Chạy |
| N5 | Vừa | Kéo Opacity không có tác dụng | Chạy |
| N6 | Vừa | (đã sửa) Tắt ngọn đèn duy nhất thì cảnh sáng lên | Chạy |
| N7 | Vừa | (đã sửa) Camera ở trong phòng thì không chọn được đồ vật bên trong | Chạy |
| N8 | Vừa | (đã sửa) Gõ góc Y = 120, chọn lại node thì thấy 180, 60, 180 | Chạy |
| N9 | Vừa | (đã sửa) Nhánh đã thu gọn trong Hierarchy tự bung ra | Chạy |
| N10 | Vừa | Không xem được qua node Camera | Đọc |
| N11 | Thấp | New Scene giữ ánh sáng và phơi sáng của cảnh cũ | Chạy |
| N12 | Thấp | Shift phải được báo là Shift trái | Chạy |
| N13 | Thấp | File CAD trục Z hướng lên bị nằm nghiêng | Đọc |
| N14 | Thấp | Các điểm nhỏ khác trong Editor | Đọc |
| N15 | Thấp | Kéo chuột xoay camera của `DomainDemo` ngược chiều với Editor | Đọc |

Tổng: 46 mục, gồm 9 Cao, 21 Vừa, 16 Thấp. Đã sửa cả 9 mục Cao, 17 mục Vừa và 1 mục Thấp; còn 19 mục: 4 Vừa, 15 Thấp.

## L. Dễ gây lỗi

### L1. Số gõ cho node này ghi vào node khác (Cao)

- **Đã thử:** chọn A (x = 1), gõ `50` vào ô Position X, không bấm Enter, rồi bấm vào B (x = 2) trong Hierarchy. Kết quả: A.x = 1, **B.x = 50**.
- **Nguyên nhân** (đọc mã, chưa theo dõi bằng debugger)**:** khi dựng lại lưới, `PropertyGridRebuilder::CloseEditors` gọi `ClearSelection(false)`, lệnh này ghi nhận ô đang gõ dở. Lúc đó node đang chọn đã là B, mà `OnPropertyChanged` ghi vào node đang chọn chứ không phải node đã đổ dữ liệu vào lưới.
- **Dẫn chứng:** `Editor/Panels/PropertyGridRebuilder.cpp:54`, `Editor/Panels/InspectorPanel.cpp:129`.
- **Hướng sửa:** lưới nhớ node của nó và ghi vào đúng node đó, sau khi kiểm bằng `ContainsNode`.
- **Đã sửa:** `InspectorPanel` nhớ node đã điền vào lưới (`mShownNode`) và ghi vào đúng node đó. Node bị xóa thì `NodeRemoving` báo trước, nên số đang gõ cho nó bị bỏ và không cần `ContainsNode`. Sửa xong thì nguyên nhân ở trên được xác nhận: cùng thao tác cho A.x = 50, B.x = 2. Test: `EditorWindowApplication` (`test_wx_integration`).

### L2. Kéo một key qua key khác thì mất key kia (Cao)

- **Đã thử:** ba key ở 0, 0,5 và 1 giây. Dời key đầu tới 0,6 giây theo từng bước 0,01 giây, như khi kéo chuột: còn hai key, key ở 0,5 giây đã mất.
- **Nguyên nhân:** mỗi lần chuột di chuyển, timeline ghi thời gian mới vào track. `SetKeyTime` gọi `AddKey`, và `AddKey` thay key nằm cùng thời điểm (sai số 0,0001 giây). Bước làm tròn 0,01 giây khiến hai key dễ trùng nhau.
- **Dẫn chứng:** `Editor/Panels/TimelineCtrl.cpp:204-205`, `Editor/Panels/AnimationPanel.cpp:229`, `Core/Systems/Animation/AnimationTrack.hpp:33` và `:81-86`.
- **Hướng sửa:** khi đang kéo chỉ đổi hình vẽ, ghi vào track lúc thả chuột; nếu trùng key khác thì hỏi hoặc dừng sát bên.
- **Đã sửa:** `AnimationEditing::MoveKey` không dời key tới thời điểm đã có key khác. Kéo qua thì key đi tiếp ở bước sau; thả đúng chỗ của key khác thì nó dừng ở vị trí ngay trước đó. Unity và Blender thay key cũ trong trường hợp này, nhưng ở đó có undo. Cùng thao tác, bằng chuột thật: còn đủ ba key, ở 0,5, 0,6 và 1 giây. Test: `AnimationEditingMoveKey` (`test_editor`).

### L3. Model lớn không hiện sau khi mở (Cao)

- **Đã thử:** hộp STL 1200 × 60 × 400 mm. Editor hiểu là 1200 × 60 × 400 m và báo mở thành công, nhưng khung nhìn có **0 điểm ảnh** khác nền. Thu nhỏ 0,001 lần rồi focus lại thì có 10 680 điểm ảnh.
- **Nguyên nhân:** file không ghi đơn vị thì 1 đơn vị là 1 m (đã ghi trong tài liệu). Focus đặt camera cách `bán kính × 3`, ở đây là 1899 m, trong khi mặt phẳng xa của camera Editor là 1000 m. Bán kính trên 250 m thì model bị cắt một phần, trên 500 m thì mất hẳn.
- **Dẫn chứng:** `Editor/Camera/EditorCameraScript.cpp:22` và `:40`, `Editor/EditorApplication.cpp:87`.
- **Hướng sửa:** cho mặt phẳng xa theo khoảng cách và bán kính; nhắc khi model lớn bất thường, kèm lựa chọn đơn vị.
- **Đã sửa:** `EditorCameraScript` đặt hai mặt cắt theo khoảng cách và theo bán kính lớn nhất đã căn vào; Focus không còn bị giới hạn 2000 m. Cùng file STL: 14 486 điểm ảnh ngay sau khi mở. **Chưa làm** phần nhắc và chọn đơn vị: hộp đó vẫn được hiểu là dài 1200 m. Test: `EditorWindowApplication`, với vật từ 2 cm tới 20 km.

### L4. Cú nhấn thứ hai khi bấm nhanh bị mất (Vừa)

- **Đã thử:** ở viewport của Editor và cửa sổ của engine, cú nhấn đầu có trạng thái giữ, cú thứ hai của lần bấm đúp thì không. Ví dụ: bấm chuột phải hai lần nhanh rồi giữ thì camera không bay.
- **Nguyên nhân:** Windows gửi cú nhấn thứ hai thành thông điệp bấm đúp (`wxEVT_*_DCLICK`), nhưng mã chỉ gắn `wxEVT_*_DOWN`.
- **Dẫn chứng:** `Editor/Window/WxEditorViewportCanvas.cpp:120`, `Core/Window/Wx/WxWindow.cpp:64-72`. Timeline cũng chỉ gắn `LEFT_DOWN` (`Editor/Panels/TimelineCtrl.cpp:23`, chỉ đọc).
- **Hướng sửa:** gắn thêm `*_DCLICK` vào cùng hàm xử lý.
- **Đã sửa:** hai canvas gắn thêm `*_DCLICK` vào hàm xử lý nhấn chuột, timeline gắn `LEFT_DCLICK`. Test: `InputApplication::CheckDoubleClickPresses`, `EditorSceneApplication::CheckDoubleClickPresses` và `CheckDoubleClickDragsKey` (`test_wx_integration`).

### L5. Phím bấm một lần đọc sai trong `OnFixedUpdate` (Vừa)

- **Đã thử:** 60 lần bấm phím, đếm bằng `CheckIsSinglePressed`:

| FPS | Thấy trong `OnUpdate` | Thấy trong `OnFixedUpdate` |
|---|---|---|
| 144 | 60 | 21 |
| 60 | 60 | 40 đến 58, tùy lần chạy |
| 25 | 60 | 120 |

- **Nguyên nhân:** input được xóa mỗi khung hình (`Core/Application/Application.cpp:126`), còn một khung hình có thể có 0, 1 hoặc nhiều bước cố định 0,02 giây.
- **Hướng sửa:** ghi rõ trong tài liệu rằng phải đọc phím bấm ở `OnUpdate`, hoặc giữ cú bấm tới bước cố định kế tiếp. Unity cũng có giới hạn này và khuyên đọc ở `Update`.

### L6. Tỉ lệ bằng 0 sinh NaN (Vừa)

- **Đã thử:** tỉ lệ (1, 0, 1) cho ma trận normal toàn NaN và vô cực. Đưa một node vào dưới node đó thì vị trí và tỉ lệ của nó thành NaN, và không tự hồi phục khi sửa lại tỉ lệ của node cha. `Rotate` với trục (0, 0, 0) cũng cho NaN.
- **Nguyên nhân:** nghịch đảo ma trận không khả nghịch mà không kiểm. Inspector cho nhập 0.
- **Dẫn chứng:** `Core/Systems/Transform/TransformComponent.cpp:58`, `:101`, `:119`, `:210`; `Editor/Inspectors/TransformInspector.cpp:34`.
- **Hướng sửa:** kiểm định thức trước khi nghịch đảo; từ chối trục 0; giữ tỉ lệ khác 0 ở ô nhập.
- **Kiểm lại ở `181df27`:** lỗi còn nguyên. Thấy thêm: mesh bị ép phẳng (tỉ lệ đúng bằng 0) nhận mọi cú bấm chọn, kể cả bấm vào chỗ trống, vì `ViewportPicker` cũng nghịch đảo ma trận model và tia thành NaN.
- **Đã sửa:** `TransformComponent::HasInverse` so định thức với tích độ dài ba trục (ngưỡng 1e-6, vì node xoay dưới node cha bị ép phẳng cho định thức gần 0 chứ không đúng bằng 0). Không có nghịch đảo thì ma trận normal là chuyển vị của ma trận phụ hợp (*Real-Time Rendering* ấn bản 4, trang 68), còn `SetWorldPosition` và `SetWorldMatrix` không đổi gì, nên đưa một node vào dưới node cha như vậy giữ nguyên giá trị cục bộ của nó. `Rotate` bỏ qua trục 0. Picking thử hộp bao trong không gian thế giới. Ma trận khả nghịch cho cùng kết quả như trước. **Không chặn** số 0 ở ô Scale: tỉ lệ 0 giờ an toàn, và clip animation có thể dùng nó để ẩn vật. Test: `TransformZeroScale` (`test_core`), `ViewportPicker` (`test_editor`).
- **Chưa sửa** (đọc mã, chưa chạy)**:** khi gộp model thành một node, `AssimpSceneImporter` nghịch đảo ma trận của node trong file (`Domain/Model/Importers/AssimpModelImporter/AssimpSceneImporter.cpp:327-328`); Assimp trả toàn NaN cho ma trận suy biến.

### L7. `Actor` của vật đã hủy trỏ sang vật mới (Vừa)

- **Đã thử:** hủy một actor rồi tạo actor khác. Bản sao cũ có `IsValid()` = 1 trở lại và đọc ra vị trí (7, 7, 7) của vật mới.
- **Nguyên nhân:** id được dùng lại mà không có số thế hệ. Hàng đợi chỉ trì hoãn việc này khi có nhiều id rảnh. Chú thích "Other copies of this actor become invalid" vì vậy chỉ đúng tạm thời.
- **Dẫn chứng:** `Core/ECS/EntityManager.cpp:17-20`, `Core/ECS/Actor.hpp:73`.
- **Hướng sửa:** thêm số thế hệ vào `EntityID`.
- **Đã sửa** (`8fb5e00`)**:** `Actor` giữ thêm số thế hệ của entity (`EntityManager::GetGeneration`, đã có sẵn từ lần sửa N3); `EntityID` giữ nguyên. Actor của entity đã hủy thì `IsValid()` sai mãi mãi và không có component nào, dù id đã thuộc về vật mới. `EntityManager::Clear()` cũng không dùng lại số thế hệ cũ. Test: `ActorOfDestroyedEntity` (`test_core`).

### L8. Đổi tên hoặc đổi cha làm track ngừng chạy (Vừa)

- **Đã thử:** track `Arm` chạy đúng; đổi tên node thành `Left arm` thì track không còn tác dụng. Node tên `L/R` không bao giờ được tìm thấy, vì `/` là dấu ngăn cách.
- **Nguyên nhân:** track tìm node theo đường dẫn tên, nên đổi cha cũng làm hỏng đường dẫn (chỉ đọc, chưa chạy). `RenameNode` và `ReparentNode` không cập nhật đường dẫn và không báo. Tài liệu (`docs/04-ANIMATION.md:80`) có nêu việc đổi tên, nhưng Editor không nhắc.
- **Dẫn chứng:** `Editor/EditorApplication.cpp:384-390`, `Editor/Animation/AnimationEditing.cpp:23`. Hai node anh em trùng tên thì chỉ node đầu được animate.
- **Hướng sửa:** cập nhật đường dẫn của track khi đổi tên hoặc đổi cha; cấm `/` và tên trùng ở node đang được animate.
- **Đã sửa** (`65c19b6`)**:** `RenameNode` và `ReparentNode` đi qua `Editor/Animation/TrackTargets`: track đổi đường dẫn theo node của nó. Tên làm mất track (có `/`, hoặc trùng với một node anh em nên track sẽ trỏ nhầm node) thì bị từ chối. Đổi cha ra khỏi cây của animator thì vẫn được, thanh trạng thái báo số track mất node. Test: `TrackTargets*` (`test_editor`), `AnimationClipTrackPath` (`test_animation`).

### L9. Add Track cho chọn thuộc tính của loại vật liệu khác (Vừa)

- **Đã thử:** trên vật liệu PBR, `Material.Diffuse` và `Material.Shininess` (của Phong) đều được báo là dùng được, ghi key được và phát được. Thực tế bộ đọc trả về giá trị rỗng, bộ ghi không làm gì.
- **Nguyên nhân:** `IsAvailableOn` chỉ kiểm có `MeshMaterialComponent`, không kiểm loại dữ liệu.
- **Dẫn chứng:** `Core/Systems/Animation/Property/ComponentProperty.hpp:24`, `Core/Systems/Animation/Property/BuiltInAnimatableProperties.cpp:25-31`, `Editor/Panels/AnimationPanel.cpp:583`.
- **Hướng sửa:** cho thuộc tính vật liệu một điều kiện kiểm loại dữ liệu riêng.
- **Đã sửa:** `ComponentProperty` nhận thêm một điều kiện tùy chọn cho `IsAvailableOn`; thuộc tính `Material.*` kiểm loại dữ liệu vật liệu, nên Add Track không còn liệt kê thuộc tính Phong trên vật liệu PBR và ngược lại. `Get`/`Set` giữ nguyên (đọc 0, không ghi gì), nên track có sẵn chạy như cũ; track đã ghi sai loại trước đây không bị xóa. Test: `AnimatablePropertyOfOtherMaterial` (`test_animation`).

### L10. `MeshConfigComponent` mặc định vẽ đè lên mọi thứ (Vừa)

- **Đã thử:** khối xanh nằm sau khối đỏ. Thêm `MeshConfigComponent` cho khối xanh chỉ để tắt `CastShadows` thì khối xanh hiện đè lên khối đỏ: (231, 0, 0) thành (0, 0, 51).
- **Nguyên nhân:** hàm tạo mặc định tắt kiểm tra độ sâu. Editor không bị, vì nó truyền cấu hình của renderer; mã client thì dễ mắc.
- **Dẫn chứng:** `Core/Systems/Renderer/Components/MeshConfigComponent.hpp`, `Core/Systems/Renderer/RendererPrimitives.hpp:110-115`.
- **Hướng sửa:** bỏ hàm tạo mặc định, hoặc cho nó bật kiểm tra độ sâu và ghi độ sâu.
- **Đã sửa:** `MeshConfigComponent` tạo mặc định thì kiểm tra độ sâu (`Less`) và ghi độ sâu; hàm tạo nhận `RendererConfiguration` không đổi. Đổi theo đó: `NodeTreeReader` không còn cảnh báo khi mesh trong suốt ghi `ReadAndWrite`, vì renderer luôn vẽ nó với độ sâu chỉ đọc; `ComponentRecordersRoundTrip` đổi bước sửa độ sâu sang `ReadOnly`. Test: `LightApplication::CheckDefaultMeshConfigKeepsDepth` (`test_wx_integration`): trước khi sửa điểm ảnh đỏ 0, sau khi sửa 255.

### L11. Độ dời chuột nhảy vọt sau khi mất focus (Vừa)

- **Đã thử:** cửa sổ của engine mất focus rồi chuột dời 3 điểm ảnh: độ dời báo là (203, 100) thay vì (3, 0).
- **Nguyên nhân:** `ResetInput` thay cả đối tượng chuột, nên vị trí cũ thành (0, 0). Lần di chuyển đầu tiên sau khi mở chương trình cũng vậy. Kéo bằng nút chuột không bị, vì khi nhấn nút độ dời được đặt lại; camera đọc độ dời mà không cần giữ nút thì bị.
- **Dẫn chứng:** `Core/Window/Wx/WxWindow.cpp:101-103` và `:305-321`. Cửa sổ của Editor đã xử lý đúng.
- **Hướng sửa:** nhớ "chưa có vị trí" như `WxEditorMouseInput`.
- **Đã sửa:** `WxMouseInput::MoveTo` chỉ cộng độ dời khi đã có vị trí trước đó, và canvas của engine dùng nó cho cả di chuyển lẫn nhấn nút. `ResetInput` tạo đối tượng mới nên vị trí cũ được quên: lần di chuyển đầu sau khi mất focus, và lần đầu sau khi mở chương trình, có độ dời (0, 0). Test: `InputApplication::CheckNoJumpAfterFocusLoss` (`test_wx_integration`).

### L12. Ảnh cũ và texture không được giải phóng (Vừa)

- **Đã thử:** thay nội dung file ảnh trên đĩa rồi nạp lại cùng đường dẫn: vẫn nhận texture cũ, tới khi tắt chương trình.
- **Đọc:** không có hàm nào giải phóng một texture; chúng chỉ bị xóa khi tắt renderer. Mở nhiều model hoặc bấm New Scene nhiều lần thì bộ nhớ GPU chỉ tăng. Ảnh nhúng trong file không được dùng lại, nên mở cùng một `.glb` hai lần là hai bản. Chưa đo dung lượng.
- **Dẫn chứng:** `Core/Systems/Renderer/Opengl/OpenglResourceManager.cpp:110-140`, `:194`, `:210`; `Core/Systems/Renderer/Resource/BaseResourceManager.hpp`.
- **Hướng sửa:** thêm thời điểm sửa file vào khóa của cache; đếm người dùng của texture và giải phóng khi New Scene.

### L13. Giới hạn component ghi sai (Thấp)

- **Đã thử:** tạo được 10 048 component mỗi loại rồi `AddComponent` mới trả về null.
- **Hệ quả:** Editor gộp model thành một node khi vượt khoảng 4032 entity, dù ECS còn chỗ. Quá 10 048 thì `NodePresets` và `ModelNodeBuilder` dùng con trỏ null (chỉ đọc).
- **Nguyên nhân:** hằng số tính theo 256 byte cho mỗi khối, trong khi mỗi khối chỉ tốn khoảng 100 byte.
- **Dẫn chứng:** `Core/ECS/ComponentContainer.hpp:14-17` và `:223-224`, `Editor/EditorApplication.cpp:33`, `Editor/Scene/NodePresets.cpp:67`. `docs/02-KIEN-TRUC-MA-NGUON.md:252` và `:887` ghi 4096, còn `BAN-GIAO-IMPORTER-EXPORTER.md:75` ghi 10 048.

### L14. Mesh lật gương bị cắt nhầm mặt (Thấp)

- **Đã thử:** renderer bật cắt mặt sau, tỉ lệ x = -1. Không có `MeshConfigComponent` thì thấy mặt trong của khối, (51, 0, 0); có thì đúng, (231, 0, 0).
- **Dẫn chứng:** việc đảo chiều chỉ nằm trong nhánh có config, `Core/Systems/Renderer/RendererSystem.cpp:150-163`. Editor và `DomainDemo` không bật cắt mặt ở cấu hình chung nên không bị.
- **Kiểm lại ở `fdb8b30`:** lỗi còn nguyên. Một mặt phẳng lật gương, renderer bật cắt mặt sau: điểm ảnh đỏ 0 thay vì 255.
- **Đã sửa:** `RendererSystem::DrawMesh` lấy trạng thái cắt mặt từ `MeshConfigComponent`, không có thì từ cấu hình renderer, rồi mới đảo chiều khi định thức âm (*Real-Time Rendering* ấn bản 4, trang 63). Shader không cần sửa: nó đã suy mặt nhìn thấy từ đạo hàm. Test: `LightApplication::CheckMirroredCulling` (`test_wx_integration`).

### L15 đến L19 (Thấp)

- **L15:** `SetTimeScale(0)` vẫn chạy đủ 5 bước cố định trong 0,1 giây. Không chỗ nào đọc giá trị này (`Core/Time/Time.hpp:18`, `:22`).
- **L16:** `CORE_ASSERT("Can't find the renderer API match")` kiểm một chuỗi, luôn đúng, nên API lạ âm thầm thành OpenGL (`Core/Application/Application.cpp:206`). `Core/Logger/LoggerFactory.cpp:11` cũng vậy.
- **L17:** `EventDispatcher` chỉ có `AddEventListener` (`Core/Event/EventDispatcher.hpp:21`). Đối tượng đăng ký mà bị hủy trước thì callback trỏ vào vùng nhớ đã giải phóng. Hiện chưa chỗ nào trong repo dùng kiểu này.
- **L18:** `AnimatorState::Speed` âm: sau 0,6 giây, thời gian là -0,6 và clip đứng ở khung đầu. Editor chặn số âm, mã client thì không.
- **L19:** vị trí mũi tên chỉ tính từ hai state, nên hai transition A sang B nằm đúng một chỗ. Bấm chuột luôn chọn cái đầu (`Editor/Panels/AnimatorGraphCtrl.cpp:125-160`), và không có danh sách nào khác để chọn cái sau. Điều kiện "hoặc" thường được làm bằng hai transition như vậy, nên cái thứ hai không sửa hay xóa được nữa sau khi bỏ chọn, trừ khi xóa cái đầu.

## T. Trái lý thuyết

### T1. Bỏ qua specular, độ bóng và màu phát sáng của OBJ, FBX, DAE (Cao)

- **Đã thử:** file MTL có vật liệu mờ (`Ks 0 0 0`, `Ns 200`, `Ke 1 0.5 0`) và vật liệu bóng (`Ks 1 1 1`, `Ns 500`). Cả hai đều thành Specular 0,3 và Shininess 32, và **không có cảnh báo nào**. FBX và DAE đi qua cùng hàm này nhưng chưa chạy thử.
- **Lý thuyết:** `Ks` và `Ns` là hai tham số của thành phần phản xạ trong mô hình Phong. Thiếu chúng thì vật mờ trông bóng, vật bóng trông mờ.
- **Dẫn chứng:** `ProcessMaterial` chỉ đọc màu diffuse, độ trong suốt và texture: `Domain/Model/Importers/AssimpModelImporter/AssimpSceneImporter.cpp:333-375`. Giá trị mặc định ở `Domain/Model/ImportedScene.hpp:37-38`. `ReportSkippedMaps` (`:466`) chỉ báo ảnh, không báo màu.
- **Hướng sửa:** đọc `AI_MATKEY_COLOR_SPECULAR` và `AI_MATKEY_SHININESS` vào `ImportedPhong`; báo cảnh báo khi màu phát sáng khác 0.
- **Đã sửa:** `ReadHighlight` đọc màu specular (nhân hệ số của FBX, 3DS) và số mũ. File không có thông tin này thì giữ 0,3 và 32. Màu phát sáng vẫn chưa hiển thị, nhưng đã có cảnh báo. Đã xem model sói (FBX) và nhện (OBJ): cả hai ghi vệt sáng bằng 0, nên hết ánh bóng như nhựa. Test: `SceneImportPhongHighlight`, `SceneImportEmissiveColor` (`test_engine_logic`).

### T2. Skybox với camera trực giao (Cao)

- **Đã thử:** phần khung hình có bầu trời theo chiều cao khung nhìn: 1,5 m là 100%, 5 m là 12%, 10 m là 3%, 20 m là 0,8%.
- **Lý thuyết:** bầu trời ở vô cực nên phải phủ kín khung hình. Mã nhân khối lập phương cạnh 2 m với phép chiếu của camera; với phép chiếu trực giao, khối đó chỉ chiếm 2 m trên màn hình.
- **Dẫn chứng:** `Core/Systems/Renderer/Opengl/OpenglDefaultShaders.hpp:713`.
- **Hướng sửa:** vẽ tam giác phủ màn hình và suy hướng nhìn từ nghịch đảo phép chiếu; với camera trực giao, mọi điểm ảnh chung một hướng, hoặc dùng một góc nhìn phối cảnh riêng cho bầu trời.
- **Kiểm lại ở `baeeddf`:** lỗi còn nguyên: camera trực giao cao 20 m cho điểm ảnh lệch 255 so với camera phối cảnh.
- **Đã sửa:** chọn góc nhìn phối cảnh riêng. `RendererSystem::DrawSkybox` thay `uProjection` bằng phép chiếu phối cảnh với `FovY` và tỉ lệ khung hình của camera trực giao. Tia song song thì đúng quang học là một màu duy nhất, nhìn như mất skybox, nên không chọn. Test: `SkyboxApplication::CheckOrthographicCamera` (`test_wx_integration`).

### T3. Hướng nhìn với camera trực giao (Vừa)

- **Đã thử:** mặt phẳng, một đèn Directional, camera trực giao nhìn thẳng xuống. Mọi điểm phải sáng như nhau, nhưng đo được 765 ở giữa, 3 ở một phần tư khung hình và 0 ở góc.
- **Lý thuyết:** tia nhìn của phép chiếu trực giao song song, nên hướng nhìn là hằng số. Shader lại tính hướng tới vị trí camera.
- **Dẫn chứng:** `OpenglDefaultShaders.hpp:426` (Phong) và `:590` (PBR). Thứ tự vẽ vật trong suốt cũng dùng khoảng cách tới điểm đặt camera thay vì độ sâu: `Core/Systems/Renderer/RendererSystem.cpp:302-311` (chỉ đọc).
- **Kiểm lại ở `baeeddf`:** cả hai lỗi còn nguyên. Camera trực giao cách mặt phẳng 1 m: điểm sáng bóng là 64 ở giữa, 0 ở hai điểm bên. Thứ tự trong suốt (chỉ đọc lúc rà soát) nay đã đo: hai tấm chồng nhau cho 64 thay vì 128, vì tấm gần bị vẽ trước.
- **Đã sửa:** `RendererSystem::ApplyCamera` đặt `uViewDirection` (trục lùi của camera trực giao, hoặc 0), shader Phong và PBR dùng nó qua `ViewDirection`; `GetSortDistance` sắp theo độ sâu khi camera trực giao. Shader riêng của client chỉ đọc `uViewPosition` thì vẫn tính kiểu phối cảnh. Test: `LightApplication::CheckOrthographicViewDirection` và `CheckOrthographicTransparentOrder` (`test_wx_integration`).

### T4. Key góc Euler (Vừa)

- **Đã thử:** ghi key ở Y = 0 rồi Y = 120. Trục đứng của vật phải đứng yên ở (0; 1; 0), nhưng ở một phần tư đường nó là (−0,37; 0,63; 0,68) và ở giữa là (0; 0,5; 0,87): vật lộn nhào.
- **Nguyên nhân:** `Transform` chỉ giữ quaternion. Khi ghi key, góc được tính ngược lại và Y chỉ nằm trong ±90°, nên 120° thành (180, 60, 180). Thuộc tính này được thêm để quay hơn nửa vòng (`docs/04-ANIMATION.md:63`), nhưng nút Add Key không làm được điều đó.
- **Dẫn chứng:** `Core/Systems/Transform/TransformComponent.cpp:50-53`, `Core/Systems/Animation/Property/BuiltInAnimatableProperties.cpp:51`, `Core/Systems/Animation/AnimationTrack.hpp` (`RecordKey`).
- **Hướng sửa:** khi ghi key, chọn bộ góc tương đương gần key trước nhất; hoặc lưu góc Euler người dùng đã nhập cạnh quaternion. Cách thứ hai sửa luôn N8.
- **Kiểm lại ở `2534db4`:** lỗi còn nguyên, đo được đúng các số trên.
- **Đã sửa (chủ repo chọn cách thứ hai):** `TransformComponent` nhớ góc Euler ghi lần cuối cạnh quaternion; `GetRotationEuler` trả nó khi phép quay còn khớp. `SetRotation` (gizmo, `Rotate`, track quaternion) và `SetWorldMatrix` đưa góc đi theo, lấy bộ gần góc trước nhất, nên xoay dần quá nửa vòng vẫn cộng đúng (lúc đầu chưa làm: xoay gizmo 200° thì đọc ra −160°). Animator nhớ kèm góc này khi trả giá trị (`SetCompanion`), Undo ghi và so nó. File glTF không lưu nó: mở lại thì góc đọc từ quaternion. Test: `TransformRotationEuler`, `TransformRotationEulerFollows` (`test_core`), `AnimatorRecordEulerKeys`, `AnimatorStopKeepsEulerAngles` (`test_animation`), `ComponentRecordersEulerTurns` (`test_editor`).

### T5. Vùng bóng của đèn Directional (Vừa)

- **Đã thử:** thiết lập mặc định, nhìn vào bóng từ góc 45°: có bóng khi camera cách tới 20 m, **mất bóng từ 25 m**.
- **Lý thuyết:** vùng bóng nên bao phần nhìn thấy của khung nhìn. Ở đây nó là ô vuông 30 m đặt quanh **vị trí camera**, nên một nửa nằm sau lưng camera.
- **Dẫn chứng:** `Core/Systems/Renderer/Shadow/ShadowRenderer.cpp:270-285`, `Core/Systems/Renderer/Shadow/ShadowSettings.hpp:23`. Người dùng chỉnh được số này ở panel Lighting, nhưng không biết vì sao bóng mất.
- **Hướng sửa:** đặt tâm vùng về phía trước camera, hoặc khớp theo khung nhìn (cascaded shadow maps).
- **Đã sửa (cascaded shadow maps):** khung nhìn được cắt thành tối đa 4 lát theo độ sâu, mỗi lát một map (`Core/Systems/Renderer/Shadow/ShadowCascades.cpp`), tới độ sâu `DirectionalDistance` (mặc định 1000 m). Trước khi sửa, test mới cho contrast 540 ở 12 m và 0 ở 25 m. Test: `CascadedShadowApplication` (`test_wx_integration`), `ShadowCascade*`, `ShadowSliceSphere`, `ShadowDepthRange` (`test_core`).

### T6. Hướng khi node cha có tỉ lệ âm hoặc không đều (Vừa)

- **Đã thử:** node cha có tỉ lệ z = −1: `GetForward()` trả về (0, 0, −1), trong khi trục −Z thật là (0, 0, 1), tức ngược 180°. Node cha có tỉ lệ x = 4 và node con xoay 45°: lệch 31°.
- **Hệ quả:** đèn và camera nằm dưới node như vậy chiếu và nhìn sai hướng so với mesh cạnh nó.
- **Dẫn chứng:** `TransformComponent.cpp:104-108` và `:141-144`. Header có ghi "their scale is ignored", nên đây là lựa chọn có chủ ý, nhưng khác cách glTF biến đổi hướng của đèn và camera.
- **Hướng sửa:** lấy hướng từ ma trận model đã chuẩn hóa.
- **Kiểm lại ở `16364b5`:** lỗi còn nguyên: lệch 180° (cha z = −1) và 31° (cha x = 4, con xoay 45°). "Khác glTF" chỉ đúng với đèn: `KHR_lights_punctual` bỏ qua tỉ lệ, trừ phần nó làm đổi hướng của node. Với camera bị lật gương hoặc bị xiên, glTF 2.0 nói view matrix không xác định.
- **Đã sửa** (chủ repo đồng ý)**:** `GetForward`, `GetRight`, `GetUp` lấy từ các trục của ma trận model; ma trận không có nghịch đảo thì dùng phép quay như trước, để không sinh NaN và để forward không song song up. `SetForward` và `LookAt` đưa hướng qua nghịch đảo phần tuyến tính của node cha và dấu tỉ lệ của node, nên đặt xong đọc lại đúng. `LightGizmo` vẽ tia theo `GetForward`. `GetWorldRotation` không đổi. Đèn và camera tự có tỉ lệ âm cũng đổi hướng theo; ảnh của camera không bị lật gương. Test: `TransformDirections` (`test_core`), `LightGizmo` (`test_editor`).

### T7. `CrossFade` giữa lúc đang chuyển (Vừa)

- **Đã thử:** A ở x = 0, B ở x = 10. Đang chuyển A sang B được 0,2 giây (x = 2) thì gọi `CrossFade` sang C: một bước sau x = 9,8.
- **Nguyên nhân:** `StartTransition` kết thúc ngay lần chuyển đang chạy, nên tư thế nhảy tới cuối. Hòa trộn phải bắt đầu từ tư thế hiện tại.
- **Dẫn chứng:** `Core/Systems/Animation/AnimatorComponent.cpp:425-428` và `:444-449`.
- **Hướng sửa:** chụp tư thế hiện tại làm nguồn của lần chuyển mới; lớp `Snapshot` sẵn có làm được việc này.
- **Đã sửa:** `StartTransition` ghi tư thế đang hòa lên node rồi mới bỏ lần chuyển cũ, và lần chuyển mới đi từ `Snapshot` của tư thế đó ở mọi track của đích. Thuộc tính chỉ có ở hai clip cũ giữ nguyên giá trị đang thấy. `GetCurrentStateName()` vẫn như trước: state mà lần chuyển cũ đang tới. Test: `AnimatorCrossFadeInterrupted` (`test_animation`).

### T8. Đổi cha của node không có transform (Vừa)

- **Đã thử:** node nhóm không có transform chứa một node con ở x = 1. Đưa nhóm vào dưới node ở x = 10 với `keepWorldTransform = true`: node con nhảy tới x = 11.
- **Nguyên nhân:** chỉ vị trí của chính node được giữ, không xét node con có transform.
- **Dẫn chứng:** `Core/Scene/Node.cpp:191-211`. Node tạo trong Editor luôn có transform; chỉ gặp khi client tạo node hoặc người dùng gỡ component Transform.
- **Đã sửa:** `Node` giữ ma trận thế giới của những `TransformComponent` cần đứng yên: của chính node, hoặc nếu node không có (hay đang tắt) thì của các node con gần nhất có transform. Áp cho `SetParent`, `AddChild` và `Detach`. Test: `ReparentWithoutTransform` (`test_core`).

### T9 đến T12 (Thấp)

- **T9:** Exit Time = 0 nghĩa là rời đi ngay. Clip không lặp rời sau 0,02 giây, clip lặp phải chờ 1,02 giây, tức hết một vòng (`Core/Systems/Animation/StateMachine/AnimatorTransition.cpp:62-63`).
- **T10:** ghi `Camera.FovY` lên camera trực giao đổi nó thành phối cảnh. Tài liệu có nêu (`docs/04-ANIMATION.md:72`), nhưng animate một số không nên đổi loại phép chiếu (`BuiltInAnimatableProperties.cpp:75`).
- **T11:** góc nhìn của shadow map Spot bị chặn ở 170° (`ShadowRenderer.cpp:27` và `:291`), còn Inspector cho nửa góc tới 89°, tức 178°. Phần rìa nón không có bóng.
- **T12:** cảnh có hơn 4 đèn Directional, 16 Point hoặc 8 Spot thì đèn thừa bị bỏ theo thứ tự lưu trong ECS, và cảnh báo chỉ ghi một lần (`Core/Systems/Renderer/LightManager.cpp:218-232`). Xóa một đèn làm đổi thứ tự lưu, nên đèn khác có thể tự tắt hoặc bật. Thường người ta chọn theo khoảng cách hoặc độ sáng.

## N. Trái với cách người dùng làm

### N1. Bấm Del liên tiếp xóa lên tới node cha (Cao)

- **Đã thử:** Plane chứa Cube và Cylinder, Cube chứa Sphere. Chọn Sphere, bấm Del ba lần: mất Sphere, rồi Cube, rồi Plane **cùng cả Cylinder**. Không hỏi, không undo.
- **Nguyên nhân:** xóa xong, Editor tự chọn node cha.
- **Dẫn chứng:** `Editor/EditorApplication.cpp:365-375`.
- **Hướng sửa:** xóa xong thì không chọn gì, như Unity và Blender.
- **Đã sửa:** đúng như trên. Bấm Del ba lần trên node cuối của nhánh A > C > D chỉ mất D. Test: `EditorWindowApplication`.

### N2. Vật mới thành con của vật đang chọn (Cao)

- **Đã thử:** Create > Plane, Cube, Sphere liên tiếp. Cây thành Plane > Cube > Sphere. Cube cỡ 5 × 1 × 5 m và Sphere cỡ 5 × 1 × 5 m, thay vì 1 m.
- **Nguyên nhân:** không nêu cha thì lấy node đang chọn, và node vừa tạo luôn được chọn. Plane mẫu có tỉ lệ (5, 1, 5), truyền xuống mọi node con.
- **Dẫn chứng:** `Editor/EditorApplication.cpp:343`, `Editor/Scene/NodePresets.cpp:55`.
- **Hướng sửa:** menu Create tạo ở gốc cảnh, "Add Child" mới tạo con; Plane mẫu nên có lưới 5 m với tỉ lệ 1.
- **Đã sửa:** đúng như trên; nút "+ Add" của Hierarchy cũng tạo ở gốc. Cùng thao tác: ba node nằm ngay dưới gốc cảnh, Plane 5 × 5 m, Cube và Sphere 1 m. Test: `NodePresets` (`test_editor`), `EditorSceneApplication` (`test_wx_integration`).

### N3. Xem thử animation làm thay đổi cảnh (Cao)

- **Đã thử:** đặt vật ở x = 100, gọi `Play` rồi `Stop` của `AnimatorComponent` (hai nút của panel Animator gọi đúng hai hàm này): vật ở x = 3, là key đầu của clip. Thuộc tính chỉ có ở state vừa rời đi (tỉ lệ 2) cũng không trở về 1.
- **Đọc:** Preview, kéo vạch thời gian, và cả việc **bấm chọn một key** đều ghi vào node thật. Export sau đó lưu luôn tư thế đang xem.
- **Dẫn chứng:** `Editor/Panels/AnimationPanel.cpp:219` và `:435-447`, `Editor/Panels/AnimatorPanel.cpp:119-128`, `Core/Systems/Animation/AnimatorComponent.cpp:39-48`.
- **Hướng sửa:** nhớ giá trị của các thuộc tính trong clip trước khi xem và trả lại khi Stop, như Unity.
- **Nguyên nhân:** `Stop` đưa animator về đầu state mặc định rồi ghi tư thế đó thêm một lần, và không nơi nào nhớ giá trị cũ.
- **Đã sửa:** `AnimatorComponent` nhớ giá trị của thuộc tính trước lần ghi đầu tiên (`AnimatedValueBackup`), `Stop` trả lại hết. Panel Animation cũng trả lại khi chuyển sang clip hoặc animator khác và khi bị ẩn; Export và đổi cha của node dừng animator trước. Thử trên cửa sổ thật, cảnh có x = −1, clip đi từ 3 tới 5: kéo vạch thời gian thấy 4,20, bấm key thấy 5,00, Preview thấy 3,67, Play thấy 3,65; `Stop` lần nào cũng về −1, và file xuất lúc đang xem cũng ghi −1. Đổi lại, sửa tay một thuộc tính đang được animate thì mất khi `Stop`, trừ khi đã bấm Add Key. Test: `AnimatorStop*` (`test_animation`), `AnimationEditingStopAnimators` (`test_editor`), `EditorSceneApplication`.

### N4. Đóng cửa sổ không hỏi (Cao)

- **Đã thử:** tạo một vật rồi đóng cửa sổ: chương trình thoát ngay. File > Exit cũng vậy (chỉ đọc). Trong khi đó New Scene luôn hỏi, kể cả khi cảnh trống.
- **Dẫn chứng:** `Editor/Window/WxEditorWindow.cpp:126-134`, `:309-313`, `:333`.
- **Hướng sửa:** nhớ cảnh đã đổi hay chưa, và chỉ hỏi khi đã đổi, ở cả ba chỗ.
- **Nguyên nhân:** Editor không ghi lại cảnh đã đổi hay chưa; nút đóng và Exit gọi thẳng `Close()`.
- **Đã sửa:** đúng như trên (`EditorApplication::IsSceneChanged`), nút mặc định của hộp thoại là No. Xuất cả cảnh mà không có cảnh báo thì coi như đã lưu. **Không tính** là thay đổi: các giá trị ở panel Lighting, vì file xuất không chứa chúng và New Scene cũng giữ nguyên chúng (N11). Test: `EditorSceneApplication`.

### N5. Kéo Opacity không có tác dụng (Vừa)

- **Đã thử:** alpha 1 và alpha 0,2 cho cùng điểm ảnh (231, 0, 0).
- **Nguyên nhân:** phải thêm component Mesh Config rồi tick Transparent thì độ trong suốt mới có hiệu lực. Bỏ qua alpha khi vật không trong suốt là đúng theo glTF; vấn đề là Inspector không cho biết.
- **Dẫn chứng:** `Editor/Inspectors/MaterialInspector.cpp:62`, `Editor/Inspectors/MeshConfigInspector.cpp:26-34`.
- **Hướng sửa:** đưa lựa chọn Opaque / Mask / Blend vào phần vật liệu, hoặc tự bật Transparent khi Opacity dưới 1.

### N6. Tắt ngọn đèn duy nhất thì cảnh sáng lên (Vừa)

- **Đã thử:** một đèn 0,2 lx cho độ sáng 261. Tắt nó đi thì độ sáng thành **729**. Muốn tối phải để đèn bật với cường độ 0 (153).
- **Nguyên nhân:** không còn đèn bật thì đèn mặc định 0,8 lx thay vào. Tài liệu có nêu, nhưng Editor không có chỗ tắt.
- **Dẫn chứng:** `Core/Systems/Renderer/LightManager.cpp:63-64` và `:168-172`.
- **Hướng sửa:** chỉ dùng đèn mặc định khi cảnh không có component đèn nào, kể cả đèn đang tắt; thêm ô bật/tắt ở panel Lighting.
- **Đã sửa:** đèn mặc định chỉ thay vào khi cảnh không có component đèn nào, kể cả đèn đang tắt; tắt ngọn đèn duy nhất thì cảnh tối đi. Một file glTF có đèn đều bị ẩn (`visible: false`) vì vậy cũng không được thêm đèn mặc định. **Chưa làm** ô bật/tắt đèn mặc định ở panel Lighting. Test: `DefaultLightOnlyWithoutLights` (`test_core`), `EnvironmentApplication::CheckDefaultLight` (`test_wx_integration`, đổi theo hành vi mới).

### N7. Không chọn được đồ vật khi camera ở trong phòng (Vừa)

- **Đã thử:** phòng 20 m, camera và ghế ở bên trong. Bấm vào ghế thì chọn phòng; cả 1250 vị trí thử trên màn hình đều chọn phòng.
- **Nguyên nhân:** tia bắt đầu bên trong hộp bao thì khoảng cách là 0, luôn gần nhất. Chọn theo hộp bao là giới hạn đã biết; trường hợp này nặng hơn vì chặn mọi vật khác.
- **Dẫn chứng:** `Editor/Viewport/ViewportPicker.cpp:91` và `:116`.
- **Hướng sửa:** khi gốc tia ở trong hộp, dùng khoảng cách tới mặt ra hoặc xếp vật đó sau cùng; tốt hơn là thử từng tam giác.
- **Đã sửa:** tia bắt đầu trong hộp thì `IntersectBox` trả khoảng cách tới chỗ tia ra khỏi hộp. Bấm vào ghế chọn được ghế, bấm vào chỗ trống vẫn chọn phòng. Vẫn chọn theo hộp bao, chưa thử từng tam giác. Test: `ViewportPickerFromInside` (`test_editor`).

### N8. Góc quay hiện khác góc đã gõ (Vừa)

- **Đã thử:** gõ Y = 120, góc đọc lại từ quaternion là (180, 60, 180). Hướng của vật đúng, nhưng sửa tiếp một ô sẽ cho kết quả khó đoán.
- **Dẫn chứng:** `Editor/Inspectors/TransformInspector.cpp:16` và `:30`. Cùng nguyên nhân với T4.
- **Đã sửa** cùng T4: Inspector đọc lại đúng góc đã gõ.

### N9. Hierarchy tự bung ra (Vừa)

- **Đã thử:** thu gọn một nhánh rồi đổi tên một node khác: nhánh đó bung ra. Model nhiều node thì phải thu gọn lại sau mỗi thao tác.
- **Dẫn chứng:** `Editor/Panels/HierarchyPanel.cpp:95` và `:104` xóa cả cây rồi gọi `ExpandAll`.
- **Hướng sửa:** nhớ các node đang thu gọn và vị trí cuộn, hoặc chỉ cập nhật mục đã đổi.
- **Đã sửa:** `HierarchyPanel` nhớ các nhánh đã thu gọn theo `SceneNodeId` trước khi dựng lại cây, nên nhánh vẫn đóng sau khi đổi tên, và cả khi Undo tạo lại node đã xóa. Node được chọn nằm trong nhánh đóng thì nhánh mở ra để thấy nó. **Chưa làm** phần nhớ vị trí cuộn. Test: `EditorWindowApplication` (`test_wx_integration`).

### N10. Không xem được qua node Camera (Vừa)

- **Đọc:** camera chính luôn là camera của Editor (`Editor/EditorApplication.cpp:89`). Góc nhìn, mặt phẳng gần/xa và phơi sáng của node Camera không có tác dụng nào thấy được, nên người dùng không biết mình chỉnh đúng hay sai.
- **Hướng sửa:** thêm khung xem trước, hoặc lệnh "Look through camera".

### N11 đến N15 (Thấp)

- **N11:** ambient đỏ và phơi sáng 3 EV vẫn còn sau New Scene. Đây là chủ ý (`Editor/EditorApplication.hpp`, "kept across New Scene"), nhưng "cảnh mới" thường được hiểu là trở về mặc định.
- **N12:** bấm Shift phải thì `RightShift` không được báo, `LeftShift` được báo thay. Ctrl và Alt cũng vậy theo mã (`Core/Input/Wx/WxKeyboardInput.cpp:148-149`, `Editor/Window/WxEditorViewportCanvas.cpp:67`).
- **N13:** STL và nhiều file CAD dùng trục Z hướng lên. Không có lựa chọn trục và không có cảnh báo, nên model nằm nghiêng.
- **N14:**
  - Esc không hủy được thao tác kéo gizmo.
  - Move chỉ theo trục thế giới (`Editor/Gizmo/TransformGizmo.cpp:127`).
  - Đèn và camera không chọn được trong viewport, chỉ chọn trong Hierarchy.
  - Kéo thả file hỏng chỉ báo ở thanh trạng thái, còn Open Model hiện hộp thoại (`Editor/Window/WxEditorWindow.cpp:260` và `:344-346`).
  - Đổi tên clip không kiểm trùng, tạo clip mới thì có.
- **N15:** trong `DomainDemo`, kéo sang phải làm góc quanh trục đứng tăng, camera đi sang phải nên cảnh chạy ngược con trỏ; kéo lên xuống thì cảnh lại theo con trỏ (`main.cpp:270-277`). Editor cho cảnh theo con trỏ ở cả hai chiều (`Editor/Camera/EditorCameraScript.cpp:130-134`). Camera quỹ đạo của `Domain/` thì ngược ở chiều dọc (`Domain/Camera/OrbitCamera/States/OrbitingState.cpp:38-40`), nhưng chỉ `examples/` và test còn dùng nó.

## Giới hạn đã ghi trong tài liệu

Không tính là phát hiện mới:

- Chưa có lưu cảnh, undo, Play mode và vật lý.
- Chưa có morph target (skin của glTF đã làm ngày 2026-12-24), framebuffer HDR.
- Phong chiếu sáng trên màu đã mã hóa gamma; alpha cũng trộn trên màu đã mã hóa.
- Vật trong suốt được sắp xếp theo mesh, không theo tam giác.
- File không ghi đơn vị thì 1 đơn vị là 1 m; chọn vật theo hộp bao.
- Không đọc ảnh opacity, bump và emissive của OBJ và FBX (có cảnh báo).

## Đã rà và không thấy sai

- Nón đèn Spot và suy giảm theo khoảng cách khớp `KHR_lights_punctual`.
- Độ phân giải bóng không giảm theo thứ tự đèn: đã đo với 28 đèn.
- Bước cố định và phần dư dùng để nội suy; thứ tự chạy các system.
- Sắp xếp vật trong suốt với camera phối cảnh; alpha cutoff trong bóng.
- Đọc và ghi glTF: hình học, animation, camera, kiểm chỉ số và kích thước của file hỏng; số NaN bị từ chối khi xuất; ghi file qua tên tạm rồi mới thay file cũ.
- Vị trí và giới hạn của camera quỹ đạo, trừ chiều kéo ở N15; input chuột của Editor, trừ L4.

## Chưa kiểm

- Linux, bản Release và GPU của hãng khác.
- Dung lượng bộ nhớ GPU tăng bao nhiêu ở L12.
- Các mục ghi "Đọc" ở bảng trên.
- Cảnh rất lớn, và GPU thật sự hết bộ nhớ.
