# Bàn giao: nhánh gộp Animation, normal map và sửa importer (InputProcessor)

Cập nhật: 2026-12-22. Luật làm việc nằm ở `CLAUDE.md`, lịch sử luật ở `claude-changelog.md`; đọc hai file đó trước khi sửa code.

## 1. Tóm tắt

- Đo hiệu năng (FPS và thời gian nạp model trên thanh trạng thái Editor) **đã vào `master`** qua [PR 22](https://github.com/KotexChick00/InputProcessor/pull/22), merge commit `6bfe3f0`.
- **Nhánh làm tiếp là `claude/animation-normal-map`**, đã push theo yêu cầu của chủ repo. Merge commit `35268b7` gộp hai phần:
  - hệ thống Animation (`claude/editor-frame-statistics`, `096bf2e`);
  - normal map, wrap mode, `doubleSided`, bỏ điểm/đường và alpha màu diffuse khi nhập model (`claude/fix-import-points-diffuse-alpha`, `808e2ec`).
- Gộp vào `master` (`6bfe3f0`) không xung đột. Việc còn lại: click thử các mục chưa kiểm tra, rồi mở PR (mục 4).
- Tài liệu hệ thống Animation: [docs/04-ANIMATION.md](docs/04-ANIMATION.md).

## 2. Các nhánh

| Nhánh | Commit | Trên GitHub | Trạng thái |
|---|---|---|---|
| `master` | `6bfe3f0` | có | Đã có đo hiệu năng. Bản `master` ở máy còn ở `3bb4f0d`, cần cập nhật |
| `claude/animation-normal-map` | `35268b7`, sau đó là commit tài liệu và commit sửa lỗi giật | có | **Nhánh làm tiếp**, chứa mọi nhánh `claude/*` bên dưới trừ hai nhánh ở `61892d7` |
| `claude/fix-import-points-diffuse-alpha` | `808e2ec` | có | Sửa importer, trên nền normal map. Đã nằm trong nhánh làm tiếp |
| `claude/lucid-liskov-1541a0` | `5149b51` | không | Normal map và MikkTSpace. Đã nằm trong nhánh làm tiếp |
| `claude/gltf-wrap-mode-double-sided` | `08f6257` | có | Wrap mode của texture, `doubleSided`. Đã nằm trong nhánh làm tiếp |
| `claude/animation-system` | `e234593` | không | Đã nằm trong nhánh làm tiếp |
| `claude/editor-frame-statistics` | `096bf2e` | chỉ tới `55a8e4b` (phần của PR 22) | Đã nằm trong nhánh làm tiếp |
| `claude/editor-perf-metrics` | `61892d7` | có | Bản gộp cũ của cả hai chức năng, PR 21 đã đóng. Không còn cần, trừ khi muốn xem lịch sử cũ |
| `claude/merge-perf-2252013-cc23c6` | `61892d7` | không | Cùng commit với nhánh trên |

`claude/animation-normal-map` đang được checkout ở worktree `D:\InputProcessor\.claude\worktrees\caveman-mode-2b41ac`. Xóa worktree không mất nhánh, nhưng mất các file chưa commit. Nhánh `2252013/AnTruong-Claude` (`0ed94ce`) đã nằm trọn trong nhánh làm tiếp.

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

Mục tiêu kế tiếp là xem file glTF đạt tiêu chuẩn của Khronos, làm ở phiên và nhánh riêng: xem [BAN-GIAO-GLTF.md](BAN-GIAO-GLTF.md). Các việc còn lại của nhánh này:

1. Chủ repo click thử các mục chưa kiểm tra ở mục 6.
2. Khi chủ repo đồng ý, mở PR từ `claude/animation-normal-map` vào `master` (PR 22 đã đóng sau khi merge, không dùng lại được).
3. Nếu `master` có thêm commit trước lúc đó, gộp `origin/master` vào nhánh rồi build và test lại. Hai file `msvc/*.filters` là file sinh tự động: khi xung đột, lấy một bên rồi chạy `py msvc/generate.py`.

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

Sau khi sửa lỗi giật (`AnimationSystem` dùng `Time::GetFixedRemainder()`), bản MSVC Debug: 5/5 bộ test đạt; hình khớp thời gian thật ở 30, 60 và 144 FPS (test `AnimationFollowsRealTime`).

Trên `35268b7` (nhánh làm tiếp), bản MSVC Debug:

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
- Bản Release và bản Linux của nhánh làm tiếp: chưa build.

## 7. Cần biết khi làm tiếp

- **`dt` của `OnUpdate` là thời gian thật của frame**, không phải phần dư sau các bước cố định. System nào nội suy giữa hai bước cố định phải lấy `Time::GetFixedRemainder()`. `AnimationSystem` từng dùng nhầm `dt` sau khi gộp `61fb49d` (đổi nghĩa của `dt`) với `0ed94ce` (viết theo nghĩa cũ), làm chuyển động bị giật; đã sửa, test `AnimationFollowsRealTime` giữ.
- Controller và clip **chỉ nằm trong bộ nhớ**, chưa có chức năng lưu: đóng Editor là mất.
- Transition tạo mới bật sẵn `Has Exit Time`, nên có thể tự chuyển state khi clip chạy hết. Muốn chỉ chuyển theo điều kiện thì bỏ tick ô này.
- Trong `AnimatorPanel::UpdateParameterValues`, dòng Float hoặc Int đang chọn cố ý không được cập nhật, để không ghi đè số đang gõ.
- Nơi nào hủy node phải gọi `WxEditorWindow::NodeRemoving(node)` trước.
- Thư mục gốc `D:\InputProcessor` đang ở `claude/editor-perf-metrics` và có file chưa theo dõi (`.agents/`, `skills-lock.json`, một số fixture trong `tests/assets`). Chưa rõ có cần giữ không; hỏi chủ repo trước khi dọn.
