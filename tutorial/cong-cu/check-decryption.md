# Check Decryption

**Câu hỏi:** giải mã có trả lại đúng dữ liệu ban đầu không? Nên kiểm tra trước mọi phép đo khác, vì một lỗi dựng sơ đồ làm các con số phía sau vô nghĩa.

**Dựa trên:** không phải phương pháp thám mã, mà là phép thử trực tiếp: mã hóa rồi giải mã và so sánh. Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
Node mã hóa rồi giải mã nhiều lần và so kết quả với dữ liệu ban đầu. Khóa và các input còn lại được ghép giữa hai nhóm **theo tên port**. Input của nhóm giải mã cũng nhận được output cùng tên của nhóm mã hóa, ví dụ `tag`.

## Cách dùng
1. `Encrypt with`: chọn nhóm mã hóa, rồi chọn port dữ liệu vào và port kết quả.
2. `Decrypt with`: chọn nhóm giải mã, rồi chọn hai port tương ứng.
3. Đặt cùng tên cho port khóa ở hai nhóm (mở nhóm, chọn node Inputs để đổi tên port).
4. `tests` là số lần thử, mặc định 100, tối đa 100.000.

## Đọc kết quả
- `ok` là `true` khi mọi lần thử đều đúng.
- Khi sai, `failure` ghi dữ liệu của lần sai đầu tiên để chép ra thử bằng tay. Sai ngay ở lần 1 thường là lỗi cấu trúc, vì lần đó mọi bit bằng 0.
- Đạt mọi lần thử không phải là chứng minh. Lỗi chỉ xảy ra với vài giá trị hiếm vẫn có thể lọt.
