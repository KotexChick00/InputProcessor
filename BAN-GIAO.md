# Bàn giao: nhánh Animation và đo hiệu năng (InputProcessor)

Cập nhật: 2026-12-22. Luật làm việc nằm ở `CLAUDE.md`, lịch sử luật ở `claude-changelog.md`; đọc hai file đó trước khi sửa code.

## 1. Tóm tắt

- Đo hiệu năng (FPS và thời gian nạp model trên thanh trạng thái Editor) **đã vào `master`** qua [PR 22](https://github.com/KotexChick00/InputProcessor/pull/22), merge commit `6bfe3f0`.
- Hệ thống Animation xong phần code và test, nằm ở nhánh `claude/animation-system` (commit code cuối: `28f0fe3`). Nhánh này **chỉ có trên máy, chưa push**, theo quyết định của chủ repo.
- Việc còn lại: gộp `master` mới vào `claude/animation-system` (có xung đột ở 6 file, xem mục 4), build và test lại, rồi mới mở PR.

## 2. Các nhánh

| Nhánh | Commit | Trên GitHub | Trạng thái |
|---|---|---|---|
| `master` | `6bfe3f0` | có | Đã có đo hiệu năng. Bản `master` ở máy còn ở `3bb4f0d`, cần cập nhật |
| `claude/animation-system` | `28f0fe3`, sau đó là commit file này | **không** | Nhánh làm tiếp. Hơn `master` 13 commit, thiếu 6 commit |
| `claude/editor-frame-statistics` | `55a8e4b` | có | Đã merge qua PR 22, không cần làm tiếp |
| `claude/editor-perf-metrics` | `61892d7` | có | Bản gộp cũ của cả hai chức năng, PR 21 đã đóng. Giữ để tham khảo khi gỡ xung đột |
| `claude/merge-perf-2252013-cc23c6` | `61892d7` | không | Cùng commit với nhánh trên |

`claude/animation-system` đang được checkout ở worktree `D:\InputProcessor\.claude\worktrees\merge-perf-2252013-cc23c6`. Xóa worktree không mất nhánh, nhưng mất các file chưa commit. Nhánh `2252013/AnTruong-Claude` (`0ed94ce`) đã nằm trọn trong `claude/animation-system`.

## 3. Nhánh Animation có gì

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

1. Trên `claude/animation-system`, chạy `git fetch origin` rồi `git merge origin/master`.
2. Gỡ xung đột. Nguyên tắc chung là **giữ cả hai bên**. Commit `61892d7` đã gộp sẵn hai chức năng, xem mẫu bằng `git show 61892d7:<file>` (riêng bản sửa Trigger `28f0fe3` chưa có ở đó):

   | File | Cách gỡ |
   |---|---|
   | `Editor/EditorApplication.cpp` | `OnLoopClient` cần cả khối `mFrameStatistics.AddFrame(...)` lẫn `mWindow->TickAnimationPanels(...)` |
   | `tests/test_editor.cpp` | Chỉ xung đột dòng chú thích `Covers:`; liệt kê đủ `AnimationEditing`, `AnimatorSelection`, `FrameStatistics` |
   | `CLAUDE.md` | Ba mục Visual Studio, Editor và danh sách target: ghép phần mô tả của hai bên |
   | `claude-changelog.md` | Giữ các dòng và mục của cả hai |
   | `msvc/Editor.vcxproj.filters`, `msvc/engine.vcxproj.filters` | File sinh tự động: lấy một bên, rồi chạy `py msvc/generate.py` để sinh lại |

3. Build và chạy đủ 5 bộ test (mục 5). Trong Editor, kiểm tra thanh trạng thái và panel Animation cùng hoạt động.
4. Khi chủ repo đồng ý, push nhánh và mở PR vào `master`. `CLAUDE.md` tách commit luật khỏi commit code, nên giữ cách tách đó nếu có sửa thêm.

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

Trên `28f0fe3`, bản MSVC Debug (**trước** khi gộp `master` mới):

- 5/5 bộ test đạt: `core`, `animation`, `engine_logic`, `editor`, `wx_integration`.
- Chủ repo tự chạy và xác nhận đúng: xóa node đang chỉnh, xóa node cha, File > New, đổi giữa hai model có Animator, kéo thanh thời gian / Preview / Add Key. Các bước này chạy trước khi tách nhánh.
- Chạy trong Editor trước `28f0fe3`: điều kiện Float, Int, Bool, Trigger chuyển state đúng; Parameter Defaults của Float, Int, Bool được khôi phục khi Stop.
- Bản sửa Trigger: kiểm bằng code tạm đổi giá trị qua sự kiện của lưới (đã bỏ trước khi commit).

Chưa kiểm tra:

- Click chuột thật vào ô Trigger sau bản sửa: bấm Play, tick Trigger, ô phải tự bỏ tick; tick lại một lần thì trigger bắn tiếp.
- Mở Editor bằng tay trên `claude/editor-frame-statistics`. Nhánh đó chỉ được build và chạy test tự động (4/4 đạt).
- Bản gộp Animation với `master` mới.

## 7. Cần biết khi làm tiếp

- Controller và clip **chỉ nằm trong bộ nhớ**, chưa có chức năng lưu: đóng Editor là mất.
- Transition tạo mới bật sẵn `Has Exit Time`, nên có thể tự chuyển state khi clip chạy hết. Muốn chỉ chuyển theo điều kiện thì bỏ tick ô này.
- Trong `AnimatorPanel::UpdateParameterValues`, dòng Float hoặc Int đang chọn cố ý không được cập nhật, để không ghi đè số đang gõ.
- Nơi nào hủy node phải gọi `WxEditorWindow::NodeRemoving(node)` trước.
- Thư mục gốc `D:\InputProcessor` đang ở `claude/editor-perf-metrics` và có file chưa theo dõi (`.agents/`, `skills-lock.json`, một số fixture trong `tests/assets`). Chưa rõ có cần giữ không; hỏi chủ repo trước khi dọn.
