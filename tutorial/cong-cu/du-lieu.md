# Công cụ cho dữ liệu

Ba node này nằm trong nhóm Misc, dùng để xem xét dữ liệu có sẵn, ví dụ bản mã hoặc một gói tin.

## Byte Statistics
- **Cơ chế:** đếm 256 giá trị byte, tính entropy Shannon (trung bình mỗi byte mang bao nhiêu bit thông tin), và đếm số khối trùng với một khối đứng trước.
- **Cách dùng:** nối dữ liệu vào `data`, chọn `Block size` bằng cỡ khối của thuật toán (AES là 16 byte).
- **Đọc kết quả:** dữ liệu mã hóa hoặc nén có entropy gần 8, văn bản thường thấp hơn nhiều. Dữ liệu ngắn không thể đạt 8, nên trạng thái ghi kèm mức cao nhất có thể. `repeated blocks` lớn hơn 0 trên bản mã là dấu hiệu của chế độ ECB.
- **Thử ngay:** project mẫu `See patterns in ECB`.

## Randomness Test
- **Cơ chế:** chạy các phép thử thống kê: số bit 1, số lần đổi bit, cân bằng của từng đoạn (theo NIST SP 800-22), và từ 1.280 byte trở lên thì thêm phân bố byte và tương quan giữa hai byte liền nhau. Mỗi phép thử cho một giá trị p: xác suất dữ liệu ngẫu nhiên thật cho kết quả lệch ít nhất tới mức này.
- **Cách dùng:** nối ít nhất 128 byte vào `data`. Nên dùng output của thuật toán với input có cấu trúc, ví dụ một bộ đếm.
- **Đọc kết quả:** p dưới 0,001 là `fail`. Dữ liệu ngẫu nhiên thật cũng rớt mỗi phép thử khoảng 1 trên 1.000 lần, nên hãy thử lại với dữ liệu khác trước khi kết luận.
- **Dựa trên:** NIST, *SP 800-22 Rev. 1a: A Statistical Test Suite for Random and Pseudorandom Number Generators*, 2010.
- **Giới hạn:** đạt mọi phép thử **không** có nghĩa là an toàn. Nhiều thuật toán yếu vẫn cho output trông ngẫu nhiên.

## Find Pattern
- **Cơ chế:** tìm mọi vị trí khớp với mẫu, kể cả các chỗ chồng lên nhau.
- **Cách dùng:** chọn `Pattern` là `Bytes`, `Text` hoặc `Hex with ??`. `??` khớp với một byte bất kỳ, ví dụ `30 82 ?? ?? 02`.
- **Đọc kết quả:** `count` là số chỗ khớp, `positions` liệt kê tối đa 10.000 vị trí đầu.
