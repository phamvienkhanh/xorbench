# Bảng DDT và LAT của S-box

**Câu hỏi:** S-box này để lộ hiệu nào và xấp xỉ tuyến tính nào mạnh nhất?

**Dựa trên:** Biham và Shamir (1991) cho DDT, Matsui (1993) cho LAT, Nyberg (1993) cho độ đồng đều vi sai và độ phi tuyến. Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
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

## Cách dùng
1. Chọn node `S-box`, chọn một bảng có sẵn (AES, PRESENT, Ascon, Heys) hoặc gõ bảng vào `table`.
2. Xem mục `PROPERTIES` trong panel để đánh giá nhanh.
3. Bấm `Open tables...`. Hàng là `a`, cột là `b`, ô càng xa 0 càng đậm.
4. Rê chuột vào một ô để xem xác suất hoặc độ lệch. Click để chép cặp `a b`.

## Đọc `PROPERTIES`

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

## Ví dụ
S-box `Heys tutorial`: DDT tại (B, 2) là 8, tức hiệu `B` thành `2` với xác suất 8/16. LAT tại (B, 4) là +4, tức xấp xỉ này đúng 12 trên 16 input, độ lệch +4/16.
