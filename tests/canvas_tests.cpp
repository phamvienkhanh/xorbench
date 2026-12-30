#include "common.h"

#include <cmath>
#include <random>

#include <nlohmann/json.hpp>

#include "core/png.h"
#include "editor/wire.h"
#include "project/arrange.h"
#include "project/group.h"
#include "project/settings.h"

namespace {

void testWireGap()
{
    const std::vector<WirePoint> path = {{0, 0}, {10, 0}, {10, 10}};
    CHECK(wireGap(path, {5, 3}) == 3 && wireGap(path, {13, 14}) == 5 && wireGap(path, {-3, -4}) == 5 && wireGap(path, {10, 5}) == 0);
    CHECK(wireGap({{1, 1}, {1, 1}}, {4, 5}) == 5);
}

void testArrange()
{
    const auto overlaps = [](const std::vector<ArrangeNode>& nodes) {
        for (std::size_t i = 0; i < nodes.size(); ++i)
            for (std::size_t j = 0; j < i; ++j)
                if (nodes[i].x < nodes[j].x + nodes[j].width && nodes[j].x < nodes[i].x + nodes[i].width
                    && nodes[i].y < nodes[j].y + nodes[j].height && nodes[j].y < nodes[i].y + nodes[i].height)
                    return true;
        return false;
    };
    std::vector<ArrangeNode> none;
    arrange(none, {});
    std::vector<ArrangeNode> one = {{5, 7, 200, 100}};
    arrange(one, {});
    CHECK(one[0].x == 5 && one[0].y == 7);

    // Chuỗi ba node cùng cỡ: thẳng hàng, dây đi ngang.
    std::vector<ArrangeNode> chain = {{900, 40, 200, 100}, {100, 300, 200, 100}, {500, 20, 200, 100}};
    arrange(chain, {{0, 1, 40, 40}, {1, 2, 40, 40}});
    CHECK(chain[0].x == 100 && chain[0].x < chain[1].x && chain[1].x < chain[2].x);
    CHECK(std::abs(chain[0].y - chain[1].y) < 1 && std::abs(chain[1].y - chain[2].y) < 1 && std::abs(chain[0].y - 20) < 1);

    // Hai nguồn vào một node: nguồn đứng ngay trước, giữ thứ tự trên dưới. Dây dài không bị node ở giữa đè lên.
    std::vector<ArrangeNode> join = {{0, 0, 200, 100}, {0, 500, 200, 100}, {300, 0, 200, 100}, {600, 0, 200, 100}};
    arrange(join, {{0, 2, 40, 40}, {2, 3, 40, 40}, {0, 3, 60, 60}, {1, 3, 40, 80}});
    CHECK(join[1].x == join[2].x && join[1].y > join[2].y && !overlaps(join));

    // Sơ đồ ngẫu nhiên, kể cả có vòng: không chồng nhau, dây đi sang phải khi không có vòng, làm lại lần nữa vẫn đúng.
    std::mt19937 random(9);
    for (int round = 0; round < 300; ++round) {
        const int count = 1 + static_cast<int>(random() % 40);
        const bool loops = round % 3 == 0;
        std::vector<ArrangeNode> nodes;
        for (int i = 0; i < count; ++i)
            nodes.push_back({static_cast<float>(random() % 2000), static_cast<float>(random() % 2000), 200.0f + static_cast<float>(random() % 200), 60.0f + static_cast<float>(random() % 300)});
        std::vector<ArrangeLink> links;
        for (unsigned i = 0; i < random() % 60; ++i) {
            const int a = static_cast<int>(random() % static_cast<unsigned>(count));
            const int b = static_cast<int>(random() % static_cast<unsigned>(count));
            if (loops || a != b)
                links.push_back({loops ? a : std::min(a, b), loops ? b : std::max(a, b), 40, 40});
        }
        float left = nodes[0].x;
        float top = nodes[0].y;
        for (const ArrangeNode& node : nodes) {
            left = std::min(left, node.x);
            top = std::min(top, node.y);
        }
        for (int again = 0; again < 2; ++again) {
            arrange(nodes, links);
            CHECK(!overlaps(nodes));
            for (const ArrangeLink& l : links)
                CHECK(loops || nodes[static_cast<std::size_t>(l.from)].x < nodes[static_cast<std::size_t>(l.to)].x);
            const auto leftmost = std::min_element(nodes.begin(), nodes.end(), [](const auto& a, const auto& b) { return a.x < b.x; });
            const auto highest = std::min_element(nodes.begin(), nodes.end(), [](const auto& a, const auto& b) { return a.y < b.y; });
            CHECK(leftmost->x == left && std::abs(highest->y - top) < 0.5f);
        }
    }
    // Sơ đồ lớn vẫn nhanh.
    std::vector<ArrangeNode> many(2000, {0, 0, 200, 100});
    std::vector<ArrangeLink> chainLinks;
    for (int i = 0; i + 40 < 2000; ++i)
        chainLinks.push_back({i, i + 40, 40, 40});
    const auto start = std::chrono::steady_clock::now();
    arrange(many, chainLinks);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    if (seconds > 0.5)
        std::printf("arrange 2000 nodes: %.2f s\n", seconds);
}

void testPurpose()
{
    Bench bench;
    Graph& graph = bench.graph;
    const NodeId random = bench.add("Random Bytes");
    const NodeId aes = bench.add("AES Encrypt");
    const NodeId hash = bench.add("Hash");
    const NodeId hmac = bench.add("HMAC");
    const auto portOf = [&](NodeId id, const std::string& name) {
        const auto& inputs = graph.find(id)->inputs();
        return static_cast<int>(std::find_if(inputs.begin(), inputs.end(), [&](const InputPort& i) { return i.name == name; }) - inputs.begin());
    };
    const int key = portOf(aes, "key");
    CHECK(purposeOf(graph, random).empty());
    CHECK(graph.connect(random, 0, aes, key) && purposeOf(graph, random) == "key");
    CHECK(graph.connect(random, 0, hmac, portOf(hmac, "key")) && purposeOf(graph, random) == "key");
    CHECK(graph.connect(random, 0, aes, portOf(aes, "iv")) && purposeOf(graph, random).empty());
    graph.disconnect(aes, portOf(aes, "iv"));
    CHECK(graph.connect(random, 0, hash, 0) && purposeOf(graph, random).empty());
    graph.disconnect(hash, 0);
    CHECK(purposeOf(graph, aes).empty());

    // Port có tên chung chung thì không nói lên điều gì; người dùng đặt tên thì có.
    const NodeId text = bench.add("Text");
    const NodeId concat = bench.add("Concat");
    CHECK(graph.connect(text, 0, concat, 0) && purposeOf(graph, text).empty());
    graph.find(concat)->setInputLabel(0, "header");
    CHECK(purposeOf(graph, text) == "header");
    // Text nhận dữ liệu từ dây thì không còn là nguồn.
    CHECK(graph.connect(random, 0, text, 0) && purposeOf(graph, text).empty());
    graph.disconnect(text, 0);

    // Qua ranh giới nhóm: tên port bên trong, hoặc tên người dùng đặt cho port của nhóm.
    graph.disconnect(hmac, portOf(hmac, "key"));
    const NodeId group = makeGroup(graph, bench.placed, {aes}, builtinNodes()).id;
    CHECK(group != 0);
    evaluate(graph);
    CHECK(purposeOf(graph, random) == "key");
    const auto link = std::find_if(graph.links().begin(), graph.links().end(), [&](const Link& l) { return l.from == random; });
    CHECK(link != graph.links().end());
    graph.find(link->to)->setInputLabel(link->toPort, "session key");
    CHECK(purposeOf(graph, random) == "session key");
}

void testNodeShape()
{
    Bench bench;
    const NodeId id = bench.add("Text");
    bench.record();
    bench.placed[0].shape = {350, true, true};
    bench.record();
    bench.undo();
    CHECK(bench.placed[0].shape == NodeShape{});
    bench.redo();
    CHECK((bench.placed[0].shape == NodeShape{350, true, true}));

    Project project;
    project.nodes.push_back({project.graph.add(builtinNodes()[static_cast<std::size_t>(bench.placed[0].type)].make()), bench.placed[0].type, 1, 2, 0, {350, true, true}});
    const std::string text = exportProject(project, builtinNodes());
    CHECK((importProject(text, builtinNodes()).nodes[0].shape == NodeShape{350, true, true}));
    nlohmann::json json = nlohmann::json::parse(text);
    json["nodes"][0]["width"] = 99999;
    CHECK(importProject(json.dump(), builtinNodes()).nodes[0].shape.width == maxNodeWidth);
    json["nodes"][0].erase("width");
    json["nodes"][0].erase("collapsed");
    json["nodes"][0].erase("flipped");
    CHECK(importProject(json.dump(), builtinNodes()).nodes[0].shape == NodeShape{});
    CHECK(bench.graph.find(id) != nullptr);
}

// Ghi chú: chữ, màu, kích thước đi qua undo, chép, gom nhóm, lưu và nạp.
void testNote()
{
    Bench bench;
    const NodeId note = bench.add("Note");
    bench.add("Hex");
    bench.record();
    Node& node = *bench.graph.find(note);
    CHECK(node.error().empty() && node.inputs().empty() && node.outputs().empty());
    node.setName("Bước 1: tạo khóa\nxem RFC 5869");
    node.setChoice(0, 3);
    node.setNumber(0, 500);
    bench.record();
    const auto same = [](const Node& n) {
        return n.name() == "Bước 1: tạo khóa\nxem RFC 5869" && n.choices()[0].value() == "Red" && n.numbers()[0].value == 500
               && n.numbers()[1].value == 140;
    };
    CHECK(same(*bench.graph.find(note)));
    bench.undo();
    CHECK(bench.graph.find(note)->name().empty() && bench.graph.find(note)->numbers()[0].value == 280);
    bench.redo();
    CHECK(same(*bench.graph.find(note)));

    const GroupResult group = makeGroup(bench.graph, bench.placed, {note}, builtinNodes());
    CHECK(group.id != 0 && bench.graph.links().empty());
    Project project;
    project.graph = std::move(bench.graph);
    project.nodes = bench.placed;
    Project loaded = importProject(exportProject(project, builtinNodes()), builtinNodes());
    int found = 0;
    for (const auto& [id, n] : loaded.graph.nodes())
        found += n->title() == "Note" && same(*n) ? 1 : 0;
    CHECK(found == 1);
    Project copy;
    copyNodes(project.graph, project.nodes, {group.id}, true, copy.graph, copy.nodes, 0, 0.0f, builtinNodes());
    CHECK(std::any_of(copy.graph.nodes().begin(), copy.graph.nodes().end(), [&](const auto& n) {
        return n.second->title() == "Note" && same(*n.second);
    }));
}

// Giải nén deflate chỉ gồm khối dùng bảng Huffman cố định, đủ để đọc lại ảnh của encodePng().
Bytes inflateFixed(const Bytes& data, std::size_t at)
{
    std::size_t bit = at * 8;
    const auto take = [&](int count) {
        int value = 0;
        for (int i = 0; i < count; ++i, ++bit)
            value |= ((data.at(bit / 8) >> (bit % 8)) & 1) << i;
        return value;
    };
    CHECK(take(3) == 3);
    Bytes out;
    for (;;) {
        int code = 0;
        int symbol = -1;
        for (int length = 1; symbol < 0 && length <= 9; ++length) {
            code = code << 1 | take(1);
            if (length == 7 && code < 24)
                symbol = 256 + code;
            else if (length == 8 && code >= 0x30 && code < 0xC0)
                symbol = code - 0x30;
            else if (length == 8 && code >= 0xC0 && code < 0xC8)
                symbol = 280 + code - 0xC0;
            else if (length == 9)
                symbol = 144 + code - 0x190;
        }
        if (symbol == 256)
            return out;
        if (symbol < 256) {
            out.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        // Độ dài và khoảng cách theo công thức của RFC 1951 thay vì bảng.
        const int l = symbol - 257;
        const int lengthExtra = l < 8 || l == 28 ? 0 : l / 4 - 1;
        const int length = l == 28 ? 258 : l < 8 ? l + 3 : ((4 + l % 4) << lengthExtra) + 3 + take(lengthExtra);
        int d = 0;
        for (int i = 0; i < 5; ++i)
            d = d << 1 | take(1);
        const int distanceExtra = d < 4 ? 0 : d / 2 - 1;
        const int distance = d < 4 ? d + 1 : ((2 + d % 2) << distanceExtra) + 1 + take(distanceExtra);
        for (int i = 0; i < length; ++i)
            out.push_back(out.at(out.size() - static_cast<std::size_t>(distance)));
    }
}

void testPng()
{
    std::mt19937 random(5);
    for (const auto& [width, height, colors] : {std::array{1, 1, 256}, {7, 3, 256}, {300, 200, 2}, {500, 90, 1}, {64, 64, 256}, {200, 300, 5}}) {
        Bytes rgb(static_cast<std::size_t>(width * height * 3));
        for (std::uint8_t& byte : rgb)
            byte = static_cast<std::uint8_t>(random() % static_cast<unsigned>(colors));
        const Bytes png = encodePng(rgb, width, height);
        CHECK(Bytes(png.begin(), png.begin() + 8) == Bytes({0x89, 'P', 'N', 'G', 13, 10, 26, 10}));
        CHECK(png[18] == width / 256 && png[19] == width % 256 && png[22] == height / 256 && png[23] == height % 256);
        const Bytes raw = inflateFixed(png, 8 + 25 + 8 + 2);
        const std::size_t row = static_cast<std::size_t>(width) * 3;
        CHECK(raw.size() == (row + 1) * static_cast<std::size_t>(height));
        Bytes shown(rgb.size());
        for (std::size_t i = 0; i < rgb.size(); ++i)
            shown[i] = static_cast<std::uint8_t>(raw[i + i / row + 1] + (i < row ? 0 : shown[i - row]));
        CHECK(shown == rgb);
        CHECK(colors > 5 || png.size() < rgb.size());
    }
}

void testWireBounds()
{
    std::mt19937 random(3);
    const auto pick = [&](float most) { return static_cast<float>(random() % 1000) / 1000.0f * most; };
    for (int i = 0; i < 4000; ++i) {
        const float fromY = pick(600);
        const float toY = pick(600);
        const WireEnds ends{{pick(900), fromY},     {pick(900), toY}, fromY - pick(80), fromY + pick(200), toY - pick(80),
                            toY + pick(200), static_cast<float>(random() % 12) * 0.5f, i % 2 == 1, i % 4 > 1};
        const float scale = 0.2f + pick(2);
        const auto [min, max] = wireBounds(ends, scale);
        for (const WireStyle style : {WireStyle::Curved, WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped})
            for (const WirePoint p : wirePath(style, ends, scale))
                CHECK(p.x >= min.x - 0.01f && p.x <= max.x + 0.01f && p.y >= min.y - 0.01f && p.y <= max.y + 0.01f);
    }
}

void testWirePath()
{
    const auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    // Node rộng 200, cao 100; port cách mép trên 40. Node gửi ở (0, 0), node nhận ở (x, y).
    const auto between = [](float x, float y, float lane = 0) {
        return WireEnds{{200, 40}, {x, y + 40}, 0, 100, y, y + 100, lane};
    };
    const WirePoint targets[] = {{400, 0}, {400, 300}, {400, -300}, {215, 200}, {200, 300}, {-300, 300}, {-300, -300}, {-300, 0}, {0, 0}};
    for (const WireStyle style : {WireStyle::Curved, WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped}) {
        for (const WirePoint target : targets) {
            for (const float lane : {0.0f, 1.5f, 40.0f}) {
                const WireEnds ends = between(target.x, target.y, lane);
                const auto path = wirePath(style, ends, 1.0f);
                CHECK(near(path.front().x, ends.from.x) && near(path.front().y, ends.from.y));
                CHECK(near(path.back().x, ends.to.x) && near(path.back().y, ends.to.y));
                for (const WirePoint p : path)
                    CHECK(std::isfinite(p.x) && std::isfinite(p.y));
                const WirePoint start = wirePointAt(path, 0);
                const WirePoint end = wirePointAt(path, 1);
                CHECK(near(start.x, ends.from.x) && near(end.x, ends.to.x) && near(end.y, ends.to.y));
                if (style != WireStyle::Angled && style != WireStyle::Stepped)
                    continue;
                // Rời port output và vào port input theo chiều ngang, từ trái sang phải.
                CHECK(path[1].x > path[0].x && near(path[1].y, path[0].y));
                const WirePoint last = path[path.size() - 2];
                CHECK(last.x < path.back().x && near(last.y, path.back().y));
            }
        }
    }

    // Đi ngược: đoạn ngang nằm trong khoảng trống giữa hai node, hoặc bên dưới cả hai.
    const auto middle = [&](float y) { return wirePointAt(wirePath(WireStyle::Stepped, between(-300, y), 1.0f), 0.5f).y; };
    CHECK(middle(300) > 100 && middle(300) < 300);
    CHECK(middle(-300) > -200 && middle(-300) < 0);
    CHECK(middle(0) > 100 && middle(50) > 150);

    // Dây khác làn rẽ ở chỗ khác nhau.
    const auto turn = [&](float y, float lane) { return wirePointAt(wirePath(WireStyle::Stepped, between(400, y, lane), 1.0f), 0.5f).x; };
    CHECK(near(turn(300, 0), 300) && turn(300, 1) < turn(300, 0) && turn(-300, 1) > turn(-300, 0));

    // Port bị lật: dây ra và vào đúng phía. Cùng lật cả hai thì là hình đối xứng.
    for (const WireStyle style : {WireStyle::Curved, WireStyle::Straight, WireStyle::Angled, WireStyle::Stepped}) {
        for (const WirePoint target : targets) {
            for (const auto& [fromFlipped, toFlipped] : {std::pair(true, true), std::pair(true, false), std::pair(false, true)}) {
                const WireEnds plain = between(target.x, target.y, 1.5f);
                WireEnds ends = plain;
                ends.fromFlipped = fromFlipped;
                ends.toFlipped = toFlipped;
                const auto path = wirePath(style, ends, 1.0f);
                CHECK(near(path.front().x, ends.from.x) && near(path.back().x, ends.to.x) && near(path.back().y, ends.to.y));
                if (style != WireStyle::Straight) {
                    CHECK((path[1].x < path[0].x) == fromFlipped);
                    CHECK((path[path.size() - 2].x > path.back().x) == toFlipped);
                }
                if (fromFlipped && toFlipped) {
                    WireEnds mirror = plain;
                    mirror.from.x = -plain.from.x;
                    mirror.to.x = -plain.to.x;
                    const auto other = wirePath(style, mirror, 1.0f);
                    CHECK(other.size() == path.size() && near(other[other.size() / 2].x, -path[path.size() / 2].x));
                }
            }
        }
    }
    // Chỉ node nhận lật: dây không đi xuyên qua node nào. Node nhận ở (x, y), port ở mép phải của nó.
    for (const WirePoint target : {WirePoint{400, 0}, WirePoint{400, 300}, WirePoint{400, -60}, WirePoint{-400, 20}, WirePoint{-400, 300}}) {
        WireEnds ends = between(target.x + 200, target.y);
        ends.toFlipped = true;
        for (const WirePoint p : wirePath(WireStyle::Stepped, ends, 1.0f)) {
            CHECK(!(p.x > 1 && p.x < 199 && p.y > 1 && p.y < 99));
            CHECK(!(p.x > target.x + 1 && p.x < target.x + 199 && p.y > target.y + 1 && p.y < target.y + 99));
        }
    }

    // Chấm chạy đều: nửa thời gian là nửa chiều dài. Dây dài bằng 0 cũng không lỗi.
    const std::vector<WirePoint> bent = {{0, 0}, {30, 0}, {30, 10}};
    CHECK(near(wireLength(bent), 40) && near(wirePointAt(bent, 0.5f).x, 20) && near(wirePointAt(bent, 0.875f).y, 5));
    const WireEnds none{{5, 5}, {5, 5}, 5, 5, 5, 5};
    CHECK(near(wirePointAt(wirePath(WireStyle::Straight, none, 1.0f), 0.5f).x, 5));
}

}  // namespace

void canvasTests()
{
    testPng();
    testWireGap();
    testArrange();
    testPurpose();
    testNodeShape();
    testNote();
    testWireBounds();
    testWirePath();
}
