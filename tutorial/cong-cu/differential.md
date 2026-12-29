# Differential Test

**Câu hỏi:** hai bản rõ lệch nhau một hiệu cho trước thì hai kết quả hay lệch nhau bao nhiêu, sau từng vòng?

**Dựa trên:** thám mã vi sai của Biham và Shamir (1991); trung bình trên khóa ngẫu nhiên theo mô hình Markov của Lai, Massey và Murphy (1991). Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
Mỗi cặp gồm một input ngẫu nhiên `x` và `x ^ difference`. Node chạy cả hai với cùng khóa, XOR hai output sau mỗi vòng rồi đếm từng hiệu. Với thuật toán lý tưởng có output n bit, mỗi hiệu ra chỉ xuất hiện với xác suất khoảng 2^-n. Một hiệu xuất hiện nhiều hơn hẳn mức đó là dấu hiệu để phân biệt thuật toán với ngẫu nhiên, và để tấn công khóa vòng cuối.

Có thể ước lượng trước bằng DDT. **Đường đi vi sai** là một chuỗi hiệu qua từng vòng. Nhân xác suất của các S-box hoạt động, tức S-box có hiệu vào khác 0, thì được xác suất của đường đi. Phép đo thường cho số **lớn hơn hoặc bằng** ước lượng này, vì nhiều đường đi khác nhau có thể cùng dẫn tới một hiệu ra.

## Cách dùng
1. Chọn nhóm, chọn input nhận hiệu (`put the difference into`) và output theo dõi (`watch`).
2. Gõ `difference`. Nên bắt đầu với hiệu chỉ chạm một S-box, tại hàng có ô lớn trong DDT.
3. `expected` để trống nếu chưa biết hiệu ra; node sẽ liệt kê các hiệu hay gặp. Khi đã có một đường đi thì gõ hiệu cuối vào đây.
4. `pairs` mặc định 10.000, tối đa 1.000.000. Input không quá 16 bit thì có thể bật `Every input`.

## Đọc kết quả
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

## Giới hạn
- Xác suất là trung bình trên nhiều khóa ngẫu nhiên. Với một khóa cụ thể, số thật có thể khác.
- Khi mọi hiệu trong danh sách chỉ xuất hiện một hai lần, đó là nhiễu. Không thấy hiệu trội với một `difference` không có nghĩa là không có hiệu xấu nào khác.
