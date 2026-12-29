# Active S-boxes

**Câu hỏi:** mọi đường đi vi sai và tuyến tính phải đi qua ít nhất bao nhiêu S-box?

**Dựa trên:** chiến lược wide trail của Daemen và Rijmen (2002). Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
S-box **hoạt động** là S-box có hiệu (hoặc mặt nạ) khác 0 đi vào. Nếu mỗi S-box hoạt động có xác suất tối đa p và đường đi nào cũng phải qua ít nhất k S-box, thì mọi đường đi có xác suất tối đa p^k.

Node **không chạy nhóm**. Nó đọc cấu trúc của một vòng, chỉ theo dõi phần tử nào khác 0, và thử mọi tập phần tử có thể:

- XOR với khóa không đổi hiệu.
- S-box khả nghịch giữ phần tử khác 0 vẫn khác 0. Mỗi phần tử khác 0 tính là một S-box hoạt động.
- Permutation dời phần tử tới chỗ khác.
- Matrix: số phần tử khác 0 ở cột vào và cột ra cộng lại phải ít nhất bằng branch number.

Đây là cách lập luận wide trail của AES. Khác với Differential Test chỉ đo một hiệu, kết quả ở đây áp dụng cho mọi đường đi.

## Cách dùng
1. Dựng một vòng chỉ bằng S-box, Permutation (`Moves` là `Elements`), Matrix và XOR với khóa. Phần tử của State phải rộng bằng S-box.
2. Cho nhóm lặp `N times`, có đúng một node `Previous Round` kiểu State mang trạng thái.
3. Chọn nhóm trong panel của `Active S-boxes`.

## Đọc kết quả
Ví dụ với AES 4 vòng:

```
round  differential  max probability  linear  max correlation
    1             1             2^-6       1             2^-3
    2             5            2^-30       5            2^-15
    3             9            2^-54       9            2^-27
    4            25           2^-150      25            2^-75
```

- Xác suất lớn nhất qua S-box của AES là 4/256 = 2^-6, nên 25 S-box cho 2^-150.
- Khối của AES là 128 bit nên chỉ có 2^128 bản rõ. Xác suất dưới 2^-128 nghĩa là không đường đi vi sai đơn lẻ nào dùng được sau 4 vòng.
- Khi thiết kế, tìm vòng đầu tiên mà xác suất xuống dưới 2^-(cỡ khối), rồi cộng thêm số vòng dự phòng.

## Giới hạn
- S-box phải khả nghịch (`Invertible` là `yes`), vì S-box không khả nghịch có thể biến hiệu khác 0 thành 0, khi đó số đếm không còn là chặn dưới. Node báo lỗi nếu gặp S-box như vậy.
- State tối đa 20 phần tử.
- Chưa đọc được hoán vị bit (như PRESENT và SPN của Heys), Feistel, ARX và node Function. Node sẽ báo rõ node nào không đọc được.
- Đây là chặn cho **từng đường đi**. Nhiều đường đi cùng tới một hiệu ra thì xác suất cộng lại, nên hiệu đó có thể mạnh hơn mức này.
- Con số không nói gì về các kiểu tấn công khác, ví dụ integral.
