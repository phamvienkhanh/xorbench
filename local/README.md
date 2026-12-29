# Công cụ kiểm tra

Mọi thứ sinh ra khi chạy nằm trong `build/local`, không được commit.

| Lệnh | Việc |
|---|---|
| `bash local/check.sh quick interact3` | Khi đang làm: bản debug, unit test, và những bài giả lập được nêu tên |
| `bash local/check.sh` | Trước khi commit: thêm bản release và mọi bài giả lập. Code không đổi từ lần đạt trước thì bỏ qua |
| `bash local/verify.sh "tiêu đề" "nội dung"` | Kiểm tra đầy đủ rồi commit |
| `bash local/sims/run.sh` | Chỉ các bài giả lập chuột và phím; thêm tên bài để chạy riêng, ví dụ `interact28` |
| `python3 local/sims/new.py interact30` | Tạo bài giả lập mới từ khung chung |
| `bash local/cross/run.sh` | So RSA, ECC, KDF, ChaCha20, Encode, Pad với `openssl` và Python (cần gói `cryptography`) |
| `bash local/tools/run.sh bench` | Đo khung hình với 500 và 2000 node, và file 100 MB |
| `bash local/tools/screens.sh` | Vẽ cả cửa sổ app ra PNG ở `build/local/screens`, không mở cửa sổ. Chọn màn hình cần xem trong `screens_list.h` |
| `bash local/tools/fuzz.sh 50 1 2 3` | Thao tác ngẫu nhiên 50 giây cho mỗi seed 1, 2, 3; thêm `FUZZ=fuzz_import` ở trước để mở file project hỏng |
| `bash local/tools/fuzz_show.sh` | Hành động cuối và ngăn xếp hàm của lần chạy trên |
| `bash local/tools/run.sh analysis` | Đo thời gian các công cụ phân tích ở cỡ bài thường gặp, báo lỗi khi vượt mục tiêu của Bước 157 (vài phút, phần lớn là biên dịch) |
| `bash local/tools/run.sh repeat speed` | Đo tốc độ nhóm lặp; bỏ `speed` để chạy riêng các test của nó |
| `bash local/tools/run.sh crack_rate file.txt` | Đo tỉ lệ XOR Crack đoán đúng khóa trên một file text |
| `bash local/tools/run.sh contrast_accent` | Tương phản màu node trên các theme; `contrast_note` cho chữ của ghi chú |

Các bài giả lập chạy app với backend rỗng của ImGui: không mở cửa sổ, và truy cập được phần private của `Editor`.
`local/tools/lib.py` là hàm sửa file theo chuỗi (báo lỗi nếu chuỗi cũ không xuất hiện đúng một lần).

## Project mẫu trong `examples/`
- `repeat-string.json`: nối một chuỗi N lần (bài `interact30` tạo ra)
- `find-pin.json`: dò PIN 4 số từ SHA-256 (`interact31`; `interact33` đọc file này)
- `find-password.json`: dò mật khẩu theo danh sách (`interact32`)

Bài giả lập ghi file vào `build/local/sims/run/<tên bài>` (thư mục này được làm mới mỗi lần chạy), chép sang đây bằng tay khi cần cập nhật.
