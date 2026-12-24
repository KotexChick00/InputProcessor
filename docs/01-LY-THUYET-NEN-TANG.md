# 01 — Lý thuyết nền tảng đằng sau code

Tài liệu này giải thích **vì sao** code được viết như vậy: các khái niệm toán và thuật toán mà engine dựa vào, kèm chỗ chúng xuất hiện trong mã nguồn. Cấu trúc thư mục, luồng chạy và sơ đồ nằm ở [02-KIEN-TRUC-MA-NGUON.md](02-KIEN-TRUC-MA-NGUON.md).

Chứng minh, công thức chi tiết và ví dụ số nằm ở [03-TOAN-HOC-VA-VAT-LY-NEN-TANG.md](03-TOAN-HOC-VA-VAT-LY-NEN-TANG.md).

Quy ước: đường dẫn như `Core/ECS/...` tính từ thư mục gốc repo. Công thức dùng cột-vector (`v' = M · v`) như GLM và OpenGL.

## Mục lục

1. [Vòng lặp chính và thời gian](#1-vòng-lặp-chính-và-thời-gian)
2. [ECS: Entity – Component – System](#2-ecs-entity--component--system)
3. [Thứ tự chạy của system: sắp xếp topo](#3-thứ-tự-chạy-của-system-sắp-xếp-topo)
4. [Cây cảnh và phép biến đổi](#4-cây-cảnh-và-phép-biến-đổi)
5. [Đường ống đồ họa: từ đỉnh đến điểm ảnh](#5-đường-ống-đồ-họa-từ-đỉnh-đến-điểm-ảnh)
6. [Chiếu sáng Phong](#6-chiếu-sáng-phong)
7. [Trong suốt: alpha test và alpha blending](#7-trong-suốt-alpha-test-và-alpha-blending)
8. [Texture và hệ tọa độ UV](#8-texture-và-hệ-tọa-độ-uv)
9. [Quản lý bộ nhớ](#9-quản-lý-bộ-nhớ)
10. [Sự kiện và nhập liệu](#10-sự-kiện-và-nhập-liệu)
11. [Đọc model: từ file đến cây Node](#11-đọc-model-từ-file-đến-cây-node)
12. [Chọn vật thể và gizmo trong Editor](#12-chọn-vật-thể-và-gizmo-trong-editor)
13. [Camera của Editor](#13-camera-của-editor)
14. [Các mẫu thiết kế được dùng](#14-các-mẫu-thiết-kế-được-dùng)
15. [Giới hạn đã biết](#15-giới-hạn-đã-biết)

---

## 1. Vòng lặp chính và thời gian

Mọi chương trình tương tác theo thời gian thực đều là một vòng lặp: **nhận sự kiện → cập nhật trạng thái → vẽ → lặp lại**. Mỗi vòng là một *frame*. Trạng thái không được cập nhật theo "số frame" mà theo **thời gian trôi qua** giữa hai frame, gọi là `deltaTime`:

```
vị trí mới = vị trí cũ + vận tốc × deltaTime
```

Nhờ vậy vật thể di chuyển cùng tốc độ trên máy 30 FPS lẫn 144 FPS.

Trong `Application::BeginLoop` (`Core/Application/Application.cpp`):

- Đặt trần FPS: thời điểm frame tiếp theo là `prevFrameTime + 1/MaxFPS`.
- Chờ tới thời điểm đó bằng **hai pha**: `sleep_for(1 ms)` khi còn hơn 16 ms, rồi `yield()` cho tới sát hạn. Lý do: bộ hẹn giờ của hệ điều hành thô (khoảng 15,6 ms trên Windows), ngủ cho phần dư ngắn sẽ ngủ quá, lỡ v-sync và làm FPS giảm một nửa. Pha `yield` tốn CPU hơn một chút nhưng chính xác.
- `deltaTime = currentTime − prevFrameTime`, lưu vào singleton `Time`.

Thứ tự trong một frame: `BeginLoop` (chờ, `Time`, giải phóng bộ nhớ per-frame, `PollEvents`) → `OnLoopClient` → `SystemManager::Update(dt)` → `EndLoop` (`EndFrame` xóa trạng thái input theo frame, `SwapBuffers`).

`SwapBuffers` có lý do riêng: vẽ vào *back buffer* rồi hoán đổi với *front buffer* để màn hình không bao giờ hiện nửa frame (tránh xé hình).

## 2. ECS: Entity – Component – System

### Ý tưởng

Cách truyền thống là kế thừa: `Cube : Mesh : GameObject`. Hệ thống phân cấp lớp cứng nhắc khi cần "vật thể vừa có mesh vừa có đèn vừa có script". ECS thay bằng **hợp thành** (composition):

| Thành phần | Là gì | Trong code |
|---|---|---|
| Entity | Chỉ là một số định danh | `EntityID` (`size_t`), `Actor` là tay cầm bọc nó cùng số thế hệ |
| Component | Dữ liệu thuần, gắn vào entity | `TransformComponent`, `MeshComponent`, ... đều kế thừa `IComponent` |
| System | Logic chạy trên mọi component cùng loại | `ScriptSystem`, `AnimationSystem`, `RendererSystem` kế thừa `ISystem` |

Một vật thể là "entity có `Transform` + `Mesh` + `MeshMaterial`". Muốn nó phát sáng, thêm `PointLightComponent`; không cần sửa lớp nào.

### Lưu trữ theo kiểu hướng dữ liệu

`ComponentContainer<T>` (`Core/ECS/ComponentContainer.hpp`) lưu mọi component loại `T` liền kề nhau để duyệt nhanh (thân thiện với cache CPU):

- `mComponents`: `vector<T*>` đóng gói chặt, là thứ hệ thống duyệt.
- `mEntityToIndex`: bảng băm `EntityID → chỉ số` để tra component của một entity trong O(1) trung bình.
- Các đối tượng thật nằm trong `MemoryChunkManager` (xem [mục 9](#9-quản-lý-bộ-nhớ)): khối cố định, cấp phát và trả O(1).

**Xóa bằng swap-and-pop**: để xóa phần tử ở vị trí `i`, đưa phần tử cuối vào chỗ trống rồi `pop_back`. Giữ mảng liền kề, độ phức tạp O(1), đổi lại **thứ tự không ổn định** (code không được dựa vào thứ tự duyệt). Vì thế `ScriptSystem` copy danh sách `EntityID` trước khi chạy: script có thể thêm/xóa actor làm hỏng view đang duyệt.

### Định danh kiểu

`TypeIDGenerator<TFamily>::Get<T>()` cấp số 0, 1, 2, ... cho mỗi kiểu `T` thông qua một biến `static` cục bộ hàm. Không cần RTTI hay `typeid` để lập chỉ mục: ID nhỏ liên tiếp nên dùng được làm chỉ số `vector` (`SystemManager::mSystems`).

### Tái chế ID

`EntityManager` dùng hàng đợi FIFO các ID đã hủy: ID mới lấy từ ID **cũ nhất** bị hủy, để một con trỏ/ID còn sót ít có khả năng trỏ nhầm vào entity mới tạo ngay sau đó.

## 3. Thứ tự chạy của system: sắp xếp topo

Các system có thể phụ thuộc nhau (`AddDependency<TSystem, TDependency>`: `TDependency` chạy trước). Tập các ràng buộc là một **đồ thị có hướng**; thứ tự chạy hợp lệ là một **sắp xếp topo**, tồn tại khi và chỉ khi đồ thị **không có chu trình**.

`SystemManager::BuildExecutionOrder` dùng **thuật toán Kahn**:

1. Tính bậc vào (số phụ thuộc chưa chạy) của mỗi system.
2. Cho các system bậc vào 0 vào hàng đợi ưu tiên.
3. Lấy một system ra, đưa vào thứ tự, giảm bậc vào của những system phụ thuộc nó; cái nào về 0 thì vào hàng đợi.
4. Nếu cuối cùng số system trong thứ tự ít hơn tổng số, còn lại là những system nằm trong chu trình: báo lỗi, `Init()` trả `false`.

Khi nhiều system cùng sẵn sàng, hàng đợi là `priority_queue` theo bộ ba `(ESystemPriority, thứ tự đăng ký, typeID)`: giá trị ưu tiên nhỏ chạy trước (`High=100 < Medium=200 < Low=300 < Last=1000`), hòa thì đăng ký trước chạy trước. Vì vậy `ScriptSystem` (`Medium`) chạy trước `RendererSystem` (`Last`) mà không cần khai báo phụ thuộc. `AnimationSystem` cũng là `Medium`, nên `Application` khai báo rõ `AddDependency<AnimationSystem, ScriptSystem>()`: script đặt parameter trước, animator đọc sau.

Tắt máy theo thứ tự **ngược**: kẻ phụ thuộc bị hủy trước thứ nó phụ thuộc.

## 4. Cây cảnh và phép biến đổi

### Tọa độ đồng nhất

Dịch chuyển không phải phép nhân ma trận 3×3. Thêm một thành phần `w` để biểu diễn mọi phép biến đổi affine bằng ma trận 4×4: điểm có `w=1` (chịu dịch chuyển), vector hướng có `w=0` (không chịu). Code dùng điều này nhiều chỗ, ví dụ khi đổi tia chọn vật thể sang không gian cục bộ: gốc tia `w=1`, hướng tia `w=0` (`ViewportPicker.cpp`).

### TRS

Mỗi `TransformComponent` giữ **vị trí** (`vec3`), **góc quay** (`quat`), **tỉ lệ** (`vec3`), tất cả cục bộ so với cha. Ma trận cục bộ:

```
Local = T(position) · R(rotation) · S(scale)
```

Áp lên đỉnh theo thứ tự: co giãn → quay → dịch chuyển.

**Vì sao dùng quaternion thay vì góc Euler cho góc quay?** Tránh *gimbal lock*, nội suy và hợp góc quay gọn, và không tích lũy sai số kiểu ma trận. `SetRotationEuler` chỉ để nhập/hiển thị cho con người. Nhiều bộ góc cho cùng một phép quay, và từ quaternion chỉ lấy lại được góc Y trong ±90°, nên `TransformComponent` nhớ bộ góc ghi lần cuối: `GetRotationEuler` trả đúng nó khi phép quay còn khớp, còn nếu phép quay được đặt cách khác (`SetRotation`: gizmo, script, track quaternion) thì góc nhớ đi theo, lấy bộ tương đương gần góc trước nhất, nên nhiều bước xoay nhỏ cộng dồn được quá nửa vòng. Ở Y = ±90° (gimbal lock) phép quay chỉ cho biết x−z hoặc x+z: z giữ nguyên, x nhận phần thay đổi.

### Cây cảnh (scene graph)

`Node` (`Core/Scene/Node.hpp`) là cây sở hữu: cha giữ `Unique<Node>` của con, hủy cha hủy cả cây con. Ma trận thế giới là tích dọc đường từ gốc:

```
World(node) = World(cha) · Local(node)
```

Một node không có `TransformComponent` được coi là ma trận đơn vị; con của nó dùng transform của *tổ tiên gần nhất có transform*.

### Đổi cha mà giữ nguyên chỗ đứng

Với `keepWorldTransform = true` (`Node::AddChild`, `SetParent`, `Detach`), vị trí thế giới được lưu trước, rồi sau khi đổi cha tính lại transform cục bộ sao cho thế giới không đổi:

```
Local_mới = World(cha_mới)⁻¹ · World_cũ
```

(`TransformComponent::SetWorldMatrix`, các setter thế giới). Node không có `TransformComponent` (hoặc transform đang tắt) thì việc này áp cho các node con gần nhất có transform, nên cả cây con vẫn đứng yên. Phép phân rã ngược ma trận thành TRS **bỏ shear** (xiên) vì TRS không biểu diễn được.

### Tính lười có cờ bẩn và số phiên bản

Tính lại ma trận cho cả cây mỗi frame rất phí khi phần lớn không đổi. `TransformComponent` chỉ tính lại khi được hỏi *và* có thay đổi:

- `mDirty`: giá trị cục bộ đã đổi.
- Số phiên bản `mWorldVersion` tăng mỗi lần ma trận thế giới được tính lại; con ghi nhớ phiên bản của cha lần trước (`mParentVersionSeen`). Cha đổi thì phiên bản lệch, con tự biết cần tính lại mà cha không phải thông báo xuống.
- Phiên bản lấy từ **một bộ đếm toàn cục**, nên một transform mới được cấp ở đúng địa chỉ bộ nhớ vừa giải phóng của cha cũ vẫn có phiên bản khác.

Các getter vẫn `const`: chỉ ghi vào các trường `mutable` của bộ nhớ đệm.

### Ma trận pháp tuyến

Pháp tuyến không biến đổi bằng chính ma trận model. Nếu bề mặt bị co giãn không đều, véc-tơ pháp tuyến sẽ không còn vuông góc với bề mặt. Điều kiện `n' · (M·t) = 0` với mọi tiếp tuyến `t` dẫn tới:

```
n' = (M⁻¹)ᵀ · n        (uNormalMatrix = transpose(inverse(mat3(Model))))
```

Cần chuẩn hóa lại sau đó (shader làm điều này). Tỉ lệ bằng 0 làm `M` không có nghịch đảo; khi đó engine dùng chuyển vị của ma trận phụ hợp ([tài liệu 03](03-TOAN-HOC-VA-VAT-LY-NEN-TANG.md)).

### Hướng nhìn

Quy ước: **−Z là phía trước**, +X là bên phải, +Y là phía trên (`GetForward/GetRight/GetUp`). Camera nhìn dọc −Z cục bộ, đèn chiếu dọc −Z cục bộ. `LookAt` và `SetForward` đặt hướng theo thế giới.

Ba hướng này là các trục cục bộ sau khi đi qua ma trận model, rồi chuẩn hóa. Nhờ vậy đèn và camera dưới node cha có tỉ lệ âm hoặc không đều quay đúng theo mesh bên cạnh, như glTF quy định cho hướng đèn; khi đó ba hướng không nhất thiết vuông góc nhau. Ma trận không có nghịch đảo (tỉ lệ 0) thì chỉ dùng các phép quay. `GetWorldRotation` vẫn chỉ ghép các phép quay.

## 5. Đường ống đồ họa: từ đỉnh đến điểm ảnh

Một đỉnh đi qua các không gian sau (vertex shader trong `Core/Systems/Renderer/Opengl/OpenglDefaultShaders.hpp`):

```
gl_Position = uProjection · uView · uModel · vec4(aPosition, 1.0)
```

| Bước | Ma trận | Từ → đến | Nguồn |
|---|---|---|---|
| Model | `uModel` | cục bộ → thế giới | `TransformComponent::GetModelMatrix` |
| View | `uView` | thế giới → không gian camera | `glm::lookAt(vị trí, vị trí+forward, up)` trong `CameraComponent::GetViewMatrix` |
| Projection | `uProjection` | camera → clip | `glm::perspective` hoặc `glm::ortho` |
| Chia phối cảnh | `/ w` | clip → NDC (−1..1) | phần cứng |
| Viewport | | NDC → pixel | `RendererConfiguration::ViewPortOptions` |

**Phép chiếu phối cảnh** nhận `fovY`, tỉ lệ khung hình, mặt phẳng gần/xa. Vật xa nhỏ hơn vì chia cho `w` (tỉ lệ với khoảng cách). **Phép chiếu trực giao** giữ kích thước không đổi theo khoảng cách (`SetOrthographic(height, near, far)`, bề rộng = `height × aspect`). Tia nhìn của nó song song, nên hướng từ điểm tới người nhìn là một hằng số (`uViewDirection` trong shader lit), không tính từ vị trí camera.

**Tỉ lệ khung hình** lấy từ viewport trước mỗi frame (`RendererSystem::OnUpdate` gọi `SetViewportSize` nếu camera chưa từ chối), nên đổi kích thước cửa sổ không làm méo hình.

**Bộ đệm độ sâu (z-buffer)**: mỗi pixel nhớ khoảng cách gần nhất đã vẽ; mảnh mới chỉ ghi nếu gần hơn (`DepthPassFunc::Less`). Đây là cách vật rắn che nhau đúng mà không phải sắp xếp. Giới hạn của nó với vật trong suốt xem [mục 7](#7-trong-suốt-alpha-test-và-alpha-blending).

Thứ tự vẽ một frame (`RendererSystem::OnUpdate`): xóa màu + độ sâu → cập nhật khối đèn → vẽ vật đặc → vẽ vật trong suốt đã sắp xếp.

### Giảm số lần đổi trạng thái GPU

Đổi shader, nạp uniform là việc đắt. `RendererSystem` nhớ shader đang gắn (`BoundShader`) và chỉ gọi `Use()` khi đổi; camera và khối đèn chỉ nạp **một lần mỗi frame cho mỗi shader** (`mFrameUniformShaders`), vì một chương trình shader giữ nguyên uniform giữa các lần vẽ. Ngược lại `uModel`/`uNormalMatrix` nạp cho **mọi mesh**, vì chúng khác nhau từng mesh.

## 6. Chiếu sáng Phong

Vật liệu của file glTF, và của file định dạng khác có metallic, dùng shader PBR ([tài liệu 03](03-TOAN-HOC-VA-VAT-LY-NEN-TANG.md), mục 19); mọi vật liệu khác dùng Phong. Các mục về ba loại đèn và khối đèn dưới đây là chung cho cả hai.

Shader Phong tính màu mỗi pixel bằng tổng ba thành phần cho từng đèn (mô hình Phong, tính **theo pixel**, không phải theo đỉnh):

```
màu = ambient_cảnh · ambient_vật_liệu · base
    + Σ_đèn  bức_xạ · ( max(N·L, 0) · base  +  max(V·R, 0)^shininess · specular )
```

- `N`: pháp tuyến đã chuẩn hóa. `L`: hướng từ pixel tới đèn. `V`: hướng từ pixel tới camera. `R = reflect(−L, N)`: hướng phản xạ.
- **Ambient**: ánh sáng nền để vùng khuất không đen hẳn.
- **Diffuse** (khuếch tán, định luật Lambert): sáng tỉ lệ với cosin góc giữa pháp tuyến và hướng đèn.
- **Specular** (phản chiếu): vệt sáng; `shininess` càng lớn vệt càng nhỏ và sắc. Chỉ tính khi `N·L > 0`.
- `base` = `Diffuse` của vật liệu × texture × (màu đỉnh nếu bật). Mesh **không có pháp tuyến** (độ dài `vNormal` ≈ 0) được vẽ **không chiếu sáng**, đúng màu `base`.

### Ba loại đèn

| Loại | Hướng `L` | Suy giảm |
|---|---|---|
| Directional (mặt trời) | `−direction`, như nhau mọi nơi | không |
| Point | từ pixel tới vị trí đèn | theo khoảng cách |
| Spot | như point | theo khoảng cách × hình nón |

**Suy giảm theo khoảng cách** (hàm `Attenuation`): luật nghịch đảo bình phương ngoài đời thật không bao giờ về 0, nên đèn ảnh hưởng vô hạn. Code nhân thêm một **cửa sổ trơn** để về đúng 0 tại `range`:

```
ratio  = d / range
window = clamp(1 − ratio⁴, 0, 1)
atten  = window² / max(d², 0.0001)
```

Khoảng cách là **mét**, và mẫu là `d²` đúng như `KHR_lights_punctual` của glTF; `max` chỉ chặn chia cho 0 khi đèn cách bề mặt dưới 1 cm. Có `range` hữu hạn thì shader bỏ qua được các đèn ở xa.

**Hình nón của spot**: so `theta = dot(−L, hướng_đèn)` (cosin góc lệch) với cosin của góc nón ngoài và trong, rồi `t²` với `t = clamp((theta − cosOuter)/(cosInner − cosOuter), 0, 1)`, đúng mã tham khảo của `KHR_lights_punctual`. Trong nón trong: 1; ngoài nón ngoài: 0; giữa hai nón: giảm nhanh rồi thoải dần ra rìa. Vì dùng cosin nên so sánh được mà không phải gọi `acos` ở mỗi pixel.

**Cường độ**: màu đèn gửi lên GPU đã **nhân sẵn cường độ** (`GetRadiance()`).

### Khối đèn dùng chung (Uniform Buffer Object, std140)

Thay vì gửi từng đèn cho từng shader, `LightManager::BuildLightBlock` gom tối đa 4 directional + 16 point + 8 spot vào `LightBlockData`, `RendererSystem` tải **một lần mỗi frame** lên một UBO gắn ở điểm bind 0. Mọi shader khai báo `LightBlock` đều đọc chung.

**std140** là quy tắc bố cục bộ nhớ của GLSL cho UBO: `vec3` bị làm tròn thành 16 byte, mảng phần tử làm tròn lên 16 byte... Code né mọi bẫy đệm bằng cách **chỉ dùng `vec4`/`ivec4`**: kích thước C++ khớp bố cục GPU, và có `CORE_STATIC_ASSERT` kiểm tra lúc biên dịch. Ví dụ `w` của `PositionRange` mang `range`, `w` của `DirectionCosOuter` mang `cos(góc ngoài)`.

Số đèn tối đa phải **khớp** giữa `LightData.hpp` và độ dài mảng trong GLSL. Đèn vượt quá bị bỏ và chỉ ghi log một lần. Khi cảnh không có đèn nào và `mUseDefaultLight` bật, `LightManager` thêm một đèn directional mặc định để cảnh không tối đen.

## 7. Trong suốt: alpha test và alpha blending

Có **hai** kỹ thuật khác nhau, và code tách bạch chúng theo `alphaMode` của glTF (`Domain/Model/ImportedScene.hpp`: `AlphaMode`).

| `AlphaMode` | Kỹ thuật | Cách thực hiện |
|---|---|---|
| `Opaque` | không dùng alpha | bỏ qua alpha, vẽ đặc |
| `Mask` | **alpha test** | shader `discard` pixel có `alpha < AlphaCutoff` (cả shader độ sâu của bóng, nên bóng đúng hình phần đặc); vẫn ghi độ sâu, **không cần blending, không cần sắp xếp** |
| `Blend` | **alpha blending** | trộn với màu đang có sẵn trong framebuffer |

### Alpha test

Quyết định nhị phân: pixel hoặc ở lại hoặc bị bỏ. Phù hợp lá cây, hàng rào, lông thú dạng thẻ (fur cards). Rẻ, đúng với z-buffer, nhưng viền răng cưa.

### Alpha blending

Phương trình trộn (`SourceAlpha`, `OneMinusSourceAlpha` cho RGB):

```
C_kết quả = α_nguồn · C_nguồn + (1 − α_nguồn) · C_đích
```

Phép này **không giao hoán**: vẽ A rồi B khác vẽ B rồi A. Do đó vật trong suốt phải được vẽ **từ xa tới gần** (thuật toán người họa sĩ, *painter's algorithm*) để mỗi lớp trộn lên những gì ở sau nó. Hai hệ quả khác:

1. Vật trong suốt **kiểm tra độ sâu nhưng không ghi** (`DepthOperation::ReadOnly`, `RendererSystem::DrawMesh`). Nếu ghi, lớp gần sẽ chặn mất lớp xa vẽ sau.
2. Vật đặc phải vẽ **trước** hết, để lớp trong suốt có gì đó mà trộn lên.

`RendererSystem::OnUpdate` làm đúng theo đó:

1. Nhóm 1: duyệt mọi mesh; mesh có `MeshConfigComponent` bật blending thì để sang bên (kèm khoảng cách bình phương tới camera), còn lại vẽ ngay.
2. Nhóm 2: sắp xếp phần để sang bên theo `RenderOrder` tăng dần, **rồi** khoảng cách giảm dần (xa trước). Vẽ theo thứ tự đó.

Khoảng cách tính từ **tâm hộp bao** của mesh (`MeshComponent::GetBoundsCenter`, đưa sang thế giới bằng ma trận model) tới camera, dùng **bình phương** để khỏi phải khai căn. `RenderOrder` cho phép ép thứ tự bất chấp khoảng cách: lưới nền của Editor dùng `−1` để luôn nằm dưới các gizmo. Với camera trực giao, "xa trước" là **độ sâu** dọc hướng nhìn (các tia nhìn song song), không phải khoảng cách tới điểm đặt camera.

Danh sách tạm này nằm trong bộ nhớ **per-frame** (xem [mục 9](#9-quản-lý-bộ-nhớ)), không `new` mỗi frame.

> **Giới hạn cố hữu.** Sắp xếp theo *tâm* chỉ xấp xỉ: hai mesh trong suốt cắt nhau hoặc một mesh lớn bao quanh mesh khác có thể vẫn trộn sai. Giải pháp chính xác (order-independent transparency) đắt hơn và nằm ngoài phạm vi.

### Alpha trong texture không tự bật blending

Một texture RGBA có kênh alpha **không** có nghĩa vật liệu trong suốt. Đây là bài học từ con sói: tấm lông có alpha trong texture nhưng `alphaMode` là `MASK` hoặc `OPAQUE`. Nếu tự suy ra blending từ kênh alpha, mesh đặc bỗng bị trộn và hiện sai. Vì vậy chỉ `alphaMode`/độ mờ của vật liệu quyết định (xem [mục 11](#11-đọc-model-từ-file-đến-cây-node)).

## 8. Texture và hệ tọa độ UV

Mỗi đỉnh mang tọa độ texture `(u, v)` ∈ [0,1]² chỉ ra điểm của ảnh cần lấy mẫu. Vấn đề: **gốc của v** không thống nhất.

- OpenGL coi gốc ảnh ở **dưới-trái**.
- Ảnh PNG/JPG lưu từ **trên xuống**.
- glTF đặt gốc UV ở **trên-trái**.
- OBJ và PLY đặt gốc ở **dưới-trái**, như OpenGL. Assimp cũng thống nhất về **dưới-trái**.

Hai chỗ lật có sẵn trong pipeline: importer (`GltfMeshReader` lật V của glTF; `ObjSceneImporter` và `PlySceneImporter` giữ nguyên; Assimp, cho các định dạng còn lại, đã trả về gốc dưới-trái) và `OpenglTexture::FromFile` (lật ảnh khi nạp bằng stb). Cộng lại là đã đúng. Nếu importer của ta còn bật `aiProcess_FlipUVs` thì lật **lần thứ ba** → ảnh đảo ngược, thân sói đen. Vì thế `AssimpSceneImporter` **không** dùng `FlipUVs`; quy tắc này nằm trong CLAUDE.md và được test bảo vệ (`SceneImportTextureCoordinates`).

### Tìm file texture

File FBX thường ghi **đường dẫn tuyệt đối trên máy tác giả**, không tồn tại trên máy khác. `TexturePathResolver::Resolve` thử lần lượt: đường dẫn gốc (tương đối so với thư mục model) → chỉ tên file cạnh model → tên file trong thư mục `textures` cạnh model. `SceneImportTextureFallback` kiểm tra. Tên không phải UTF-8 (file MTL, 3DS cũ) được đọc theo Latin-1.

Resource manager còn lưu **một texture cho mỗi đường dẫn** (`mTexturePathCache`), nên nhiều mesh dùng chung ảnh không nạp lại.

### Normal map và không gian tiếp tuyến

Normal map lưu một pháp tuyến cho mỗi điểm ảnh, để bề mặt phẳng được chiếu sáng như có chi tiết lồi lõm; hình dạng mesh không đổi. Pháp tuyến đó nằm trong **không gian tiếp tuyến** của bề mặt: X theo chiều U tăng (tangent `T`), Y theo chiều V tăng (bitangent `B`), Z theo pháp tuyến `N` của mesh. Shader đổi về thế giới bằng `N' = normalize(x·T + y·B + z·N)`.

- Đỉnh chỉ lưu `T` và một dấu `w` (±1): `B = cross(N, T)·w`. Dấu cần thiết vì UV có thể bị lật gương (hai nửa nhân vật dùng chung một nửa ảnh).
- Người làm model "nướng" normal map theo một cách tính tangent cụ thể, nên engine phải tính giống. Tangent có trong file thì giữ nguyên; thiếu thì `MeshTangentGenerator` tính bằng **MikkTSpace**, chuẩn mà glTF quy định. Không dùng `aiProcess_CalcTangentSpace` của Assimp: bitangent của nó ngược chiều V.
- Ở đường nối của UV lật gương, một đỉnh cần hai tangent ngược nhau, nên bộ sinh **tách đôi** đỉnh đó. Vì vậy số đỉnh sau khi nạp có thể nhiều hơn trong file.

## 9. Quản lý bộ nhớ

Cấp phát động (`new`/`malloc`) chậm, gây phân mảnh và không dự đoán được. Engine có ba bộ cấp phát chuyên dụng (`Core/Memory/`), mỗi bộ đánh đổi tính linh hoạt lấy tốc độ:

| Bộ cấp phát | Cách hoạt động | Cấp phát | Giải phóng | Dùng cho |
|---|---|---|---|---|
| `LinearAllocator` | con trỏ "bump" chỉ tiến lên | O(1) | chỉ `Clear()` cả khối | dữ liệu **một frame** |
| `StackAllocator` | ngăn xếp, giải phóng theo LIFO | O(1) | O(1), phải ngược thứ tự | cấp phát có vòng đời lồng nhau |
| `PoolAllocator` | khối kích thước cố định, danh sách trống | O(1) | O(1), **thứ tự bất kỳ** | nhiều đối tượng cùng cỡ |

- `MemoryManager` sở hữu một `LinearAllocator` per-frame được `Update()` xóa mỗi frame (`Application::BeginLoop` gọi), và một `StackAllocator`. Giải phóng sai thứ tự trên stack **được hoãn** cho tới khi mọi thứ phía trên đã được giải phóng; `DetectMemoryLeak()` cảnh báo các cấp phát chưa trả.
- `MemoryChunkManager` cấp từng khối cố định từ các `MemoryChunk` (mỗi chunk bọc một `PoolAllocator`), và tạo chunk mới trên stack khi tất cả đã đầy. `Free` tìm chunk sở hữu bằng `Contains(địa chỉ)`.
- `ComponentContainer<T>` dùng `MemoryChunkManager` (64 component mỗi chunk), nên component cùng loại nằm sát nhau trong bộ nhớ.
- Bộ nhớ per-frame dùng cho danh sách vật trong suốt trong `RendererSystem` (`AllocateOnPerframe`): tạo mỗi frame, không cần giải phóng riêng.

Tài nguyên GPU thì khác: phải được giải phóng **khi context OpenGL còn hiệu lực**. Vì vậy `Application::Shutdown` đi theo thứ tự: hủy system → xóa component (giải phóng buffer của `MeshComponent`) → hủy `IRendererPlatform` → đóng cửa sổ.

## 10. Sự kiện và nhập liệu

Có **hai đường** lấy đầu vào, đều xuất phát từ cửa sổ:

1. **Polling** (hỏi trạng thái): `Application::GetInput()` trả `InputState` chứa `KeyboardInput*`, `MouseInput*`. Script hỏi mỗi frame: `CheckIsHeld(key)`, `CheckIsSinglePressed(key)`, `CheckIsReleased(key)`. Hợp với điều khiển liên tục (WASD).
2. **Sự kiện** (được báo): `EventDispatcher` theo mẫu **Observer**. Client đăng ký `AddEventListener<T>(callback)`. Hợp với hành động rời rạc (đổi kích thước cửa sổ).

Cửa sổ (`IWindow`) báo sự kiện **thô** bằng kiểu riêng của nó (`WindowKeyboardKey`, ...). `Application::SetupEvents` **dịch** sang kiểu dùng chung (`KeyboardKey`, `MouseButton`, ...) rồi `Notify`. Lớp dịch này che giấu backend: đổi thư viện cửa sổ không đụng tới code client.

`EventDispatcher` lập chỉ mục theo `typeid(T).name()`. Một callback trả `true` để **dừng lan truyền** (sự kiện đã được xử lý).

**Nhấn-nhả trong cùng một frame.** Một cú nhấp nhanh có thể có cả `down` lẫn `up` giữa hai lần `PollEvents`. Nếu chỉ lưu trạng thái hiện tại thì sẽ mất cú nhấp. Lớp input giữ cờ "vừa nhấn trong frame này" (`mPressedThisFrame`) riêng với trạng thái đang giữ; cờ bị xóa khi `Update()` chạy trong `EndFrame`, và auto-repeat khi giữ phím không tính là lần nhấn mới (test `WxInputTapWithinOneFrame`).

## 11. Đọc model: từ file đến cây Node

Pipeline nhập model (`Domain/Model/`):

```
file .gltf/.glb → GltfReader → GltfDocument → GltfSceneImporter ┐
file .obj       → ObjReader  → ObjDocument  → ObjSceneImporter  ┤
file .ply       → PlyReader  → PlyDocument  → PlySceneImporter  ┤
file .stl       → StlReader  → StlDocument  → StlSceneImporter  ┤
file khác       → Assimp → aiScene → AssimpSceneImporter        ┤
  → ImportedScene (dữ liệu trung gian, không phụ thuộc engine)
  → ModelNodeBuilder → cây Node (Transform + Mesh + MeshMaterial + đèn)
```

Tách `ImportedScene` ra giữa có lý do: importer (phụ thuộc định dạng file, và Assimp hoặc RapidJSON) và builder (phụ thuộc ECS) không biết nhau; dễ test từng bước, và mọi importer dùng chung mọi bước phía sau.

- **Giữ nguyên cây node**: transform cục bộ của file được giữ (`ImportedNode`), **không** nướng vào đỉnh. Nhờ vậy Editor cho phép di chuyển từng bộ phận.
- **Phân rã ma trận**: ma trận 4×4 của node được tách thành TRS. Nếu file có shear mà TRS không biểu diễn được, `HasShear = true` và shear bị bỏ.
- **Quá nhiều node**: ECS có giới hạn component, nên khi số entity cần dựng vượt `maxEntities`, scene bị **gộp thành một node** (`Flattened`), đỉnh/đèn được biến đổi sang tọa độ thế giới.
- **Hai loại vật liệu** (`ImportedMaterial::Shading`): vật liệu glTF là `Pbr`, giữ đủ màu nền, metallic, roughness, normal, occlusion, emissive và `KHR_materials_unlit`. FBX, OBJ và các định dạng khác là `Pbr` khi file có hệ số metallic hoặc map metalness/roughness, còn lại là `Phong`: màu diffuse, texture màu, specular, shininess và emissive lấy từ file. Hai ngoại lệ của glTF cũng là `Phong`: vật liệu do engine xuất từ Phong (có khối trong `extras.InputProcessor`) và vật liệu chỉ có `KHR_materials_pbrSpecularGlossiness`.
- **`alphaMode`**: importer glTF đọc thẳng từ JSON; `AssimpSceneImporter` đọc qua `AI_MATKEY_GLTF_ALPHAMODE` / `AI_MATKEY_GLTF_ALPHACUTOFF`. Định dạng không có khóa này (FBX): `Blend` nếu độ mờ < 1, còn lại `Opaque`. Độ mờ chỉ lấy từ `AI_MATKEY_OPACITY` (thiếu thì là 1), **không** lấy từ alpha của màu diffuse: COLLADA để alpha đó bằng 0 ở vật liệu đặc, lấy nhầm thì model vô hình. `.obj` không qua Assimp: `ObjSceneImporter` lấy độ mờ từ `d` của file MTL (không có `d` thì `1 − Tr`), rồi theo cùng quy tắc `Blend`/`Opaque`.
- **Chỉ giữ tam giác**: `aiProcess_Triangulate` không đổi điểm và đường thành tam giác, nên một mesh có thể lẫn các mặt 1 hoặc 2 chỉ số. Importer bỏ các mặt đó cùng những đỉnh chỉ chúng dùng; mesh không còn tam giác nào thì bị bỏ qua kèm cảnh báo, phần còn lại của file vẫn nạp.
- **Vật liệu → thành phần**: `ModelNodeBuilder::AddMesh` luôn tạo `MeshComponent` + `MeshMaterialComponent` (`PbrMaterialData` hoặc `PhongMaterialData`); chỉ khi `Blend` mới thêm `MeshConfigComponent` bật blending; `Mask` chỉ đặt `AlphaCutoff`.
- **Tầng**: `Core/` chỉ biết `AlphaCutoff` (một số thực), không biết `AlphaMode`. `Domain/` dịch khái niệm của file sang số cho `Core/`.

Mesh có đúng một cái thì nằm ngay trên node; nhiều mesh thì mỗi cái là một node con. Cùng quy tắc cho đèn.

## 12. Chọn vật thể và gizmo trong Editor

### Chọn bằng tia (ray picking)

Bấm chuột vào viewport phải ra được node ở dưới con trỏ (`Editor/Viewport/ViewportPicker.cpp`):

1. **Bỏ chiếu** (unproject): đổi vị trí chuột thành tọa độ NDC `(x, y)`, lấy hai điểm `(x, y, −1)` (mặt gần) và `(x, y, +1)` (mặt xa), nhân với `(Projection · View)⁻¹`, chia cho `w`. Hiệu hai điểm là hướng tia.
2. **Đưa tia vào không gian cục bộ** của từng mesh bằng `Model⁻¹` (gốc tia `w=1`, hướng `w=0`). Làm vậy hộp bao **trục song song** (AABB) luôn đúng dù node đã quay hoặc co giãn; không phải dựng hộp xoay.
3. **Giao tia–AABB bằng phương pháp "slab"**: với mỗi trục, tia vào và ra khỏi hai mặt phẳng song song tại các tham số `t₁, t₂`. Giao tập hợp ba khoảng `[min(t₁,t₂), max(t₁,t₂)]`; có va chạm khi `tvào ≤ tra` và `tra ≥ 0`.
4. Chọn mesh có `tvào` nhỏ nhất (gần nhất).

Đơn giản và nhanh, nhưng chọn theo **hộp bao**, không theo từng tam giác, nên có thể chọn trúng ở góc trống của hộp. Camera nằm trong hộp của một mesh (ví dụ một căn phòng) thì khoảng cách tới mesh đó tính tới chỗ tia ra khỏi hộp, nên vẫn chọn được đồ vật ở trong.

Quy tắc **nhấp (không kéo)**: chọn chỉ khi nhấn rồi nhả mà chuột không dịch quá `ClickDragThreshold` (4 pixel; `mClickPending`, `mClickStart` trong `EditorApplication`), để thao tác kéo không vô tình đổi vùng chọn. Nhấn vào tay cầm gizmo thì bắt đầu kéo gizmo thay vì chọn.

### Gizmo: kéo theo trục

Kéo mũi tên dịch chuyển phải đổi chuyển động 2D của chuột thành dịch chuyển 1D dọc một trục 3D. Cách làm (`TransformGizmo`): tạo tia từ chuột và tìm điểm trên **đường thẳng trục** gần tia nhất, tức bài toán **điểm gần nhất giữa hai đường thẳng chéo nhau**. Tham số dọc trục của điểm đó khi bắt đầu kéo và hiện tại cho ra độ dịch.

- **Xoay**: tia cắt **mặt phẳng vuông góc trục xoay** đi qua tâm; góc giữa hai hướng (tâm → điểm cắt) trước và sau là góc xoay.
- **Kích thước không đổi trên màn hình**: kích thước thế giới của tay cầm tỉ lệ với khoảng cách tới camera, nên gần hay xa nó đều to như nhau.
- **Bước nhảy**: giữ Ctrl để làm tròn (0,25 m; 0,1 tỉ lệ; 15°).
- Gizmo là **actor ngoài cây cảnh**: mesh màu đỉnh + `MeshConfigComponent` tắt kiểm tra độ sâu để luôn nổi lên trên, và không bao giờ bị chọn, lưu hay liệt kê.

### Lưới nền

`GridGizmo` vẽ **một quad** theo camera trên mặt phẳng y = 0, còn các đường kẻ được **fragment shader tìm theo từng pixel**: đường chống răng cưa, bề rộng không đổi trên màn hình, mức lưới (1, 10, 100 m) mờ dần khi ô quá nhỏ, và mờ theo khoảng cách. Rẻ hơn nhiều so với vẽ hàng nghìn đoạn thẳng.

## 13. Camera của Editor

`EditorCameraScript` điều khiển bằng **tọa độ cầu** quanh một **điểm trục** (pivot): `yaw` quanh +Y, `pitch` lên xuống, `distance` tới pivot. Vị trí camera:

```
vị_trí = pivot − forward(yaw, pitch) · distance
```

- **Bay (Fly)**: giữ chuột phải để nhìn quanh, WASD di chuyển, Q/E xuống/lên; di chuyển mang pivot theo.
- **Quỹ đạo (Orbit)**: chuột giữa xoay quanh pivot; Shift + chuột giữa dịch ngang; con lăn phóng to về pivot.
- **Focus** (phím F): đặt pivot vào tâm hộp bao thế giới của node chọn (`NodeBounds::GetWorldBounds`), `distance` sao cho hình cầu bán kính bằng nửa đường chéo hộp nằm vừa khung nhìn. Node không có mesh thì dùng vị trí và cỡ của transform.

Script chỉ sửa `TransformComponent` của actor camera; `CameraComponent` đọc từ đó. Đây là mẫu chung: **script đổi dữ liệu, system đọc dữ liệu**.

Thư viện `Domain/Camera` (`OrbitCamera`, `InputMap`, máy trạng thái `Idle/Orbiting/Panning/Dollying`) là phiên bản cũ độc lập, hiện chỉ được test và `examples/gltf_viewer.cpp` (không còn được build) dùng; Editor dùng `EditorCameraScript`. `OrbitCamera` là camera "đĩa quay" (turntable), không phải arcball: elevation bị kẹp trong (−90°, 90°) nên không lật qua đỉnh.

## 14. Các mẫu thiết kế được dùng

| Mẫu | Chỗ dùng | Vì sao |
|---|---|---|
| **Entity–Component–System** | `Core/ECS` | hợp thành thay vì kế thừa; dữ liệu liền kề |
| **Facade** | `Actor`, `Node` | một tay cầm gọn che các `ComponentManager` |
| **Singleton** | `ComponentManager`, `EntityManager`, `SystemManager`, `Time`, `CameraManager`, `LightManager`, `GlobalMemoryManager`, `AnimatablePropertyRegistry` | trạng thái toàn cục của engine, truy cập tại chỗ |
| **Factory + Spec** | `WindowPlatformFactory`, `RendererPlatformFactory`, `LoggerFactory`; `KeyInterpolationFactory`, `AnimatorConditionFactory` | chọn backend hoặc thuật toán qua enum `*Spec`; hai factory nền tảng có thêm `Injection` cho test |
| **Strategy** | `IMaterialData::ApplyMaterial`, `IRendererPlatform`, `IWindow`, `IKeyInterpolation`, `IAnimatorCondition` | thay thuật toán/backend mà không đổi chỗ gọi |
| **Registry** | `AnimatablePropertyRegistry` | animate một trường mới bằng một lần đăng ký, không sửa hệ thống Animation |
| **Template Method** | `Script::OnCreate/OnUpdate/OnDestroy`, `ISystem` | khung vòng đời cố định, client điền phần thân |
| **Observer** | `EventDispatcher`, callback của `IWindow` | tách bên phát khỏi bên nghe |
| **Visitor** | `IWindowVisitor` | chạm tới cửa sổ cụ thể (ImGui) không phải ép kiểu |
| **State** | `OrbitCamera/States` | mỗi chế độ chuột là một trạng thái |
| **RAII / sở hữu rõ ràng** | `Unique<T>`, `Shared<T>`, con trỏ thô = mượn | không rò rỉ, ai sở hữu thì ai hủy |
| **Dependency Injection** | `InjectedWindow`, `InjectedRendererPlatform` | test và Editor cắm cửa sổ/renderer riêng |

**Phân tầng**: `Core/` ← `Domain/` ← `Editor/`. Mỗi tầng chỉ biết tầng bên trái. Ràng buộc này giữ cho engine tái dùng được và test chạy không cần cửa sổ hay GPU (xem CLAUDE.md, "Design principle").

## 15. Giới hạn đã biết

- **Chưa có morph target.**
- **Chưa vẽ điểm và đường.** File chỉ có điểm hoặc đường (đám mây điểm PLY, đường OBJ) không hiện gì.
- **Chưa đọc texture opacity riêng của FBX, OBJ.**
- **Ánh sáng môi trường chỉ có khi cảnh có skybox** và chỉ cho PBR ([tài liệu 02](02-KIEN-TRUC-MA-NGUON.md), mục IBL). Không có skybox thì kim loại chỉ phản chiếu đèn và một màu ambient, nên trông tối và phẳng hơn trong trình xem của Khronos. Vật liệu FBX, OBJ không có metallic vẫn là Phong.
- **Trong suốt chỉ sắp xếp theo mesh**, không theo tam giác.
- **OBJ, STL, PLY, 3DS không ghi đơn vị**: 1 đơn vị của file được coi là 1 m. Model làm bằng mm hay cm sẽ to gấp 1000 hoặc 100 lần; sửa bằng Scale của node gốc.
- **Chọn theo hộp bao**, không theo tam giác.
- **Chỉ backend OpenGL 4.1** (enum có `DirectX`, `Vulkan` nhưng chưa cài đặt) và **chỉ cửa sổ wxWidgets**.
- **Chưa có build Release hay CI**; test chỉ chạy tay trên Debug.
