# XorBench

Công cụ mật mã trực quan dạng node-based. Xem [docs/SPEC](docs/SPEC).

Hướng dẫn chi tiết các công cụ phân tích: [phamvienkhanh.github.io/xorbench](https://phamvienkhanh.github.io/xorbench/), nội dung nằm trong [tutorial/](tutorial/).

## Cài thư viện phụ thuộc

Cần trình biên dịch C++20, CMake >= 3.24, Ninja, GLFW >= 3.3, OpenGL, OpenSSL 3.x và zenity (hộp thoại chọn file).

Fedora (dnf):

```sh
sudo dnf install git gcc-c++ cmake ninja-build glfw-devel libglvnd-devel openssl-devel zenity
```

Debian/Ubuntu (apt), cần bản phân phối có CMake >= 3.24 và OpenSSL 3 (ví dụ Ubuntu 24.04, Debian 12):

```sh
sudo apt install git g++ cmake ninja-build libglfw3-dev libgl-dev libssl-dev zenity
```

## Lấy mã nguồn

Dear ImGui, portable-file-dialogs và nlohmann/json là git submodule, nên clone kèm submodule:

```sh
git clone --recurse-submodules <url> XorBench
```

Nếu đã clone mà thiếu thư viện trong `3rd/`:

```sh
git submodule update --init
```

## Build và chạy

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/xorbench
```

Bản release: thay `debug` bằng `release`.

Mở luôn một project, hoặc file dữ liệu cho node Read File: `./build/release/xorbench project.json`.

## Cài vào máy

```sh
cmake --build --preset release
cmake --install build/release --prefix ~/.local
```

Sau đó XorBench có trong menu ứng dụng, và chạy được bằng lệnh `xorbench` nếu `~/.local/bin` nằm trong `PATH`. Lệnh cài chỉ thêm ba file, để gỡ thì xóa chúng: `~/.local/bin/xorbench`, `~/.local/share/applications/xorbench.desktop`, `~/.local/share/icons/hicolor/scalable/apps/xorbench.svg`.

## Unit test

```sh
ctest --preset debug -j6          # mọi nhóm test
ctest --preset debug -R state     # chỉ nhóm có tên chứa "state"
```

## Thao tác

- Click tên nhóm trong panel trái để đóng/mở nhóm.
- Ô tìm node tìm cả theo thuật toán và chế độ: gõ `sha512`, `gcm` hay `pbkdf2` thì node thêm vào được đặt sẵn lựa chọn đó.
- Kéo node từ panel trái vào canvas; kéo node để di chuyển. Node tự hút cho thẳng dây hoặc thẳng mép với node khác; tắt được trong Settings, trang Wires.
- `Ctrl+P` hoặc `Ctrl+F` mở bảng lệnh: gõ tên để tới một node (kể cả trong nhóm), chạy lệnh, đổi theme hoặc thêm node. Mũi tên để chọn, `Enter` để chạy.
- Menu project có `Open sample` với mười project mẫu: dò PIN, dò mật khẩu theo danh sách, nhìn ra khối lặp trong ECB, phá XOR có khóa lặp, hiệu ứng lan truyền của mã băm, dùng lại nonce, sửa tin nhắn CBC, đoán từ trong hai tin nhắn, ghép AES từ các lớp của nó, đo vi sai và tuyến tính trên SPN nhỏ trong bài hướng dẫn của Heys.
- Thả file từ ngoài vào cửa sổ để thêm node Read File; thả một file project thì mở nó.
- Chọn nhiều node rồi `Compare outputs...` (menu click phải) để xem từng cặp khác nhau bao nhiêu phần trăm số bit.
- Chọn nhiều node để đổi chung các lựa chọn và công tắc giống nhau trong panel phải.
- `Copy report` (menu project hoặc `Ctrl+P`) chép ra clipboard bản tóm tắt Markdown: lựa chọn, input, output và lỗi của từng node. Đang chọn node thì chỉ ghi các node đó. `Save report...` lưu bản đó thành file `.md`, kèm ảnh sơ đồ ở file bên cạnh.
- Footbar hiện số node đang lỗi, kể cả trong nhóm; click vào đó để tới từng node.
- Kéo từ port này sang port kia để nối; kéo đầu dây ra khỏi port input để ngắt. Thả dây ra chỗ trống thì chọn được node mới để nối luôn.
- Rê chuột vào port để xem kiểu, công dụng và giá trị hiện tại; rê vào dây để xem dữ liệu đang đi qua, click phải vào dây để chèn node, xem dữ liệu, tới node ở hai đầu hoặc ngắt. Thả một node chưa nối gì lên dây để chèn nó vào giữa; tắt được trong Settings, trang Wires.
- `Ctrl+Shift+F` tìm chữ hoặc hex trong dữ liệu của mọi node, kể cả node trong nhóm. Chọn một dòng thì mở `Inspect` ngay tại chỗ khớp.
- `Show values on wires` (trong Settings, trang Wires, hoặc `Ctrl+P`) ghi vài byte đầu của dữ liệu ngay trên mỗi dây.
- Click phải vào port để xem dữ liệu, chép (hex, Base64, text...), ghim, nối thêm node mới hoặc ngắt dây. Để so hai output, chọn `Compare with another output...` ở output thứ nhất rồi click phải vào output thứ hai: app thêm sẵn node Compare và mở hai dữ liệu cạnh nhau. `Remember this value` nhớ giá trị hiện tại của một output; sửa input rồi chọn `Show what changed` để xem những byte nào đã đổi.
- Click phải vào node, chọn `Watch` để ghim một output: giá trị của nó luôn hiện ở góc dưới bên trái, kể cả khi đang ở nhóm khác. Click vào dòng đó để tới node, dấu × để bỏ ghim. Danh sách ghim được lưu trong file project.
- Kéo trên nền canvas để khoanh vùng chọn nhiều node; kéo một node trong nhóm để di chuyển cả nhóm.
- Kéo mép trong của panel trái hoặc phải để đổi bề rộng, double-click vào mép để trở về mặc định.
- Giữ `Space` và kéo chuột để di chuyển canvas; click hoặc kéo trên minimap để nhảy tới vùng khác. Tắt minimap trong `Settings`, trang `Display`.
- Lăn chuột trên canvas để zoom quanh con trỏ; thanh `- 100% +` phía trên minimap cũng zoom được, click vào số phần trăm để về 100%.
- Click phải vào node: nhân bản, ngắt mọi dây, xóa. Click phải vào nền canvas: thêm node, có ô tìm kiếm (gõ tên rồi `Enter` để thêm kết quả đầu tiên).
- Mũi tên ở cuối thanh tiêu đề (hiện khi rê chuột vào node) thu gọn node chỉ còn tiêu đề; kéo mép phải của node để đổi độ rộng.
- Double-click vào tiêu đề, nhấn `F2`, hoặc click vào tiêu đề của panel để đặt tên cho node; loại node vẫn hiện ở dòng nhỏ bên dưới. Random Bytes, Text, Hex, Read File chưa đặt tên thì tiêu đề kèm tên port mà nó nối tới, ví dụ `Random Bytes → key`.
- Click phải vào node, chọn `Change type...` để đổi sang loại khác mà giữ dây và thiết lập, ví dụ AES Encrypt thành ChaCha20 Encrypt.
- Chọn node thì các dây của node sáng lên, các dây khác mờ đi.
- Panel thuộc tính hiện khi có node được chọn; nút mũi tên ở hai mép canvas để đóng/mở panel. Mọi node theo cùng một thứ tự: tên, trạng thái hoặc lỗi cùng nút chính, phần riêng của node, `SETTINGS`, `INPUTS`, `OUTPUTS`. Click vào tiêu đề để đóng mở từng phần, app nhớ lựa chọn. Input đã nối thu gọn còn một dòng, click để xem dữ liệu.
- Click tên project ở footbar: New (`Ctrl+N`), Open (`Ctrl+O`), Save (`Ctrl+S`), Save As (`Ctrl+Shift+S`). Chấm tròn cạnh tên là có thay đổi chưa lưu.
- Menu project có danh sách file mở gần đây. Khi có thay đổi chưa lưu, app tự ghi bản nháp mỗi 10 giây vào `~/.config/xorbench/drafts`, không đụng tới file project; nếu app bị tắt đột ngột thì lần mở sau hỏi có khôi phục không.
- File project (JSON) lưu cả kiểu dây và hiệu ứng trên dây. Khi mở, nếu chúng khác settings hiện tại thì app hỏi có dùng không.
- Nút bánh răng ở footbar: theme (Dark, Midnight, Nord, Dracula, Gruvbox, Light), kiểu dây nối (cong, thẳng, gấp khúc chéo, vuông góc), hiệu ứng trên dây, cỡ giao diện (75-200%), FPS.
- File của node Read File bị sửa bên ngoài thì node hiện nút `Reload`; bật `Reload when the file changes` trong panel để tự đọc lại.
- Node Random Bytes và Keygen chỉ tạo giá trị mới khi bấm `Generate`.
- `Ctrl+G` gom các node đang chọn thành một nhóm, `Ctrl+Shift+G` tách nhóm. Double-click vào nhóm để mở; đường dẫn ở góc trên bên trái canvas để quay ra. Trong nhóm, chọn node Inputs hoặc Outputs để thêm, xóa, đổi tên port.
- `Ctrl+L` tự sắp xếp các node đang chọn (hoặc tất cả) thành các cột theo chiều dữ liệu đi. Chọn từ hai node trở lên thì menu click phải có thêm `Align` để căn theo cạnh hoặc chia đều khoảng cách.
- `Ctrl+C`, `Ctrl+X`, `Ctrl+V`: chép, cắt, dán các node đang chọn cùng dây giữa chúng, dán tại con trỏ chuột; dán được cả sang project khác và cửa sổ XorBench khác. Dán chữ hay hex chép từ nơi khác thì tạo node Text hoặc Hex. `Ctrl+B` tạm bỏ qua các node đang chọn: dữ liệu đi thẳng qua, node mờ đi. `Ctrl+A` chọn tất cả, `F` đưa mọi node vào tầm nhìn.
- `Export image...` trong menu project (hoặc `Ctrl+P`) xuất sơ đồ của nhóm đang mở ra file PNG.
- Click phải vào nhóm, chọn `Save to library` để dùng lại trong project khác: nhóm hiện ở mục My groups trên cùng của panel trái, kéo ra để thêm. Click phải vào thẻ của nhóm để xóa. Mỗi nhóm là một file trong `~/.config/xorbench/groups`.
- Node Note (nhóm Misc) là khung ghi chú nằm sau các node: gõ chữ và chọn màu ở panel, kéo góc dưới bên phải để đổi kích thước, kéo phần chữ để di chuyển cùng những node nằm gọn trong khung.
- Node Byte Statistics (nhóm Analysis): biểu đồ 256 giá trị byte, entropy và số khối lặp lại. Chỉ chuột vào biểu đồ trong panel để xem số đếm.
- Node XOR Crack (nhóm Analysis) đoán khóa XOR một byte hoặc khóa lặp khi dữ liệu gốc là text. Port `candidates` liệt kê 5 khóa khả dĩ nhất kèm đoạn giải thử; chọn khóa muốn dùng ở `Use candidate`.
- Node Flip Bits (nhóm Bytes) đảo một bit hoặc cả một byte. Nối dữ liệu gốc và dữ liệu đã sửa qua cùng thuật toán rồi vào Compare để xem khác bao nhiêu bit.
- Node Math tính trên số 64 bit, Compare so sánh được số với `=`, `<`, `>`. Number to Text viết số thành chữ, có thể thêm số 0 ở đầu.
- Node State (nhóm Cipher Design) là mảng hoặc ma trận các phần tử 1 đến 64 bit, dùng làm trạng thái của thuật toán. Gõ thẳng vào lưới hoặc nối dữ liệu vào `data`; chọn hình dạng, cỡ phần tử, thứ tự byte và cách xếp trong panel. Dây State nối được vào mọi port nhận bytes; muốn đổi hình dạng thì cho đi qua một node State khác.
- Node Function (nhóm Cipher Design) chạy code Python của bạn, cần `python3` 3.9 trở lên trên máy. Viết hàm `transform`: tên input là tên tham số, output trả về bằng dict, ví dụ `return {"out": out}`. Thêm input và output trong panel, chọn kiểu cho từng port. Code được dùng khi bấm `Run`, `Ctrl+Enter` hoặc rời khỏi ô code.
- Trong code, state một chiều đọc bằng `s[i]`, ma trận bằng `s[r][c]`; chỉ số tự quay vòng, ghi vào thì tự lấy modulo theo cỡ phần tử. Có sẵn `State`, `rotl(x, n, bits)`, `rotr(x, n, bits)`, `gf_mul(a, b, poly=0x11B)`. Phép tính ở giữa là số nguyên không giới hạn, nên `(a + b) >> 3` khác với C.
- `Insert example` trong panel của Function có sẵn S-box, ShiftRows, MixColumns, hoán vị bit, vòng kép ChaCha20 và lịch khóa AES. Project mẫu `Build AES from its layers` ghép chúng thành AES-128 đầy đủ.
- `Open in editor` mở code bằng editor ngoài, lưu file thì node đổi theo sau khoảng 1 giây. Bấm `Stop editing outside` để sửa lại trong app. Chọn editor và chương trình Python (ví dụ của môi trường ảo có numpy) ở Settings, trang `Python`; nút `Test` cho biết phiên bản.
- Mở project, kéo nhóm hoặc dán node có code chưa từng chạy trên máy này thì app hỏi trước, vì code Python đọc và xóa được file. Chọn `Not now` thì đọc code trước được, rồi bấm `Allow` ở từng node. Danh sách đã cho phép nằm trong `~/.config/xorbench/known_code`.
- Code phải ra cùng kết quả với cùng input: app có thể chạy lại bất cứ lúc nào và chạy song song trong nhóm lặp. Muốn giữ giá trị sang vòng sau thì dùng `Previous Round`.
- AND, OR, XOR, NOT nhận bytes, text, bool, number hoặc state: node tự theo kiểu của dây nối vào, các input phải cùng kiểu. State đi được với bytes dài bằng nó, ví dụ để cộng khóa. Shift / Rotate dịch và xoay bit của số 8, 16, 32 hoặc 64 bit.
- Nhóm có node cần bấm nút bên trong (Random Bytes, Keygen, Write File) thì khung nhóm có nút chạy chúng, theo thứ tự dữ liệu đi. Có nhiều node thì panel của nhóm có thêm nút riêng cho từng node.
- Nhóm có mục `Repeat` trong panel để chạy các node bên trong nhiều vòng. Bên trong nhóm, node `Previous Round` đưa ra kết quả của vòng trước (nối kết quả của vòng này vào `next`), node `Round Number` cho số thứ tự vòng (0, 1, 2...). `Join all rounds` ghép kết quả của mọi vòng. `Each block` cắt một input thành từng khối, mỗi vòng một khối, rồi ghép các kết quả lại; `Each line` cắt theo dòng. `stop when` dừng ở vòng đầu tiên mà một output ra `true`, dùng để dò tìm. Mở nhóm rồi chọn `Round` ở góc trên để xem dữ liệu bên trong ở một vòng.
- Mục `Repeat` còn có `Skip failed rounds` (bỏ qua vòng bị lỗi, dùng để thử nhiều khóa) và `Keep a table of rounds` (giữ kết quả từng vòng; `Open table` mở bảng có lọc, sắp xếp, xuất CSV, click một hàng để xem vòng đó).
- Nhóm có mục `Tests` trong panel: một bảng input cho trước và output mong đợi. `Add current` lấy giá trị hiện tại làm một hàng, `Open tests...` mở bảng để sửa, xóa hàng, hoặc nhập từ CSV (dòng đầu là tên port, bytes viết bằng hex). App tự chạy lại bảng mỗi khi nhóm đổi, ghi số hàng đạt ngay trên khung nhóm, và chỉ ra byte sai của hàng đang chọn.
- Node `S-box` thay từng phần tử của State theo một bảng 3 đến 8 bit: gõ hoặc dán hex vào `table`, nối dây, hay chọn bảng AES, PRESENT, Ascon, Heys có sẵn. `Inverse` dùng bảng ngược. Mục `PROPERTIES` trong panel cho biết độ đồng đều vi sai, độ phi tuyến, bậc đại số, độ lệch tuyến tính lớn nhất, branch number và số điểm bất động của bảng. `Open tables...` mở bảng DDT (trang `Differences`) và LAT (trang `Linear`): rê chuột vào một ô để xem xác suất hoặc độ lệch, click để chép cặp `a b`.
- Node `Permutation` đổi chỗ các phần tử hoặc các bit của State theo một danh sách vị trí. Bảng cho biết mỗi vị trí lấy từ đâu hoặc đi tới đâu, đếm từ 0 hoặc 1. Có sẵn ShiftRows của AES và lớp bit của PRESENT. Bảng sai thì node ghi rõ vị trí nào bị trùng, vị trí nào thiếu.
- Node `Matrix` (nhóm Cipher Design) nhân từng cột của State (hoặc cả mảng một chiều) với một ma trận vuông trên GF(2^n), phần tử 1, 4 hoặc 8 bit. Gõ ma trận vào `matrix`, mỗi dòng một hàng, phần tử viết hex; `polynomial` để trống là x^4 + x + 1 với 4 bit và đa thức của AES với 8 bit. Có sẵn MixColumns và InvMixColumns của AES, `Inverse` dùng ma trận ngược. `PROPERTIES` cho biết có đảo được không, branch number vi sai và tuyến tính (ma trận tới 8 hàng), có phải MDS không.
- Node `Check Decryption` kiểm tra một nhóm giải mã có trả lại đúng dữ liệu mà một nhóm mã hóa đã nhận không. Chọn hai nhóm trong panel; khóa và các input khác được ghép theo tên. Node thử với dữ liệu toàn bit 0, toàn bit 1, rồi dữ liệu ngẫu nhiên. Sai thì output `failure` ghi lại dữ liệu của lần sai đầu tiên.
- Node `Diffusion Test` đo một nhóm khuếch tán nhanh tới đâu: đổi từng bit của một input rồi xem bao nhiêu bit của output đổi theo sau mỗi vòng. Trạng thái ghi sau mấy vòng thì mọi bit vào ảnh hưởng tới mọi bit ra. `Open bit map...` vẽ bảng bit vào, bit ra của từng vòng: ô nền là không bao giờ đổi, màu chính của giao diện là đổi khoảng một nửa số lần, tức là tốt nhất. Input và output tối đa 64 byte, và chỉ xem 64 vòng đầu.
- `Inspect` ở góc mỗi lưới hex trong panel và cạnh tên các output text, mở cửa sổ lớn, có bảy trang: `Structure` hiện các phần tử bên trong khóa và chứng chỉ (DER, PEM); `Bytes` để tìm kiếm, nhảy tới vị trí, chọn byte và đọc chúng thành số hoặc text, chép theo nhiều dạng (hex, Base64, mảng C, Python...) hoặc lưu ra file; `Text` hiện dữ liệu dạng text có số dòng; `Statistics` vẽ entropy dọc theo dữ liệu và khoảng cách hay lặp lại; `Blocks` tô cùng màu các khối giống nhau; `Picture` vẽ mỗi byte thành một điểm để nhìn ra cấu trúc của dữ liệu; `Columns` xếp dữ liệu thành các bản ghi dài bằng nhau và cho biết byte nào của bản ghi đứng yên, byte nào thay đổi.
- Chọn một đoạn byte trong trang `Bytes` của `Inspect` rồi bấm `Cut out with a Slice node` để thêm node Slice cắt đúng đoạn đó.
- `Mark the selected bytes` ở cùng chỗ đặt tên và tô màu một đoạn byte, ví dụ header, IV, tag. Đánh dấu được lưu trong project. `Split with an Unpack node` thêm node Unpack tách dữ liệu theo các đánh dấu.
- Bảng kết quả các vòng của nhóm lặp có thêm trang `Chart`, vẽ một cột theo số thứ tự vòng.
- Node Compare có nút `Side by side` để xem hai dữ liệu cạnh nhau, byte khác nhau tô đỏ. Chỗ một bên bị chèn hoặc mất byte thì bên kia để trống, nên phần sau vẫn khớp. Trang `Byte counts` vẽ chồng phân bố byte của hai dữ liệu.
- Patch (nhóm Bytes): ghi đè, chèn hoặc xóa byte ở một vị trí. Trong `Inspect`, chọn một đoạn rồi bấm `Change with a Patch node` để sửa đúng đoạn đó.
- Crib Drag (nhóm Analysis): nối XOR của hai bản mã dùng chung khóa hoặc nonce, gõ một từ đoán được, node liệt kê những vị trí mà bản kia đọc được. Bấm `Read both texts...` để đọc dần cả hai tin: gõ chữ vào tin này thì tin kia hiện ra.
- Node `Differential Test` (nhóm Analysis) đo xác suất một hiệu ở input của một nhóm đi tới từng hiệu ở output, sau mỗi vòng. Chọn nhóm, input và output trong panel, gõ `difference` (và `expected` nếu muốn) bằng hex. Mỗi cặp là một input ngẫu nhiên và chính nó XOR `difference`; các input khác như khóa lấy ngẫu nhiên cho từng cặp. `Every input` thử mọi giá trị khi input không quá 16 bit. Output `report` liệt kê 10 hiệu hay gặp nhất của từng vòng.
- Node `Linear Test` (nhóm Analysis) đo độ lệch của một xấp xỉ tuyến tính: bao nhiêu lần các bit của input chọn bởi `input mask` và các bit của output chọn bởi `output mask` có cùng tính chẵn lẻ, sau mỗi vòng. Với `keys` là 1, các input khác như khóa giữ giá trị đang nối, vì dấu của độ lệch đổi theo khóa; lớn hơn 1 thì thử từng khóa ngẫu nhiên.
- Node `Last Round Attack` (nhóm Analysis) tìm một phần khóa của vòng cuối. Chọn nhóm mã hóa (khóa thật là giá trị đang nối vào nó) và nhóm lùi một vòng (nhận bản mã và khóa đoán). `key bits` chọn tối đa 16 bit khóa để đoán; node thử mọi giá trị, lùi một vòng mọi bản mã rồi chấm điểm: `Differential` đếm cặp có hiệu `expected` trên các bit của `check mask`, `Linear` đo độ lệch của hai mặt nạ. `ranking` xếp các khóa theo điểm và ghi khóa đang nối vào nhóm lùi đứng thứ mấy.
- Node `Integral Test` (nhóm Analysis) là tấn công Square: các phần tử ghi trong `active` (đếm từ 0, cỡ 4 hoặc 8 bit) chạy qua mọi giá trị, phần còn lại của input giữ nguyên, rồi node xem từng phần tử của output sau mỗi vòng: không đổi (C), đủ mọi giá trị (A), XOR tất cả bằng 0 (B) hay không biết (?). Với AES, một byte active thì mọi byte còn balanced sau 3 vòng.
- Node `Active S-boxes` (nhóm Analysis) đếm số S-box hoạt động ít nhất của mọi đường đi vi sai và tuyến tính qua một nhóm lặp, theo từng phần tử như wide trail của AES. Nhóm chỉ được có S-box, Permutation dời phần tử, Matrix và XOR, nối từ Previous Round. Node không chạy nhóm, ra bảng theo vòng cùng xác suất và tương quan lớn nhất suy ra từ đó. Với AES 4 vòng là 25 S-box, p không quá 2^-150.
- Nhóm Analysis còn có Find Pattern (tìm mẫu byte, có thể dùng `??`) và Randomness Test (dữ liệu có giống ngẫu nhiên không).
- Nhóm Misc, cuối panel trái, chứa Strings (các chuỗi đọc được trong file lạ), Detect Format (đoán định dạng) và Note.
- Click vào FPS ở footbar để xem 10 node tính lâu nhất; click vào một dòng để tới node đó.
- `Delete`: xóa các node đang chọn; `Shift+Delete` xóa rồi nối thẳng dây vào với dây ra.
- Menu click phải của node có `Select` để chọn thêm mọi node phía trước, phía sau hoặc cùng loại; menu của output có `Keep this value in a new node` để giữ lại giá trị hiện tại.
- `Ctrl+D` nhân bản. Phím mũi tên dịch các node đang chọn 10 đơn vị, thêm `Shift` thì dịch 1. `Ctrl`+trái/phải đi theo dây sang node trước/sau, `Ctrl`+lên/xuống sang node gần nhất phía trên/dưới.
- `F1` hiện danh sách phím tắt.
- `Ctrl+Z` hoàn tác, `Ctrl+Shift+Z` hoặc `Ctrl+Y` làm lại; cũng có trong menu click phải vào nền canvas. `Ctrl+H` hiện danh sách các bước đã làm, click một bước để về thẳng đó.
- Ô hex: click rồi gõ 2 ký tự; `Backspace` xóa và lùi; `Esc` thoát ô. Chọn nhiều ô bằng cách kéo chuột trong panel, `Shift`+click hoặc `Shift`+mũi tên; `Ctrl+A`, `Ctrl+C`, `Ctrl+X`, `Ctrl+V` và `Delete` dùng như ô text. Dán được hex có dấu cách, dấu phẩy, xuống dòng hoặc `0x`.
