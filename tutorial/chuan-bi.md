# Chuẩn bị

## Dựng thuật toán thành một nhóm lặp
Diffusion, Differential, Linear và Integral Test đo sau từng vòng. Muốn vậy, thuật toán phải là một nhóm lặp `N times`:

1. Dựng một vòng bằng các node, ví dụ State, XOR với khóa, S-box, Permutation. Nối kết quả của vòng ra một node Hex, để nhóm có output.
2. Chọn các node của vòng (không chọn State và khóa đầu vào), nhấn `Ctrl+G` để gom thành nhóm.
3. Double-click vào nhóm để mở, thêm node `Previous Round`, chọn `Type` là `State`.
4. Nối dữ liệu từ node Inputs vào `start`, nối `value` vào node đầu tiên của vòng, nối kết quả của vòng vào `next`. Kết quả đó vẫn nối ra node Outputs.
5. Quay ra ngoài, chọn nhóm. Trong panel, đặt `Repeat` là `N times` và gõ số vòng vào `rounds`.

Nhóm không lặp vẫn đo được, khi đó chỉ có một kết quả là output của nhóm. Nhóm lặp `Each block` hoặc `Each line` thì không đo được, vì mỗi vòng xử lý một phần khác của dữ liệu.

Project mẫu `Attack a toy cipher` (menu project, `Open sample`) đã dựng sẵn một nhóm như vậy.

## Các quy ước chung
- **Node chạy trên bản sao của nhóm.** Sơ đồ đang mở không đổi. Sửa nhóm thì node tự đo lại.
- **Phải nối dữ liệu mẫu vào nhóm.** App lấy độ dài và hình dạng của input từ giá trị đang nối. Input kiểu bytes chưa nối gì thì được coi là dài 16 byte.
- **Hiệu, mặt nạ và khóa viết bằng hex**, dài đúng bằng input hoặc output tương ứng. State có 4 phần tử 4 bit thì dài 2 byte, ví dụ `0b00`.
- **Bit 0 là bit cao nhất của byte đầu tiên.** Trong `0b00`, phần tử thứ hai có giá trị `B`.
- **Input và output được đo dài tối đa 64 byte**, và app chỉ đo 64 vòng đầu.
- **Kết quả lặp lại được.** Cùng thiết lập thì ra cùng số. Bấm `New random data` để thử với bộ dữ liệu ngẫu nhiên khác.
- **Xem báo cáo đầy đủ:** dòng trạng thái trên node chỉ ghi kết quả của vòng cuối. Bấm `Inspect` cạnh output `report` để xem mọi vòng.

## Các input khác được xử lý thế nào
Đây là điểm dễ hiểu nhầm nhất, vì mỗi công cụ cần khóa theo một cách:

| Công cụ | Khóa và các input khác |
|---|---|
| Check Decryption | cùng một giá trị ở hai nhóm; lần đầu mọi bit 0, lần hai mọi bit 1, sau đó ngẫu nhiên |
| Diffusion Test | ngẫu nhiên cho mỗi mẫu |
| Differential Test | ngẫu nhiên cho mỗi cặp, hai input của một cặp dùng chung khóa |
| Linear Test, `keys` = 1 | giữ giá trị đang nối |
| Linear Test, `keys` > 1 | mỗi khóa là một giá trị ngẫu nhiên |
| Integral Test | giữ giá trị đang nối |
| Last Round Attack | giữ giá trị đang nối; đó là khóa thật cần tìm |

Input kiểu number luôn giữ giá trị đang nối, vì nó thường là số vòng.

## Khi nào một con số có nghĩa
Các phép đo dùng dữ liệu ngẫu nhiên nên luôn có sai số. Với N là số cặp hoặc số mẫu:

- **Xác suất p**: không thấy được gì nhỏ hơn khoảng 1/N. Muốn đo p tương đối chính xác thì cần số cặp ít nhất vài chục lần 1/p. Ví dụ p = 1/38 thì 10.000 cặp cho khoảng 264 lần trúng, là đủ.
- **Độ lệch**: ngẫu nhiên cũng cho độ lệch cỡ 1/(2√N). Với 10.000 mẫu, mức đó là 0,005. Muốn thấy độ lệch ε thì cần vài lần 1/ε² mẫu.
- **Input không quá 16 bit**: bật `Every input` để thử mọi giá trị của input. Với nhóm không có khóa, kết quả là chính xác. Với nhóm có khóa, Differential Test vẫn lấy khóa ngẫu nhiên cho mỗi cặp, còn Linear Test cho số chính xác với đúng khóa đang nối.
