# Công cụ cho dữ liệu

Các node này cũng thuộc nhóm Analysis, nhưng xem xét dữ liệu có sẵn chứ không chạy một nhóm.

## Byte Statistics
- **Cơ chế:** đếm 256 giá trị byte, tính entropy Shannon (trung bình mỗi byte mang bao nhiêu bit thông tin), và đếm số khối trùng với một khối đứng trước.
- **Cách dùng:** nối dữ liệu vào `data`, chọn `Block size` bằng cỡ khối của thuật toán (AES là 16 byte).
- **Đọc kết quả:** dữ liệu mã hóa hoặc nén có entropy gần 8, văn bản thường thấp hơn nhiều. Dữ liệu ngắn không thể đạt 8, nên trạng thái ghi kèm mức cao nhất có thể. `repeated blocks` lớn hơn 0 trên bản mã là dấu hiệu của chế độ ECB.
- **Thử ngay:** project mẫu `See patterns in ECB`.

## Randomness Test
- **Cơ chế:** chạy các phép thử thống kê: số bit 1, số lần đổi bit, cân bằng của từng đoạn (theo NIST SP 800-22), và từ 1.280 byte trở lên thì thêm phân bố byte và tương quan giữa hai byte liền nhau. Mỗi phép thử cho một giá trị p: xác suất dữ liệu ngẫu nhiên thật cho kết quả lệch ít nhất tới mức này.
- **Cách dùng:** nối ít nhất 128 byte vào `data`. Nên dùng output của thuật toán với input có cấu trúc, ví dụ một bộ đếm.
- **Đọc kết quả:** p dưới 0,001 là `fail`. Dữ liệu ngẫu nhiên thật cũng rớt mỗi phép thử khoảng 1 trên 1.000 lần, nên hãy thử lại với dữ liệu khác trước khi kết luận.
- **Giới hạn:** đạt mọi phép thử **không** có nghĩa là an toàn. Nhiều thuật toán yếu vẫn cho output trông ngẫu nhiên.

## XOR Crack
- **Cơ chế:** nếu khóa dài L byte lặp lại, các byte cách nhau L vị trí được XOR với cùng một byte khóa. Với mỗi độ dài L, node tách dữ liệu thành L cột, thử 256 giá trị cho từng cột và chấm điểm theo tần suất chữ cái tiếng Anh. Khóa dài luôn khớp hơn, nên mỗi byte khóa bị trừ điểm để so công bằng.
- **Cách dùng:** nối bản mã vào `data`, đặt `max key length` (mặc định 32, tối đa 256), hoặc chọn `Key` là `Single byte`.
- **Đọc kết quả:** `candidates` liệt kê 5 khóa tốt nhất kèm đoạn giải thử. Chọn khóa khác ở `Use candidate`. Tỉ lệ `readable` dưới 90% thì nhiều khả năng dữ liệu gốc không phải text, hoặc không phải XOR với khóa lặp.
- **Giới hạn:** chỉ dùng cho dữ liệu gốc là text, tốt nhất là tiếng Anh. Dữ liệu cần dài hơn khóa nhiều lần. Node chỉ xem 64 KB đầu để đoán khóa.
- **Thử ngay:** project mẫu `Crack repeating XOR`.

## Crib Drag
- **Cơ chế:** hai tin mã hóa bằng cùng một dòng khóa thì `c1 ^ c2 = p1 ^ p2`, khóa bị triệt tiêu. Đoán đúng một từ của tin này ở đúng vị trí thì XOR vào sẽ hiện ra chữ của tin kia.
- **Cách dùng:** XOR hai bản mã, nối vào `xored`. Gõ một từ hay gặp vào `guess`, ví dụ ` the ` (có dấu cách hai đầu). Bấm `Read both texts...` để đọc dần cả hai tin: gõ chữ vào tin này thì tin kia hiện ra.
- **Đọc kết quả:** `matches` liệt kê những vị trí cho ra chữ đọc được, tốt nhất trước. Từ đoán càng dài thì càng ít vị trí trúng do tình cờ.
- **Thử ngay:** project mẫu `Guess words in two messages`.

## Find Pattern
- **Cơ chế:** tìm mọi vị trí khớp với mẫu, kể cả các chỗ chồng lên nhau.
- **Cách dùng:** chọn `Pattern` là `Bytes`, `Text` hoặc `Hex with ??`. `??` khớp với một byte bất kỳ, ví dụ `30 82 ?? ?? 02`.
- **Đọc kết quả:** `count` là số chỗ khớp, `positions` liệt kê tối đa 10.000 vị trí đầu.
