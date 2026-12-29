# Khả năng của công cụ

Trang này ghi đúng hiện trạng của từng công cụ: nó trả lời câu hỏi gì, dựa trên phương pháp nào, đọc được thuật toán dựng theo kiểu nào, giới hạn ở đâu, và khi nào kết quả đáng tin. Thời gian đo bằng `bash local/tools/run.sh analysis` ở bản tối ưu trên máy 4 nhân; bài đo báo lỗi khi vượt mục tiêu ghi trong SPEC. Chỗ nào còn thiếu thì ghi rõ là đang thiếu; các bước sửa đã được đề xuất và sẽ cập nhật trang này khi xong.

Mọi công cụ đều **tổng quát**: chúng đọc thuật toán từ các node bạn ghép, không có chỗ nào viết riêng cho AES, PRESENT hay SPN của Heys. Các thuật toán đó chỉ là bài kiểm tra để so với số đã công bố.

## Tổng quan

| Công cụ | Câu hỏi | Chạy nhóm? | Thuật toán đọc được | Đã kiểm trên |
|---|---|---|---|---|
| [S-box](cong-cu/sbox.md) | S-box mạnh hay yếu, chỗ yếu ở đâu | không | mọi S-box n bit sang n bit, 3 tới 8 bit | AES, PRESENT, Heys |
| [Matrix](cong-cu/matrix.md) | lớp trộn ép hiệu lan ra bao nhiêu phần tử | không | ma trận vuông trên GF(2^n), tối đa 8 hàng | AES, LED, Midori |
| [Check Decryption](cong-cu/check-decryption.md) | giải mã có đảo ngược đúng mã hóa không | có | bất kỳ | unit test của chính nó |
| [Diffusion Test](cong-cu/diffusion.md) | sau mấy vòng mọi bit vào ảnh hưởng mọi bit ra | có | bất kỳ, kể cả Function | AES, PRESENT |
| [Differential Test](cong-cu/differential.md) | một hiệu vào đi tới hiệu ra nào, xác suất bao nhiêu | có | bất kỳ, kể cả Function | Heys, PRESENT |
| [Linear Test](cong-cu/linear.md) | một xấp xỉ tuyến tính lệch bao nhiêu | có | bất kỳ, kể cả Function | Heys, PRESENT |
| [Last Round Attack](cong-cu/last-round-attack.md) | tìm được khóa vòng cuối không, với bao nhiêu dữ liệu | có | bất kỳ, bạn tự dựng nhóm lùi một vòng | Heys, PRESENT |
| [Integral Test](cong-cu/integral.md) | còn tổng XOR bằng 0 tới vòng nào | có | bất kỳ; phần tử 1 tới 8 hoặc 16 bit | AES, PRESENT |
| [Active S-boxes](cong-cu/active-sboxes.md) | cần bao nhiêu vòng để chặn mọi đường đi vi sai và tuyến tính | không, đọc cấu trúc | SPN: theo phần tử (S-box, Matrix, node dời phần tử hoặc cộng khóa), hoặc theo bit (một S-box, lớp tuyến tính trên GF(2) bất kỳ) | AES, LED, PRESENT, GIFT-64 |

"Chạy nhóm" nghĩa là công cụ đo bằng dữ liệu thật trên bản sao của nhóm, nên dùng được với mọi cách dựng, kể cả node Function. Công cụ không chạy nhóm thì phải đọc được cấu trúc, nên chỉ nhận một số loại node.

## Hai cách để biết một con số

- **Đo** (Diffusion, Differential, Linear, Integral, Last Round Attack): chạy thuật toán trên nhiều dữ liệu ngẫu nhiên. Đúng với mọi cách dựng, nhưng có sai số thống kê và chỉ thấy được xác suất không quá nhỏ. Với N cặp hay N mẫu, xác suất dưới khoảng 1/N và độ lệch dưới khoảng 1/(2√N) là không thấy được. Xem [Khi nào một con số có nghĩa](chuan-bi.md#khi-nào-một-con-số-có-nghĩa).
- **Chứng minh chặn** (Active S-boxes, branch number của Matrix): suy từ cấu trúc, đúng cho mọi đường đi, không có sai số. Đổi lại chỉ đọc được các cấu trúc đã biết cách lập luận.

Thường dùng cả hai: chặn dưới cho biết cần bao nhiêu vòng, phép đo cho biết bản rút gọn vòng thực sự yếu tới đâu.

## Từng công cụ

### S-box: DDT, LAT và PROPERTIES
- **Dựa trên:** Biham và Shamir (1991), Matsui (1993), Nyberg (1993).
- **Vào:** bảng S-box 8 tới 256 phần tử.
- **Ra:** DDT, LAT, độ đồng đều vi sai, độ phi tuyến, bậc đại số, branch number vi sai và tuyến tính, số điểm bất động.
- **Giới hạn:** chưa nhận S-box n bit sang m bit khác nhau, như S-box 6 sang 4 bit của DES.
- **Thời gian:** tức thì.
- **Đáng tin:** số chính xác, không lấy mẫu.

### Matrix
- **Dựa trên:** branch number trong wide trail của Daemen và Rijmen (2002).
- **Giới hạn:** branch number chỉ tính với ma trận tối đa 8 hàng.
- **Đã kiểm:** MixColumns của AES và MixColumnsSerial của LED là MDS (số nhánh 5); ma trận nhị phân của Midori có số nhánh 4, không MDS.

### Check Decryption
- **Dựa trên:** phép thử trực tiếp, không phải phương pháp thám mã.
- **Giới hạn:** tối đa 100.000 lần thử. Đạt mọi lần thử không phải là chứng minh.

### Diffusion Test
- **Dựa trên:** SAC của Webster và Tavares (1985), tính đầy đủ của Kam và Davida (1979).
- **Giới hạn:** input và output tối đa 64 byte, 64 vòng đầu, tối đa 1.000 mẫu cho mỗi bit.
- **Đáng tin:** "khuếch tán hết" không bao giờ báo sớm, vì mỗi ảnh hưởng thấy được là có thật. Nhưng với ít mẫu, một cặp bit ít khi ảnh hưởng nhau có thể bị bỏ sót, nên vòng khuếch tán hết có thể bị báo muộn.
- **Thời gian:** các lớp AES 3 vòng, 100 mẫu: khoảng 0,3 giây.
- **Đã kiểm:** AES khuếch tán hết sau 2 vòng; PRESENT sau 3 vòng, bit vào tới 4, 16 rồi cả 64 bit. Với PRESENT, 20 mẫu là chưa đủ: vài cặp bit phụ thuộc yếu sau vòng 3 chưa đổi lần nào, nên node báo muộn một vòng. Vì vậy mặc định là 100 mẫu, và report ghi cặp đổi hiếm tới mức nào thì có thể bị bỏ sót.

### Differential Test
- **Dựa trên:** Biham và Shamir (1991); Lai, Massey và Murphy (1991).
- **Giới hạn:** tối đa 1.000.000 cặp; `Every input` cho input tối đa 16 bit; `expected` phải khớp cả output.
- **Đáng tin:** xác suất là trung bình trên nhiều khóa ngẫu nhiên. Số đếm có thể chỉ là tình cờ thì ghi `within noise` (phân phối Poisson, hiệu chỉnh Bonferroni cho hiệu hay gặp nhất).
- **Thời gian:** Heys 3 vòng, 10.000 cặp: khoảng 0,5 giây.
- **Đã kiểm:** Heys 3 vòng, 0B00 thành 0606 với p gần 27/1024; PRESENT 2 vòng, đường đi hai S-box với p = 2^-4, vì xác suất vi sai lớn nhất của S-box PRESENT là 2^-2.

### Linear Test
- **Dựa trên:** Matsui (1993).
- **Giới hạn:** tối đa 1.000.000 mẫu và 100 khóa.
- **Thời gian:** Heys 3 vòng, 10.000 mẫu cho mỗi khóa, 10 khóa: khoảng 3 giây.
- **Đáng tin:** `within noise` đánh dấu độ lệch quá nhỏ so với số mẫu. Nhiều khóa thì báo `RMS bias` từ ELP (Nyberg 1994), ngưỡng nhiễu theo phân phối chi bình phương.
- **Đã kiểm:** Heys 3 vòng, độ lệch khoảng 1/32; PRESENT 2 vòng, |bias| = 2 × (2^-2)^2 = 1/8.

### Last Round Attack
- **Dựa trên:** Biham và Shamir (1991), Algorithm 2 của Matsui (1993), theo cách trình bày của Heys (2002).
- **Giới hạn:** đoán tối đa 16 bit khóa; các bit không đoán luôn bằng 0.
- **Thời gian:** đoán 8 bit với 5.000 cặp vi sai, hay 10.000 bản rõ tuyến tính: khoảng 30 giây. Mỗi bit đoán thêm làm thời gian gấp đôi.
- **Đáng tin:** báo lỗi khi phần được kiểm còn phụ thuộc vào bit khóa không đoán, và báo khi nhiều khóa cùng điểm.
- **Đã kiểm:** Heys 4 vòng tìm đúng 8 bit khóa. PRESENT 3 vòng: hiệu (mặt nạ) vào S-box cuối chỉ có một bit, nên khóa thật cùng điểm với 3 khóa khác (vi sai) hay 15 khóa khác (tuyến tính). Node báo đúng nhóm cùng điểm đó.
- **Đang thiếu:** phần lớn thời gian còn lại là chi phí tính lại sơ đồ của mỗi lần chạy nhóm, chưa tối ưu.

### Integral Test
- **Dựa trên:** Daemen, Knudsen và Rijmen (1997); Knudsen và Wagner (2002).
- **Giới hạn:** phần tử 1 tới 8 bit hoặc 16 bit; tối đa 16 bit active, tức 2^16 input cho mỗi lần chạy.
- **Thời gian:** các lớp AES 4 vòng, 2 byte active (65.536 input, chạy 2 lần): khoảng 3 giây.
- **Đáng tin:** tự chạy nhiều lần (8 bit: 2 lần, 4 bit: 4 lần, 1 bit: 16 lần) với phần cố định và khóa khác nhau, nên cơ hội ra `B` do tình cờ tối đa 2^-16 cho mỗi phần tử.
- **Đã kiểm:** AES, một byte active: mọi byte balanced sau 3 vòng. PRESENT, một nibble active, phần tử 1 bit: mọi bit balanced sau vòng 4, tức 3,5 vòng của Z'aba và cộng sự (2008), vì nửa vòng cuối chỉ là lớp bit.

### Active S-boxes
- **Dựa trên:** wide trail của Daemen và Rijmen (2002); đếm theo bit theo tìm kiếm có cắt nhánh của Matsui (1994).
- **Vào:** một nhóm lặp `N times` với Previous Round kiểu State.
- **Đọc được:** S-box khả nghịch rộng đúng bằng một phần tử, Matrix, và mọi node chỉ dời phần tử hoặc cộng thêm một giá trị (nhận ra bằng cách thử, nên Function làm ShiftRows cũng được). Mọi vòng phải giống nhau. State tối đa 20 phần tử.
- **Đếm theo bit (`Count` là `Bits`):** một S-box mỗi vòng, mọi node khác tuyến tính trên GF(2) (nhận ra bằng cách thử từng bit), state tối đa 128 bit. Số đếm là chính xác.
- **Không đọc được:** Feistel, ARX; đếm theo phần tử thì không đọc hoán vị bit và lớp trộn không dựng bằng Matrix. Node báo rõ node nào không đọc được.
- **Trả lời thẳng:** vòng đầu tiên mà mọi đường đi vi sai và tuyến tính khó hơn dò hết các khối.
- **Thời gian:** AES 4 vòng theo phần tử: dưới 0,2 giây. Theo bit, PRESENT và GIFT-64 9 vòng: vài giây (xem bài đo).
- **Đáng tin:** là chặn dưới đúng cho mọi đường đi; S-box không khả nghịch thì báo lỗi.
- **Đã kiểm:** AES và LED, mỗi cái 25 S-box hoạt động sau 4 vòng như bài báo. Theo bit: PRESENT 1, 2, 4, 6, 10 (vi sai); GIFT-64 vi sai 1, 2, 3, 5, 7, 10 và tuyến tính 1, 2, 3, 5, 7, 9.
- **Đang thiếu:** số đếm chưa cho xác suất đường đi tốt nhất (cần tìm theo trọng số, như Matsui), nên với PRESENT tuyến tính chặn còn lỏng.
