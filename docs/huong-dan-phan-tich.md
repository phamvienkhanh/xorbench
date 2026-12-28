# Hướng dẫn dùng các công cụ phân tích

Tài liệu này giải thích từng công cụ phân tích của XorBench: nó trả lời câu hỏi gì, cơ chế bên trong, cách dùng từng bước, cách đọc kết quả và những giới hạn cần biết. Mọi con số trong ví dụ đều lấy từ kết quả chạy thật của app.

- Mới bắt đầu: đọc [Chuẩn bị](#chuẩn-bị), rồi làm theo [Bài thực hành](#bài-thực-hành-từ-s-box-tới-khóa).
- Đã biết cần đo gì: tra bảng dưới đây rồi đọc mục của công cụ đó.

## Chọn công cụ

| Câu hỏi | Công cụ |
|---|---|
| S-box này mạnh hay yếu, chỗ yếu nằm ở đâu? | [Bảng DDT và LAT của S-box](#bảng-ddt-và-lat-của-s-box) |
| Lớp trộn này trộn tốt không? | [Matrix](#matrix) |
| Nhóm giải mã có đảo ngược đúng nhóm mã hóa không? | [Check Decryption](#check-decryption) |
| Đổi một bit thì bao nhiêu bit đổi theo, sau mấy vòng thì lan hết? | [Diffusion Test](#diffusion-test) |
| Một hiệu ở đầu vào đi tới hiệu nào, xác suất bao nhiêu? | [Differential Test](#differential-test) |
| Một xấp xỉ tuyến tính lệch bao nhiêu? | [Linear Test](#linear-test) |
| Từ các số trên, có tìm được khóa vòng cuối không? | [Last Round Attack](#last-round-attack) |
| Cho vài phần tử chạy qua mọi giá trị thì còn dấu vết sau mấy vòng? | [Integral Test](#integral-test) |
| Cần ít nhất bao nhiêu vòng để chặn mọi đường đi vi sai và tuyến tính? | [Active S-boxes](#active-s-boxes) |
| Dữ liệu lạ này có cấu trúc gì, có phải XOR với khóa lặp không? | [Công cụ cho dữ liệu](#công-cụ-cho-dữ-liệu) |

Thứ tự thường dùng khi đánh giá một thuật toán tự thiết kế: Check Decryption, bảng của S-box và Matrix, Diffusion Test, Active S-boxes, Differential Test và Linear Test, Integral Test, cuối cùng là Last Round Attack trên bản rút gọn vòng.

## Chuẩn bị

### Dựng thuật toán thành một nhóm lặp
Diffusion, Differential, Linear và Integral Test đo sau từng vòng. Muốn vậy, thuật toán phải là một nhóm lặp `N times`:

1. Dựng một vòng bằng các node, ví dụ State, XOR với khóa, S-box, Permutation. Nối kết quả của vòng ra một node Hex, để nhóm có output.
2. Chọn các node của vòng (không chọn State và khóa đầu vào), nhấn `Ctrl+G` để gom thành nhóm.
3. Double-click vào nhóm để mở, thêm node `Previous Round`, chọn `Type` là `State`.
4. Nối dữ liệu từ node Inputs vào `start`, nối `value` vào node đầu tiên của vòng, nối kết quả của vòng vào `next`. Kết quả đó vẫn nối ra node Outputs.
5. Quay ra ngoài, chọn nhóm. Trong panel, đặt `Repeat` là `N times` và gõ số vòng vào `rounds`.

Nhóm không lặp vẫn đo được, khi đó chỉ có một kết quả là output của nhóm. Nhóm lặp `Each block` hoặc `Each line` thì không đo được, vì mỗi vòng xử lý một phần khác của dữ liệu.

Project mẫu `Attack a toy cipher` (menu project, `Open sample`) đã dựng sẵn một nhóm như vậy.

### Các quy ước chung
- **Node chạy trên bản sao của nhóm.** Sơ đồ đang mở không đổi. Sửa nhóm thì node tự đo lại.
- **Phải nối dữ liệu mẫu vào nhóm.** App lấy độ dài và hình dạng của input từ giá trị đang nối. Input kiểu bytes chưa nối gì thì được coi là dài 16 byte.
- **Hiệu, mặt nạ và khóa viết bằng hex**, dài đúng bằng input hoặc output tương ứng. State có 4 phần tử 4 bit thì dài 2 byte, ví dụ `0b00`.
- **Bit 0 là bit cao nhất của byte đầu tiên.** Trong `0b00`, phần tử thứ hai có giá trị `B`.
- **Input và output được đo dài tối đa 64 byte**, và app chỉ đo 64 vòng đầu.
- **Kết quả lặp lại được.** Cùng thiết lập thì ra cùng số. Bấm `New random data` để thử với bộ dữ liệu ngẫu nhiên khác.
- **Xem báo cáo đầy đủ:** dòng trạng thái trên node chỉ ghi kết quả của vòng cuối. Bấm `Inspect` cạnh output `report` để xem mọi vòng.

### Các input khác được xử lý thế nào
Đây là điểm dễ hiểu nhầm nhất, vì mỗi công cụ cần khóa theo một cách:

| Công cụ | Khóa và các input khác |
|---|---|
| Check Decryption | cùng một giá trị ở hai nhóm; lần đầu mọi bit 0, lần hai mọi bit 1, sau đó ngẫu nhiên |
| Diffusion Test | ngẫu nhiên cho mỗi mẫu |
| Differential Test | ngẫu nhiên cho mỗi cặp, hai input của một cặp dùng chung khóa |
| Linear Test, `keys` = 1 | giữ giá trị đang nối |
| Linear Test, `keys` > 1 | mỗi khóa là một giá trị ngẫu nhiên |
| Integral Test | giữ giá trị đang nối |
| Last Round Attack | giữ giá trị đang nối; đó là khóa thật cần tìm |

Input kiểu number luôn giữ giá trị đang nối, vì nó thường là số vòng.

### Khi nào một con số có nghĩa
Các phép đo dùng dữ liệu ngẫu nhiên nên luôn có sai số. Với N là số cặp hoặc số mẫu:

- **Xác suất p**: không thấy được gì nhỏ hơn khoảng 1/N. Muốn đo p tương đối chính xác thì cần số cặp ít nhất vài chục lần 1/p. Ví dụ p = 1/38 thì 10.000 cặp cho khoảng 264 lần trúng, là đủ.
- **Độ lệch**: ngẫu nhiên cũng cho độ lệch cỡ 1/(2√N). Với 10.000 mẫu, mức đó là 0,005. Muốn thấy độ lệch ε thì cần vài lần 1/ε² mẫu.
- **Input không quá 16 bit**: bật `Every input` để thử mọi giá trị của input. Với nhóm không có khóa, kết quả là chính xác. Với nhóm có khóa, Differential Test vẫn lấy khóa ngẫu nhiên cho mỗi cặp, còn Linear Test cho số chính xác với đúng khóa đang nối.

## Bảng DDT và LAT của S-box

**Câu hỏi:** S-box này để lộ hiệu nào và xấp xỉ tuyến tính nào mạnh nhất?

### Cơ chế
S-box thường là phần phi tuyến duy nhất của thuật toán, nên mọi đường tấn công vi sai và tuyến tính đều bắt đầu từ hai bảng của nó.

**DDT (trang `Differences`).** Lấy hai input lệch nhau đúng `a`, xem output lệch nhau bao nhiêu:

```
DDT[a][b] = số x thỏa S(x) ^ S(x ^ a) = b
```

Chia cho số input thì được xác suất hiệu `a` thành hiệu `b`. S-box lý tưởng rải đều các ô. Một ô lớn là một bước đi thuận lợi cho kẻ tấn công. Cộng khóa bằng XOR không làm đổi hiệu, vì `(x ^ k) ^ (x' ^ k) = x ^ x'`. Vì vậy có thể theo dõi hiệu qua nhiều vòng mà không cần biết khóa.

**LAT (trang `Linear`).** Chọn vài bit của input bằng mặt nạ `a`, vài bit của output bằng mặt nạ `b`, rồi đếm số lần hai nhóm bit có cùng tính chẵn lẻ:

```
LAT[a][b] = (số x mà a·x = b·S(x)) - (số input) / 2
```

Ô bằng 0 nghĩa là đúng một nửa số lần, tức là không cho biết gì. Ô càng xa 0, dù âm hay dương, thì S-box càng giống một hàm tuyến tính ở các bit đó. Chia cho số input thì được độ lệch (bias), nhân đôi độ lệch thì được tương quan (correlation).

### Cách dùng
1. Chọn node `S-box`, chọn một bảng có sẵn (AES, PRESENT, Ascon, Heys) hoặc gõ bảng vào `table`.
2. Xem mục `PROPERTIES` trong panel để đánh giá nhanh.
3. Bấm `Open tables...`. Hàng là `a`, cột là `b`, ô càng xa 0 càng đậm.
4. Rê chuột vào một ô để xem xác suất hoặc độ lệch. Click để chép cặp `a b`.

### Đọc `PROPERTIES`

| Chỉ số | Ý nghĩa | Muốn | Heys | PRESENT | Ascon | AES |
|---|---|---|---|---|---|---|
| Differential uniformity | ô lớn nhất của DDT (bỏ hàng a = 0) | thấp | 8 | 4 | 8 | 4 |
| Nonlinearity | một nửa số input trừ đi ô lớn nhất của LAT | cao | 2 | 4 | 8 | 112 |
| Largest linear bias | ô lớn nhất của LAT, trên số input | thấp | 6/16 | 4/16 | 8/32 | 16/256 |
| Algebraic degree | bậc của các bit ra khi viết thành đa thức của các bit vào | cao | 3 | 3 | 2 | 7 |
| Differential branch number | ít nhất bao nhiêu bit khác nhau ở input và output cộng lại | cao | 3 | 3 | 3 | 2 |
| Linear branch number | như trên, cho mặt nạ | cao | 2 | 2 | 3 | 2 |
| Fixed points | số x mà S(x) = x | thường muốn 0 | 0 | 0 | 0 | 0 |

- Chỉ so sánh trực tiếp hai S-box cùng cỡ. Khác cỡ thì so tỉ lệ: ô lớn nhất của DDT là 4/16 với PRESENT nhưng chỉ 4/256 với AES.
- Branch number vi sai từ 3 trở lên nghĩa là đổi một bit vào thì luôn đổi ít nhất hai bit ra. Điều này quan trọng khi lớp trộn chỉ là hoán vị bit, như PRESENT.

### Ví dụ
S-box `Heys tutorial`: DDT tại (B, 2) là 8, tức hiệu `B` thành `2` với xác suất 8/16. LAT tại (B, 4) là +4, tức xấp xỉ này đúng 12 trên 16 input, độ lệch +4/16.

## Matrix

**Câu hỏi:** lớp trộn này bắt hiệu lan ra ít nhất bao nhiêu phần tử?

### Cơ chế
Node nhân từng cột của State (hoặc cả mảng một chiều) với một ma trận vuông trên GF(2^n). Hiệu đi qua ma trận theo một cách cố định, vì `M·x ^ M·x' = M·(x ^ x')`. Do đó ma trận không làm giảm xác suất, mà ép hiệu lan sang nhiều phần tử, để vòng sau có nhiều S-box phải chịu hiệu hơn.

**Branch number** đo điều này: số phần tử khác 0 ít nhất ở input và output cộng lại, với mọi input khác 0. Ma trận n hàng có branch number tối đa là n + 1. Đạt mức đó gọi là **MDS**.

MixColumns của AES có branch number 5 với ma trận 4x4, tức là MDS. Đổi một byte vào thì cả 4 byte ra đều đổi; đổi hai byte vào thì ít nhất 3 byte ra đổi.

### Cách dùng
1. Nối State vào `s`. Phần tử phải rộng 1, 4 hoặc 8 bit. Số hàng của State (hoặc độ dài mảng) phải bằng cỡ ma trận.
2. Gõ ma trận vào `matrix`, mỗi dòng một hàng, phần tử viết hex. Có sẵn MixColumns và InvMixColumns của AES.
3. Để trống `polynomial` nếu dùng đa thức mặc định: `13` (x^4 + x + 1) với 4 bit, `11B` với 8 bit.
4. Xem `PROPERTIES`: `Invertible`, `Differential branch number`, `Linear branch number`, `MDS`.

### Giới hạn
Branch number chỉ tính với ma trận tối đa 8 hàng, lớn hơn thì ghi `too large`. Ma trận có `Invertible` là `no` thì không giải mã được bằng cách đảo ngược từng lớp.

## Check Decryption

**Câu hỏi:** giải mã có trả lại đúng dữ liệu ban đầu không? Nên kiểm tra trước mọi phép đo khác, vì một lỗi dựng sơ đồ làm các con số phía sau vô nghĩa.

### Cơ chế
Node mã hóa rồi giải mã nhiều lần và so kết quả với dữ liệu ban đầu. Khóa và các input còn lại được ghép giữa hai nhóm **theo tên port**. Input của nhóm giải mã cũng nhận được output cùng tên của nhóm mã hóa, ví dụ `tag`.

### Cách dùng
1. `Encrypt with`: chọn nhóm mã hóa, rồi chọn port dữ liệu vào và port kết quả.
2. `Decrypt with`: chọn nhóm giải mã, rồi chọn hai port tương ứng.
3. Đặt cùng tên cho port khóa ở hai nhóm (mở nhóm, chọn node Inputs để đổi tên port).
4. `tests` là số lần thử, mặc định 100, tối đa 100.000.

### Đọc kết quả
- `ok` là `true` khi mọi lần thử đều đúng.
- Khi sai, `failure` ghi dữ liệu của lần sai đầu tiên để chép ra thử bằng tay. Sai ngay ở lần 1 thường là lỗi cấu trúc, vì lần đó mọi bit bằng 0.
- Đạt mọi lần thử không phải là chứng minh. Lỗi chỉ xảy ra với vài giá trị hiếm vẫn có thể lọt.

## Diffusion Test

**Câu hỏi:** đổi một bit đầu vào thì sau mấy vòng mọi bit đầu ra đều có thể đổi theo?

### Cơ chế
Với mỗi mẫu dữ liệu ngẫu nhiên, node đổi lần lượt từng bit của input, chạy nhóm, rồi đếm những bit output nào đổi sau mỗi vòng. Với thuật toán tốt, mỗi bit output đổi khoảng một nửa số lần. Nếu một bit output không bao giờ đổi theo một bit input, output đó không phụ thuộc vào input này, và kẻ tấn công có thể xử lý từng phần riêng.

### Cách dùng
1. Chọn nhóm ở `Group to test`.
2. `flip the bits of`: input cần đổi bit. Chọn bản rõ để đo khuếch tán của dữ liệu, chọn khóa để đo ảnh hưởng của khóa.
3. `watch`: output cần theo dõi.
4. `samples`: số mẫu cho mỗi bit, mặc định 20, tối đa 1.000.
5. Bấm `Open bit map...` để xem bảng bit vào, bit ra của từng vòng.

### Đọc kết quả
Ví dụ với các vòng AES (S-box, ShiftRows, MixColumns, cộng khóa):

```
round  changed  weakest input bit  linked pairs
    1    12.7%        47 (11.1%)  25.0%
    2    50.0%        30 (46.4%)  100.0%
    3    49.9%        76 (47.3%)  100.0%
```

- `changed`: trung bình bao nhiêu phần trăm bit output đổi. Tốt nhất là gần 50%.
- `weakest input bit`: bit input làm đổi ít bit output nhất.
- `linked pairs`: bao nhiêu phần trăm cặp bit vào, bit ra có ảnh hưởng tới nhau. Vòng đầu tiên đạt 100% là vòng khuếch tán hết, được ghi ở dòng trạng thái: `Full diffusion after 2 rounds`.
- Sau vòng 1, một byte chỉ ảnh hưởng tới một cột, tức 4 trên 16 byte, nên `linked pairs` là 25%.
- Trong bảng bit, màu nền là không bao giờ đổi, màu chính là đổi khoảng một nửa số lần, ngả sang màu báo lỗi là gần như luôn đổi. Luôn đổi cũng là điểm yếu, vì đoán trước được.

### Giới hạn
- Khuếch tán hết là điều kiện cần, chưa đủ để an toàn. AES khuếch tán hết sau 2 vòng nhưng 3 vòng vẫn bị [Integral Test](#integral-test) phân biệt được.
- `linked pairs` chưa đạt 100% có thể do ít mẫu. Tăng `samples` trước khi kết luận.

## Differential Test

**Câu hỏi:** hai bản rõ lệch nhau một hiệu cho trước thì hai kết quả hay lệch nhau bao nhiêu, sau từng vòng?

### Cơ chế
Mỗi cặp gồm một input ngẫu nhiên `x` và `x ^ difference`. Node chạy cả hai với cùng khóa, XOR hai output sau mỗi vòng rồi đếm từng hiệu. Với thuật toán lý tưởng có output n bit, mỗi hiệu ra chỉ xuất hiện với xác suất khoảng 2^-n. Một hiệu xuất hiện nhiều hơn hẳn mức đó là dấu hiệu để phân biệt thuật toán với ngẫu nhiên, và để tấn công khóa vòng cuối.

Có thể ước lượng trước bằng DDT. **Đường đi vi sai** là một chuỗi hiệu qua từng vòng. Nhân xác suất của các S-box hoạt động, tức S-box có hiệu vào khác 0, thì được xác suất của đường đi. Phép đo thường cho số **lớn hơn hoặc bằng** ước lượng này, vì nhiều đường đi khác nhau có thể cùng dẫn tới một hiệu ra.

### Cách dùng
1. Chọn nhóm, chọn input nhận hiệu (`put the difference into`) và output theo dõi (`watch`).
2. Gõ `difference`. Nên bắt đầu với hiệu chỉ chạm một S-box, tại hàng có ô lớn trong DDT.
3. `expected` để trống nếu chưa biết hiệu ra; node sẽ liệt kê các hiệu hay gặp. Khi đã có một đường đi thì gõ hiệu cuối vào đây.
4. `pairs` mặc định 10.000, tối đa 1.000.000. Input không quá 16 bit thì có thể bật `Every input`.

### Đọc kết quả
Ví dụ trên project mẫu, `difference` là `0b00`, `expected` là `0606`:

```
Round 3, expected 0606: 286 of 10000 pairs, p = 0.0286 = 2^-5.13
  0606  286 of 10000 pairs, p = 0.0286 = 2^-5.13
  0624  103 of 10000 pairs, p = 0.0103 = 2^-6.60
```

- `report` liệt kê 10 hiệu hay gặp nhất của từng vòng.
- `best difference` là hiệu hay gặp nhất của vòng cuối. `probability` là xác suất của `expected`, hoặc của `best difference` nếu `expected` để trống.
- Hiệu `0606` trội hơn hẳn hiệu đứng thứ hai, nên dùng được cho Last Round Attack.
- Một tấn công vi sai cần số cặp cỡ vài lần 1/p.

### Giới hạn
- Xác suất là trung bình trên nhiều khóa ngẫu nhiên. Với một khóa cụ thể, số thật có thể khác.
- Khi mọi hiệu trong danh sách chỉ xuất hiện một hai lần, đó là nhiễu. Không thấy hiệu trội với một `difference` không có nghĩa là không có hiệu xấu nào khác.

## Linear Test

**Câu hỏi:** một nhóm bit của bản rõ và một nhóm bit của kết quả có liên quan tuyến tính với nhau không, mạnh tới đâu?

### Cơ chế
`input mask` chọn vài bit của input, `output mask` chọn vài bit của output. Với mỗi input ngẫu nhiên, node XOR các bit được chọn ở mỗi bên rồi đếm số lần hai bên bằng nhau:

```
bias = (số lần bằng nhau) / (số mẫu) - 1/2
correlation = 2 * bias
```

Thuật toán tốt cho độ lệch gần 0 với mọi cặp mặt nạ. Độ lệch xa 0 cho kẻ tấn công một phương trình tuyến tính đúng thường xuyên hơn đoán mò.

**Dấu của độ lệch phụ thuộc khóa.** Khóa được XOR vào thì chỉ có thể lật cả phương trình, nên độ lệch đổi từ + sang -, còn độ lớn gần như giữ nguyên. Nếu lấy trung bình có dấu trên nhiều khóa, độ lệch sẽ triệt tiêu. Vì vậy node đo riêng từng khóa rồi lấy trung bình của độ lớn.

Có thể ước lượng trước bằng LAT. Với m S-box hoạt động có độ lệch ε1, ..., εm, bổ đề piling-up cho độ lệch cả đường đi là `2^(m-1) * ε1 * ... * εm`.

### Cách dùng
1. Chọn nhóm, input (`mask the bits of`) và output (`watch`).
2. Gõ `input mask` và `output mask`, thường lấy từ các ô mạnh của LAT.
3. `samples` mặc định 10.000, tối đa 1.000.000. Input không quá 16 bit thì có thể bật `Every input`.
4. `keys` bằng 1 thì dùng khóa đang nối. Tăng lên 5 tới 20 (tối đa 100) để biết kết quả có đúng với mọi khóa không.

### Đọc kết quả
Ví dụ trên project mẫu với mặt nạ `0b00` và `0505`, sau 3 vòng:

```
bias -0.0303 (correlation -0.0606, |bias| = 2^-5.04)
```

- `bias` là số có dấu của vòng cuối khi `keys` là 1, và là trung bình độ lớn khi `keys` lớn hơn 1.
- `within noise` ở dòng của một khóa nghĩa là độ lệch quá nhỏ so với số mẫu, chưa kết luận được. Tăng `samples` rồi xem lại.
- Một tấn công tuyến tính cần số bản rõ cỡ vài lần 1/bias². Với độ lệch 1/32, đó là vài lần 1.024.

### Giới hạn
Với `keys` lớn hơn 1, dòng `average |bias|` không bao giờ về 0 dù không có liên hệ gì, vì nó là trung bình của các số dương. Mức nền của nó là khoảng 0,4/√samples, tức 0,004 với 10.000 mẫu, và **không giảm khi tăng số khóa**. Dòng này có thể thiếu chữ `within noise` dù chỉ là nhiễu, nên hãy tự so với mức nền. Muốn hạ mức nền thì tăng `samples`.

## Last Round Attack

**Câu hỏi:** từ một hiệu hoặc một xấp xỉ mạnh, có tìm ra được khóa của vòng cuối không, và cần bao nhiêu dữ liệu?

### Cơ chế
Giả sử thuật toán có r vòng, và ta biết một tính chất mạnh của r - 1 vòng đầu.

1. Mã hóa nhiều bản rõ bằng khóa thật.
2. Đoán vài bit của khóa vòng cuối. Với mỗi giá trị đoán, lùi mọi bản mã lại một vòng.
3. Kiểm tra tính chất ở chỗ vừa lùi tới. Đoán đúng thì tính chất hiện ra rõ. Đoán sai thì giống như trộn thêm một vòng, nên tính chất mờ đi.
4. Xếp hạng mọi khóa đoán theo điểm.

Nhờ vậy, kẻ tấn công chỉ phải đoán vài bit của một khóa vòng thay vì cả khóa.

| `Method` | Dữ liệu | Điểm của một khóa đoán |
|---|---|---|
| `Differential` | các cặp bản rõ lệch nhau `difference` | tỉ lệ cặp có hiệu `expected` trước vòng cuối |
| `Linear` | các bản rõ ngẫu nhiên | độ lớn của độ lệch giữa `input mask` và `output mask` |

Node mã hóa bằng khóa đang nối, nhưng không dùng khóa đó để đoán. Các bit khóa không đoán luôn được đặt bằng 0.

### Cách dùng
Cần hai nhóm:

- **Nhóm mã hóa** đủ r vòng, có nối khóa thật.
- **Nhóm lùi một vòng**: nhận bản mã và khóa đoán, trả về trạng thái ngay trước lớp S-box của vòng cuối. Với SPN, nhóm này gồm XOR với khóa rồi S-box bật `Inverse`.

Các bước:

1. `Encrypt with`: chọn nhóm mã hóa, port bản rõ và port bản mã.
2. `Undo the last round with`: chọn nhóm lùi, rồi chọn port cho bản mã, cho khóa đoán và cho kết quả. Hai port đầu phải khác nhau.
3. Nối một giá trị vào port khóa của nhóm lùi để app biết độ dài và hình dạng. Nối đúng khóa vòng cuối thật thì báo cáo sẽ cho biết khóa thật đứng thứ mấy.
4. `key bits`: mặt nạ hex của các bit khóa cần đoán, tối đa 16 bit. Chỉ chọn các bit ảnh hưởng tới S-box có hiệu hoặc mặt nạ khác 0. Ví dụ `expected` là `0606` thì chọn `0f0f`.
5. Gõ `difference` và `expected`, hoặc hai mặt nạ. Đây là các giá trị đã đo cho r - 1 vòng.
6. `check mask` (chỉ với `Differential`): những bit được so với `expected`. Để trống là so mọi bit. **Nên để trống** nếu các S-box không đoán có hiệu bằng 0 trong `expected`: hiệu 0 thì lùi lại vẫn là 0 với mọi khóa, nên so thêm các bit đó giúp loại bớt cặp sai.
7. `pairs`: số cặp, hoặc số bản rõ với `Linear`. Mặc định 5.000. Nên thử vài trăm trước.

### Đọc kết quả
Ví dụ với SPN của Heys đủ 4 vòng, 500 cặp, `check mask` để trống:

```
rank  key  right pairs
   1  0a0c  0.0200  <- the key now connected
   2  0a09  0.0160
   3  0f0c  0.0120
```

- Output `key` là khóa đứng đầu. `ranking` liệt kê 20 khóa đầu.
- `<- the key now connected` đánh dấu khóa đang nối vào nhóm lùi.
- Điểm của khóa đứng đầu phải gần với xác suất hoặc độ lệch đã đo ở r - 1 vòng, và cách khóa thứ hai một khoảng rõ. Điểm các khóa sát nhau nghĩa là chưa đủ dữ liệu.
- Khóa thật đứng thứ vài trên 256 vẫn là thành công một phần: chỉ còn phải thử vài khóa thay vì 256.

### Giới hạn
- **Chậm khi nhiều dữ liệu.** Số lần chạy nhóm là (số bản rõ) × (2^số bit đoán + 1), và mỗi cặp vi sai tính là hai bản rõ. Đoán 8 bit với 500 cặp mất khoảng 4 giây trên máy 4 nhân; 5.000 cặp mất khoảng 40 giây trở lên. Mỗi bit đoán thêm làm thời gian tăng gấp đôi.
- Cách này chỉ đúng khi các bit khóa không đoán không ảnh hưởng tới phần được kiểm tra. Vòng cuối có thêm lớp trộn thì phải lùi qua cả lớp đó, và thường phải đoán nhiều bit hơn.

## Integral Test

**Câu hỏi:** cho vài phần tử của input chạy qua mọi giá trị, tổng XOR của output còn bằng 0 tới vòng thứ mấy?

### Cơ chế
Đây là tấn công Square, còn gọi là integral. Thay vì xem một cặp, ta xem cả một tập input: các phần tử `active` nhận mọi giá trị đúng một lần, phần còn lại giữ nguyên. Sau mỗi vòng, mỗi phần tử output thuộc một trong bốn loại:

| Ký hiệu | Loại | Ý nghĩa |
|---|---|---|
| `C` | constant | giống nhau trong cả tập |
| `A` | all values | mỗi giá trị xuất hiện số lần bằng nhau |
| `B` | balanced | XOR của cả tập bằng 0 |
| `?` | unknown | không thấy tính chất nào |

`C` và `A` đi qua S-box khả nghịch vẫn là `C` và `A`, vì S-box chỉ đổi chỗ các giá trị. Lớp trộn cộng nhiều phần tử `A` lại thì thường chỉ còn `B`. `B` đi qua S-box thì mất, vì S-box không tuyến tính. Do đó tính chất này tồn tại vài vòng rồi biến mất, bất kể S-box mạnh tới đâu. Đây là cách tấn công cấu trúc của thuật toán, bổ sung cho vi sai và tuyến tính.

### Cách dùng
1. Chọn nhóm, input có phần tử active và output theo dõi. Nối giá trị vào mọi input khác, kể cả khóa.
2. `Element size`: 4 hoặc 8 bit, nên bằng cỡ S-box.
3. `active`: vị trí các phần tử, đếm từ 0, ví dụ `0` hoặc `0 5 10 15`. Tổng cộng tối đa 16 bit, tức 2 phần tử 8 bit hoặc 4 phần tử 4 bit.

### Đọc kết quả
Ví dụ với AES, `active` là `0`, chỉ cần 256 input:

```
round 1  AAAACCCCCCCCCCCC  16 of 16 balanced
round 2  AAAAAAAAAAAAAAAA  16 of 16 balanced
round 3  BBBBBBBBBBBBBBBB  16 of 16 balanced
round 4  ????????????????  0 of 16 balanced
```

- Mỗi chữ là một phần tử của output. Số phần tử `balanced` ở cuối dòng tính cả `C`, `A` và `B`.
- `last balanced round` là vòng cuối còn ít nhất một phần tử không phải `?`. Ở đây là 3, nghĩa là 256 bản rõ đủ để phân biệt AES 3 vòng với ngẫu nhiên.

### Giới hạn
- Một phần tử có thể ra `B` do tình cờ, với xác suất 1/256 nếu rộng 8 bit và 1/16 nếu rộng 4 bit. Bấm `New random data` vài lần, và đổi cả khóa. Chỉ tin phần tử nào lần nào cũng `B`.
- Kết quả đúng với khóa đang nối và phần input giữ nguyên hiện tại. Đây là quan sát, không phải chứng minh.

## Active S-boxes

**Câu hỏi:** mọi đường đi vi sai và tuyến tính phải đi qua ít nhất bao nhiêu S-box?

### Cơ chế
S-box **hoạt động** là S-box có hiệu (hoặc mặt nạ) khác 0 đi vào. Nếu mỗi S-box hoạt động có xác suất tối đa p và đường đi nào cũng phải qua ít nhất k S-box, thì mọi đường đi có xác suất tối đa p^k.

Node **không chạy nhóm**. Nó đọc cấu trúc của một vòng, chỉ theo dõi phần tử nào khác 0, và thử mọi tập phần tử có thể:

- XOR với khóa không đổi hiệu.
- S-box khả nghịch giữ phần tử khác 0 vẫn khác 0. Mỗi phần tử khác 0 tính là một S-box hoạt động.
- Permutation dời phần tử tới chỗ khác.
- Matrix: số phần tử khác 0 ở cột vào và cột ra cộng lại phải ít nhất bằng branch number.

Đây là cách lập luận wide trail của AES. Khác với Differential Test chỉ đo một hiệu, kết quả ở đây áp dụng cho mọi đường đi.

### Cách dùng
1. Dựng một vòng chỉ bằng S-box, Permutation (`Moves` là `Elements`), Matrix và XOR với khóa. Phần tử của State phải rộng bằng S-box.
2. Cho nhóm lặp `N times`, có đúng một node `Previous Round` kiểu State mang trạng thái.
3. Chọn nhóm trong panel của `Active S-boxes`.

### Đọc kết quả
Ví dụ với AES 4 vòng:

```
round  differential  max probability  linear  max correlation
    1             1             2^-6       1             2^-3
    2             5            2^-30       5            2^-15
    3             9            2^-54       9            2^-27
    4            25           2^-150      25            2^-75
```

- Xác suất lớn nhất qua S-box của AES là 4/256 = 2^-6, nên 25 S-box cho 2^-150.
- Khối của AES là 128 bit nên chỉ có 2^128 bản rõ. Xác suất dưới 2^-128 nghĩa là không đường đi vi sai đơn lẻ nào dùng được sau 4 vòng.
- Khi thiết kế, tìm vòng đầu tiên mà xác suất xuống dưới 2^-(cỡ khối), rồi cộng thêm số vòng dự phòng.

### Giới hạn
- S-box phải khả nghịch (`Invertible` là `yes`). Node không tự kiểm tra điều này; S-box không khả nghịch có thể biến hiệu khác 0 thành 0, khi đó số đếm không còn là chặn dưới đúng.
- State tối đa 20 phần tử.
- Chưa đọc được hoán vị bit (như PRESENT và SPN của Heys), Feistel, ARX và node Function. Node sẽ báo rõ node nào không đọc được.
- Đây là chặn cho **từng đường đi**. Nhiều đường đi cùng tới một hiệu ra thì xác suất cộng lại, nên hiệu đó có thể mạnh hơn mức này.
- Con số không nói gì về các kiểu tấn công khác, ví dụ integral.

## Bài thực hành: từ S-box tới khóa

Bài này đi trọn một cuộc tấn công trên SPN 16 bit trong bài hướng dẫn của Howard Heys, "A Tutorial on Linear and Differential Cryptanalysis". Mở project mẫu `Attack a toy cipher`. Mẫu có sẵn nhóm `Three rounds`, một Differential Test và một Linear Test. Mỗi vòng gồm XOR khóa, bốn S-box 4 bit, rồi hoán vị bit: bit i của S-box j đi tới bit j của S-box i.

### 1. Tìm hiệu tốt cho S-box
Double-click vào nhóm `Three rounds`, chọn node `Heys S-box`, bấm `Open tables...`. Ở trang `Differences`:

- hàng B, cột 2 có giá trị 8: hiệu `B` thành `2` với xác suất 8/16;
- hàng 4, cột 6 có giá trị 6: hiệu `4` thành `6` với xác suất 6/16;
- hàng 2, cột 5 có giá trị 6: hiệu `2` thành `5` với xác suất 6/16.

### 2. Nối các bước thành đường đi qua 3 vòng

| Vòng | Hiệu vào | Qua S-box | Sau hoán vị | Xác suất của vòng |
|---|---|---|---|---|
| 1 | `0b00` | `0200` | `0040` | 8/16 |
| 2 | `0040` | `0060` | `0220` | 6/16 |
| 3 | `0220` | `0550` | `0606` | 6/16 × 6/16 |

Nhân lại: 1/2 × 3/8 × 3/8 × 3/8 = 27/1024, khoảng 0,026.

### 3. Đo lại bằng Differential Test
Chọn node `Differential: 0B00 to 0606` rồi mở `report`. Sau vòng 1, hiệu `0040` xuất hiện 50,7% số cặp. Sau vòng 2, `0220` xuất hiện 19,0%, gần với 1/2 × 3/8 = 18,75%. Sau vòng 3, `0606` xuất hiện 2,86%, cao hơn 27/1024 một chút, một phần do sai số và một phần do các đường đi khác cùng tới `0606`.

### 4. Làm tương tự với tuyến tính
Ở trang `Linear` của S-box, ô (B, 4) là +4 và ô (4, 5) là -4. Đường đi là `0b00` → `0400` → `0404` → `0505`, qua 4 S-box hoạt động, mỗi S-box có độ lệch 1/4. Piling-up cho 2^3 × (1/4)^4 = 1/32, khoảng 0,031.

Node `Linear: 0B00 and 0505` đo được -0,0303. Đặt `keys` là 5: các khóa cho độ lớn từ 0,027 tới 0,036.

### 5. Thêm vòng thứ 4
Bài của Heys có vòng cuối gồm XOR khóa, S-box, rồi XOR thêm một khóa nữa, không có hoán vị. Dựng ở ngoài nhóm `Three rounds`:

1. Thêm hai node State cho hai khóa: `Shape` là `Array`, `Element size` là `4 bits`, `Length` là 4. Gõ `9e07` vào khóa thứ nhất và `7a3c` vào khóa thứ hai.
2. Nối output của `Three rounds` vào một node XOR cùng khóa thứ nhất, rồi vào một node S-box dùng bảng `Heys tutorial`, rồi vào một XOR cùng khóa thứ hai. Nối XOR cuối ra một node Hex, để nhóm có output.
3. Chọn `Three rounds`, hai XOR và S-box, nhấn `Ctrl+G`. Đặt tên nhóm là `Cipher`.

Nên đưa khóa qua node State như trên thay vì nối thẳng Hex vào XOR. Hiện app có lỗi: project có XOR giữa State và bytes nối ra port State đôi khi lưu xong không mở lại được.

### 6. Dựng nhóm lùi một vòng
1. Thêm hai node State cùng hình dạng: một cho bản mã (giá trị bất kỳ), một cho khóa đoán. Gõ `7a3c` vào khóa đoán để báo cáo cho biết khóa thật đứng thứ mấy.
2. Nối cả hai vào một XOR, rồi vào một S-box dùng bảng `Heys tutorial` và bật `Inverse`. Nối output của S-box ra một node Hex.
3. Chọn XOR và S-box này, nhấn `Ctrl+G`. Đặt tên nhóm là `Undo last round`.

### 7. Tìm khóa
Thêm node `Last Round Attack`:

1. `Encrypt with` là `Cipher`, với port bản rõ là `plaintext`.
2. `Undo the last round with` là `Undo last round`. Chọn port bản mã và port khóa đoán.
3. `key bits`: `0f0f`, `difference`: `0b00`, `expected`: `0606`, `check mask` để trống, `pairs`: 500.

Sau vài giây, node báo `Best guess 0a0c, the key now connected`. Đó đúng là các bit của `7a3c` nằm trong mặt nạ `0f0f`: hai nibble `a` và `c`.

### 8. Thử với ít dữ liệu và với `Linear`
- Chuyển `Method` sang `Linear`, mặt nạ `0b00` và `0505`. Với 500 bản rõ, khóa đứng đầu là sai và khóa thật đứng thứ 245 trên 256. Với 2.000 bản rõ, khóa thật lên thứ 4. Với 10.000 bản rõ (khoảng 40 giây), nó đứng thứ 3 và ba khóa đầu có điểm sát nhau: 0,0315, 0,0313, 0,0303.
- Bài học: độ lệch 1/32 cần vài lần 1.024 bản rõ mới bắt đầu thấy được, và khi điểm sát nhau thì phải coi cả nhóm đứng đầu là ứng viên. Với cặp khóa này, vi sai cần ít dữ liệu hơn tuyến tính.

## Công cụ cho dữ liệu

Các node này cũng thuộc nhóm Analysis, nhưng xem xét dữ liệu có sẵn chứ không chạy một nhóm.

### Byte Statistics
- **Cơ chế:** đếm 256 giá trị byte, tính entropy Shannon (trung bình mỗi byte mang bao nhiêu bit thông tin), và đếm số khối trùng với một khối đứng trước.
- **Cách dùng:** nối dữ liệu vào `data`, chọn `Block size` bằng cỡ khối của thuật toán (AES là 16 byte).
- **Đọc kết quả:** dữ liệu mã hóa hoặc nén có entropy gần 8, văn bản thường thấp hơn nhiều. Dữ liệu ngắn không thể đạt 8, nên trạng thái ghi kèm mức cao nhất có thể. `repeated blocks` lớn hơn 0 trên bản mã là dấu hiệu của chế độ ECB.
- **Thử ngay:** project mẫu `See patterns in ECB`.

### Randomness Test
- **Cơ chế:** chạy các phép thử thống kê: số bit 1, số lần đổi bit, cân bằng của từng đoạn (theo NIST SP 800-22), và từ 1.280 byte trở lên thì thêm phân bố byte và tương quan giữa hai byte liền nhau. Mỗi phép thử cho một giá trị p: xác suất dữ liệu ngẫu nhiên thật cho kết quả lệch ít nhất tới mức này.
- **Cách dùng:** nối ít nhất 128 byte vào `data`. Nên dùng output của thuật toán với input có cấu trúc, ví dụ một bộ đếm.
- **Đọc kết quả:** p dưới 0,001 là `fail`. Dữ liệu ngẫu nhiên thật cũng rớt mỗi phép thử khoảng 1 trên 1.000 lần, nên hãy thử lại với dữ liệu khác trước khi kết luận.
- **Giới hạn:** đạt mọi phép thử **không** có nghĩa là an toàn. Nhiều thuật toán yếu vẫn cho output trông ngẫu nhiên.

### XOR Crack
- **Cơ chế:** nếu khóa dài L byte lặp lại, các byte cách nhau L vị trí được XOR với cùng một byte khóa. Với mỗi độ dài L, node tách dữ liệu thành L cột, thử 256 giá trị cho từng cột và chấm điểm theo tần suất chữ cái tiếng Anh. Khóa dài luôn khớp hơn, nên mỗi byte khóa bị trừ điểm để so công bằng.
- **Cách dùng:** nối bản mã vào `data`, đặt `max key length` (mặc định 32, tối đa 256), hoặc chọn `Key` là `Single byte`.
- **Đọc kết quả:** `candidates` liệt kê 5 khóa tốt nhất kèm đoạn giải thử. Chọn khóa khác ở `Use candidate`. Tỉ lệ `readable` dưới 90% thì nhiều khả năng dữ liệu gốc không phải text, hoặc không phải XOR với khóa lặp.
- **Giới hạn:** chỉ dùng cho dữ liệu gốc là text, tốt nhất là tiếng Anh. Dữ liệu cần dài hơn khóa nhiều lần. Node chỉ xem 64 KB đầu để đoán khóa.
- **Thử ngay:** project mẫu `Crack repeating XOR`.

### Crib Drag
- **Cơ chế:** hai tin mã hóa bằng cùng một dòng khóa thì `c1 ^ c2 = p1 ^ p2`, khóa bị triệt tiêu. Đoán đúng một từ của tin này ở đúng vị trí thì XOR vào sẽ hiện ra chữ của tin kia.
- **Cách dùng:** XOR hai bản mã, nối vào `xored`. Gõ một từ hay gặp vào `guess`, ví dụ ` the ` (có dấu cách hai đầu). Bấm `Read both texts...` để đọc dần cả hai tin: gõ chữ vào tin này thì tin kia hiện ra.
- **Đọc kết quả:** `matches` liệt kê những vị trí cho ra chữ đọc được, tốt nhất trước. Từ đoán càng dài thì càng ít vị trí trúng do tình cờ.
- **Thử ngay:** project mẫu `Guess words in two messages`.

### Find Pattern
- **Cơ chế:** tìm mọi vị trí khớp với mẫu, kể cả các chỗ chồng lên nhau.
- **Cách dùng:** chọn `Pattern` là `Bytes`, `Text` hoặc `Hex with ??`. `??` khớp với một byte bất kỳ, ví dụ `30 82 ?? ?? 02`.
- **Đọc kết quả:** `count` là số chỗ khớp, `positions` liệt kê tối đa 10.000 vị trí đầu.

## Thông báo thường gặp

| Thông báo | Cách xử lý |
|---|---|
| `Choose a group in the panel` | Chọn nhóm. Danh sách trống thì tạo nhóm bằng `Ctrl+G`. |
| `Type a difference of 2 bytes for ...` | Hiệu, mặt nạ phải dài đúng bằng port. Thêm số 0 cho đủ. |
| `The difference is all zeros...` | Hai input của cặp giống hệt nhau. Gõ một hiệu khác 0. |
| `"Every input" works with inputs of at most 16 bits` | Tắt `Every input`, dùng dữ liệu ngẫu nhiên. |
| `Connect a value to "key" of the group...` | Nối khóa vào nhóm. Với Linear Test cũng có thể đặt `keys` lớn hơn 1. |
| `... works on one piece of its input per round` | Nhóm đang lặp `Each block` hoặc `Each line`. Đổi sang `N times`. |
| `... is a state: connect one, so its shape is known` | Nối một node State có đúng hình dạng vào port đó. |
| `Choose different inputs of ...` | Bản mã và khóa đoán đang vào cùng một port của nhóm lùi. |
| `... moves bits. This count follows whole elements...` | Active S-boxes chưa đọc được hoán vị bit. Dùng Differential Test và Linear Test. |
| `Two inputs of ... depend on the state` | Active S-boxes chưa đọc được Feistel và ARX. |

## Thuật ngữ

- **Hiệu (difference):** XOR của hai giá trị.
- **Mặt nạ (mask):** các bit bằng 1 chỉ ra những bit được chọn.
- **Tính chẵn lẻ (parity):** XOR của các bit được chọn.
- **Độ lệch (bias):** tần suất một phương trình đúng, trừ đi 1/2.
- **Tương quan (correlation):** hai lần độ lệch.
- **Đường đi (trail):** chuỗi hiệu hoặc mặt nạ cụ thể qua từng vòng.
- **S-box hoạt động:** S-box có hiệu hoặc mặt nạ khác 0 đi vào.
- **Bộ phân biệt (distinguisher):** tính chất cho phép phân biệt thuật toán với hoán vị ngẫu nhiên.
- **SPN:** thuật toán xếp xen kẽ lớp S-box, lớp trộn và cộng khóa.
- **Feistel, ARX:** hai kiểu cấu trúc khác; ARX chỉ dùng phép cộng, xoay bit và XOR.
