# Integral Test

**Câu hỏi:** cho vài phần tử của input chạy qua mọi giá trị, tổng XOR của output còn bằng 0 tới vòng thứ mấy?

**Dựa trên:** tấn công Square của Daemen, Knudsen và Rijmen (1997), tổng quát thành integral bởi Knudsen và Wagner (2002). Xem [Tài liệu tham khảo](../tham-khao.md) và [Khả năng của công cụ](../kha-nang.md).

## Cơ chế
Đây là tấn công Square, còn gọi là integral. Thay vì xem một cặp, ta xem cả một tập input: các phần tử `active` nhận mọi giá trị đúng một lần, phần còn lại giữ nguyên. Sau mỗi vòng, mỗi phần tử output thuộc một trong bốn loại:

| Ký hiệu | Loại | Ý nghĩa |
|---|---|---|
| `C` | constant | giống nhau trong cả tập |
| `A` | all values | mỗi giá trị xuất hiện số lần bằng nhau |
| `B` | balanced | XOR của cả tập bằng 0 |
| `?` | unknown | không thấy tính chất nào |

`C` và `A` đi qua S-box khả nghịch vẫn là `C` và `A`, vì S-box chỉ đổi chỗ các giá trị. Lớp trộn cộng nhiều phần tử `A` lại thì thường chỉ còn `B`. `B` đi qua S-box thì mất, vì S-box không tuyến tính. Do đó tính chất này tồn tại vài vòng rồi biến mất, bất kể S-box mạnh tới đâu. Đây là cách tấn công cấu trúc của thuật toán, bổ sung cho vi sai và tuyến tính.

## Cách dùng
1. Chọn nhóm, input có phần tử active và output theo dõi. Nối giá trị vào mọi input khác, kể cả khóa.
2. `Element size`: từ 1 tới 8 bit, hoặc 16 bit, nên bằng cỡ S-box. Phần tử được đếm từ bit cao nhất của byte đầu và có thể nằm vắt qua hai byte, ví dụ S-box 5 bit. Chọn 1 bit để xem tính chất của từng bit.
3. `active`: vị trí các phần tử, đếm từ 0, ví dụ `0` hoặc `0 5 10 15`. Tổng cộng tối đa 16 bit, tức 2 phần tử 8 bit hoặc 4 phần tử 4 bit.

## Đọc kết quả
Ví dụ với AES, `active` là `0`, chỉ cần 256 input:

```
round 1  AAAACCCCCCCCCCCC  16 of 16 balanced
round 2  AAAAAAAAAAAAAAAA  16 of 16 balanced
round 3  BBBBBBBBBBBBBBBB  16 of 16 balanced
round 4  ????????????????  0 of 16 balanced
```

- Mỗi chữ là một phần tử của output. Số phần tử `balanced` ở cuối dòng tính cả `C`, `A` và `B`.
- `last balanced round` là vòng cuối còn ít nhất một phần tử không phải `?`. Ở đây là 3, nghĩa là 256 bản rõ đủ để phân biệt AES 3 vòng với ngẫu nhiên.

## Giới hạn
- Một phần tử ra `B` do tình cờ với xác suất 1/256 nếu rộng 8 bit và 1/16 nếu rộng 4 bit. Vì vậy node tự chạy nhiều lần: lần đầu với khóa đang nối, các lần sau với phần không active và khóa ngẫu nhiên khác. Phần tử b bit chạy đủ số lần để b × số lần ít nhất là 16 (8 bit chạy 2 lần, 4 bit chạy 4 lần, 1 bit chạy 16 lần), và một chữ chỉ được giữ khi lần nào cũng đúng. Cơ hội ra `B` giả còn tối đa 2^-16 cho mỗi phần tử.
- Đây là quan sát trên vài khóa, không phải chứng minh.
