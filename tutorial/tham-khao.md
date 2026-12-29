# Tài liệu tham khảo

Các phương pháp mà công cụ của XorBench dựa vào.

## Vi sai và tuyến tính
- E. Biham, A. Shamir. *Differential Cryptanalysis of DES-like Cryptosystems*. Journal of Cryptology 4(1), 1991. Dùng cho: DDT, Differential Test, Last Round Attack.
- M. Matsui. *Linear Cryptanalysis Method for DES Cipher*. EUROCRYPT 1993. Dùng cho: LAT, Linear Test, bổ đề piling-up, Last Round Attack.
- M. Matsui. *On Correlation Between the Order of S-boxes and the Strength of DES*. EUROCRYPT 1994. Dùng cho: tìm kiếm có cắt nhánh trong Active S-boxes (đếm theo bit).
- X. Lai, J. L. Massey, S. Murphy. *Markov Ciphers and Differential Cryptanalysis*. EUROCRYPT 1991. Dùng cho: xác suất vi sai trung bình trên khóa trong Differential Test.
- K. Nyberg. *Differentially Uniform Mappings for Cryptography*. EUROCRYPT 1993. Dùng cho: độ đồng đều vi sai và độ phi tuyến của S-box.
- K. Nyberg. *Linear Approximation of Block Ciphers*. EUROCRYPT 1994. Thế tuyến tính kỳ vọng (ELP), dự kiến dùng cho Linear Test nhiều khóa.
- H. M. Heys. *A Tutorial on Linear and Differential Cryptanalysis*. Cryptologia 26(3), 2002. Thuật toán mẫu `Attack a toy cipher` và bài thực hành.

## Cấu trúc và khuếch tán
- J. Daemen, V. Rijmen. *The Design of Rijndael*. Springer, 2002. Dùng cho: branch number, wide trail, Active S-boxes.
- J. B. Kam, G. I. Davida. *Structured Design of Substitution-Permutation Encryption Networks*. IEEE Transactions on Computers 28(10), 1979. Dùng cho: tính đầy đủ trong Diffusion Test.
- A. F. Webster, S. E. Tavares. *On the Design of S-Boxes*. CRYPTO 1985. Dùng cho: tiêu chí thác lũ trong Diffusion Test.

## Integral
- J. Daemen, L. Knudsen, V. Rijmen. *The Block Cipher Square*. FSE 1997. Dùng cho: Integral Test.
- L. Knudsen, D. Wagner. *Integral Cryptanalysis*. FSE 2002. Dùng cho: Integral Test.

## Thuật toán dùng để kiểm
- NIST. *FIPS 197: Advanced Encryption Standard (AES)*. 2001.
- A. Bogdanov và cộng sự. *PRESENT: An Ultra-Lightweight Block Cipher*. CHES 2007.
- J. Guo, T. Peyrin, A. Poschmann, M. Robshaw. *The LED Block Cipher*. CHES 2011.
- S. Banik và cộng sự. *Midori: A Block Cipher for Low Energy*. ASIACRYPT 2015.
- S. Banik và cộng sự. *GIFT: A Small Present*. CHES 2017.
- M. R. Z'aba, H. Raddum, M. Henricksen, E. Dawson. *Bit-Pattern Based Integral Attack*. FSE 2008. Dùng cho: số vòng balanced của PRESENT.

## Công cụ cho dữ liệu
- NIST. *SP 800-22 Rev. 1a: A Statistical Test Suite for Random and Pseudorandom Number Generators*. 2010. Dùng cho: Randomness Test.
