# Active S-boxes

**Câu hỏi:** mọi đường đi vi sai và tuyến tính phải đi qua ít nhất bao nhiêu S-box?

**Dựa trên:** chiến lược wide trail của Daemen và Rijmen (2002) khi đếm theo phần tử; tìm kiếm có cắt nhánh của Matsui (1994) khi đếm theo bit. Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
S-box **hoạt động** là S-box có hiệu (hoặc mặt nạ) khác 0 đi vào. Nếu mỗi S-box hoạt động có xác suất tối đa p và đường đi nào cũng phải qua ít nhất k S-box, thì mọi đường đi có xác suất tối đa p^k.

Node **không chạy nhóm**. Nó đọc cấu trúc của một vòng, chỉ theo dõi phần tử nào khác 0, và thử mọi tập phần tử có thể:

- S-box khả nghịch giữ phần tử khác 0 vẫn khác 0. Mỗi phần tử khác 0 tính là một S-box hoạt động.
- Matrix: số phần tử khác 0 ở cột vào và cột ra cộng lại phải ít nhất bằng branch number.
- Mọi node khác được **thử**: node chạy riêng node đó với vài state (mỗi phần tử một giá trị khác nhau, và vài state ngẫu nhiên). Nếu kết quả trừ đi kết quả của state 0 chỉ là các phần tử của input đổi chỗ, node đó là lớp dời phần tử (như ShiftRows, dù dựng bằng Permutation hay Function). Nếu phần tử nào cũng ở nguyên chỗ, node đó chỉ cộng thêm một giá trị (như XOR với khóa) và không đổi hiệu. Các trường hợp khác thì báo lỗi.

Đây là cách lập luận wide trail. Khác với Differential Test chỉ đo một hiệu, kết quả ở đây áp dụng cho mọi đường đi.

### Đếm theo bit (`Count` là `Bits`)
Với thuật toán trộn từng bit, như PRESENT và GIFT (hoán vị bit), đếm theo phần tử không đọc được, vì một phần tử khác 0 có thể chỉ chạm tới vài bit của S-box sau. Khi đó chọn `Count` là `Bits`:

- Mỗi vòng có đúng một node S-box. Mọi node khác được thử với từng bit đơn vị: kết quả trừ đi kết quả của state 0 phải tuyến tính trên GF(2), kiểm lại bằng vài state ngẫu nhiên. Hoán vị bit, Matrix, XOR với khóa, hay Function làm các việc đó đều được. Các lớp ghép thành một ma trận nhị phân M.
- Node tìm hiệu thật, từng bit: qua S-box, hiệu a đi tới hiệu b chỉ khi DDT(a, b) khác 0; qua M, hiệu x thành M·x. Với tuyến tính, mặt nạ đi theo LAT khác 0 và (M^-1)^T.
- Tìm kiếm có cắt nhánh như Matsui: tính số ít nhất B(1), B(2), ... lần lượt. Khi tìm cho r vòng, một nhánh bị bỏ ngay khi số S-box đã đếm cộng B của các vòng còn lại vượt mức đang thử. Hiệu ra được chọn cho từng S-box một, và số S-box hoạt động ở vòng sau chỉ tăng khi chọn thêm, nên cắt được sớm.

Số đếm là **chính xác** cho mô hình này: có một đường đi đúng bằng số đó, và không đường đi nào ít hơn. Xác suất ghi cạnh là chặn trên tính từ ô lớn nhất của DDT và LAT, đường đi thật có thể yếu hơn.

## Cách dùng
1. Dựng một vòng bằng S-box, Matrix, và các node chỉ dời phần tử hoặc cộng khóa (Permutation với `Moves` là `Elements`, XOR, hay Function làm việc đó). Phần tử của State phải rộng bằng S-box.
2. Cho nhóm lặp `N times`, có đúng một node `Previous Round` kiểu State mang trạng thái.
3. Chọn nhóm trong panel của `Active S-boxes`. Với hoán vị bit, chọn `Count` là `Bits`.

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
- Cuối `report`, node ghi vòng đầu tiên mà mọi đường đi vi sai có xác suất dưới 2^-(cỡ state), và mọi đường đi tuyến tính có bình phương tương quan dưới mức đó (vì tấn công tuyến tính cần khoảng 1/tương quan² bản rõ). Với AES, cả hai là vòng 4. Dòng trạng thái cũng ghi vòng này.
- Khi thiết kế, lấy vòng đó rồi cộng thêm số vòng dự phòng.

Ví dụ đếm theo bit với PRESENT 5 vòng, khớp bài báo PRESENT (5 vòng có ít nhất 10 S-box hoạt động):

```
round  differential  max probability  linear  max correlation
    1             1             2^-2       1             2^-1
    2             2             2^-4       2             2^-2
    3             4             2^-8       3             2^-3
    4             6            2^-12       4             2^-4
    5            10            2^-20       5             2^-5
```

Cột tuyến tính là 1 mỗi vòng vì PRESENT có đường đi tuyến tính chỉ qua một S-box mỗi vòng (một bit vào, một bit ra). Mỗi S-box đó có |tương quan| 2^-2, nhỏ hơn mức lớn nhất 2^-1 của bảng, nên chặn từ số S-box ở đây rất lỏng. Bài báo PRESENT dùng lập luận riêng cho tuyến tính. Đây là lúc nên đo thêm bằng Linear Test.

Với GIFT-64, node ra vi sai 1, 2, 3, 5, 7, 10 và tuyến tính 1, 2, 3, 5, 7, 9 cho 1 tới 6 vòng, như bảng trong bài báo GIFT.

## Giới hạn
- S-box phải khả nghịch (`Invertible` là `yes`), vì S-box không khả nghịch có thể biến hiệu khác 0 thành 0, khi đó số đếm không còn là chặn dưới. Node báo lỗi nếu gặp S-box như vậy.
- Đếm theo phần tử: state tối đa 20 phần tử. Chưa đọc được hoán vị bit (dùng `Bits`), Feistel, ARX, và lớp trộn tuyến tính không dựng bằng node Matrix (ví dụ MixColumns viết bằng Function), vì cần branch number. Node sẽ báo rõ node nào không đọc được.
- Đếm theo bit: state tối đa 128 bit, một lớp S-box mỗi vòng, các lớp khác tuyến tính trên GF(2) và ghép lại khả nghịch. Thời gian tăng nhanh theo số vòng và cỡ S-box: PRESENT và GIFT-64 9 vòng mất vài giây, nhưng S-box 8 bit như AES trên 128 bit thì quá lâu. Khi đó dùng đếm theo phần tử.
- Việc thử một node dùng vài state, nên là kiểm tra xác suất chứ không phải chứng minh; một node phi tuyến khó mà qua được. Node Function chạy ở nền nên lúc đọc vòng có thể chậm một chút.
- Mọi vòng phải giống nhau.
- Đây là chặn cho **từng đường đi**. Nhiều đường đi cùng tới một hiệu ra thì xác suất cộng lại, nên hiệu đó có thể mạnh hơn mức này.
- Con số không nói gì về các kiểu tấn công khác, ví dụ integral.
