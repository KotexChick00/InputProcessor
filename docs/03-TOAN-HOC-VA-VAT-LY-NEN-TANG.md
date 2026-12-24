# 03 — Toán học và vật lý nền tảng

Tài liệu này đi sâu vào **toán và vật lý** mà dự án thực sự dùng, có chứng minh ngắn và ví dụ số, kèm chỗ chúng xuất hiện trong code. Phần "vì sao thiết kế như vậy" nằm ở [01-LY-THUYET-NEN-TANG.md](01-LY-THUYET-NEN-TANG.md); cấu trúc mã ở [02-KIEN-TRUC-MA-NGUON.md](02-KIEN-TRUC-MA-NGUON.md).

> **Phạm vi thật của "vật lý" trong dự án.** Engine **không có** mô phỏng vật lý động lực học: không va chạm, trọng lực, rigid body hay lực. "Vật lý" ở đây là (a) **quang học hình học**: ánh sáng truyền thẳng, nghịch đảo bình phương, định luật cosin Lambert, định luật phản xạ, trộn màu trong suốt; và (b) **động học đơn giản**: chuyển động theo vận tốc nhân thời gian (camera bay, thu phóng). Tài liệu chỉ nói những gì có trong code.

Các con số ví dụ dưới đây được tính lại bằng script (Python/NumPy) khi viết tài liệu.

## Mục lục

**Toán học**

1. [Quy ước hệ tọa độ](#1-quy-ước-hệ-tọa-độ)
2. [Vector](#2-vector)
3. [Ma trận và phép biến đổi affine](#3-ma-trận-và-phép-biến-đổi-affine)
4. [Quaternion](#4-quaternion)
5. [Phép chiếu và bộ đệm độ sâu](#5-phép-chiếu-và-bộ-đệm-độ-sâu)
6. [Hình học giao cắt](#6-hình-học-giao-cắt)
7. [Tham số hóa mặt cong](#7-tham-số-hóa-mặt-cong)
8. [Nội suy và hàm làm mượt](#8-nội-suy-và-hàm-làm-mượt)
9. [Số dấu phẩy động](#9-số-dấu-phẩy-động)
10. [Độ phức tạp thuật toán](#10-độ-phức-tạp-thuật-toán)

**Vật lý**

11. [Ánh sáng như tia và định luật nghịch đảo bình phương](#11-ánh-sáng-như-tia-và-định-luật-nghịch-đảo-bình-phương)
12. [Định luật cosin Lambert và phản xạ khuếch tán](#12-định-luật-cosin-lambert-và-phản-xạ-khuếch-tán)
13. [Định luật phản xạ và thành phần phản chiếu Phong](#13-định-luật-phản-xạ-và-thành-phần-phản-chiếu-phong)
14. [Suy giảm theo khoảng cách có cửa sổ](#14-suy-giảm-theo-khoảng-cách-có-cửa-sổ)
15. [Đèn chiếu hình nón](#15-đèn-chiếu-hình-nón)
16. [Màu, alpha và trộn lớp](#16-màu-alpha-và-trộn-lớp)
17. [Camera như máy ảnh lỗ kim](#17-camera-như-máy-ảnh-lỗ-kim)
18. [Động học và thời gian](#18-động-học-và-thời-gian)
19. [Vật liệu PBR metallic-roughness](#19-vật-liệu-pbr-metallic-roughness)

[Bảng công thức tra nhanh](#bảng-công-thức-tra-nhanh) · [Giới hạn của mô hình](#giới-hạn-của-mô-hình) · [Tài liệu tham khảo](#tài-liệu-tham-khảo)

---

# Phần A — Toán học

## 1. Quy ước hệ tọa độ

| Quy ước | Giá trị | Nơi thể hiện |
|---|---|---|
| Hệ tay | **phải** (right-handed) | `glm::lookAt`, `glm::perspective` mặc định của GLM |
| Trục lên | +Y | `TransformComponent::GetUp`, `LookAt(..., up = (0,1,0))` |
| Hướng "phía trước" | **−Z** | `GetForward`; camera và đèn nhìn/chiếu theo −Z cục bộ |
| Bên phải | +X | `GetRight` |
| Vector | **cột**: `v' = M · v` | GLM và GLSL |
| Bố cục ma trận | cột chính (column-major) | `m[cột][hàng]`; cột 3 là phần dịch chuyển (`model[3]`) |
| NDC | x, y, z ∈ [−1, 1] | OpenGL |
| Gốc pixel của chuột | **trên-trái**, y hướng xuống | nên phải lật y khi đổi sang NDC |
| Gốc ảnh texture / UV | **dưới-trái** | xem [01, mục 8](01-LY-THUYET-NEN-TANG.md#8-texture-và-hệ-tọa-độ-uv) |

Hệ tay phải nghĩa là: nếu +X chỉ sang phải và +Y chỉ lên thì +Z chỉ **về phía người nhìn** (ra khỏi màn hình). Vì thế "phía trước" của camera là −Z.

### Đơn vị đo

Mọi đại lượng dùng hệ **SI**. Editor hiện đơn vị ngay sau giá trị.

| Đại lượng | Đơn vị | Ghi chú |
|---|---|---|
| Độ dài, vị trí, tầm đèn, near/far | mét (m) | model được đổi sang mét khi nhập (tài liệu 02, mục nhập model) |
| Thời gian | giây (s) | `Time`, key của animation; thanh trạng thái ghi ms |
| Góc | radian (rad) trong code | Editor hiện độ (°), là đơn vị ngoài SI được phép dùng cùng SI |
| Cường độ đèn Point, Spot | candela (cd) | như `KHR_lights_punctual` của glTF |
| Cường độ đèn Directional | lux (lx) | độ rọi trên mặt vuông góc với tia |

Không có đơn vị SI: tỉ lệ, màu, độ mờ, `shininess`, metallic, roughness, emissive strength là số thuần; phơi sáng tính bằng EV, mỗi bậc gấp đôi.

## 2. Vector

Một vector `v = (x, y, z)` vừa là điểm vừa là hướng (xem tọa độ đồng nhất ở mục 3).

**Độ dài và chuẩn hóa**: `|v| = √(x²+y²+z²)`, `v̂ = v/|v|`. Chuẩn hóa vector độ dài ~0 sinh `NaN`; code luôn kiểm tra trước (`dot(v,v) > 0`, `LightManager` thay hướng bằng "xuống dưới", shader dùng `max(d, 1e-4)`).

**Tích vô hướng (dot)**: `a·b = |a||b| cos θ`.

- Hai vector đơn vị: `a·b = cos θ` — cách rẻ nhất để lấy góc mà không cần `acos`.
- `a·b = 0` ⇔ vuông góc. `a·b < 0` ⇔ góc tù.
- **Hình chiếu** của `a` lên hướng đơn vị `n`: `(a·n) n`.
- Chỗ dùng trong code: `max(N·L, 0)` (Lambert), `V·R` (phản chiếu), `dot(−L, hướng đèn)` (nón spot), `dot(điểm − camera, forward)` (độ sâu theo trục nhìn), `dot(v, v)` thay cho `|v|²` để tránh căn.

**Tích có hướng (cross)**: `a×b` vuông góc với cả `a` và `b`, `|a×b| = |a||b| sin θ`, chiều theo quy tắc bàn tay phải.

- Dựng hệ trục: `right = up × back`, `realUp = back × right` (`TransformComponent::SetForward`).
- Dấu của góc quay: `(a×b)·n` cho biết `a` quay tới `b` theo chiều thuận hay nghịch quanh `n` (gizmo xoay).
- Không giao hoán: `a×b = −(b×a)`.

**Phản xạ**: vector tới `I` phản xạ qua mặt có pháp tuyến đơn vị `N`:

```
R = I − 2 (N·I) N
```

Chứng minh: phân `I` thành phần song song `(N·I)N` và vuông góc `I − (N·I)N` với pháp tuyến. Phản xạ đảo dấu thành phần song song, giữ thành phần vuông góc: `R = I − (N·I)N − (N·I)N`. Shader gọi `reflect(−L, N)` với `L` hướng tới đèn nên `I = −L` và `R = 2(N·L)N − L`.

## 3. Ma trận và phép biến đổi affine

### Tọa độ đồng nhất

Dịch chuyển `p' = p + t` không phải phép nhân ma trận 3×3. Thêm thành phần `w`:

```
┌ A  t ┐   ┌ p ┐   ┌ A·p + t·w ┐
└ 0  1 ┘ · └ w ┘ = └     w     ┘
```

Điểm có `w = 1` (chịu dịch chuyển); vector hướng có `w = 0` (không chịu). Một ma trận 4×4 như vậy gọi là **affine**. Ví dụ trong code: gốc tia dùng `w=1`, hướng tia `w=0` khi đưa vào không gian cục bộ (`ViewportPicker`).

### Ba phép cơ bản

```
T(t) = ┌ I  t ┐      S(s) = diag(sx, sy, sz, 1)      R: ma trận trực chuẩn 3×3, det = +1
       └ 0  1 ┘
```

`TransformComponent` hợp lại thành:

```
Local = T · R · S      (áp lên đỉnh: co giãn trước, rồi quay, rồi dịch chuyển)
```

Phép nhân ma trận **không giao hoán**: `T·R ≠ R·T`. Quay rồi dịch khác dịch rồi quay: đảo thứ tự làm vật quay quanh gốc thay vì quay quanh chính nó.

### Cây cảnh là tích ma trận

```
World(node) = World(cha) · Local(node)
```

Phép nhân kết hợp, nên mỗi node chỉ cần ma trận của cha. Đổi cha mà giữ nguyên chỗ đứng cần nghịch đảo:

```
Local_mới = World(cha_mới)⁻¹ · World_cũ
```

### Nghịch đảo

- Phép quay: `R⁻¹ = Rᵀ` (trực chuẩn).
- `S⁻¹ = diag(1/sx, 1/sy, 1/sz)` — chia cho 0 nếu scale = 0, nên ma trận suy biến, không có nghịch đảo. `TransformComponent::HasInverse` kiểm định thức trước khi nghịch đảo: dưới node cha như vậy, `SetWorldPosition` và `SetWorldMatrix` không đổi gì; picking thử tia với hộp bao trong không gian thế giới.
- Với `M = T·R·S`: `M⁻¹ = S⁻¹ · Rᵀ · T⁻¹` (thứ tự đảo ngược).

### Ma trận pháp tuyến (chứng minh)

Pháp tuyến không biến đổi bằng `M`. Giả sử `t` là một tiếp tuyến của bề mặt tại điểm đó, `n` là pháp tuyến: `n·t = 0`, tức `nᵀ t = 0`. Sau biến đổi, tiếp tuyến thành `t' = M t` (chỉ dùng phần 3×3, ký hiệu `M`). Cần `n'` sao cho `n'ᵀ t' = 0` với mọi `t`:

```
n'ᵀ (M t) = (Mᵀ n')ᵀ t = 0
```

Điều này thỏa nếu `Mᵀ n' = n` (một lời giải; độ dài không quan trọng), tức:

```
n' = (Mᵀ)⁻¹ n = (M⁻¹)ᵀ n
```

Đó là `uNormalMatrix = transpose(inverse(mat3(Model)))`. Trường hợp đặc biệt:

- `M` là quay thuần: `(M⁻¹)ᵀ = M`, pháp tuyến biến đổi giống điểm.
- `M` có scale không đều (vd `diag(2,1,1)`): `(M⁻¹)ᵀ = diag(½,1,1)`. Một bề mặt nghiêng 45° bị kéo dài theo X sẽ **dốc hơn**, nên pháp tuyến phải nghiêng về phía trục X ít hơn. Dùng `M` sẽ cho kết quả sai.

Sau biến đổi độ dài thay đổi, nên shader `normalize` lại.

Khi `M` không có nghịch đảo (một tỉ lệ bằng 0), engine dùng **chuyển vị của ma trận phụ hợp** (ma trận cofactor, *Real-Time Rendering* ấn bản 4, mục 4.1.7): nó luôn tồn tại, nên mặt bị ép phẳng vẫn có pháp tuyến đúng. Cột dài nhất được đưa về độ dài 1, vì shader coi pháp tuyến quá ngắn là mesh không có pháp tuyến.

### Look-at

`glm::lookAt(eye, target, up)` dựng ma trận View. Với `back = −normalize(target − eye)`, `right = normalize(up × back)`, `realUp = back × right`, khung camera trong thế giới là `[right | realUp | back]`. Ma trận View là **nghịch đảo** của phép đặt camera vào thế giới:

```
View = ┌ rightᵀ   −right·eye  ┐
       │ realUpᵀ  −realUp·eye │
       │ backᵀ    −back·eye   │
       └ 0 0 0     1          ┘
```

Hàng là các trục (vì `Rᵀ = R⁻¹`), cột cuối là `−Rᵀ·eye`. Cùng cách dựng khung nằm trong `SetForward`, nơi `mat3(right, realUp, back)` (**cột** là trục) được đổi thành quaternion bằng `quat_cast`. Khi `up` song song `forward`, `cross` cho 0, nên code chọn một trục lên khác (`(0,1,0)` hoặc `(1,0,0)`) để tránh chia cho 0.

### Phân rã ma trận về TRS

`aiMatrix4x4::Decompose` tách ma trận của `aiNode` thành `scaling`, `rotation`, `position`: `position` là cột dịch chuyển, `scaling` là độ dài các trục cơ sở, `rotation` là các trục đã chuẩn hóa. Ma trận có **shear** (xiên) không viết được thành `T·R·S`, nên importer ghép lại rồi so với bản gốc (`IsShearDropped`: mỗi cột của phần 3×3 lệch không quá 1e−4 độ dài của nó); lệch thì đặt `HasShear` và bỏ shear.

## 4. Quaternion

Một phép quay góc `θ` quanh trục đơn vị `k` được mã hóa thành quaternion đơn vị:

```
q = (w, x, y, z) = ( cos(θ/2),  sin(θ/2) · k )        |q| = 1
```

Quay một vector `v` (coi như quaternion thuần `(0, v)`):

```
v' = q v q⁻¹        với q⁻¹ = (w, −x, −y, −z) khi |q| = 1
```

Tương đương **công thức Rodrigues**:

```
v' = v cos θ + (k × v) sin θ + k (k·v)(1 − cos θ)
```

Kiểm tra bằng số: quay `(1,0,0)` 90° quanh `+Y`: `cos 90° = 0`, `k×v = (0,1,0)×(1,0,0) = (0,0,−1)`, `k·v = 0` → `v' = (0, 0, −1)`.

**Hợp phép quay**: `q_tổng = q₂ · q₁` áp `q₁` trước rồi `q₂` (như ma trận). Không giao hoán.

**Vì sao không dùng góc Euler làm biểu diễn chính**:

- **Gimbal lock**: với Euler (yaw, pitch, roll), khi pitch = ±90° hai trục xoay trùng nhau và mất một bậc tự do.
- Hợp hai phép quay Euler không phải cộng góc.
- Quaternion chỉ 4 số, hợp bằng 16 phép nhân, không tích lũy sai số như ma trận (chỉ cần chuẩn hóa lại).

`SetRotationEuler`/`GetRotationEuler` có để **nhập và hiển thị cho con người** (Inspector), không phải biểu diễn lưu trữ.

**Ví dụ trong code**: `EditorCameraScript` dựng hướng từ hai góc:

```
rotation = angleAxis(yaw, +Y) · angleAxis(pitch, +X)
```

Đọc từ phải sang trái: pitch quanh trục X **cục bộ** trước, rồi yaw quanh trục Y **thế giới**. Thứ tự này giữ đường chân trời nằm ngang (không bị nghiêng/roll), đúng với camera kiểu FPS. Pitch bị kẹp trong ±89° để tránh lật qua đỉnh.

## 5. Phép chiếu và bộ đệm độ sâu

### Phép chiếu phối cảnh (chứng minh bằng tam giác đồng dạng)

Camera ở gốc, nhìn theo −Z, mặt phẳng ảnh ở khoảng cách `n` (near). Điểm `(x, y, z)` trong không gian camera (`z < 0`) chiếu lên mặt phẳng ảnh tại:

```
x' = x · n / (−z)        y' = y · n / (−z)        (tam giác đồng dạng)
```

Vì phép chia theo `z` không phải tuyến tính, người ta đẩy nó vào bước **chia cho `w`** của phần cứng: đặt `w_clip = −z`, rồi `x_ndc = x_clip / w_clip`. Với `f = 1/tan(fovY/2)`, `A = aspect`, `N`, `F` là near/far, `glm::perspective` cho:

```
┌ f/A  0     0              0         ┐
│ 0    f     0              0         │
│ 0    0   −(F+N)/(F−N)  −2FN/(F−N)   │
└ 0    0    −1              0         ┘
```

Hàng thứ ba rút ra từ điều kiện `z_ndc = −1` tại `z = −N` và `z_ndc = +1` tại `z = −F`. Hàng cuối là `w_clip = −z`.

Biên của khung nhìn ở khoảng cách `d`: nửa chiều cao nhìn thấy là `d · tan(fovY/2)`, nửa bề rộng là `d · tan(fovY/2) · A`. Đây là lý do `A` nhân vào hàng x: giữ hình không méo khi đổi kích thước cửa sổ.

**Phép chiếu trực giao** `glm::ortho(−w/2, w/2, −h/2, h/2, N, F)` không có chia cho `w` (`w_clip = 1`): kích thước không phụ thuộc khoảng cách.

### Độ sâu không tuyến tính

Từ ma trận trên, độ sâu NDC của điểm cách camera `d = −z`:

```
z_ndc(d) = (F+N)/(F−N) − 2FN / ((F−N) · d)
```

Phụ thuộc theo `1/d`: **gần camera, độ sâu thay đổi rất nhanh; xa camera gần như phẳng**. Ví dụ với camera của Editor (`N = 0,05`, `F = 1000`), giá trị ghi vào bộ đệm sau khi quy về [0, 1]:

| Khoảng cách `d` | `z_ndc` | Giá trị độ sâu [0,1] |
|---|---|---|
| 0,05 (mặt gần) | −1,0000 | 0,0000 |
| 0,1 | 0,00005 | 0,5000 |
| 1 | 0,9001 | 0,9500 |
| 10 | 0,9901 | 0,9950 |
| 100 | 0,9991 | 0,9996 |
| 1000 (mặt xa) | 1,0000 | 1,0000 |

**95% dải độ sâu đã dùng hết trong 1 m đầu tiên.** Hệ quả thực tế: độ chính xác độ sâu ở xa kém. Với bộ đệm 24-bit (phụ thuộc phần cứng), tại `d = 100` hai bề mặt phải cách nhau khoảng `0,012` m mới phân biệt được; gần hơn sẽ **z-fighting** (hai mặt chập chờn). Khoảng cách đó xấp xỉ `d² / (N · 2²⁴)`: cách giảm là tăng `N` (near xa camera hơn), còn `F` hầu như không ảnh hưởng khi `F` lớn hơn `N` nhiều. Vì vậy camera Editor dời cả hai mặt cắt ra xa khi lùi khỏi một model lớn ([mục 17](#17-camera-như-máy-ảnh-lỗ-kim)).

### Bỏ chiếu (unproject)

Ngược lại với chiếu: từ pixel ra tia trong thế giới.

```
ndc = ( 2·mouseX/W − 1,   1 − 2·mouseY/H )        (lật y vì gốc chuột ở trên-trái)
P_gần = (Projection·View)⁻¹ · (ndc, −1, 1)  rồi chia cho w
P_xa  = (Projection·View)⁻¹ · (ndc, +1, 1)  rồi chia cho w
hướng = normalize(P_xa − P_gần)
```

Phải **chia cho `w` sau khi nhân ma trận nghịch đảo**, vì phép chiếu phối cảnh làm `w ≠ 1`.

### Chia khung nhìn cho bóng (cascaded shadow maps)

Một shadow map trải đều trên cả vùng nhìn thì phần gần camera, nơi một texel phủ nhiều pixel, bị răng cưa. **Cascaded shadow maps** (*Real-Time Rendering*, ấn bản 4, mục 7.4) cắt khung nhìn theo độ sâu thành `m` lát, mỗi lát một map.

**Chỗ cắt.** Chia theo logarit giữ tỉ số xa/gần như nhau ở mọi lát (công thức 7.5 của sách), chia đều giữ độ dày như nhau. Engine pha hai cách bằng `λ` (mặc định 0,75), với `n`, `f` là hai đầu khoảng cần che:

```
dᵢ = λ · n (f/n)^(i/m) + (1 − λ) · (n + (f − n) i/m),   i = 1 … m
```

Camera trực giao có cỡ pixel không đổi theo độ sâu nên dùng `λ = 0`.

**Mặt cầu bao một lát** `[n, f]`. Gọi `a`, `b` là nửa đường chéo của thiết diện khung nhìn ở `n` và `f` (tỉ lệ với độ sâu khi chiếu phối cảnh, không đổi khi chiếu trực giao). Tâm nằm trên trục nhìn, cách đều góc gần và góc xa:

```
(c − n)² + a² = (f − c)² + b²   ⇒   c = (n + f)/2 + (b² − a²) / (2 (f − n)),   kẹp vào [n, f]
```

Bán kính chỉ phụ thuộc `n`, `f` và phép chiếu, nên không đổi khi camera xoay hay dịch. Map vuông bao mặt cầu, và tâm của nó trong hệ tọa độ đèn được làm tròn xuống bội của một texel, nên mỗi điểm của thế giới giữ nguyên chỗ trong texel: mép bóng không rung.

## 6. Hình học giao cắt

### Tia–mặt phẳng

Tia `O + t·d`, mặt phẳng qua `P₀` với pháp tuyến `n`: `(O + t d − P₀)·n = 0` ⇒

```
t = ((P₀ − O)·n) / (d·n)        (không giao khi d·n ≈ 0: tia song song mặt phẳng)
```

Gizmo xoay dùng công thức này (`GetPlaneVector`, ngưỡng `|d·n| < 1e−4`).

### Tia–hộp bao song song trục (AABB), phương pháp slab

Một AABB là giao của ba "tấm" (slab), mỗi tấm nằm giữa hai mặt phẳng vuông góc một trục. Với trục `i`:

```
t₁ = (min_i − O_i) / d_i        t₂ = (max_i − O_i) / d_i
khoảng của tia bên trong slab = [min(t₁,t₂), max(t₁,t₂)]
```

Tia nằm trong hộp khi **ba khoảng giao nhau**:

```
t_vào = max(các t_nhỏ)          t_ra = min(các t_lớn)
va chạm ⇔ t_vào ≤ t_ra  và  t_ra ≥ 0
```

Trường hợp `d_i ≈ 0` (tia song song slab): nếu `O_i` nằm ngoài `[min_i, max_i]` thì trượt, ngược lại slab đó không hạn chế gì. Code (`ViewportPicker::IntersectBox`) khởi tạo `t_vào = 0`; khi gốc tia nằm trong hộp (`t_vào` vẫn bằng 0) thì trả `t_ra`. Nhờ vậy hộp của căn phòng không che mọi vật ở trong phòng.

**Tại sao đưa tia vào không gian cục bộ**: sau khi nhân `Model⁻¹`, hộp bao của mesh **luôn song song trục**, dù node đã quay. Hướng cục bộ **không chuẩn hóa**, nên tham số `t` vẫn là khoảng cách **thế giới** (vì biến đổi tuyến tính giữ tỉ lệ `t`), để so sánh giữa các mesh có scale khác nhau.

### Điểm gần nhất giữa hai đường thẳng (kéo gizmo theo trục)

Trục: `A + t·a` (`a` đơn vị). Tia chuột: `R + s·d` (`d` đơn vị). Cần `t` và `s` làm tối thiểu `f = |w + t a − s d|²`, với `w = A − R` và `b = a·d`. Cho đạo hàm theo `t` và theo `s` bằng 0:

```
∂f/∂t = 0 :   a·w + t − b·s = 0
∂f/∂s = 0 :   d·w + b·t − s = 0        ⇒   s = d·w + b·t
```

Thế `s` vào phương trình đầu: `a·w + t − b(d·w + b·t) = 0`, suy ra:

```
t = ( b·(d·w) − a·w ) / (1 − b²)
```

Chính là công thức trong `TransformGizmo::GetAxisParameter` (`offset = mOrigin − rayOrigin`, `denominator = 1 − b²`). Khi `b² → 1` (tia song song trục) mẫu số về 0 và bài toán suy biến, nên code bỏ qua khi `|1 − b²| < 1e−5`.

Ý nghĩa: biến chuyển động 2D của chuột thành vị trí 1D dọc trục. Độ dịch = `t_hiện_tại − t_lúc_bắt_đầu`.

### Góc có dấu (gizmo xoay)

Hai vector đơn vị `a`, `b` trong mặt phẳng vuông góc trục `n`:

```
góc = atan2( (a × b)·n ,  a·b )          ∈ (−π, π]
```

`(a×b)·n = sin θ` (mang dấu), `a·b = cos θ`; `atan2` ghép hai giá trị để cho góc đúng cả bốn góc phần tư. Dùng `acos(a·b)` thì mất dấu và kém chính xác gần 0 và π. Khi bật bước nhảy, góc được làm tròn về bội của 15°.

### Kích thước không đổi trên màn hình

Chiều cao thế giới hiển thị tại độ sâu `d` (đo **dọc trục nhìn**, `dot(điểm − camera, forward)`, không phải khoảng cách Euclid) là `2 d tan(fovY/2)`. Một pixel rộng:

```
pixel_thế_giới = 2 d tan(fovY/2) / H
```

Muốn đối tượng chiếm tỉ lệ cố định `φ` của nửa chiều cao màn hình thì kích thước thế giới là `d · tan(fovY/2) · φ`. `TransformGizmo` dùng `φ = 0,2` (`GizmoScreenFraction`); với camera trực giao là `orthographicHeight/2 · φ` (không phụ thuộc `d`). Ví dụ `d = 10`, `fovY = 60°`, `H = 900` pixel: một pixel rộng khoảng `0,0128` đơn vị. Cũng dùng cho độ dày cạnh hộp bao.

### Hộp bao trong thế giới

`NodeBounds::GetWorldBounds` đưa **từng đỉnh** của mỗi mesh qua ma trận model rồi lấy min/max từng trục — chính xác. Cách rẻ hơn là chỉ biến đổi 8 góc của hộp cục bộ; cho kết quả **lỏng hơn** (hộp bao của hộp bị quay lớn hơn hộp bao của chính mesh). Tâm hộp `(min+max)/2` và bán kính `|max−min|/2` dùng để đặt camera (Focus).

## 7. Tham số hóa mặt cong

Mesh hình cầu (`MeshPrimitives::MakeSphere`) dùng **tọa độ cầu** với góc cực `φ ∈ [0, π]` (0 ở đỉnh) và góc phương vị `θ ∈ [0, 2π]`:

```
n(φ, θ) = ( sin φ · sin θ,   cos φ,   sin φ · cos θ )
vị trí  = 0,5 · n          (bán kính 0,5)
pháp tuyến = n
UV = ( θ/2π,  1 − φ/π )
```

Với mặt cầu tâm gốc, **pháp tuyến bằng chính vị trí chuẩn hóa**, nên không cần tính. Lưới `rings × segments` ô, mỗi ô chia thành hai tam giác `{a,b,c}` và `{a,c,d}` (`AddQuad`):

- Số đỉnh = `(segments + 1) · (rings + 1)` — nhiều hơn `segments · rings` vì **đường nối** (θ = 0 và θ = 2π) trùng vị trí nhưng khác UV (`u = 0` và `u = 1`), nên phải có hai bản sao.
- Số tam giác = `2 · segments · rings`. Ở hai cực các tam giác suy biến (diện tích 0) vì cả hàng đỉnh trùng một điểm.

Hình trụ (`MakeCylinder`) tương tự: thân dùng `(sin α, 0, cos α)` làm pháp tuyến, hai nắp là các quạt tròn với pháp tuyến ±Y. Thân và nắp **không dùng chung đỉnh** vì pháp tuyến khác nhau tại cạnh (cạnh cứng).

## 8. Nội suy và hàm làm mượt

- **Nội suy tuyến tính**: `lerp(a, b, t) = a + t(b − a)`; GLSL `mix`. Dùng khi trộn màu trục lưới.
- **`clamp(x, lo, hi)`**: kẹp giá trị. Dùng khắp nơi (pitch camera, cửa sổ suy giảm).
- **`smoothstep(e₀, e₁, x)`**: với `t = clamp((x − e₀)/(e₁ − e₀), 0, 1)`:

```
smoothstep = 3t² − 2t³          (đa thức Hermite)
```

Giá trị 0 tại `t = 0`, 1 tại `t = 1`, và **đạo hàm bằng 0 ở cả hai đầu**: chuyển tiếp trơn, không có "gãy". Dùng cho độ mờ của lưới. Ví dụ `smoothstep(0, 1, 0,25) ≈ 0,156`.

- **Hàm mũ cho thu phóng**: `distance ← distance · 0,88^cuộn` và `tốc độ bay ← tốc độ · 1,2^cuộn`. Nhân cùng một hệ số mỗi nấc cho cảm giác **đều theo tỉ lệ** (mỗi nấc giảm 12% khoảng cách), không phải cộng một lượng cố định: cộng cố định thì gần thì quá nhạy mà xa thì quá chậm.

## 9. Số dấu phẩy động

Engine dùng `float` 32-bit: 1 bit dấu, 8 bit mũ, **24 bit** định trị ⇒ khoảng 7 chữ số thập phân; sai số tương đối tối đa `ε ≈ 1,19·10⁻⁷`. Hệ quả:

- **Không so sánh bằng `==`**; dùng ngưỡng: `1e−8` cho "độ dài bằng 0" (bình phương), `1e−5`/`1e−4` cho song song và mẫu số, `0,999`... Mỗi ngưỡng gắn với bài toán cụ thể (xem các hằng trong `TransformGizmo`, `ViewportPicker`).
- **Mất chính xác khi cộng số lớn với số nhỏ**: khoảng cách giữa hai số `float` liền kề tại giá trị `x` là `≈ x · 2⁻²³`. Tại `x = 3600` là khoảng `2,4·10⁻⁴`.
- **Thời gian bằng `float` giây**: `Time::GetTimeNow` và `IWindow::GetCurrentSeconds` trả `float`. `deltaTime = hiện_tại − trước` là hiệu của hai số lớn gần nhau. Tại 1 giờ chạy (3600 s) khoảng cách giữa hai giá trị `float` là `2,4·10⁻⁴ s`, chiếm khoảng **1,5%** của một frame 60 FPS (16,7 ms); sau 10 giờ (36000 s) là `3,9 ms`, tức khoảng **23%** một frame. Chương trình chạy vài phút thì không đáng kể; chạy rất lâu thì chuyển động bị rung. Đổi sang `double` cho thời điểm tuyệt đối (chỉ `deltaTime` ép về `float`) sẽ loại bỏ vấn đề này. Đây là phân tích từ code hiện tại, chưa có test.
- **Độ sâu và z-fighting**: xem mục 5.
- **Chia cho 0**: shader dùng `max(x, 1e−4)` cho khoảng cách và `range`; hàm `Attenuation` có `+1` ở mẫu.
- **`NaN` lan truyền**: một `normalize(0)` làm hỏng mọi thứ phụ thuộc vào nó. Vì vậy các chỗ chuẩn hóa đều có nhánh bảo vệ.

## 10. Độ phức tạp thuật toán

| Thao tác | Độ phức tạp | Chỗ dùng |
|---|---|---|
| Tra component theo entity | O(1) trung bình (bảng băm) | `ComponentContainer::Get` |
| Thêm component | O(1) | `ComponentContainer::Add` |
| Xóa component | O(1) (hoán đổi với phần tử cuối) | `ComponentContainer::Remove` |
| Duyệt mọi component loại `T` | O(n), bộ nhớ liền kề | `ComponentView` |
| Cấp/trả khối từ pool | O(1) | `PoolAllocator` |
| Sắp xếp topo system (Kahn + hàng đợi ưu tiên) | O((V + E) log V) | `SystemManager::BuildExecutionOrder` |
| Sắp xếp mesh trong suốt | O(m log m), `m` = số mesh trong suốt | `RendererSystem::OnUpdate` |
| Chọn bằng tia | O(tổng số đỉnh của mọi mesh), vì mỗi lần chọn duyệt đỉnh để lấy hộp bao | `ViewportPicker` |
| Hộp bao thế giới của một node | O(tổng số đỉnh) | `NodeBounds::GetWorldBounds` |
| Duyệt cây cảnh | O(số node) | `Node::Traverse` |
| Nghịch đảo ma trận (4×4 và 3×3) | hằng số (nhưng đắt) | mỗi mesh khi chọn (4×4); mỗi `UpdateMatrices` cho ma trận pháp tuyến (3×3) |

Hai điểm đáng chú ý: (1) mỗi lần chọn, picker tính lại hộp bao từ **mọi đỉnh** của mọi mesh — đủ nhanh cho model cỡ vài chục nghìn đỉnh nhưng sẽ chậm với model rất lớn (có thể lưu sẵn hộp bao); (2) `RendererSystem` cấp danh sách mesh trong suốt **một lần mỗi frame** trong bộ nhớ per-frame, nên không có chi phí cấp phát động.

# Phần B — Vật lý

## 11. Ánh sáng như tia và định luật nghịch đảo bình phương

Engine dùng **quang học hình học**: ánh sáng đi thẳng từ nguồn tới bề mặt, không có nhiễu xạ hay phản xạ nhiều lần (ánh sáng gián tiếp). Mỗi pixel chỉ hỏi "mỗi đèn chiếu vào điểm này mạnh bao nhiêu" rồi cộng lại; bóng đổ được tính riêng bằng shadow map (tài liệu 02, mục Bóng).

**Định luật nghịch đảo bình phương.** Một nguồn điểm phát công suất `Φ` đều mọi hướng. Năng lượng lan trên mặt cầu bán kính `d` có diện tích `4π d²`, nên **công suất trên một đơn vị diện tích** (độ rọi, *irradiance*) tại khoảng cách `d`, trên mặt vuông góc với tia, là:

```
E = Φ / (4π d²)   ∝   1 / d²
```

Nhân đôi khoảng cách thì độ rọi còn 1/4.

| Loại đèn | Mô hình vật lý | Trong code |
|---|---|---|
| **Directional** (mặt trời) | nguồn ở vô cực: tia song song, cường độ như nhau mọi nơi | không suy giảm; chỉ cần hướng |
| **Point** | nguồn điểm, đẳng hướng | suy giảm theo `d`, tầm `range` |
| **Spot** | nguồn điểm bị chắn thành hình nón | suy giảm theo `d` và theo góc |

Cường độ của Point và Spot tính bằng **candela**, của Directional bằng **lux** (`Color × Intensity`, đã nhân sẵn khi gửi lên GPU). Hai đơn vị khớp nhau qua `E = I / d²`: đèn 2 cd ở cách 2 m rọi 0,5 lx, sáng đúng bằng đèn Directional 0,5 lx (`CheckLightUnits` trong `test_wx_integration`). Mức hiển thị: 1 lx chiếu thẳng vào mặt trắng cho pixel trắng khi phơi sáng 0 EV.

> **Giới hạn.** Phong cộng ánh sáng trên màu đã mã hóa gamma, nên gấp đôi số lux không bằng tăng 1 EV (bằng 2,2 EV). Vì vậy chưa thể nhập số đo ngoài đời, như nắng 100 000 lx, rồi bù bằng phơi sáng. Vật liệu PBR (mục 19) cộng ánh sáng tuyến tính nên không bị giới hạn này: gấp đôi số lux đúng bằng tăng 1 EV.

## 12. Định luật cosin Lambert và phản xạ khuếch tán

Một chùm sáng có tiết diện `dA` chiếu vào bề mặt nghiêng góc `θ` so với pháp tuyến trải ra trên diện tích `dA / cos θ`: cùng năng lượng, nhưng trên diện tích lớn hơn nên **loãng đi** theo `cos θ`. Cộng với nghịch đảo bình phương:

```
E = I · cos θ / d²         với cos θ = N · L   (N, L đơn vị)
```

Bề mặt **khuếch tán lý tưởng** (Lambert) tán xạ ánh sáng đều mọi hướng, nên màu nhìn thấy **không phụ thuộc hướng nhìn**, chỉ phụ thuộc `N·L` và màu vật liệu `base` (suất phản chiếu, *albedo*):

```
diffuse = base · max(N·L, 0) · bức_xạ_đèn
```

Giải thích `max(·, 0)`: khi `N·L < 0` đèn ở phía sau mặt phẳng, bề mặt quay lưng với nó và không nhận ánh sáng. Không có "ánh sáng âm", nên kẹp về 0. Shader cũng dùng điều kiện này (`diffuseFactor > 0`) để quyết định có tính phản chiếu hay không.

> **Quy ước.** Phản xạ Lambert đúng vật lý có thừa số `1/π` (`BRDF = albedo/π`). Code **không** nhân `1/π`: coi cường độ đèn đã gộp hằng số này, để đèn cường độ 1 chiếu thẳng vào vật albedo 1 cho đúng pixel trắng 1. Đây là quy ước phổ biến của mô hình Phong cổ điển. Vật liệu PBR theo cùng quy ước (mục 19).

## 13. Định luật phản xạ và thành phần phản chiếu Phong

**Định luật phản xạ** (gương phẳng): góc tới bằng góc phản xạ, tia tới, tia phản xạ và pháp tuyến cùng nằm trong một mặt phẳng. Dạng vector đã chứng minh ở mục 2: `R = 2(N·L)N − L`.

Bề mặt bóng không phải gương hoàn hảo: nó phản xạ mạnh nhất quanh hướng `R` và yếu dần khi hướng nhìn `V` lệch khỏi `R`. Phong mô hình sự suy yếu bằng lũy thừa của cosin góc lệch:

```
specular = specular_màu · max(V·R, 0)^shininess · bức_xạ_đèn
```

`shininess` (`n`) càng lớn, vệt sáng càng **nhỏ và sắc**. Nửa độ rộng góc của vệt (nơi giá trị giảm còn một nửa), tức `cos^n θ = ½` ⇒ `θ = arccos(2^(−1/n))`:

| `shininess` | nửa độ rộng của vệt |
|---|---|
| 1 | 60,0° |
| 8 | 23,5° |
| 32 (mặc định của importer) | 11,9° |
| 128 | 6,0° |

Chi tiết cài đặt:

- Shader dùng `max(shininess, 1.0)` để tránh `pow` với số mũ ≤ 0.
- Thành phần phản chiếu **chỉ tính khi `N·L > 0`**: đèn phải ở phía mặt sáng.
- Đây là **Phong thật** (dùng `R`). Biến thể **Blinn–Phong** dùng vector nửa `H = normalize(L + V)` và `(N·H)^n`: rẻ hơn và ổn định hơn ở góc nhìn xiên, nhưng cho vệt có hình khác một chút. Engine không dùng Blinn–Phong.
- Màu phản chiếu nhân với texture specular nếu có.

**Ambient.** Ánh sáng gián tiếp (ánh sáng đã bật qua lại giữa các vật) quá đắt để tính đúng, nên được xấp xỉ bằng một **hằng số đều khắp**: `ambient_cảnh · ambient_vật_liệu · base`. Vì không phụ thuộc hướng, vùng khuất vẫn có chút sáng nhưng trông phẳng.

## 14. Suy giảm theo khoảng cách có cửa sổ

Nghịch đảo bình phương thuần túy `1/d²` có hai vấn đề: **→ ∞ khi `d → 0`** (đèn sát bề mặt làm cháy sáng) và **không bao giờ về 0** (mọi đèn ảnh hưởng mọi pixel, không thể bỏ qua đèn ở xa). Engine dùng công thức (`Attenuation` trong shader Phong):

```
atten(d) = clamp(1 − (d/range)⁴, 0, 1)²  /  max(d², 0,0001)
```

- Mẫu `max(d², 0,0001)` là đúng `d²` từ 1 cm trở ra; dưới 1 cm giá trị đứng ở 10 000 thay vì tới vô cực.
- Tử số là một **cửa sổ trơn** bằng 1 gần đèn và về đúng **0 tại `d = range`** với đạo hàm cũng bằng 0 (vì lũy thừa bốn rồi bình phương), nên không có "mép" lộ ra khi đèn vừa chạm tới vật.

Ví dụ với `range = 10`:

| `d` | `1/d²` thuần | `atten(d)` có cửa sổ |
|---|---|---|
| 0,5 | 4,0000 | 4,0000 |
| 1 | 1,0000 | 0,9998 |
| 5 | 0,0400 | 0,0352 |
| 9 | 0,0123 | 0,0015 |
| 10 | 0,0100 | **0** |

Gần đèn trùng với `1/d²`; chỉ gần `range` mới bị ép về 0. Cửa sổ lấy từ Unreal Engine 4 (Brian Karis, *Real Shading in Unreal Engine 4*, SIGGRAPH 2013). Mẫu gốc ở đó là `d² + 1` vì Unreal tính bằng **cm**: `+1` chỉ có tác dụng trong khoảng 1 cm quanh đèn. Engine này tính bằng mét, nên cùng số `+1` làm đèn cách bề mặt 1 m chỉ còn một nửa độ sáng; vì vậy không dùng.

## 15. Đèn chiếu hình nón

Đèn spot có trục `s` (hướng chiếu), nửa góc nón trong `αᵢ` ("sáng hoàn toàn") và nửa góc nón ngoài `αₒ` ("hết sáng"), `αᵢ ≤ αₒ`. Với pixel cách đèn theo hướng đơn vị `L` (từ pixel tới đèn), tia từ đèn tới pixel là `−L`, và góc lệch `θ` với trục thỏa:

```
cos θ = (−L) · s
```

Vì `cos` **giảm** trên [0, π], `θ < α ⇔ cos θ > cos α`. Do đó chỉ cần so cosin, không phải gọi `acos` cho từng pixel:

```
t        = clamp( (cos θ − cos αₒ) / max(cos αᵢ − cos αₒ, 0,001), 0, 1 )
hình_nón = t²
```

Bằng 0 ngoài nón ngoài, 1 trong nón trong, ở giữa giảm nhanh gần nón trong rồi thoải dần ra rìa. Đây là mã tham khảo của `KHR_lights_punctual`, nên một file glTF ra cùng nón với các trình xem khác. Ví dụ nón trong 20°, nón ngoài 30°, điểm lệch 25° ⇒ `t² ≈ 0,299`. Hai nón bằng nhau thì `max` chặn chia cho 0 và nón có mép sắc. Hệ số cuối là `hình_nón × suy_giảm_theo_khoảng_cách`.

## 16. Màu, alpha và trộn lớp

### Màu

Màu là bộ ba (đỏ, lục, lam) trong [0, 1], nhân từng kênh: `base = Diffuse × texture × màu_đỉnh` (PBR: `BaseColor` thay cho `Diffuse`). Tổng ánh sáng cộng từng kênh và có thể **vượt 1**; giá trị > 1 bị phần cứng cắt về 1 khi ghi vào ảnh 8 bit (đèn mạnh làm "cháy" màu).

> **Gamma.** Màn hình không hiển thị tuyến tính: giá trị điểm ảnh `x` hiển thị độ sáng xấp xỉ `x^2,2`. Các phép chiếu sáng đúng vật lý phải làm trong **không gian tuyến tính** rồi mã hóa lại. Hai loại vật liệu của engine làm khác nhau:
>
> - **PBR** làm đúng như vậy: texture màu nạp dạng `GL_SRGB8_ALPHA8` để GPU giải mã khi lấy mẫu, ánh sáng cộng trên số tuyến tính, và cuối shader mã hóa `x^(1/2,2)`. GPU giải mã bằng đường cong sRGB thật còn shader mã hóa bằng số mũ 2,2, nên một màu không chiếu sáng đi qua shader lệch nhiều nhất khoảng 2/255 ở mức từ 64 trở lên và 9/255 ở vùng rất tối.
> - **Phong** chiếu sáng thẳng trên giá trị đã mã hóa: texture nạp dạng `GL_RGBA8`, không giải mã, không mã hóa. Một pixel "0,5" hiển thị tối hơn độ sáng 0,5 tuyến tính (`0,5^2,2 ≈ 0,22`), và vùng chuyển sáng-tối trông gắt hơn. Đây là giới hạn đã biết, giữ lại để cảnh cũ không đổi màu.
>
> Framebuffer không bật sRGB, nên trộn alpha của cả hai loại làm trên màu đã mã hóa.

### Hợp lớp "over" (Porter–Duff)

Lớp nguồn (màu `C_s`, alpha `α_s`) phủ lên nền (màu `C_d`, alpha `α_d`):

```
α_o = α_s + α_d (1 − α_s)
C_o = α_s C_s + (1 − α_s) C_d        (khi nền đặc: α_d = 1, nên α_o = 1)
```

Nghĩa vật lý: `α_s` là **tỉ lệ diện tích pixel mà lớp nguồn che** (độ phủ). Phần che lấy màu nguồn, phần còn lại nhìn xuyên xuống nền.

Cấu hình blend của engine: RGB dùng `SourceAlpha / OneMinusSourceAlpha`; alpha dùng `One / OneMinusSourceAlpha`. Đúng bằng hai công thức trên: `C_o = α_s·C_s + (1−α_s)·C_d` và `α_o = 1·α_s + (1−α_s)·α_d`. Alpha của ảnh ghi ra được tính nhất quán dù nền chưa đặc.

**Không giao hoán.** Nền `0`, lớp A: màu 1, `α = 0,5`; lớp B: màu 0,2, `α = 0,5`.

```
A rồi B:  A over nền = 0,5·1 + 0,5·0 = 0,5;   B over đó = 0,5·0,2 + 0,5·0,5 = 0,35
B rồi A:  B over nền = 0,5·0,2 + 0,5·0 = 0,1; A over đó = 0,5·1  + 0,5·0,1 = 0,55
```

0,35 ≠ 0,55. Kết quả phụ thuộc thứ tự, nên vật trong suốt phải sắp xếp **từ xa tới gần** (mục 7 của tài liệu 01).

### Alpha test

`discard` khi `α < cutoff`: coi độ phủ là **nhị phân** (0 hoặc 1). Không phụ thuộc thứ tự, vẫn dùng z-buffer, nhưng viền răng cưa vì không có giá trị trung gian.

### Texture và bộ lọc

Texture nạp `GL_RGBA8` hoặc `GL_SRGB8_ALPHA8` (mục Màu ở trên) kèm `glGenerateMipmap`: các mức thu nhỏ (**mipmap**) là trung bình các pixel mức trên. Với ảnh có alpha, trung bình làm alpha **thấp đi ở vùng mảnh** (lông, lá), nên tấm lông xa trông "mỏng" hơn. Với alpha test, vật có thể biến mất dần khi ra xa. Màu cũng bị trung bình **không nhân với alpha** (alpha thẳng, *straight alpha*), nên viền có thể ám màu của pixel trong suốt ở rìa.

## 17. Camera như máy ảnh lỗ kim

Phép chiếu phối cảnh mô hình **máy ảnh lỗ kim**: mọi tia đi qua một điểm (camera), ảnh nằm trên mặt phẳng phía trước.

- **FOV dọc `fovY`** là tham số; FOV ngang suy ra từ tỉ lệ khung hình `A`: `fovX = 2·atan( tan(fovY/2) · A )`. Ví dụ `fovY = 60°`, màn hình 16:9 ⇒ `fovX ≈ 91,5°`.
- **Kích thước biểu kiến tỉ lệ nghịch với khoảng cách**: một vật cao `S` ở độ sâu `d` chiếm `H · S / (2 d tan(fovY/2))` pixel trên màn hình cao `H` pixel. Đúng với chia cho `w` ở mục 5.
- **FOV lớn** làm cảnh rộng hơn nhưng méo cạnh nhiều hơn; **FOV nhỏ** như ống kính tele, ép khoảng cách. Camera Editor dùng `60°`; near ít nhất `0,05` m và far ít nhất `1000` m. Khi camera ở xa, near = khoảng cách × 0,0005 và far = 10 × số lớn hơn giữa khoảng cách và bán kính lớn nhất đã căn vào (`EditorCameraScript`), nên model dài hàng km vẫn hiện trọn.
- Camera **không mô phỏng** độ sâu trường ảnh, mờ chuyển động hay phơi sáng: mọi thứ đều nét.

## 18. Động học và thời gian

Mọi chuyển động theo thời gian dùng cùng một dạng: **vị trí mới = vị trí cũ + vận tốc × `deltaTime`** (tích phân Euler hiện). Với vận tốc không đổi nó **chính xác**; với vận tốc đổi, sai số tỉ lệ với bước thời gian (cấp 1), nhưng engine chỉ cần điều này cho camera bay nên không đáng kể.

Việc nhân `deltaTime` làm chuyển động **độc lập tốc độ khung hình**: 30 FPS di chuyển cùng quãng đường mỗi giây với 144 FPS.

Các hằng số liên quan trong `EditorCameraScript`:

| Đại lượng | Giá trị | Ghi chú |
|---|---|---|
| Tốc độ bay | 5 m/s | Shift ×3; con lăn khi giữ chuột phải nhân `1,2^nấc` |
| Độ nhạy nhìn | 0,005 rad/pixel | chuyển động chuột (pixel) → góc: ánh xạ **tuyến tính**; nhìn quanh dựa trên **độ dời chuột**, không nhân `deltaTime` |
| Thu phóng | `khoảng_cách × 0,88^nấc` | thay đổi theo tỉ lệ (mục 8) |
| Dịch ngang (pan) | `2 · d · tan(fovY/2) / H` mét mỗi pixel | cùng công thức "một pixel rộng bao nhiêu" ở mục 6, nên điểm dưới con trỏ **bám theo chuột** ở độ sâu của điểm trục |
| Giới hạn pitch | ±89° | tránh `forward ∥ up` |

Hướng nhìn từ hai góc (tọa độ cầu):

```
forward = ( −sin(yaw)·cos(pitch),   sin(pitch),   −cos(yaw)·cos(pitch) )
vị trí camera = pivot − forward · distance
```

Kiểm tra: `yaw = 0`, `pitch = 0` cho `forward = (0, 0, −1)`: nhìn dọc −Z, khớp quy ước ở mục 1.

`Application` **không kẹp** `deltaTime`: sau một lần đứng hình dài (kéo cửa sổ, điểm dừng debug) bước thời gian đầu tiên rất lớn, camera có thể nhảy xa. Với script mới cần cân nhắc tự kẹp.

## 19. Vật liệu PBR metallic-roughness

Vật liệu của file glTF, và vật liệu metallic-roughness của file FBX, OBJ và định dạng khác (có hệ số metallic, map metalness hoặc map roughness), được vẽ bằng `PbrMaterialData`, theo mô hình trong phụ lục B của đặc tả glTF 2.0. Số trong ngoặc là số công thức trong *Real-Time Rendering* (bản 4), cũng là số ghi trong chú thích của shader.

**Ý tưởng.** Bề mặt gồm vô số mặt gương nhỏ (*microfacet*) nghiêng quanh pháp tuyến. Roughness càng lớn thì chúng càng nghiêng lung tung và vệt sáng càng rộng. Vệt sáng chỉ do các mặt gương hướng đúng vào vector nửa `h = normalize(l + v)`. Kim loại phản chiếu ánh sáng theo màu của nó và không khuếch tán; chất điện môi (nhựa, gỗ, đá) phản chiếu 4% không màu khi nhìn thẳng, phần còn lại khuếch tán theo màu nền.

Với `α = roughness²`, `n` pháp tuyến, `l` hướng tới đèn, `v` hướng tới camera:

```
π·D = α² / ((n·h)²(α² − 1) + 1)²                                              (9.41)  phân bố GGX
V   = 0,5 / ( n·l √(α² + (n·v)²(1 − α²)) + n·v √(α² + (n·l)²(1 − α²)) )       (9.43)  che khuất Smith, đã chia 4 (n·l)(n·v)
F   = F₀ + (1 − F₀)(1 − v·h)⁵                                                 (9.16)  Fresnel, xấp xỉ Schlick

phản_chiếu = (π·D) · V
điện_môi   = mix(màu_nền, phản_chiếu, F với F₀ = 0,04)
kim_loại   = phản_chiếu · (F với F₀ = màu_nền)

ánh_sáng = Σ_đèn  bức_xạ · (n·l) · mix(điện_môi, kim_loại, metallic)
```

`F₀ = 0,04` là phản xạ khi nhìn thẳng của chất có chiết suất 1,5: `((1,5 − 1)/(1,5 + 1))²` (9.17).

> **Quy ước.** BRDF trong đặc tả có `1/π` ở phần khuếch tán và ở `D`. Code nhân cả BRDF với π, giống Phong (mục 12): đèn 1 lx chiếu thẳng vào mặt trắng nhám cho ánh sáng 0,97 (điểm ảnh 251/255, với Phong là 255), nên hai loại vật liệu sáng gần như nhau dưới cùng một đèn. Trình xem khác giữ `1/π` thì cùng một file có đèn sẽ tối hơn π lần.

**Kiểm bằng tay** khi `l`, `v`, `n` trùng nhau (`n·h = 1`, `V = 1/4`, `F = F₀`), đèn 1 lx (`PbrMaterialApplication::CheckByHand`):

| Vật liệu | Tính | Ánh sáng ra |
|---|---|---|
| điện môi trắng, roughness 1 | `0,96·1 + 0,04·1·¼` | 0,97 |
| điện môi đen, roughness 0,5 (`α = 0,25`, `π·D = 16`) | `0,04·16·¼` | 0,16 |
| kim loại xám 0,5, roughness 1 | `0,5·1·¼` | 0,125 |

**Ambient** được coi là môi trường một màu, sáng đều từ mọi phía. Bề mặt trắng phản chiếu lại toàn bộ. Kim loại phản chiếu màu môi trường nhân màu của nó, nên không bị đen dù chưa có ảnh môi trường. Ở rìa vật, độ phản chiếu tăng theo `F₀ + (max(1 − roughness, F₀) − F₀)(1 − n·v)⁵` (9.18): bề mặt càng nhám thì rìa càng ít sáng lên. Màu ambient trong Editor là màu hiển thị, nên shader giải mã nó trước (`^2,2`).

**Ánh sáng từ ảnh môi trường (IBL).** Khi cảnh có skybox, nó thay cho ambient. Ánh sáng phản chiếu là tích phân trên nửa cầu `∫ L(l) f(l, v) (n·l) dl`, được tách thành hai phần tính sẵn (split-sum, *Real-Time Rendering* 4, mục 10.5.2; Karis 2013):

```
phản_chiếu ≈ L_lọc(r, roughness) · (F₀·a + b)                                  (10.1)
khuếch_tán = màu_nền · E(n)/π · (1 − (0,04·a + b))                              (10.2)
E(n)/π     ≈ Σ_{i=1..9} c_i · Y_i(n)                                            (10.3)
```

- `L_lọc`: môi trường làm mờ theo thùy GGX quanh hướng phản xạ `r`, coi `n = v = r`. Lấy mẫu theo `D` (mục 10.5.1); mỗi mẫu đọc mức mip có texel phủ đúng góc khối của mẫu (Křivánek và Colbert) để bớt nhiễu.
- `a`, `b`: tích phân của BRDF theo `(n·v, roughness)` khi môi trường trắng, lưu thành bảng 2 chiều.
- `c_i`: chiếu môi trường lên 9 hàm spherical harmonics bậc 0 đến 2 rồi nhân hệ số của hàm cosin (Ramamoorthi và Hanrahan 2001; mục 10.6.1).
- Kim loại lấy `F₀ = màu_nền` và không có phần khuếch tán. Với môi trường một màu, các công thức trên cho đúng màu đó trên mặt trắng nhám, giống ambient.

**Các texture.** Metallic-roughness: kênh G nhân với roughness, kênh B nhân với metallic. Occlusion: kênh R chỉ bớt **ambient** (hoặc ánh sáng môi trường), không bớt ánh sáng của đèn. Emissive: cộng thêm vào ánh sáng ra, nhân `EmissiveStrength`.

**Cuối shader:** `màu = mã_hóa(nén(ánh_sáng · 2^EV))`, với nén là Reinhard nếu bật và mã hóa là `x^(1/2,2)`.

Chi tiết cài đặt:

- Roughness nhỏ nhất là 0,045. Đèn của engine không có kích thước, nên dưới mức đó vệt sáng quá nhỏ để thấy, và `α²` nhỏ gần bằng sai số của `float` khi tính `(n·h)²(α² − 1) + 1`.
- `n·v` được chặn dưới ở 10⁻⁴: ở rìa vật hoặc khi có normal map, pháp tuyến có thể quay lưng với camera.
- Mô hình chỉ tính ánh sáng nảy một lần giữa các mặt gương nhỏ, nên kim loại rất nhám tối hơn ngoài đời một chút.

---

## Bảng công thức tra nhanh

| Khái niệm | Công thức | Mục | Code |
|---|---|---|---|
| Góc giữa hai vector đơn vị | `cos θ = a·b` | 2 | khắp nơi |
| Phản xạ | `R = I − 2(N·I)N` | 2, 13 | `reflect` trong shader |
| Ma trận cục bộ | `T·R·S` | 3 | `TransformComponent::GetLocalMatrix` |
| Ma trận thế giới | `World(cha)·Local` | 3 | `GetModelMatrix` |
| Giữ chỗ khi đổi cha | `World(cha_mới)⁻¹·World_cũ` | 3 | `Node::SetParent` |
| Ma trận pháp tuyến | `(M⁻¹)ᵀ` | 3 | `GetNormalMatrix` |
| Quay quaternion | `v' = q v q⁻¹` | 4 | `glm::quat` |
| Chiếu phối cảnh | `x' = x·n/(−z)`, `w = −z` | 5 | `glm::perspective` |
| Độ sâu NDC | `(F+N)/(F−N) − 2FN/((F−N)d)` | 5 | phần cứng |
| Tia từ pixel | `(P·V)⁻¹·(ndc, ±1, 1)`, chia `w` | 5 | `ViewportPicker::GetMouseRay` |
| Tia–mặt phẳng | `t = ((P₀−O)·n)/(d·n)` | 6 | `TransformGizmo::GetPlaneVector` |
| Tia–AABB | giao ba khoảng slab | 6 | `ViewportPicker::IntersectBox` |
| Điểm gần nhất trên trục | `t = (b(d·w) − a·w)/(1−b²)` | 6 | `TransformGizmo::GetAxisParameter` |
| Góc có dấu | `atan2((a×b)·n, a·b)` | 6 | `TransformGizmo::Drag` |
| Cỡ không đổi trên màn hình | `d·tan(fovY/2)·φ` | 6 | `TransformGizmo::GetScreenScale` |
| Mặt cầu | `(sin φ sin θ, cos φ, sin φ cos θ)` | 7 | `MeshPrimitives::MakeSphere` |
| smoothstep | `3t² − 2t³` | 8 | `GridShader` |
| Nghịch đảo bình phương | `E = Φ/(4πd²)` | 11 | `Attenuation` |
| Lambert | `E = I cos θ / d²`, `max(N·L,0)` | 12 | `Shade` |
| Phong | `max(V·R,0)^shininess` | 13 | `Shade` |
| Phân bố GGX | `α²/((n·h)²(α²−1)+1)²` | 19 | `Shade` (PBR) |
| Split-sum (IBL) | `L_lọc(r, α) · (F₀·a + b)` | 19 | `ShadeEnvironment`, `IntegrateBrdf` |
| Spherical harmonics | `E(n)/π = Σ c_i Y_i(n)` | 19 | `ProjectIrradiance` |
| Fresnel (Schlick) | `F₀ + (1−F₀)(1−v·h)⁵` | 19 | `Shade` (PBR) |
| Mã hóa màu | `x^(1/2,2)` | 16, 19 | `ToDisplay` |
| Suy giảm có cửa sổ | `clamp(1−(d/r)⁴)²/max(d²,0,0001)` | 14 | `Attenuation` |
| Nón spot | `clamp((cos θ − cos αₒ)/(cos αᵢ − cos αₒ), 0, 1)²` | 15 | `ConeAttenuation` |
| Over | `C_o = α_s C_s + (1−α_s) C_d` | 16 | `BlendOptions` trong `ModelNodeBuilder` |
| FOV ngang | `2·atan(tan(fovY/2)·A)` | 17 | |
| Tích phân chuyển động | `x += v·dt` | 18 | `EditorCameraScript` |

## Giới hạn của mô hình

Những thứ **chưa** có, để biết khi nhìn một hình vẽ ra có vẻ "không đúng":

- **Ánh sáng gián tiếp chỉ đến từ bầu trời** (PBR, mục 19) hoặc ambient hằng số: vật trong cảnh không hắt sáng và không phản chiếu nhau. Phong chỉ có ambient.
- **Phong chiếu sáng trên giá trị đã mã hóa gamma** (mục 16), không bảo toàn năng lượng và không có Fresnel: nó có thể phản xạ nhiều hơn năng lượng nhận vào. PBR thì không mắc các lỗi này (mục 19).
- **Trộn alpha trên màu đã mã hóa** (mục 16), với cả hai loại vật liệu.
- **Không có framebuffer HDR**: giá trị > 1 bị cắt, trừ khi bật tone mapping Reinhard hoặc giảm phơi sáng (tài liệu 02, mục Renderer).
- **Sắp xếp trong suốt chỉ theo mesh** (mục 7, tài liệu 01).
- **Không có mô phỏng vật lý**: không va chạm, không chuyển động có lực.
- **Độ chính xác `float`** cho thời gian và độ sâu (mục 5, 9).

## Tài liệu tham khảo

- Tomas Akenine-Möller, Eric Haines, Naty Hoffman. *Real-Time Rendering* (4th ed.). Chiếu sáng, độ sâu, trộn alpha, giao cắt.
- Fletcher Dunn, Ian Parberry. *3D Math Primer for Graphics and Game Development*. Vector, ma trận, quaternion.
- Peter Shirley, Steve Marschner. *Fundamentals of Computer Graphics*. Phép chiếu, ray tracing, hình học giao cắt.
- Eric Lengyel. *Mathematics for 3D Game Programming and Computer Graphics*. Ma trận pháp tuyến, phép chiếu, độ chính xác độ sâu.
- Brian Karis. *Real Shading in Unreal Engine 4*, SIGGRAPH 2013 (cửa sổ suy giảm khoảng cách).
- Joey de Vries. *LearnOpenGL* (learnopengl.com): ánh sáng Phong, UBO và std140, trộn alpha, gamma.
- Ravi Ramamoorthi, Pat Hanrahan. *An Efficient Representation for Irradiance Environment Maps*. SIGGRAPH 2001.
- Khronos Group. *glTF 2.0 Specification*, Appendix B: BRDF Implementation (vật liệu metallic-roughness).
- Bui Tuong Phong. *Illumination for Computer Generated Pictures*. Communications of the ACM, 1975 (mô hình Phong).
- Thomas Porter, Tom Duff. *Compositing Digital Images*. SIGGRAPH 1984 (toán tử "over").
