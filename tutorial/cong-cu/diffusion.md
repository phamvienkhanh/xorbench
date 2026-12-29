# Diffusion Test

**Câu hỏi:** đổi một bit đầu vào thì sau mấy vòng mọi bit đầu ra đều có thể đổi theo?

**Dựa trên:** tiêu chí thác lũ chặt (SAC) của Webster và Tavares (1985), tính đầy đủ (completeness) của Kam và Davida (1979). Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
Với mỗi mẫu dữ liệu ngẫu nhiên, node đổi lần lượt từng bit của input, chạy nhóm, rồi đếm những bit output nào đổi sau mỗi vòng. Với thuật toán tốt, mỗi bit output đổi khoảng một nửa số lần. Nếu một bit output không bao giờ đổi theo một bit input, output đó không phụ thuộc vào input này, và kẻ tấn công có thể xử lý từng phần riêng.

## Cách dùng
1. Chọn nhóm ở `Group to test`.
2. `flip the bits of`: input cần đổi bit. Chọn bản rõ để đo khuếch tán của dữ liệu, chọn khóa để đo ảnh hưởng của khóa.
3. `watch`: output cần theo dõi.
4. `samples`: số mẫu cho mỗi bit, mặc định 100, tối đa 1.000.
5. Bấm `Open bit map...` để xem bảng bit vào, bit ra của từng vòng.

## Đọc kết quả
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

## Giới hạn
- Khuếch tán hết là điều kiện cần, chưa đủ để an toàn. AES khuếch tán hết sau 2 vòng nhưng 3 vòng vẫn bị [Integral Test](../cong-cu/integral.md) phân biệt được.
- `linked pairs` chưa đạt 100% có thể do ít mẫu. Một cặp bit chỉ đổi với xác suất q thì không đổi lần nào trong N mẫu với xác suất (1 − q)^N, dưới 5% khi q ≥ 3/N (quy tắc số 3). Report ghi mức 3/N đó, và trạng thái ghi `No full diffusion seen in N samples`. Ví dụ PRESENT: với 20 mẫu node báo chưa khuếch tán hết sau 4 vòng, với 100 mẫu thì đúng là sau 3 vòng. Tăng `samples` trước khi kết luận.
