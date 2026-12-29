# Thông báo thường gặp

| Thông báo | Cách xử lý |
|---|---|
| `Choose a group in the panel` | Chọn nhóm. Danh sách trống thì tạo nhóm bằng `Ctrl+G`. |
| `Type a difference of 2 bytes for ...` | Hiệu, mặt nạ phải dài đúng bằng port. Thêm số 0 cho đủ. |
| `The difference is all zeros...` | Hai input của cặp giống hệt nhau. Gõ một hiệu khác 0. |
| `"Every input" works with inputs of at most 16 bits` | Tắt `Every input`, dùng dữ liệu ngẫu nhiên. |
| `Connect a value to "key" of the group...` | Nối khóa vào nhóm. Với Linear Test cũng có thể đặt `keys` lớn hơn 1. |
| `... works on one piece of its input per round` | Nhóm đang lặp `Each block` hoặc `Each line`. Đổi sang `N times`. |
| `... is a state: connect one, so its shape is known` | Nối một node State có đúng hình dạng vào port đó. |
| `Choose different inputs of ...` | Bản mã và khóa đoán đang vào cùng một port của nhóm lùi. |
| `... moves bits. This count follows whole elements...` | Active S-boxes chưa đọc được hoán vị bit. Dùng Differential Test và Linear Test. |
| `Two inputs of ... depend on the state` | Active S-boxes chưa đọc được Feistel và ARX. |
