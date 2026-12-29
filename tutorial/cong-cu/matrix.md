# Matrix

**Câu hỏi:** lớp trộn này bắt hiệu lan ra ít nhất bao nhiêu phần tử?

**Dựa trên:** branch number trong chiến lược wide trail của Daemen và Rijmen (2002). Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
Node nhân từng cột của State (hoặc cả mảng một chiều) với một ma trận vuông trên GF(2^n). Hiệu đi qua ma trận theo một cách cố định, vì `M·x ^ M·x' = M·(x ^ x')`. Do đó ma trận không làm giảm xác suất, mà ép hiệu lan sang nhiều phần tử, để vòng sau có nhiều S-box phải chịu hiệu hơn.

**Branch number** đo điều này: số phần tử khác 0 ít nhất ở input và output cộng lại, với mọi input khác 0. Ma trận n hàng có branch number tối đa là n + 1. Đạt mức đó gọi là **MDS**.

MixColumns của AES có branch number 5 với ma trận 4x4, tức là MDS. Đổi một byte vào thì cả 4 byte ra đều đổi; đổi hai byte vào thì ít nhất 3 byte ra đổi.

## Cách dùng
1. Nối State vào `s`. Phần tử phải rộng 1, 4 hoặc 8 bit. Số hàng của State (hoặc độ dài mảng) phải bằng cỡ ma trận.
2. Gõ ma trận vào `matrix`, mỗi dòng một hàng, phần tử viết hex. Có sẵn MixColumns và InvMixColumns của AES.
3. Để trống `polynomial` nếu dùng đa thức mặc định: `13` (x^4 + x + 1) với 4 bit, `11B` với 8 bit.
4. Xem `PROPERTIES`: `Invertible`, `Differential branch number`, `Linear branch number`, `MDS`.

## Giới hạn
Branch number chỉ tính với ma trận tối đa 8 hàng, lớn hơn thì ghi `too large`. Ma trận có `Invertible` là `no` thì không giải mã được bằng cách đảo ngược từng lớp.
