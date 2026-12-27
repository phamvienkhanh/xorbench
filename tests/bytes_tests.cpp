#include "common.h"

#include <map>
#include <random>

namespace {

void testReadFileErrors()
{
    Graph graph;
    Node& node = *graph.find(add<ReadFileNode>(graph));

    evaluate(graph);
    CHECK(node.error().empty());  // chưa chọn file không phải lỗi

    node.setLocal(0, toBytes((tempDir() / "missing").string()));
    evaluate(graph);
    CHECK(node.error().find("not found") != std::string::npos);

    node.setLocal(0, toBytes(tempDir().string()));
    evaluate(graph);
    CHECK(!node.error().empty());

    writeFile(tempDir() / "in.bin", std::string("a\0b", 3));
    node.setLocal(0, toBytes((tempDir() / "in.bin").string()));
    evaluate(graph);
    CHECK(node.error().empty());
    CHECK((node.outputValue(0) == Bytes{'a', 0, 'b'}));
}

void testReadFileReload()
{
    const auto path = tempDir() / "reload.bin";
    const auto change = [&](const std::string& text) {
        const auto before = std::filesystem::exists(path) ? std::filesystem::last_write_time(path) : std::filesystem::file_time_type{};
        writeFile(path, text);
        std::filesystem::last_write_time(path, before + std::chrono::seconds(2));
    };
    const auto settle = [](Graph& graph, const Node& node) {
        do
            evaluate(graph);
        while (node.busy());
        evaluate(graph);
    };
    for (const std::size_t size : {std::size_t{3}, std::size_t{2} << 20}) {  // file dài thì đọc ở nền
        change(std::string(size, 'a'));
        Graph graph;
        const NodeId id = add<ReadFileNode>(graph);
        const NodeId text = add<TextNode>(graph);
        Node& node = *graph.find(id);
        CHECK(graph.connect(id, 0, text, 0));
        node.checkOutside();
        CHECK(node.actionLabel() == nullptr);  // chưa chọn file
        node.setLocal(0, toBytes(path.string()));
        settle(graph, node);
        node.checkOutside();
        CHECK(node.actionLabel() == nullptr && node.outputValue(0).size() == size);

        change(std::string(size, 'b'));
        settle(graph, node);
        CHECK(node.outputValue(0)[0] == 'a' && node.actionLabel() == nullptr);
        node.checkOutside();
        settle(graph, node);
        CHECK(node.outputValue(0)[0] == 'a' && node.actionLabel() != nullptr && !node.status().empty());
        node.runAction();
        settle(graph, node);
        node.checkOutside();
        CHECK(node.outputValue(0)[0] == 'b' && node.actionLabel() == nullptr);
        CHECK(graph.find(text)->inputValue(0)[0] == 'b');

        node.setToggle(0, true);
        settle(graph, node);
        change(std::string(size, 'c'));
        node.checkOutside();
        settle(graph, node);
        CHECK(node.outputValue(0)[0] == 'c' && node.actionLabel() == nullptr);

        // File bị xóa rồi có lại.
        std::filesystem::remove(path);
        node.checkOutside();
        settle(graph, node);
        CHECK(!node.error().empty() && node.outputValue(0).empty());
        change(std::string(size, 'd'));
        node.checkOutside();
        settle(graph, node);
        CHECK(node.error().empty() && node.outputValue(0)[0] == 'd');
    }

    // Nội dung không đổi thì node phía sau không tính lại.
    change("same");
    Graph graph;
    const NodeId id = add<ReadFileNode>(graph);
    const NodeId text = add<TextNode>(graph);
    Node& node = *graph.find(id);
    node.setLocal(0, toBytes(path.string()));
    node.setToggle(0, true);
    CHECK(graph.connect(id, 0, text, 0));
    evaluate(graph);
    const std::uint64_t computed = graph.find(text)->computed();
    const std::uint64_t read = node.computed();
    change("same");
    node.checkOutside();
    evaluate(graph);
    CHECK(node.computed() > read && graph.find(text)->computed() == computed);
}

void testBytesToText()
{
    Graph graph;
    const NodeId hex = add<HexNode>(graph);
    const NodeId text = add<TextNode>(graph);
    const NodeId reader = add<ReadFileNode>(graph);
    CHECK(graph.connect(hex, 0, text, 0));
    graph.find(hex)->setLocal(0, toBytes("chữ"));
    evaluate(graph);
    CHECK(graph.find(text)->outputValue(0) == toBytes("chữ"));
    CHECK(graph.find(text)->status().empty());

    graph.find(hex)->setLocal(0, {'a', 0xff});  // không phải UTF-8: báo, nhưng không mất byte
    evaluate(graph);
    CHECK(graph.find(text)->error().empty());
    CHECK(!graph.find(text)->status().empty());
    CHECK((graph.find(text)->outputValue(0) == Bytes{'a', 0xff}));

    // Byte 0 trong đường dẫn không được làm mở nhầm file có tên bị cắt.
    writeFile(tempDir() / "cut", "x");
    Bytes path = toBytes((tempDir() / "cut").string());
    path.insert(path.end(), {0, 'z'});
    graph.find(hex)->setLocal(0, path);
    CHECK(graph.connect(hex, 0, reader, 0));
    evaluate(graph);
    CHECK(!graph.find(reader)->error().empty());
}

void testWriteFile()
{
    const fs::path out = tempDir() / "out.bin";
    Graph graph;
    const NodeId source = add<HexNode>(graph);
    const NodeId id = add<WriteFileNode>(graph);
    Node& writer = *graph.find(id);
    Node& data = *graph.find(source);

    writer.setLocal(1, toBytes(out.string()));
    data.setLocal(0, toBytes("one"));
    evaluate(graph);
    writer.runAction();
    CHECK(!writer.error().empty());  // chưa nối data
    CHECK(!fs::exists(out));

    CHECK(graph.connect(source, 0, id, 0));
    evaluate(graph);
    CHECK(!fs::exists(out));  // tự ghi mặc định tắt

    writer.runAction();
    CHECK(writer.error().empty());
    CHECK(readFile(out) == "one");

    writeFile(out, "keep");
    writer.setToggle(0, true);
    evaluate(graph);
    CHECK(readFile(out) == "keep");  // bật công tắc không tự ghi đè

    data.setLocal(0, toBytes("two"));
    evaluate(graph);
    CHECK(readFile(out) == "two");

    writeFile(out, "keep");
    graph.disconnect(id, 0);
    evaluate(graph);
    CHECK(readFile(out) == "keep");  // rút dây không ghi file rỗng

    writer.setLocal(1, toBytes((tempDir() / "no_dir" / "x").string()));
    CHECK(graph.connect(source, 0, id, 0));
    evaluate(graph);
    CHECK(!writer.error().empty());
}

void testConcat()
{
    Graph graph;
    const NodeId id = add<ConcatNode>(graph);
    Node& node = *graph.find(id);
    const auto result = [&] {
        evaluate(graph);
        return node.outputValue(0);
    };
    CHECK(result().empty() && node.error().empty());
    node.setLocal(0, {1, 2});
    node.setLocal(1, {3});
    CHECK((result() == Bytes{1, 2, 3}));
    node.setLocal(8, {0xff});
    CHECK((result() == Bytes{1, 2, 0xff, 3}));

    node.setLocal(3, {4});  // port d đang ẩn
    CHECK((result() == Bytes{1, 2, 0xff, 3}));
    node.setChoice(0, 2);  // bốn input, c rỗng
    CHECK(node.inputs()[3].visible && !node.inputs()[4].visible && node.inputs()[8].visible);
    CHECK((result() == Bytes{1, 2, 0xff, 3, 0xff, 0xff, 4}));

    // Giảm số input thì dây ở port bị ẩn tự ngắt.
    const NodeId text = add<TextNode>(graph);
    graph.find(text)->setLocal(0, toBytes("x"));
    CHECK(graph.connect(text, 0, id, 3));
    node.setChoice(0, 0);
    CHECK((result() == Bytes{1, 2, 0xff, 3}) && graph.links().empty());

    node.setChoice(1, 1);
    CHECK(node.label() == "Concat Text" && node.outputs()[0].type == ValueType::Text);
    CHECK(node.inputs()[7].type == ValueType::Text && node.inputs()[8].type == ValueType::Text);
    node.setLocal(0, toBytes("xin"));
    node.setLocal(1, toBytes("chào"));
    node.setLocal(8, toBytes(" "));
    CHECK(result() == toBytes("xin chào"));
}

void testSlice()
{
    Graph graph;
    const NodeId id = add<SliceNode>(graph);
    Node& node = *graph.find(id);
    CHECK(node.inputs().size() == 1);
    const auto slice = [&](Number64 start, Number64 length) {
        node.setNumber(0, start);
        node.setNumber(1, length);
        evaluate(graph);
        return node.outputValue(0);
    };
    const auto fails = [&](Number64 start, Number64 length) {
        return slice(start, length).empty() && !node.error().empty();
    };
    CHECK(slice(-16, 16).empty() && node.error().empty());  // chưa có dữ liệu

    node.setLocal(0, {0, 1, 2, 3, 4});
    CHECK((slice({}, {}) == Bytes{0, 1, 2, 3, 4}));
    CHECK((slice(1, 2) == Bytes{1, 2}) && node.status().empty());
    CHECK((slice(3, {}) == Bytes{3, 4}));
    CHECK((slice(-2, {}) == Bytes{3, 4}) && (slice(-5, 1) == Bytes{0}));
    CHECK(slice(5, {}).empty() && node.error().empty());  // ngay cuối: đoạn rỗng
    CHECK(slice(2, 0).empty() && node.error().empty());
    CHECK(fails(6, {}) && fails(-6, {}) && fails(3, 3) && fails(-1, 2) && fails({}, -1));
    CHECK(fails({}, INT64_MAX) && fails(INT64_MIN, {}) && fails(INT64_MAX, {}));

    node.setChoice(1, 1);
    node.setLocal(0, toBytes("chào bạn"));
    CHECK(node.outputs()[0].type == ValueType::Text && node.outputs()[7].type == ValueType::Text);
    CHECK(slice(0, 4) == toBytes("chào") && slice(-3, {}) == toBytes("bạn"));
    CHECK(fails(0, 9));

    // Dữ liệu rỗng từ dây: thiếu byte vẫn phải báo lỗi.
    const NodeId source = add<HexNode>(graph);
    CHECK(graph.connect(source, 0, id, 0));
    CHECK(fails(-16, {}));
    CHECK(slice({}, {}).empty() && node.error().empty());
}

void testSliceOutputs()
{
    Graph graph;
    const NodeId id = add<SliceNode>(graph);
    Node& node = *graph.find(id);
    node.setLocal(0, {0, 1, 2, 3, 4});
    node.setNumber(1, 2);
    node.setNumber(2, 9);  // start của output 2 đang ẩn: không ảnh hưởng
    evaluate(graph);
    CHECK(!node.outputs()[1].visible && node.error().empty() && (node.outputValue(0) == Bytes{0, 1}));

    node.setChoice(0, 2);
    evaluate(graph);
    CHECK(node.outputs()[2].visible && !node.outputs()[3].visible);
    CHECK(node.error().starts_with("result 2: ") && node.outputValue(0).empty());
    node.setOutputLabel(1, "IV");
    evaluate(graph);
    CHECK(node.error().starts_with("IV: ") && node.outputs()[1].shownName() == "IV");
    node.setOutputLabel(1, "");
    CHECK(node.outputs()[1].shownName() == "result 2");
    node.setNumber(2, 2);
    node.setNumber(3, 1);
    node.setNumber(4, -2);
    evaluate(graph);
    CHECK(node.error().empty() && (node.outputValue(0) == Bytes{0, 1}));
    CHECK((node.outputValue(1) == Bytes{2}) && (node.outputValue(2) == Bytes{3, 4}));
    CHECK(node.status().empty());

    // Giảm số output thì dây ở port bị ẩn tự ngắt.
    const NodeId first = add<HexNode>(graph);
    const NodeId last = add<HexNode>(graph);
    CHECK(graph.connect(id, 0, first, 0) && graph.connect(id, 2, last, 0));
    evaluate(graph);
    CHECK((graph.find(last)->outputValue(0) == Bytes{3, 4}));
    node.setChoice(0, 0);
    evaluate(graph);
    CHECK(graph.links().size() == 1 && graph.linkTo(first, 0) != nullptr);
}

void testNumberBytes()
{
    Graph graph;
    const NodeId to = add<NumberToBytesNode>(graph);
    const NodeId from = add<BytesToNumberNode>(graph);
    Node& write = *graph.find(to);
    Node& read = *graph.find(from);
    CHECK(graph.connect(to, 0, from, 0));
    // order: 0 = LE, 1 = BE. size: 0..3 = 1, 2, 4, 8 byte.
    const auto encode = [&](const char* number, int order, int size, int sign) {
        write.setLocal(0, toBytes(number));
        for (Node* node : {&write, &read}) {
            node->setChoice(0, order);
            node->setChoice(1, size);
            node->setChoice(2, sign);
        }
        evaluate(graph);
        return write.outputValue(0);
    };
    CHECK(encode("", 0, 2, 0).empty() && write.error().empty());
    CHECK((encode("305419896", 0, 2, 0) == Bytes{0x78, 0x56, 0x34, 0x12}) && write.label() == "Number to U32 LE");
    CHECK((encode("305419896", 1, 2, 0) == Bytes{0x12, 0x34, 0x56, 0x78}) && read.label() == "U32 BE to Number");
    CHECK((encode(" 258 ", 1, 1, 0) == Bytes{1, 2}) && read.outputValue(0) == toBytes("258"));
    CHECK((encode("-2", 0, 1, 1) == Bytes{0xfe, 0xff}));

    // Hai đầu của mọi miền giá trị đi và về không đổi; lố một đơn vị là lỗi.
    const char* limits[4][2][4] = {
        {{"0", "255", "-1", "256"}, {"-128", "127", "-129", "128"}},
        {{"0", "65535", "-1", "65536"}, {"-32768", "32767", "-32769", "32768"}},
        {{"0", "4294967295", "-1", "4294967296"}, {"-2147483648", "2147483647", "-2147483649", "2147483648"}},
        {{"0", "18446744073709551615", "-1", "18446744073709551616"},
         {"-9223372036854775808", "9223372036854775807", "-9223372036854775809", "9223372036854775808"}}};
    for (int size = 0; size < 4; ++size)
        for (int sign = 0; sign < 2; ++sign)
            for (int order = 0; order < 2; ++order)
                for (int i = 0; i < 4; ++i) {
                    const char* number = limits[size][sign][i];
                    const Bytes bytes = encode(number, order, size, sign);
                    if (i < 2)
                        CHECK(bytes.size() == std::size_t{1} << size && read.outputValue(0) == toBytes(number));
                    else
                        CHECK(bytes.empty() && write.error().find("does not fit") != std::string::npos);
                }
    for (const char* wrong : {"1.5", "x", "-", "1 2", "0x10", "--1", "+1"})
        CHECK(encode(wrong, 0, 2, 0).empty() && write.error() == "Number must be a whole number");

    graph.disconnect(from, 0);
    evaluate(graph);
    CHECK(read.error().empty() && read.outputValue(0).empty());
    read.setLocal(0, {1, 2, 3});
    evaluate(graph);
    CHECK(read.error() == "U32 LE needs 4 bytes, have 3");

    // Number nối vào text thành chữ số; port number chỉ nhận number.
    const NodeId text = add<TextNode>(graph);
    encode("77", 0, 2, 0);
    CHECK(graph.connect(to, 0, from, 0) && graph.connect(from, 0, text, 0));
    evaluate(graph);
    CHECK(graph.find(text)->outputValue(0) == toBytes("77"));
    const NodeId other = add<TextNode>(graph);
    const NodeId second = add<NumberToBytesNode>(graph);
    CHECK(!graph.connect(other, 0, second, 0) && graph.connect(from, 0, second, 0));
    CHECK(!canConvert(ValueType::Bool, ValueType::Number) && !canConvert(ValueType::Number, ValueType::Bool));
}

void testEncode()
{
    enum { Base64, Base64Url, Hex };
    const auto encode = [](const Bytes& data, int format) {
        return toString(run(std::make_unique<EncodeNode>(), {data}, {format}).out[0]);
    };
    const auto decode = [](const std::string& text, int format) {
        return run(std::make_unique<DecodeNode>(), {toBytes(text)}, {format});
    };
    // RFC 4648, mục 10.
    const std::pair<const char*, const char*> vectors[] = {{"", ""},          {"f", "Zg=="},        {"fo", "Zm8="},
                                                           {"foo", "Zm9v"},   {"foob", "Zm9vYg=="}, {"fooba", "Zm9vYmE="},
                                                           {"foobar", "Zm9vYmFy"}};
    for (const auto& [plain, text] : vectors) {
        CHECK(encode(toBytes(plain), Base64) == text);
        CHECK(decode(text, Base64).error.empty() && decode(text, Base64).out[0] == toBytes(plain));
    }
    CHECK(encode(unhex("fbff"), Base64) == "+/8=" && encode(unhex("fbff"), Base64Url) == "-_8");
    CHECK(encode(unhex("00ff1a"), Hex) == "00ff1a");

    Bytes data;
    for (int size = 0; size <= 300; ++size) {
        for (const int format : {Base64, Base64Url, Hex}) {
            const Run back = decode(encode(data, format), format);
            CHECK(back.error.empty() && back.out[0] == data);
        }
        data.push_back(static_cast<std::uint8_t>(size * 37));
    }

    CHECK(decode("Zg", Base64).out[0] == toBytes("f"));  // thiếu dấu = vẫn nhận
    CHECK(decode("Zm9v\r\n Ym Fy\n", Base64).out[0] == toBytes("foobar"));
    CHECK(decode("00 FF\n1a", Hex).out[0] == unhex("00ff1a"));

    CHECK(decode("Zm9!", Base64).error == "Bad character '!' at position 4");
    CHECK(decode("Zm9!", Base64).out[0].empty());
    CHECK(decode("Zm9v\nY-==", Base64).error == "Bad character '-' at line 2, column 2");
    CHECK(decode("+/8=", Base64Url).error == "Bad character '+' at position 1");
    CHECK(decode("é1ệ", Hex).error == "Bad character 'é' at position 1");
    CHECK(decode("aa ệ", Hex).error == "Bad character 'ệ' at position 4");
    CHECK(decode(std::string("aa\x01"), Hex).error == "Bad character 0x01 at position 3");
    CHECK(decode("aa\xff", Hex).error == "Bad character 0xFF at position 3");
    CHECK(decode("abc", Hex).error.find("3 digits") != std::string::npos);
    CHECK(decode("Zg==Zg==", Base64).error == "Bad character 'Z' at position 5");
    CHECK(!decode("Zg=", Base64).error.empty() && !decode("Zm9v=", Base64).error.empty());
    CHECK(!decode("Zm9vY", Base64).error.empty());
}

void testPad()
{
    enum { Pkcs7, Iso7816, Zero };
    const auto pad = [](const Bytes& data, const char* block, int scheme) {
        return run(std::make_unique<PadNode>(), {data, toBytes(block)}, {scheme});
    };
    const auto unpad = [](const Bytes& data, const char* block, int scheme) {
        return run(std::make_unique<UnpadNode>(), {data, toBytes(block)}, {scheme});
    };
    CHECK(hex(pad({1, 2, 3}, "8", Pkcs7).out[0]) == "0102030505050505");
    CHECK(hex(pad({1, 2, 3}, "8", Iso7816).out[0]) == "0102038000000000");
    CHECK(hex(pad({1, 2, 3}, "8", Zero).out[0]) == "0102030000000000");
    CHECK(hex(pad({1, 2}, "2", Pkcs7).out[0]) == "01020202" && hex(pad({1, 2}, "2", Iso7816).out[0]) == "01028000");
    CHECK(hex(pad({1, 2}, "2", Zero).out[0]) == "0102");

    for (const int scheme : {Pkcs7, Iso7816, Zero})
        for (const char* block : {"1", "8", "16", "255"})
            for (std::size_t size = 1; size < 40; ++size) {
                const Bytes data(size, 0x80);  // byte dễ nhầm với phần đệm ISO
                const Run padded = pad(data, block, scheme);
                CHECK(padded.error.empty() && padded.out[0].size() % static_cast<std::size_t>(std::stoi(block)) == 0);
                CHECK(unpad(padded.out[0], block, scheme).out[0] == data);
            }

    // Đệm của Pad khớp với đệm mà AES-CBC tự thêm.
    const Bytes key(16, 1);
    const Bytes text = toBytes("hello");
    CHECK(aes(true, "CBC", text, key, key).data
          == aes(true, "CBC", pad(text, "16", Pkcs7).out[0], key, key, {}, {}, false).data);

    CHECK(unpad(unhex("0102030405060700"), "8", Pkcs7).error == "Bad PKCS#7 padding");
    CHECK(unpad(unhex("0102030405060302"), "8", Pkcs7).error == "Bad PKCS#7 padding");
    CHECK(unpad(unhex("0909090909090909"), "8", Pkcs7).error == "Bad PKCS#7 padding");
    CHECK(unpad(unhex("0102030405060000"), "8", Iso7816).error == "Bad ISO 7816-4 padding");
    CHECK(unpad(unhex("80000000"), "2", Iso7816).error == "Bad ISO 7816-4 padding");
    CHECK(unpad(Bytes(4), "4", Zero).out[0] == Bytes(1));  // Zero chỉ thêm tối đa block - 1 byte
    CHECK(unpad({1, 2, 3}, "2", Pkcs7).error == "Data must be a multiple of 2 bytes, got 3");
    CHECK(pad({1}, "256", Pkcs7).error == "Block size must be 1 to 255" && pad({1}, "256", Zero).error.empty());
    CHECK(!pad({1}, "0", Zero).error.empty() && !pad({1}, "", Pkcs7).error.empty() && !pad({1}, "x", Pkcs7).error.empty());
    CHECK(pad({}, "16", Pkcs7).error.empty() && pad({}, "16", Pkcs7).out[0].empty());  // chưa nhập gì

    Bench bench;
    const NodeId source = bench.add("Hex");
    const NodeId padder = bench.add("Pad");
    const NodeId back = bench.add("Unpad");
    CHECK(bench.graph.connect(source, 0, padder, 0) && bench.graph.connect(padder, 0, back, 0));
    evaluate(bench.graph);  // dữ liệu rỗng từ dây: thêm nguyên một khối
    CHECK(bench.graph.find(padder)->outputValue(0) == Bytes(16, 16) && bench.graph.find(back)->error().empty());
    bench.graph.find(source)->setLocal(0, {5});
    evaluate(bench.graph);
    CHECK(bench.graph.find(back)->outputValue(0) == Bytes{5});
}

void testLength()
{
    enum { AsBytes, AsText };
    enum { CountBytes, CountCharacters };
    const auto length = [](const Bytes& data, int as, int count) {
        const Run r = run(std::make_unique<LengthNode>(), {data}, {as, count});
        CHECK(r.error.empty());
        return toString(r.out[0]);
    };
    const Bytes text = toBytes("Xin chào 👋");  // à là 2 byte, 👋 là 4 byte
    CHECK(length(text, AsText, CountBytes) == "14" && length(text, AsText, CountCharacters) == "10");
    CHECK(length(text, AsBytes, CountCharacters) == "14");  // Count đang ẩn thì đếm byte
    CHECK(length(unhex("00ff10"), AsBytes, CountBytes) == "3");
    CHECK(length({}, AsText, CountBytes).empty());

    // Nối dây: dữ liệu rỗng là 0, và kết quả là số dùng được ở node khác.
    Bench bench;
    const NodeId source = bench.add("Text");
    const NodeId count = bench.add("Length");
    const NodeId bytes = bench.add("Number to Bytes");
    CHECK(bench.graph.connect(source, 0, count, 0) && bench.graph.connect(count, 0, bytes, 0));
    evaluate(bench.graph);
    CHECK(toString(bench.graph.find(count)->outputValue(0)) == "0");
    bench.graph.find(source)->setLocal(0, text);
    bench.graph.find(count)->setChoice(1, CountCharacters);
    evaluate(bench.graph);
    CHECK(hex(bench.graph.find(bytes)->outputValue(0)) == "0a000000");
    CHECK(bench.graph.find(count)->status().empty());
    bench.graph.find(source)->setLocal(0, {'a', 0xff});
    evaluate(bench.graph);
    CHECK(!bench.graph.find(count)->status().empty());  // nhắc dữ liệu không phải UTF-8
}

void testUnpack()
{
    Graph graph;
    const NodeId id = add<UnpackNode>(graph);
    Node& node = *graph.find(id);
    const auto shown = [&] {
        std::string names;
        for (const OutputPort& output : node.outputs())
            if (output.visible)
                names += output.shownName() + (output.type == ValueType::Number ? "# " : " ");
        return names;
    };
    const auto unpack = [&](const char* layout) {
        node.setLocal(1, toBytes(layout));
        evaluate(graph);
        return node.error();
    };
    evaluate(graph);
    CHECK(shown() == "first rest " && node.error().empty() && node.status() == "Enter data");

    const Bytes data{'P', 'K', 3, 0, 9, 8, 7, 1, 2, 0xAA, 0xBB};
    node.setLocal(0, data);
    CHECK(unpack("magic: 2\nsize: u16le\n\n body : size \nextra: *\ntag: 2").empty());
    CHECK(shown() == "magic size# body extra tag ");
    CHECK(node.outputValue(0) == toBytes("PK") && node.outputValue(1) == toBytes("3"));
    CHECK((node.outputValue(2) == Bytes{9, 8, 7}) && (node.outputValue(3) == Bytes{1, 2}));
    CHECK((node.outputValue(4) == Bytes{0xAA, 0xBB}));
    CHECK(unpack("a: 7\nn: I32BE").empty() && node.outputValue(1) == toBytes("16951995"));
    CHECK(unpack("a: 9\nn: i16le").empty() && node.outputValue(1) == toBytes("-17494"));
    CHECK(unpack("a: 10\nn: u8").empty() && node.outputValue(1) == toBytes("187"));
    CHECK(unpack("a: 0\nb: *\nc: 11").empty() && node.outputValue(0).empty() && node.outputValue(1).empty());

    // Lỗi cú pháp: ghi rõ dòng, port cũ còn nguyên.
    CHECK(unpack("x: 1\ny: *").empty());
    for (const auto& [layout, message] : {std::pair{"x: 1\ny", "Layout line 2: expected name: size"},
                                          {"x:", "Layout line 1: missing size"},
                                          {": 4", "Layout line 1: missing name"},
                                          {"x: 1\n\nx: 2", "Layout line 3: \"x\" is used twice"},
                                          {"x: *\ny: *", "Layout line 2: only one field can use *"},
                                          {"x: -1", "Layout line 1: size must be 0 or more"},
                                          {"x: u24le", "Layout line 1: unknown size \"u24le\""},
                                          {"x: 1\ny: x", "Layout line 2: \"x\" is not a number field"},
                                          {"y: n\nn: u8", "Layout line 1: unknown size \"n\""},
                                          {"r: *\nn: u8\ny: n", "Layout line 3: \"n\" must come before *"}})
        CHECK(unpack(layout) == message && shown() == "x y " && node.outputState(0) == OutputState::Waiting);
    std::string many;
    for (int i = 0; i < 17; ++i)
        many += "f" + std::to_string(i) + ": 0\n";
    CHECK(unpack(many.c_str()) == "Layout line 17: at most 16 fields");
    CHECK(unpack(" \n").empty() && node.status() == "Enter a layout" && shown() == "x y ");

    // Dữ liệu không khớp layout: không output nào có giá trị.
    CHECK(unpack("x: 4") == "7 bytes left over; add a field with *" && node.outputValue(0).empty());
    CHECK(unpack("x: 9\ny: 3") == "y: needs 3 bytes, only 2 left");
    CHECK(unpack("x: 9\nr: *\ny: 3") == "y: needs 3 bytes, only 2 left");
    CHECK(unpack("x: 10\nn: u8\ny: n") == "y: n is 187, data has 11 bytes");
    CHECK(unpack("x: 9\nn: i16le\ny: n") == "y: n is -17494, data has 11 bytes");
    node.setLocal(0, Bytes(8, 0xff));
    CHECK(unpack("n: u64be\ny: n") == "y: n is 18446744073709551615, data has 8 bytes");
}

// Đổi layout: dây đi theo tên trường, và node phía sau không bao giờ nhận nhầm trường.
void testUnpackWires()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId id = bench.add("Unpack");
    const NodeId a = bench.add("Hex");
    const NodeId b = bench.add("Hex");
    const NodeId number = bench.add("Number to Bytes");
    const auto layout = [&](const char* text) {
        graph.find(id)->setLocal(1, toBytes(text));
        bench.record();
    };
    const auto value = [&](NodeId node) { return graph.find(node)->outputValue(0); };
    graph.find(id)->setLocal(0, {1, 2, 3, 4});
    layout("n: u8\na: 1\nb: *");
    CHECK(graph.connect(id, 0, number, 0) && graph.connect(id, 1, a, 0) && graph.connect(id, 2, b, 0));
    bench.record();
    CHECK((value(a) == Bytes{2}) && (value(b) == Bytes{3, 4}) && (value(number) == Bytes{1, 0, 0, 0}));

    layout("b: 1\nx: 1\nn: u8\na: *");  // chèn và đảo thứ tự
    CHECK((value(a) == Bytes{4}) && (value(b) == Bytes{1}) && (value(number) == Bytes{3, 0, 0, 0}));
    layout("b: 1\nx: 1\nn: u8\nrenamed: *");
    CHECK(graph.links().size() == 3 && (value(a) == Bytes{4}));
    layout("b: 1\nx: 1\nn: u8\nrenamed");  // gõ dở
    CHECK(graph.links().size() == 3 && graph.find(a)->waiting());
    layout("b: 1\nn: 1\nrenamed: *");  // n không còn là số: dây vào port number ngắt
    CHECK(graph.links().size() == 2 && graph.linkTo(number, 0) == nullptr && (value(b) == Bytes{1}));
    layout("b: 4");
    CHECK(graph.links().size() == 1 && value(a).empty() && (value(b) == Bytes{1, 2, 3, 4}));

    for (int i = 0; i < 2; ++i)
        bench.undo();
    CHECK(graph.links().size() == 3 && graph.find(a)->waiting());
    bench.undo();
    CHECK(graph.links().size() == 3 && (value(a) == Bytes{4}) && (value(number) == Bytes{3, 0, 0, 0}));
    for (int i = 0; i < 3; ++i)
        bench.redo();
    CHECK(graph.links().size() == 1 && (value(b) == Bytes{1, 2, 3, 4}));

    // Xóa node rồi undo, và nạp lại từ file: port có sẵn trước khi nối dây, kể cả khi layout đến từ dây.
    const NodeId source = bench.add("Text");
    graph.find(source)->setLocal(0, toBytes("b: 2\nn: u16be"));
    CHECK(graph.connect(source, 0, id, 1));
    bench.record();
    CHECK(graph.connect(id, 1, number, 0));
    bench.record();
    CHECK((value(number) == Bytes{4, 3, 0, 0}));
    bench.remove(id);
    bench.record();
    bench.undo();
    CHECK(graph.links().size() == 3 && (value(number) == Bytes{4, 3, 0, 0}) && (value(b) == Bytes{1, 2}));

    Project project;
    project.graph = std::move(bench.graph);
    project.nodes = bench.placed;
    Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    CHECK(loaded.graph.links().size() == 3);
    evaluate(loaded.graph);
    CHECK((loaded.graph.nodes().at(loaded.nodes[2].id)->outputValue(0) == Bytes{4, 3, 0, 0}));
}

void testPack()
{
    Graph graph;
    const NodeId id = add<PackNode>(graph);
    Node& node = *graph.find(id);
    const auto shown = [&] {
        std::string names;
        for (const InputPort& input : node.inputs())
            if (input.visible)
                names += input.shownName() + (input.type == ValueType::Number ? "# " : " ");
        return names;
    };
    const auto pack = [&](const char* layout, const std::map<std::string, Bytes>& values) {
        node.setLocal(0, toBytes(layout));
        evaluate(graph);
        for (int i = 1; i < static_cast<int>(node.inputs().size()); ++i)
            if (const auto it = values.find(node.inputs()[i].label); it != values.end())
                node.setLocal(i, it->second);
        evaluate(graph);
        return node.error();
    };
    evaluate(graph);
    CHECK(shown() == "layout body " && node.error().empty() && node.status() == "Enter data");
    CHECK(node.outputState(0) == OutputState::Waiting);

    CHECK(pack("magic: 2\nver: u8\nsize: u16be\nbody: size\ntail: *", {{"magic", toBytes("PK")}, {"body", {7, 8, 9}}}).empty());
    CHECK(shown() == "layout magic ver# body tail " && node.status() == "Enter ver");
    CHECK(pack("magic: 2\nver: u8\nsize: u16be\nbody: size\ntail: *", {{"ver", toBytes("5")}, {"tail", {1}}}).empty());
    CHECK(hex(node.outputValue(0)) == "504b05000307080901");

    // Đổi layout: giá trị đã nhập đi theo tên; đổi sang kiểu khác thì bỏ.
    CHECK(pack("tail: *\nmagic: 2\nver: i16le", {}).empty() && hex(node.outputValue(0)) == "01504b0500");
    CHECK(pack("tail: *\nMAGIC: 2\nver: i16le", {}).empty() && hex(node.outputValue(0)) == "01504b0500");
    CHECK(pack("tail: *\nMAGIC: 2\nver: 1", {}).empty() && node.status() == "Enter ver");
    CHECK(pack("tail: *\nMAGIC: 2\nver", {}).find("line 3") != std::string::npos && shown() == "layout tail MAGIC ver ");
    CHECK(pack("a: 0\nb: *", {{"b", {4}}}).empty() && hex(node.outputValue(0)) == "04");

    CHECK(pack("a: 2", {{"a", {1, 2, 3}}}) == "a: needs 2 bytes, have 3" && node.outputValue(0).empty());
    CHECK(pack("a: u8", {{"a", toBytes("256")}}) == "a: 256 does not fit in U8");
    CHECK(pack("a: u8", {{"a", toBytes("x")}}) == "a: Number must be a whole number");
    CHECK(pack("n: u8\na: n", {{"a", Bytes(256)}}) == "n: 256 does not fit in U8");
    CHECK(pack("n: u8\na: n\nb: n", {{"a", {1}}, {"b", {2, 3}}}) == "n is the size of a (1) and b (2): they must be equal");
    CHECK(pack("n: u8\na: n\nb: n", {{"a", {1, 4}}}).empty() && hex(node.outputValue(0)) == "0201040203");
    CHECK(pack(" ", {}).empty() && node.status() == "Enter a layout" && shown() == "layout a b ");
}

// Dây theo trường khi đổi layout, undo, lưu và nạp; và Unpack đọc lại đúng những gì Pack ghi.
void testPackWires()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId id = bench.add("Pack");
    const NodeId a = bench.add("Hex");
    const NodeId b = bench.add("Hex");
    const NodeId number = bench.add("Length");
    const NodeId view = bench.add("Hex");
    graph.find(a)->setLocal(0, {0xa1, 0xa2});
    graph.find(b)->setLocal(0, {0xb1});
    graph.find(number)->setLocal(0, toBytes("12345"));
    const auto layout = [&](const char* text) {
        graph.find(id)->setLocal(0, toBytes(text));
        bench.record();
        return hex(graph.find(view)->outputValue(0));
    };
    layout("n: u8\na: 2\nb: *");
    CHECK(graph.connect(number, 0, id, 1) && graph.connect(a, 0, id, 2) && graph.connect(b, 0, id, 3));
    CHECK(graph.connect(id, 0, view, 0));
    bench.record();
    CHECK(hex(graph.find(view)->outputValue(0)) == "05a1a2b1");
    CHECK(layout("b: 1\nn: u16be\na: *") == "b10005a1a2");
    CHECK(layout("b: 1\nn: u16be\nrenamed: *") == "b10005a1a2" && graph.links().size() == 4);
    CHECK(layout("b: 1\nn: 2\nrenamed: *").empty() && graph.links().size() == 4);  // number vào bytes vẫn hợp
    CHECK(graph.find(id)->error() == "n: needs 2 bytes, have 1");
    CHECK(layout("b: u8\nrenamed: *").empty() && graph.links().size() == 2);  // bytes vào number thì ngắt
    bench.undo();
    bench.undo();
    CHECK(hex(graph.find(view)->outputValue(0)) == "b10005a1a2" && graph.links().size() == 4);

    // Node phía trước đang lỗi thì vẫn đổi được layout.
    const NodeId bad = bench.add("Decode");
    graph.find(bad)->setLocal(0, toBytes("!"));
    CHECK(graph.connect(bad, 0, id, 1));
    bench.record();
    CHECK(graph.find(id)->waiting());
    CHECK(layout("n: u8\nb: *\na: 2").empty() && graph.find(id)->waiting() && graph.linkTo(id, 2)->from == bad);
    CHECK(graph.linkTo(id, 1)->from == number);
    graph.find(bad)->setLocal(0, toBytes("AAAA"));
    bench.record();
    CHECK(hex(graph.find(view)->outputValue(0)) == "05000000a1a2");

    Project project;
    project.graph = std::move(bench.graph);
    project.nodes = bench.placed;
    project.graph.find(id)->setLocal(1, toBytes("77"));  // giá trị nằm dưới dây, kiểu number
    const std::string saved = exportProject(project, builtinNodes());
    Project loaded = importProject(saved, builtinNodes());
    evaluate(project.graph);
    evaluate(loaded.graph);
    const auto dataOf = [](Graph& g, NodeId n) { return g.find(n)->outputValue(0); };
    CHECK(loaded.graph.links().size() == project.graph.links().size());
    CHECK(dataOf(loaded.graph, loaded.nodes[0].id) == dataOf(project.graph, id) && !dataOf(project.graph, id).empty());
    CHECK(loaded.graph.find(loaded.nodes[0].id)->inputs()[1].local == toBytes("77"));

    // Ngẫu nhiên: ghép rồi tách phải ra đúng dữ liệu ban đầu.
    std::mt19937 random(26);
    const auto pick = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
    for (int round = 0; round < 200; ++round) {
        Graph g;
        const NodeId packer = add<PackNode>(g);
        const NodeId unpacker = add<UnpackNode>(g);
        std::string text;
        std::vector<Bytes> values;
        std::string sizeField;
        bool rest = false;
        const int count = 1 + pick(10);
        for (int i = 0; i < count; ++i) {
            const std::string name = "f" + std::to_string(i);
            Bytes value(static_cast<std::size_t>(1 + pick(20)));
            for (std::uint8_t& byte : value)
                byte = static_cast<std::uint8_t>(random());
            const int kind = pick(4);
            if (kind == 0 && !rest) {
                text += name + ": *\n";
                rest = true;
            } else if (kind == 1 && !sizeField.empty()) {
                text += name + ": " + sizeField + "\n";
                sizeField.clear();
            } else if (kind == 2 && sizeField.empty() && !rest && i + 1 < count) {
                constexpr const char* types[] = {"u8", "i8", "u16le", "u16be", "u32le", "i64be"};
                text += name + ": " + types[pick(6)] + "\n";
                sizeField = name;
                value = toBytes(std::to_string(pick(100)));  // dùng nếu không trường nào lấy nó làm kích thước
            } else {
                text += name + ": " + std::to_string(value.size()) + "\n";
            }
            values.push_back(value);
        }
        g.find(packer)->setLocal(0, toBytes(text));
        g.find(unpacker)->setLocal(1, toBytes(text));
        evaluate(g);
        for (int i = 0; i < count; ++i)
            if (g.find(packer)->inputs()[i + 1].visible)
                g.find(packer)->setLocal(i + 1, values[static_cast<std::size_t>(i)]);
        CHECK(g.connect(packer, 0, unpacker, 0));
        evaluate(g);
        CHECK(g.find(packer)->error().empty() && g.find(unpacker)->error().empty());
        for (int i = 0; i < count; ++i)
            if (g.find(packer)->inputs()[i + 1].visible)
                CHECK(g.find(unpacker)->outputValue(i) == values[static_cast<std::size_t>(i)]);
    }
}

void testPatch()
{
    Graph graph;
    Node& node = *graph.find(add<PatchNode>(graph));
    const auto patch = [&](int kind, const char* offset, const Bytes& added, const char* length = "1") {
        node.setChoice(0, kind);
        node.setLocal(1, toBytes(offset));
        node.setLocal(2, added);
        node.setLocal(3, toBytes(length));
        evaluate(graph);
        return node.error().empty() ? hex(node.outputValue(0)) : node.error();
    };
    CHECK(patch(0, "0", {1}).empty() && node.status() == "Enter data");
    node.setLocal(0, {0x00, 0x11, 0x22, 0x33});
    CHECK(patch(0, "1", {0xaa, 0xbb}) == "00aabb33" && node.status() == "Overwrote 2 bytes at 1");
    CHECK(patch(0, "-1", {0xaa}) == "001122aa" && patch(0, "4", {}) == "00112233");
    CHECK(patch(0, "3", {1, 2}) == "Cannot change 2 bytes from offset 3, the data ends at 4");
    CHECK(patch(0, "5", {1}) == "Offset 5 is outside the data (4 bytes)" && patch(0, "-5", {1}).starts_with("Offset -5 is"));
    CHECK(patch(0, "x", {1}) == "offset must be a whole number");
    CHECK(patch(1, "0", {0xaa}) == "aa00112233" && patch(1, "4", {0xaa, 0xbb}) == "00112233aabb");
    CHECK(node.inputs()[2].visible && !node.inputs()[3].visible);
    CHECK(patch(2, "1", {}, "2") == "0033" && node.status() == "Removed 2 bytes at 1");
    CHECK(!node.inputs()[2].visible && node.inputs()[3].visible);
    CHECK(patch(2, "0", {}, "4").empty() && node.error().empty() && patch(2, "2", {}, "3").starts_with("Cannot change 3 bytes from offset 2"));
    CHECK(patch(2, "0", {}, "-1") == "length must be 0 or more" && patch(2, "2", {}, "9223372036854775807").starts_with("Cannot change "));
}

void testFlipBits()
{
    Graph graph;
    const NodeId id = add<FlipBitsNode>(graph);
    Node& node = *graph.find(id);
    const auto flip = [&](const char* byte, const char* bit) {
        node.setLocal(1, toBytes(byte));
        node.setLocal(2, toBytes(bit));
        evaluate(graph);
        return node.error().empty() ? hex(node.outputValue(0)) : node.error();
    };
    CHECK(flip("0", "0").empty() && !node.status().empty());  // chưa có dữ liệu
    node.setLocal(0, {0x00, 0x41, 0xff});
    CHECK(flip("0", "0") == "0141ff" && flip("1", "7") == "00c1ff");
    CHECK(flip("-1", "3") == "0041f7" && node.status() == "Byte 2: ff -> f7");
    CHECK(flip("3", "0") == "Byte 3 is outside the data (3 bytes)" && flip("-4", "0").starts_with("Byte -4 is outside"));
    CHECK(flip("0", "8") == "bit must be 0 to 7" && flip("0", "") == "bit must be 0 to 7");
    CHECK(flip("", "0") == "byte must be a whole number");
    node.setChoice(0, 1);
    evaluate(graph);
    CHECK(!node.inputs()[2].visible);
    CHECK(flip("1", "x") == "00beff");

    // GCM từ chối ciphertext bị sửa một bit; CBC thì vẫn giải mã, hỏng khối đó và một bit của khối sau.
    node.setChoice(0, 0);
    const NodeId enc = add<AesEncryptNode>(graph);
    const NodeId dec = add<AesDecryptNode>(graph);
    for (const NodeId aes : {enc, dec}) {
        graph.find(aes)->setLocal(1, Bytes(16, 7));
        graph.find(aes)->setLocal(2, Bytes(12, 9));
    }
    const Bytes plain(48, 'p');
    graph.find(enc)->setLocal(0, plain);
    CHECK(graph.connect(enc, 0, id, 0) && graph.connect(id, 0, dec, 0) && graph.connect(enc, 1, dec, 4));
    flip("2", "4");
    CHECK(!graph.find(dec)->error().empty());
    for (const NodeId aes : {enc, dec}) {
        choose(*graph.find(aes), "CBC");
        graph.find(aes)->setLocal(2, Bytes(16, 9));
    }
    flip("2", "4");
    Bytes broken = graph.find(dec)->outputValue(0);
    CHECK(graph.find(dec)->error().empty() && broken.size() == 48);
    if (broken.size() == 48) {
        CHECK(!std::equal(plain.begin(), plain.begin() + 16, broken.begin()));
        broken[16 + 2] ^= 1 << 4;
        CHECK(std::equal(plain.begin() + 16, plain.end(), broken.begin() + 16));
    }
}

}  // namespace

void bytesTests()
{
    testReadFileErrors();
    testReadFileReload();
    testBytesToText();
    testWriteFile();
    testConcat();
    testSlice();
    testSliceOutputs();
    testNumberBytes();
    testEncode();
    testPad();
    testLength();
    testUnpack();
    testUnpackWires();
    testPack();
    testPackWires();
    testPatch();
    testFlipBits();
}
