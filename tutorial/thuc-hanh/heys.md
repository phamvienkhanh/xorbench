# Bài thực hành: từ S-box tới khóa

Bài này đi trọn một cuộc tấn công trên SPN 16 bit trong bài hướng dẫn của Howard Heys, "A Tutorial on Linear and Differential Cryptanalysis". Mở project mẫu `Attack a toy cipher`. Mẫu có sẵn nhóm `Three rounds`, một Differential Test và một Linear Test. Mỗi vòng gồm XOR khóa, bốn S-box 4 bit, rồi hoán vị bit: bit i của S-box j đi tới bit j của S-box i.

## 1. Tìm hiệu tốt cho S-box
Double-click vào nhóm `Three rounds`, chọn node `Heys S-box`, bấm `Open tables...`. Ở trang `Differences`:

- hàng B, cột 2 có giá trị 8: hiệu `B` thành `2` với xác suất 8/16;
- hàng 4, cột 6 có giá trị 6: hiệu `4` thành `6` với xác suất 6/16;
- hàng 2, cột 5 có giá trị 6: hiệu `2` thành `5` với xác suất 6/16.

## 2. Nối các bước thành đường đi qua 3 vòng

| Vòng | Hiệu vào | Qua S-box | Sau hoán vị | Xác suất của vòng |
|---|---|---|---|---|
| 1 | `0b00` | `0200` | `0040` | 8/16 |
| 2 | `0040` | `0060` | `0220` | 6/16 |
| 3 | `0220` | `0550` | `0606` | 6/16 × 6/16 |

Nhân lại: 1/2 × 3/8 × 3/8 × 3/8 = 27/1024, khoảng 0,026.

## 3. Đo lại bằng Differential Test
Chọn node `Differential: 0B00 to 0606` rồi mở `report`. Sau vòng 1, hiệu `0040` xuất hiện 50,7% số cặp. Sau vòng 2, `0220` xuất hiện 19,0%, gần với 1/2 × 3/8 = 18,75%. Sau vòng 3, `0606` xuất hiện 2,86%, cao hơn 27/1024 một chút, một phần do sai số và một phần do các đường đi khác cùng tới `0606`.

## 4. Làm tương tự với tuyến tính
Ở trang `Linear` của S-box, ô (B, 4) là +4 và ô (4, 5) là -4. Đường đi là `0b00` → `0400` → `0404` → `0505`, qua 4 S-box hoạt động, mỗi S-box có độ lệch 1/4. Piling-up cho 2^3 × (1/4)^4 = 1/32, khoảng 0,031.

Node `Linear: 0B00 and 0505` đo được -0,0303. Đặt `keys` là 5: các khóa cho độ lớn từ 0,027 tới 0,036.

## 5. Thêm vòng thứ 4
Bài của Heys có vòng cuối gồm XOR khóa, S-box, rồi XOR thêm một khóa nữa, không có hoán vị. Dựng ở ngoài nhóm `Three rounds`:

1. Thêm hai node State cho hai khóa: `Shape` là `Array`, `Element size` là `4 bits`, `Length` là 4. Gõ `9e07` vào khóa thứ nhất và `7a3c` vào khóa thứ hai.
2. Nối output của `Three rounds` vào một node XOR cùng khóa thứ nhất, rồi vào một node S-box dùng bảng `Heys tutorial`, rồi vào một XOR cùng khóa thứ hai. Nối XOR cuối ra một node Hex, để nhóm có output.
3. Chọn `Three rounds`, hai XOR và S-box, nhấn `Ctrl+G`. Đặt tên nhóm là `Cipher`.

Nên đưa khóa qua node State như trên thay vì nối thẳng Hex vào XOR. Hiện app có lỗi: project có XOR giữa State và bytes nối ra port State đôi khi lưu xong không mở lại được.

## 6. Dựng nhóm lùi một vòng
1. Thêm hai node State cùng hình dạng: một cho bản mã (giá trị bất kỳ), một cho khóa đoán. Gõ `7a3c` vào khóa đoán để báo cáo cho biết khóa thật đứng thứ mấy.
2. Nối cả hai vào một XOR, rồi vào một S-box dùng bảng `Heys tutorial` và bật `Inverse`. Nối output của S-box ra một node Hex.
3. Chọn XOR và S-box này, nhấn `Ctrl+G`. Đặt tên nhóm là `Undo last round`.

## 7. Tìm khóa
Thêm node `Last Round Attack`:

1. `Encrypt with` là `Cipher`, với port bản rõ là `plaintext`.
2. `Undo the last round with` là `Undo last round`. Chọn port bản mã và port khóa đoán.
3. `key bits`: `0f0f`, `difference`: `0b00`, `expected`: `0606`, `check mask` để trống, `pairs`: 500.

Sau vài giây, node báo `Best guess 0a0c, the key now connected`. Đó đúng là các bit của `7a3c` nằm trong mặt nạ `0f0f`: hai nibble `a` và `c`.

## 8. Thử với ít dữ liệu và với `Linear`
- Chuyển `Method` sang `Linear`, mặt nạ `0b00` và `0505`. Với 500 bản rõ, khóa đứng đầu là sai và khóa thật đứng thứ 245 trên 256. Với 2.000 bản rõ, khóa thật lên thứ 4. Với 10.000 bản rõ (khoảng 40 giây), nó đứng thứ 3 và ba khóa đầu có điểm sát nhau: 0,0315, 0,0313, 0,0303.
- Bài học: độ lệch 1/32 cần vài lần 1.024 bản rõ mới bắt đầu thấy được, và khi điểm sát nhau thì phải coi cả nhóm đứng đầu là ứng viên. Với cặp khóa này, vi sai cần ít dữ liệu hơn tuyến tính.
