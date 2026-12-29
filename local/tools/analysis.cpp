// Đo thời gian các công cụ phân tích ở cỡ bài thường gặp, so với mục tiêu ghi trong SPEC (Bước 157).
// bash local/tools/run.sh analysis
#include "../../tests/design_tests.cpp"

#include <chrono>

namespace {

// Các lớp của AES lặp N vòng: S-box, ShiftRows, MixColumns (node Matrix), cộng khóa.
struct AesLayers {
    Bench bench;
    Graph& graph = bench.graph;
    NodeId group = 0;
    int plaintext = 0;

    explicit AesLayers(int rounds)
    {
        const NodeId start = bench.add("State"), key = bench.add("State"), box = bench.add("S-box"), rows = bench.add("Permutation"),
                     mix = bench.add("Matrix"), add = bench.add("XOR"), view = bench.add("Hex");
        for (const NodeId id : {start, key})
            graph.find(id)->setChoice(3, 1);
        graph.find(key)->setLocal(0, unhex("000102030405060708090a0b0c0d0e0f"));
        CHECK(graph.connect(start, 0, box, 0) && graph.connect(box, 0, rows, 0) && graph.connect(rows, 0, mix, 0) && graph.connect(mix, 0, add, 0)
              && graph.connect(key, 0, add, 1) && graph.connect(add, 0, view, 0));
        evaluate(graph);
        group = makeGroup(graph, bench.placed, {box, rows, mix, add}, builtinNodes()).id;
        const NodeId in = endOf(graph, bench.placed, group, GroupRole::Inputs);
        const Link first = *graph.linkTo(box, 0);
        plaintext = first.fromPort;
        const NodeId previous = addInside(bench, group, "Previous Round");
        graph.find(previous)->setChoice(0, 3);
        graph.disconnect(box, 0);
        CHECK(graph.connect(in, first.fromPort, previous, 0) && graph.connect(previous, 0, box, 0) && graph.connect(add, 0, previous, 1));
        Node& out = *graph.find(endOf(graph, bench.placed, group, GroupRole::Outputs));
        out.setChoice(0, 1);
        out.setNumber(Rounds, rounds);
    }
};

int slow = 0;

// Chạy node tới khi xong, in thời gian và so với mục tiêu (giây).
void measure(const char* what, Bench& bench, const Node& node, double target)
{
    const auto start = std::chrono::steady_clock::now();
    finishRepeats(bench.graph, bench.placed);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const bool ok = node.error().empty() && seconds <= target;
    slow += ok ? 0 : 1;
    std::printf("%-58s %6.2f s  target %5.1f s  %s\n", what, seconds, target, ok ? "ok" : node.error().empty() ? "TOO SLOW" : node.error().c_str());
}

}  // namespace

int main()
{
    std::printf("%d threads\n", static_cast<int>(std::thread::hardware_concurrency()));
    {
        HeysGroup heys(3);
        Node& node = *heys.graph.find(heys.bench.add("Differential Test"));
        node.setNumber(DifferentialTestNode::Group, heys.group);
        node.setNumber(DifferentialTestNode::Input, heys.plaintext);
        node.setLocal(DifferentialTestNode::Difference, unhex("0b00"));
        node.setLocal(DifferentialTestNode::Expected, unhex("0606"));
        measure("Differential Test, Heys 3 rounds, 10000 pairs", heys.bench, node, 1);
    }
    {
        HeysGroup heys(3);
        Node& node = *heys.graph.find(heys.bench.add("Linear Test"));
        node.setNumber(LinearTestNode::Group, heys.group);
        node.setNumber(LinearTestNode::Input, heys.plaintext);
        node.setLocal(LinearTestNode::InputMask, unhex("0b00"));
        node.setLocal(LinearTestNode::OutputMask, unhex("0505"));
        node.setNumber(LinearTestNode::Keys, 10);
        measure("Linear Test, Heys 3 rounds, 10000 samples x 10 keys", heys.bench, node, 4);
    }
    {
        HeysAttack setup;
        Node& node = *setup.graph.find(setup.attack);
        node.setLocal(LastRoundAttackNode::KeyBits, unhex("0f0f"));
        node.setLocal(LastRoundAttackNode::Difference, unhex("0b00"));
        node.setLocal(LastRoundAttackNode::Expected, unhex("0606"));
        node.setNumber(LastRoundAttackNode::Pairs, 5000);
        measure("Last Round Attack, Heys, differential, 5000 pairs", setup.bench, node, 40);
        node.setChoice(0, LastRoundAttackNode::Linear);
        node.setLocal(LastRoundAttackNode::InputMask, unhex("0b00"));
        node.setLocal(LastRoundAttackNode::OutputMask, unhex("0505"));
        node.setNumber(LastRoundAttackNode::Pairs, 10000);
        measure("Last Round Attack, Heys, linear, 10000 plaintexts", setup.bench, node, 40);
    }
    {
        AesLayers aes(3);
        Node& node = *aes.graph.find(aes.bench.add("Diffusion Test"));
        node.setNumber(DiffusionTestNode::Group, aes.group);
        node.setNumber(DiffusionTestNode::Input, aes.plaintext);
        measure("Diffusion Test, AES layers 3 rounds, 100 samples", aes.bench, node, 1);
    }
    {
        AesLayers aes(4);
        Node& node = *aes.graph.find(aes.bench.add("Integral Test"));
        node.setNumber(IntegralTestNode::Group, aes.group);
        node.setNumber(IntegralTestNode::Input, aes.plaintext);
        node.setLocal(IntegralTestNode::Active, toBytes("0 5"));
        measure("Integral Test, AES layers 4 rounds, 2 active bytes", aes.bench, node, 5);
    }
    {
        AesLayers aes(4);
        Node& node = *aes.graph.find(aes.bench.add("Active S-boxes"));
        node.setNumber(ActiveSboxesNode::Group, aes.group);
        measure("Active S-boxes, AES layers 4 rounds", aes.bench, node, 1);
    }
    {
        PresentGroup present(9);
        Node& node = *present.graph.find(present.bench.add("Active S-boxes"));
        node.setNumber(ActiveSboxesNode::Group, present.group);
        node.setChoice(ActiveSboxesNode::Count, ActiveSboxesNode::Bits);
        measure("Active S-boxes by bits, PRESENT 9 rounds", present.bench, node, 10);
    }
    {
        GiftGroup gift(9);
        Node& node = *gift.graph.find(gift.bench.add("Active S-boxes"));
        node.setNumber(ActiveSboxesNode::Group, gift.group);
        node.setChoice(ActiveSboxesNode::Count, ActiveSboxesNode::Bits);
        measure("Active S-boxes by bits, GIFT-64 9 rounds", gift.bench, node, 10);
    }
    std::printf(slow == 0 && failures == 0 ? "all within target\n" : "%d slow, %d failed checks\n", slow, failures);
    return slow == 0 && failures == 0 ? 0 : 1;
}
