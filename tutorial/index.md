# Hướng dẫn công cụ phân tích của XorBench

Tài liệu này giải thích từng công cụ phân tích của XorBench: nó trả lời câu hỏi gì, cơ chế bên trong, cách dùng từng bước, cách đọc kết quả và những giới hạn cần biết. Mọi con số trong ví dụ đều lấy từ kết quả chạy thật của app.

- Mới bắt đầu: đọc [Chuẩn bị](chuan-bi.md), rồi làm theo [Bài thực hành](thuc-hanh/heys.md).
- Đã biết cần đo gì: tra bảng dưới đây rồi đọc mục của công cụ đó.
- Muốn biết công cụ làm được gì và không làm được gì: đọc [Khả năng của công cụ](kha-nang.md).

## Chọn công cụ

| Câu hỏi | Công cụ |
|---|---|
| S-box này mạnh hay yếu, chỗ yếu nằm ở đâu? | [Bảng DDT và LAT của S-box](cong-cu/sbox.md) |
| Lớp trộn này trộn tốt không? | [Matrix](cong-cu/matrix.md) |
| Nhóm giải mã có đảo ngược đúng nhóm mã hóa không? | [Check Decryption](cong-cu/check-decryption.md) |
| Đổi một bit thì bao nhiêu bit đổi theo, sau mấy vòng thì lan hết? | [Diffusion Test](cong-cu/diffusion.md) |
| Một hiệu ở đầu vào đi tới hiệu nào, xác suất bao nhiêu? | [Differential Test](cong-cu/differential.md) |
| Một xấp xỉ tuyến tính lệch bao nhiêu? | [Linear Test](cong-cu/linear.md) |
| Từ các số trên, có tìm được khóa vòng cuối không? | [Last Round Attack](cong-cu/last-round-attack.md) |
| Cho vài phần tử chạy qua mọi giá trị thì còn dấu vết sau mấy vòng? | [Integral Test](cong-cu/integral.md) |
| Cần ít nhất bao nhiêu vòng để chặn mọi đường đi vi sai và tuyến tính? | [Active S-boxes](cong-cu/active-sboxes.md) |
| Dữ liệu lạ này có cấu trúc gì, có phải XOR với khóa lặp không? | [Công cụ cho dữ liệu](cong-cu/du-lieu.md) |

Thứ tự thường dùng khi đánh giá một thuật toán tự thiết kế: Check Decryption, bảng của S-box và Matrix, Diffusion Test, Active S-boxes, Differential Test và Linear Test, Integral Test, cuối cùng là Last Round Attack trên bản rút gọn vòng.
