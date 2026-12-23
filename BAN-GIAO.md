# Bàn giao: tình trạng chung của InputProcessor

Cập nhật: 2026-12-23. Luật làm việc nằm ở `CLAUDE.md`, lịch sử luật ở `claude-changelog.md`; đọc hai file đó trước khi sửa code.

## 1. Tóm tắt

- **Làm tiếp từ `master`.** Mọi tính năng từng nằm ở nhánh riêng đã vào `master`: đo hiệu năng ([PR 22](https://github.com/KotexChick00/InputProcessor/pull/22)); Animation, normal map, importer và exporter glTF, vật liệu PBR, chạy trên card rời ([PR 23](https://github.com/KotexChick00/InputProcessor/pull/23)); đợt sửa theo review ([PR 24](https://github.com/KotexChick00/InputProcessor/pull/24), merge commit `281241e`).
- Việc tiếp theo là B2, bộ UV thứ hai và `KHR_texture_transform`: [BAN-GIAO-TEXTURE-TRANSFORM.md](BAN-GIAO-TEXTURE-TRANSFORM.md).
- Undo/Redo của Editor đã xong trên nhánh `claude/editor-undo-redo-bf4264`, chưa vào `master`: [BAN-GIAO-UNDO-REDO.md](BAN-GIAO-UNDO-REDO.md).
- Tài liệu hệ thống Animation: [docs/04-ANIMATION.md](docs/04-ANIMATION.md).

## 2. Các nhánh

Cắt nhánh mới từ `origin/master` vừa fetch. Nhánh nào còn commit chưa vào `master` thì xem bằng lệnh này, đừng tin một bảng chép tay:

```powershell
git branch -a --no-merged origin/master
```

Ngày 2026-12-23 lệnh đó liệt kê:

| Nhánh | Ở đâu | Là gì |
|---|---|---|
| `claude/no-comments` | chỉ ở máy | Bản sao của `master` không có comment, sinh bằng công cụ. Không push, không gộp vào `master` |
| `claude/editor-perf-metrics` | GitHub | Bản gộp cũ của đo hiệu năng và Animation, PR 21 đã đóng. Không còn cần |
| `2211170-branch`, `2211170-feat/core`, `2211170-feat/domain`, `feat/domain` | GitHub | Nhánh cũ từ trước thiết kế ECS hiện nay |

## 3. Phần Animation có gì

Nền là hệ thống Animation của `2252013/AnTruong-Claude` (clip, keyframe, state machine kiểu Unity Animator, panel Animator và Animation). Các thay đổi thêm sau khi gộp:

| Commit | Nội dung |
|---|---|
| `69ea0c3` | Panel Animation dùng `Time::GetDeltaTime`, bỏ đồng hồ riêng |
| `e56c952` | Kéo thanh thời gian không còn dựng lại Inspector mỗi lần di chuột (nguyên nhân tụt hiệu năng khi kéo nhanh) |
| `7ac5509` | Tách test Animation thành executable `test_animation` |
| `98ea0cb` | Hàm trợ giúp điều kiện chuyển sang `Editor/Animation/AnimationEditing`, có test |
| `6277361` | `AnimatorSelection` dùng chung cho hai panel; `NodeRemoving` báo trước khi hủy node, tránh dùng node đã giải phóng |
| `f89eec7` | Bốn `switch` theo kiểu tham số thành `SetParameter`, `AddParameter`, `ReadParameter` |
| `b038bbf`, `0cc6ef4` | Luật tương ứng trong `CLAUDE.md` và changelog |
| `28f0fe3` | Ô Trigger tự bỏ tick khi trigger reset, kể cả khi dòng đang được chọn |

## 4. Việc tiếp theo

Mục tiêu chung là xem file glTF đạt tiêu chuẩn của Khronos: [BAN-GIAO-GLTF.md](BAN-GIAO-GLTF.md) nêu tiêu chuẩn, [BAN-GIAO-IMPORTER-EXPORTER.md](BAN-GIAO-IMPORTER-EXPORTER.md) nêu phần đã làm và thứ tự các việc còn lại (B2 trước). Ngoài ra, chủ repo còn phải bấm thử các mục chưa kiểm tra ở mục 6.

Khi gộp hai nhánh mà hai file `msvc/*.filters` xung đột: chúng là file sinh tự động, lấy một bên rồi chạy `py msvc/generate.py`.

## 5. Build và test

Mở **x64** Developer PowerShell và đặt `VCPKG_ROOT`; shell x86 làm CMake báo lỗi với wxWidgets.

```powershell
cmake --preset vcpkg-debug
```

```powershell
cmake --build --preset vcpkg-debug
```

```powershell
ctest --preset vcpkg-debug
```

Bộ `wx_integration` cần màn hình và OpenGL 4.1; bốn bộ còn lại thì không.

## 6. Đã kiểm tra

Trên code của PR 24 (`85f76f8`, cùng nội dung với `281241e`): 5/5 bộ test đạt ở cả bản MSVC Debug lẫn Release; 202 ảnh chụp của 101 model giống `master` trước đó từng điểm ảnh.

Sau khi sửa lỗi giật (`AnimationSystem` dùng `Time::GetFixedRemainder()`), bản MSVC Debug: 5/5 bộ test đạt; hình khớp thời gian thật ở 30, 60 và 144 FPS (test `AnimationFollowsRealTime`).

Trên `35268b7` (lúc gộp Animation với normal map), bản MSVC Debug:

- 5/5 bộ test đạt: `core`, `animation`, `engine_logic`, `editor`, `wx_integration`.
- Bộ file test của Assimp: nhật ký nạp file và 131/131 ảnh giống hệt trước khi gộp Animation.
- `Editor.exe` mở và đóng bình thường.

Trên `b77e2ce` (Animation và đo hiệu năng, chưa có normal map), bản MSVC Debug:

- 5/5 bộ test đạt.
- Mở Editor: ô FPS trên thanh trạng thái và panel Animation cùng hiện, cảnh trống chạy 60 FPS (mức trần mặc định).

Trước khi gộp, trên nhánh Animation:

- Chủ repo tự chạy và xác nhận đúng: xóa node đang chỉnh, xóa node cha, File > New, đổi giữa hai model có Animator, kéo thanh thời gian / Preview / Add Key. Các bước này chạy trước khi tách nhánh.
- Chạy trong Editor trước `28f0fe3`: điều kiện Float, Int, Bool, Trigger chuyển state đúng; Parameter Defaults của Float, Int, Bool được khôi phục khi Stop.
- Bản sửa Trigger: kiểm bằng code tạm đổi giá trị qua sự kiện của lưới (đã bỏ trước khi commit).

Chưa kiểm tra:

- Click chuột thật vào ô Trigger sau bản sửa: bấm Play, tick Trigger, ô phải tự bỏ tick; tick lại một lần thì trigger bắn tiếp.
- Thời gian nạp model trên thanh trạng thái, và dùng panel Animation trên bản gộp (mới mở Editor xem, chưa thao tác).
- So sánh hiệu năng khi có và không có animator: chưa đo.
- Bản Linux: chưa build.

## 7. Cần biết khi làm tiếp

- **`dt` của `OnUpdate` là thời gian thật của frame**, không phải phần dư sau các bước cố định. System nào nội suy giữa hai bước cố định phải lấy `Time::GetFixedRemainder()`. `AnimationSystem` từng dùng nhầm `dt` sau khi gộp `61fb49d` (đổi nghĩa của `dt`) với `0ed94ce` (viết theo nghĩa cũ), làm chuyển động bị giật; đã sửa, test `AnimationFollowsRealTime` giữ.
- Controller và clip **chỉ nằm trong bộ nhớ**, chưa có chức năng lưu: đóng Editor là mất.
- Transition tạo mới bật sẵn `Has Exit Time`, nên có thể tự chuyển state khi clip chạy hết. Muốn chỉ chuyển theo điều kiện thì bỏ tick ô này.
- Trong `AnimatorPanel::UpdateParameterValues`, dòng Float hoặc Int đang chọn cố ý không được cập nhật, để không ghi đè số đang gõ.
- Nơi nào hủy node phải gọi `WxEditorWindow::NodeRemoving(node)` trước.
- Thư mục gốc `D:\InputProcessor` đang ở `master` (`03a7adb`, chưa có PR 24) và có file chưa theo dõi (`.agents/`, `skills-lock.json`, một số fixture trong `tests/assets`). Chưa rõ có cần giữ không; hỏi chủ repo trước khi dọn.
