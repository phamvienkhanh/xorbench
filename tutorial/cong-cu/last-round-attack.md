# Last Round Attack

**Câu hỏi:** từ một hiệu hoặc một xấp xỉ mạnh, có tìm ra được khóa của vòng cuối không, và cần bao nhiêu dữ liệu?

**Dựa trên:** khôi phục khóa vòng cuối của Biham và Shamir (1991) và Algorithm 2 của Matsui (1993), trình bày theo Heys (2002). Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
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

## Cách dùng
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

## Đọc kết quả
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
- Nhiều khóa cùng điểm thì thứ tự giữa chúng không có nghĩa. Dòng trạng thái báo `tied with ... other keys` khi khóa đứng đầu bằng điểm khóa khác, và `shares ranks a to b` khi khóa đang nối cùng điểm với các khóa từ hạng a tới b.

## Giới hạn
- **Chậm khi nhiều dữ liệu.** Số lần chạy nhóm là (số bản rõ) × (2^số bit đoán + 1), và mỗi cặp vi sai tính là hai bản rõ. Đoán 8 bit với 500 cặp mất khoảng 3 giây trên máy 4 nhân; 5.000 cặp mất khoảng 30 giây. Mỗi bit đoán thêm làm thời gian tăng gấp đôi.
- Cách này chỉ đúng khi các bit khóa không đoán không ảnh hưởng tới phần được kiểm tra. Trước khi chấm điểm, node lùi 128 bản mã đầu với các bit không đoán bằng 0 rồi bằng hai giá trị ngẫu nhiên. Kết quả kiểm của bản mã nào đổi thì node báo lỗi `... also depend on key bits that "key bits" does not guess`: hãy đoán thêm các bit đó, hoặc thu hẹp `check mask` hay `output mask`.
- Vòng cuối có thêm lớp trộn thì phải lùi qua cả lớp đó, và thường phải đoán nhiều bit hơn.
