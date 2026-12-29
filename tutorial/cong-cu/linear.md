# Linear Test

**Câu hỏi:** một nhóm bit của bản rõ và một nhóm bit của kết quả có liên quan tuyến tính với nhau không, mạnh tới đâu?

**Dựa trên:** thám mã tuyến tính và bổ đề piling-up của Matsui (1993). Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
`input mask` chọn vài bit của input, `output mask` chọn vài bit của output. Với mỗi input ngẫu nhiên, node XOR các bit được chọn ở mỗi bên rồi đếm số lần hai bên bằng nhau:

```
bias = (số lần bằng nhau) / (số mẫu) - 1/2
correlation = 2 * bias
```

Thuật toán tốt cho độ lệch gần 0 với mọi cặp mặt nạ. Độ lệch xa 0 cho kẻ tấn công một phương trình tuyến tính đúng thường xuyên hơn đoán mò.

**Dấu của độ lệch phụ thuộc khóa.** Khóa được XOR vào thì chỉ có thể lật cả phương trình, nên độ lệch đổi từ + sang -, còn độ lớn gần như giữ nguyên. Nếu lấy trung bình có dấu trên nhiều khóa, độ lệch sẽ triệt tiêu. Vì vậy node đo riêng từng khóa rồi lấy trung bình của độ lớn.

Có thể ước lượng trước bằng LAT. Với m S-box hoạt động có độ lệch ε1, ..., εm, bổ đề piling-up cho độ lệch cả đường đi là `2^(m-1) * ε1 * ... * εm`.

## Cách dùng
1. Chọn nhóm, input (`mask the bits of`) và output (`watch`).
2. Gõ `input mask` và `output mask`, thường lấy từ các ô mạnh của LAT.
3. `samples` mặc định 10.000, tối đa 1.000.000. Input không quá 16 bit thì có thể bật `Every input`.
4. `keys` bằng 1 thì dùng khóa đang nối. Tăng lên 5 tới 20 (tối đa 100) để biết kết quả có đúng với mọi khóa không.

## Đọc kết quả
Ví dụ trên project mẫu với mặt nạ `0b00` và `0505`, sau 3 vòng:

```
bias -0.0303 (correlation -0.0606, |bias| = 2^-5.04)
```

- `bias` là số có dấu của vòng cuối khi `keys` là 1, và là trung bình độ lớn khi `keys` lớn hơn 1.
- `within noise` ở dòng của một khóa nghĩa là độ lệch quá nhỏ so với số mẫu, chưa kết luận được. Tăng `samples` rồi xem lại.
- Một tấn công tuyến tính cần số bản rõ cỡ vài lần 1/bias². Với độ lệch 1/32, đó là vài lần 1.024.

## Giới hạn
Với `keys` lớn hơn 1, dòng `average |bias|` không bao giờ về 0 dù không có liên hệ gì, vì nó là trung bình của các số dương. Mức nền của nó là khoảng 0,4/√samples, tức 0,004 với 10.000 mẫu, và **không giảm khi tăng số khóa**. Dòng này có thể thiếu chữ `within noise` dù chỉ là nhiễu, nên hãy tự so với mức nền. Muốn hạ mức nền thì tăng `samples`.
