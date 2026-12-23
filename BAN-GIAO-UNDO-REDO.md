# Bàn giao: Undo/Redo của Editor

Cập nhật: 2026-12-23. Code và số dòng được đối chiếu ở commit `3b4eee4`, nhánh `claude/editor-undo-redo-bf4264`.

Đọc trước: `CLAUDE.md` (luật làm việc, mục **Editor** có luật của lịch sử), rồi [docs/02-KIEN-TRUC-MA-NGUON.md, Undo và Redo](docs/02-KIEN-TRUC-MA-NGUON.md#undo-và-redo) (thiết kế). File này chỉ ghi tình trạng, việc còn lại và những điều hai nơi kia không có.

## 1. Tình trạng

- **Tính năng đã xong:** Edit > Undo (`Ctrl+Z`) và Redo (`Ctrl+Y`) cho node, component và animation. L7 và L8 của [RA-SOAT-LOGIC.md](RA-SOAT-LOGIC.md) đã sửa.
- **Chưa push, chưa có PR, chưa vào `master`.** Nhánh cắt từ `238d392` và hơn `origin/master` 14 commit (theo lần fetch gần nhất trên máy). Chủ repo dặn: hỏi trước mỗi commit, không push.
- **Đã kiểm độc lập cả nhánh** (`238d392..1047297`): 0 lỗi Critical, 2 Important, 6 nhỏ. Bốn lỗi đã sửa ở `6c5d40c`, bốn lỗi nhỏ còn lại ở mục 4.
- **Đã rà các phép so sánh số thực** theo yêu cầu của chủ repo: [RA-SOAT-SO-SANH.md](RA-SOAT-SO-SANH.md). S1 đến S4 đã sửa (nhánh `claude/float-comparison-undo-redo-cf286b`).

## 2. Các commit

| Commit | Nội dung |
|---|---|
| `a53827e` | Kế hoạch: [docs/superpowers/plans/2026-12-23-editor-undo-redo.md](docs/superpowers/plans/2026-12-23-editor-undo-redo.md) |
| `8fb5e00` | L7: `Actor` của vật đã hủy không trỏ sang vật mới |
| `65c19b6` | L8: track đi theo node khi đổi tên hoặc đổi cha |
| `74c7671` | `HistoryStack` |
| `bfc3d99` | `ComponentRecorders` |
| `8b36e7e` | `SceneRecord`, `SceneHistory` |
| `84734a8` | Lịch sử giữ cả animator và clip |
| `e4fa10e` | Undo và Redo trong Editor |
| `04a7445` | Undo cho clip, key và state machine |
| `3178c65`, `44ac7ff`, `1047297` | Tài liệu, luật, hash trong changelog |
| `6c5d40c` | Bốn lỗi do lần kiểm cuối tìm ra |
| `3b4eee4` | Rà soát phép so sánh |
| `a0c8606`, `5185118`, `1ed4363`, `73b97f7` | So sánh số thực: ngưỡng shear, hướng đèn, phép quay trong test, parameter Int |
| `da3ac2c` | Ô lựa chọn không gộp bước Undo |
| `47db090` | So phép quay theo từng thành phần ở test glTF và cây Node |
| `09aa584` | Undo giữ đúng track, transition đang chọn |
| `20947d1` | Undo, Redo rỗng không dừng animation |
| `6f4482e` | Enter chốt giá trị ở ô Length và Time |
| `33a5a83` | Kết quả thử lỗi tên state bị từ chối |
| `ddeb814`, `56fbba4`, `82114cb` | Hai animator dùng chung giá trị nhớ; luật và changelog |

## 3. Việc tiếp theo

1. **Đưa nhánh vào `master`**: đã mở [KotexChick00/InputProcessor#27](https://github.com/KotexChick00/InputProcessor/pull/27). Việc còn lại xem [BAN-GIAO-PHIEN-MOI.md](BAN-GIAO-PHIEN-MOI.md).
2. **S1 đến S4** của [RA-SOAT-SO-SANH.md](RA-SOAT-SO-SANH.md) đã sửa.
3. **Bấm thử bằng tay** các mục "Chưa kiểm tra" ở mục 6.
4. **Các lỗi nhỏ** ở mục 4, khi chủ repo muốn.

## 4. Lỗi nhỏ còn để lại

| Lỗi | Chỗ | Ghi chú |
|---|---|---|
| ~~Đổi một ô lựa chọn (enum) rồi đổi lại trong 1 giây thành một bước không làm gì~~ | `Editor/Inspectors/PropertyHelpers.cpp:216` | **Đã sửa:** ô enum không có khóa gộp; test `CheckUndoChoiceChangedBack` |
| ~~Undo việc xóa track làm vùng chọn sang track khác~~ | `Editor/Panels/AnimationPanel.cpp:326` | **Đã sửa:** nhớ track theo (path, thuộc tính); test `CheckSelectionFollowsTrack` |
| ~~Undo việc xóa transition có thể làm vùng chọn sang transition bên cạnh~~ | `Editor/Panels/AnimatorGraphCtrl.cpp` | **Đã sửa:** `AnimatorTransition::Id`, giữ trong `ControllerRecord`; test `CheckSelectionFollowsTransition` |
| Tên state bị từ chối, rồi Undo | `Editor/Inspectors/AnimatorStateInspector.cpp:37` | Đã thử bằng test tạm. Ô mất focus: cảnh báo hiện ngay lúc đó, Undo sau đó hoàn tác bước trước như thường (tên bị từ chối không thành bước), không phải lỗi. Còn đang ở trong ô mà bấm Edit > Undo: cảnh báo hiện rồi bước trước vẫn bị hoàn tác trong cùng một lần bấm; chưa sửa |
| ~~`Ctrl+Z` khi không còn gì để hoàn tác vẫn dừng animation~~ | `Editor/EditorApplication.cpp:554` | **Đã sửa:** chốt sửa đổi còn treo, không còn bước nào thì trả về trước `StopAnimations()`; test `CheckUndoWithNothingKeepsPreview` |
| ~~Hai animator cùng chạy trên **một** thuộc tính của **một** node: Stop để lại tư thế trong cảnh~~ | `Core/Systems/Animation/AnimatedValueBackup.cpp` | Đã sửa: mỗi animator có bản lưu riêng nên animator ghi sau lưu tư thế của animator ghi trước. Giờ các bản lưu dùng chung giá trị, animator cuối cùng còn giữ mới trả lại; lần chốt lịch sử đổi mỗi giá trị một lần (trước đó ghi tư thế vào cảnh) |
| Hai animator dùng chung một controller: đổi tên node làm mất track của animator kia | `Editor/Animation/TrackTargets.cpp` | Editor không tạo ra được trường hợp này |
| ~~Enter ở ô Length và Time của tab Animation không chốt giá trị~~ | `Editor/Panels/AnimationPanel.cpp:61`, `:78` | **Đã sửa:** ô có `wxTE_PROCESS_ENTER` và đọc chữ đã gõ khi nhận `wxEVT_TEXT_ENTER`; test `CheckEnterInSpinFields` (chỉ Windows) |
| `CameraManager` giữ id trần của camera chính | `Core/Systems/Renderer/CameraManager.hpp:39` | Có từ trước nhánh, `CLAUDE.md` nêu là ngoại lệ |

## 5. Quyết định nên biết trước khi sửa

- **Sai số của phép quay là `1e-6`, không phải `1e-5` như kế hoạch ghi** (chủ repo đã đồng ý). Với `1e-5`, sửa 0,001° trong Inspector không sinh bước nào.
- **Đổi tên bị từ chối nếu làm mất track; đổi cha thì vẫn làm** và thanh trạng thái báo số track mất. Đổi cha rồi trả lại sẽ làm thay đổi thứ tự con và transform, nên không có đường lùi sạch.
- **`SceneRecord` so mọi controller mà một node hoặc một bước còn giữ**, kể cả controller không còn trong cảnh. Bỏ phần này thì một lần sửa đi kèm việc xóa node sẽ hiện ra sau đó thành một bước không ai làm, và xóa mất Redo.
- **Lệnh menu, New Scene và đóng cửa sổ kết thúc việc kéo gizmo hoặc key trước** (`WxEditorWindow::FinishDrag`), rồi chốt ô đang gõ (`FinishEditing`). Lệnh mới nào có thể bỏ cảnh cũng phải làm hai việc đó trước khi hỏi `IsSceneChanged()`.
- **Dấu "đã lưu" gắn với một file** (`EditorApplication::mSceneFile`). Chỉ khi đúng file đó bị ghi đè bằng thứ khác thì dấu mới mất. Xuất một node ra file khác không làm cảnh thành "đã đổi".
- **Chủ ý không phải là bước:** panel Lighting, vị trí ô trên đồ thị state, vùng chọn, camera của Editor. Lịch sử giữ tối đa 100 bước.

## 6. Đã kiểm tra

Trên code của `6c5d40c`, bản MSVC Debug: 5/5 bộ test đạt, clang-format đã chạy, `tools/tidy.ps1` 0 lỗi. Mỗi lỗi trong bốn lỗi sửa ở commit đó có test đã thấy thất bại trước khi sửa.

Trong `Editor.exe` thật, thao tác gửi bằng script, ở các commit trước:

- Trước `65c19b6`: đổi tên node có animation.
- Trước `e4fa10e`: mở một file glb và một file FBX, xóa, kéo gizmo, sửa một ô, Undo hết rồi Redo hết: cây node như cũ, 0 trong 135 924 điểm ảnh lấy mẫu khác đi.

Tốc độ, bản Release, đo lúc làm phần lịch sử:

| Trường hợp | Thời gian |
|---|---|
| Chốt khi không có gì đổi, 5000 node | trung vị 3,7 đến 5,7 ms, lâu nhất 12,8 ms |
| Undo và Redo cả 5000 node | 17 đến 21 ms, 12 đến 17 ms |
| Chốt với một model có 1 200 000 key | 3,8 ms, lâu nhất 4,8 ms |

**Chưa kiểm tra:**

- Bốn lỗi sửa ở `6c5d40c` mới chạy qua `EditorSceneApplication` (cửa sổ Editor thật, thao tác gửi bằng code), chưa bấm bằng chuột và bàn phím thật.
- Kéo thả trong Hierarchy để đổi cha bằng chuột thật.
- Bản Release và bản Linux của commit cuối.
- Sơ đồ Mermaid trong tài liệu chỉ xem bằng mắt, chưa chạy qua trình vẽ.

## 7. Cần biết khi chạy test

- **`InputApplication.hpp:215` đôi khi thất bại** nếu chuột thật đi qua cửa sổ test: `WxWindow` cộng mọi lần di chuột vào độ dời. Chạy lại, đừng coi là lỗi mới.
- **Chạy song song nhiều phần của `test_engine_logic` thì mỗi phần cần thư mục `TMP` riêng**: test `GltfExport`, `GltfMaterial` và `NodeTree` dùng chung thư mục `ip_gltf_export`.
- **wxWidgets 3.3.3 làm sập chương trình khi hai cửa sổ Editor lần lượt chạy trong một tiến trình**: nó giữ bộ kiểm số trong một con trỏ tĩnh đã giải phóng. `EditorWindowApplication` xóa danh sách đó khi kết thúc; Editor chỉ khởi động wx một lần nên không bị.
- **clang-tidy trên `tests/test_editor.cpp` có thể mất vài phút** (từng đo khoảng 280 giây khi chạy riêng).
- **Quên thêm một trường mới vào recorder thì không có gì báo.** Danh sách nơi phải thêm ở `CLAUDE.md`, mục Editor.
