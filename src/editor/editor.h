#pragma once

#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "core/der.h"
#include "core/crib.h"
#include "core/find_data.h"
#include "core/function.h"
#include "core/align.h"
#include "core/graph.h"
#include "core/group_end.h"
#include "core/inspect.h"
#include "core/node_search.h"
#include "core/registry.h"
#include "core/statistics.h"
#include "editor/hex_edit.h"
#include "editor/picture.h"
#include "editor/theme.h"
#include "editor/wire.h"
#include "imgui.h"
#include "project/drafts.h"
#include "project/history.h"
#include "project/library.h"
#include "project/project.h"
#include "project/repeat.h"
#include "project/settings.h"
#include "project/test_runner.h"

namespace pfd {
class open_file;
class save_file;
}  // namespace pfd

struct NodeLayout;

// Những gì cần để vẽ một node. Với khung nhóm, port bên trái và bên phải thuộc về hai node chuyển tiếp của nó.
struct NodeView {
    NodeId id;
    NodeId inputId;
    NodeId outputId;
    const Node& node;
    const Node& in;   // node giữ các input
    const Node& out;  // node giữ các output
    std::string message;
    bool failed;
    bool inactive;
    NodeShape shape{};
    std::string title{};
    std::string purpose{};  // chữ mờ sau tiêu đề, xem purposeOf()
    std::string kind{};     // dòng nhỏ dưới tiêu đề khi title là tên người dùng đặt
    std::string action{};  // chữ trên nút hành động, rỗng = không có nút
    bool canAct = false;
};

// Toàn bộ giao diện: panel thư viện (trái), canvas (giữa), panel thuộc tính (phải), footbar (dưới).
class GroupTestNode;
struct Diffusion;
class TableNode;

class Editor {
public:
    Editor(const std::vector<NodeType>& types, std::filesystem::path settingsFile);
    ~Editor();

    // Gọi một lần mỗi frame, giữa ImGui::NewFrame() và ImGui::Render().
    void frame(float scale);
    // Cỡ giao diện người dùng chọn, nhân với cỡ của màn hình trước khi gọi frame().
    float interfaceSize() const { return static_cast<float>(settings_.size) / 100.0f; }

    // Gọi lúc đóng app: cỡ cửa sổ khi không phóng to, pixel ở cỡ 100%. Bằng 0 = không biết, giữ cỡ cũ.
    void rememberWindow(float width, float height, bool maximized);

    // Người dùng muốn đóng cửa sổ. closed() thành true khi không còn gì để hỏi.
    void requestClose() { command_ = ProjectCommand::Quit; }
    // Các file vừa được thả vào cửa sổ, xử lý ở frame sau khi đã biết vị trí chuột.
    void dropFiles(std::vector<std::string> paths) { droppedFiles_ = std::move(paths); }
    bool closed() const { return closed_; }
    // Ảnh cần vẽ sau frame này, nullptr = không có. Vẽ xong thì đưa cho savePicture() để người dùng chọn chỗ lưu.
    std::unique_ptr<Picture> takePicture() { return std::move(picture_); }
    void savePicture(const Bytes& rgb, int width, int height);
    // Sau frame này, nếu không có phím hay chuột thì bao nhiêu giây nữa mới cần vẽ lại. 0 = vẽ tiếp ngay.
    double waitTime() const;
    std::string windowTitle() const;

private:
    // Editor giữ vị trí; thứ tự trong vector là thứ tự vẽ (cuối = trên cùng).
    struct Placed {
        NodeId id;
        int type;    // chỉ số trong types_
        ImVec2 pos;  // tọa độ world
        NodeId group = 0;  // nhóm chứa node, 0 = ngoài cùng
        NodeShape shape{};
    };

    struct ViewPlace {
        ImVec2 pan;
        float zoom;
    };

    // Ô hex đang được nhập.
    struct HexFocus {
        NodeId node = 0;
        int input = 0;
        HexCursor cursor;
        bool follow = false;  // cuộn panel tới con trỏ
        int columns = 8;      // số ô mỗi hàng của lưới đang nhập, cho phím lên và xuống
        bool selecting = false;  // đang kéo chuột để chọn
        NodeId left = 0;         // node vừa rời vì click, để Shift+click chọn tiếp được
    };

    struct WireDrag {
        NodeId node;
        int port;
        bool fromInput;
        bool pulled = false;  // rút từ input đã nối; thả ra chỗ trống là ngắt dây
    };

    struct PortRef {
        NodeId node;
        int port;
    };

    // Port đang nằm dưới chuột; chú thích hiện trễ một chút để không vướng khi nối dây.
    struct PortHover {
        NodeId node;  // node hoặc khung nhóm trên canvas
        bool input;
        int port;
        double since;
    };

    // Hiệu ứng dữ liệu chạy của một dây: bắt đầu lại khi nguồn hoặc giá trị đổi.
    struct Flow {
        NodeId from;
        int fromPort;
        unsigned revision;
        double start;
    };

    // Câu hỏi trước khi làm một việc không hoàn tác được.
    struct Question {
        std::string text;
        const char* button;
        std::function<void()> action;
        const char* no = "Cancel";
        const char* title = "Group library";  // phải khác tên mọi panel
    };

    // Đang xem gì trong cửa sổ lớn.
    enum class ViewerKind {
        Rounds,  // bảng kết quả từng vòng của nhóm
        Bytes,   // dữ liệu của một port
        Diff,    // hai input đầu của node, cạnh nhau
        Compare,  // từng cặp trong các output đang chọn
        Crib,    // hai text đang đoán của node Crib Drag
        Changes,  // giá trị đã nhớ của một output và giá trị bây giờ, cạnh nhau
        Tests,    // bảng test vector của nhóm
        Diffusion,  // bit nào đổi theo bit nào, của node Diffusion Test
        Sbox,       // DDT và LAT của node S-box
    };
    struct Viewer {
        ViewerKind kind;
        NodeId node;
        bool input = false;
        int port = 0;
    };

    // Các trang khi xem dữ liệu của một port.
    enum class BytesPage {
        Bytes,
        Statistics,
        Blocks,
        Picture,
        Columns,
        Text,
        Structure,
    };

    // Trạng thái khi xem dữ liệu của một port. Vùng chọn gồm cả hai đầu.
    struct BytesShown {
        std::size_t anchor = 0;
        std::size_t caret = 0;
        bool follow = false;  // cuộn tới vùng chọn
        ImS64 top = 0;        // hàng đầu tiên đang thấy
        ImS64 visible = 1;    // số hàng thấy được ở frame trước
        Alignment lines;        // khi xem hai dữ liệu cạnh nhau
        bool lineUp = true;     // chừa chỗ cho byte bị chèn hoặc mất
        bool linedUp = false;   // lines đang chừa chỗ, thay vì so theo vị trí
        std::size_t at = 0;     // đoạn khác nhau đang xem
        std::string bits;       // số bit khác nhau, khi hai dữ liệu dài bằng nhau
        std::array<double, 256> sharesA{};  // tỉ lệ từng giá trị byte của hai dữ liệu đang so
        std::array<double, 256> sharesB{};
        int searchKind = 0;   // 0 = text, 1 = hex
        std::string search;
        std::string go;
        std::vector<std::size_t> matches;
        std::size_t matchSize = 0;
        std::size_t match = 0;
        std::optional<BytesPage> page;                 // trang cần chuyển tới
        std::future<Statistics> studying;              // đang tính ở nền
        std::optional<Statistics> statistics;
        const std::uint8_t* studied = nullptr;         // dữ liệu của statistics
        std::future<BlockMap> mapping;
        std::optional<BlockMap> blocks;
        std::pair<const std::uint8_t*, int> mapped;  // dữ liệu và độ dài khối của blocks
        int blockSize = 16;
        int blocksPerRow = 0;       // 0 = vừa bề rộng cửa sổ
        int pictureWidth = 256;     // số byte mỗi hàng của trang Picture
        int pictureDot = 4;         // số pixel của mỗi byte
        int pictureByKind = 0;      // tô màu theo giá trị hay theo loại byte
        std::vector<TextRow> rows;  // các hàng của trang Text
        std::pair<const std::uint8_t*, std::size_t> wrapped;  // dữ liệu và số ký tự mỗi hàng của rows
        int columnWidth = 16;       // độ dài bản ghi của trang Columns
        std::vector<ColumnStats> columns;
        std::pair<const std::uint8_t*, int> columned;  // dữ liệu và độ dài bản ghi của columns
        DerTree tree;               // các phần tử của trang Structure
        bool treeInPem = false;     // vị trí trong tree tính theo dữ liệu đã giải PEM
        std::pair<const std::uint8_t*, std::size_t> structured;  // dữ liệu của tree
        std::uint32_t lit = 0;      // nhóm khối đang được làm nổi
        std::vector<std::pair<const std::uint8_t*, std::size_t>> seen;  // dữ liệu đã tìm hoặc so, chỉ để biết đã đổi chưa
    };

    // Các output đang được so từng cặp.
    struct ComparedShown {
        std::vector<PortRef> ports;
        std::vector<SharedBytes> data;  // dữ liệu của bits
        std::vector<double> bits;  // bảng vuông, tỉ lệ bit khác nhau; -1 = độ dài khác nhau
    };

    // Trạng thái khi đoán hai text. Vị trí con trỏ nằm trong BytesShown::caret.
    struct CribShown {
        Bytes data;           // dữ liệu và từ đoán của hits
        std::string guess;
        CribHits hits;
        std::optional<std::size_t> at{};  // chỗ khớp đang thử
        bool second = false;  // con trỏ ở text 2
        std::size_t columns = 1;
    };

    // Bảng kết quả từng vòng: rows là các hàng còn lại sau khi lọc và sắp xếp.
    struct RoundsShown {
        std::shared_ptr<const RepeatResult> result;
        std::vector<int> rows;
        bool sorted = false;  // rows đúng với bộ lọc và cách sắp xếp hiện tại
        std::string filter;
        bool hideFailed = false;
        int charted = 0;      // cột đang vẽ
        std::optional<RoundSeries> series;  // tính lại khi bộ lọc hoặc cột đổi
    };

    // Bảng test đang sửa. Ô được đánh địa chỉ bằng: hàng, là input, vị trí port.
    struct TestsShown {
        Bytes from;  // rows được đọc từ đây
        std::vector<TestVector> rows;
        std::map<std::tuple<int, bool, int>, std::string> drafts;  // chữ đang gõ hoặc chưa đọc được
        std::optional<std::tuple<int, bool, int>> typing;
        int chosen = 0;
        std::string message;  // kết quả của lần nhập CSV
        bool failed = false;
    };

    struct PaletteItem {
        std::string name;
        std::string detail;
        int type;  // loại node để vẽ biểu tượng, -1 = lệnh
        std::function<void()> run;
        bool adds = false;  // thêm một node loại `type`
    };
    struct Palette {
        bool open = false;  // mở ở frame này
        std::string query;
        std::vector<PaletteItem> items;
        std::vector<int> shown;
        int chosen = 0;
    };

    enum class DialogPurpose {
        NodePath,
        OpenProject,
        SaveProject,
        SaveCsv,
        SaveBytes,
        SavePicture,
        SaveReport,
        ImportTests,
    };

    enum class ProjectCommand {
        New,
        Open,
        OpenRecent,
        Save,
        SaveAs,
        Quit,
    };

    void drawLibrary();
    void drawProperties();
    void drawSelectionSummary();
    void drawCommonSettings();
    void drawPanelHeader(NodeId id, Node& node);
    std::string titleOf(NodeId id) const;
    bool renamable(NodeId id) const;
    void startRename(NodeId id);
    void drawRename(const NodeView& view, const NodeLayout& layout);
    void drawInput(NodeId id, Node& node, int input, float height);
    void drawChart(NodeId id, int type, const Node& node, float height);
    void drawChoices(Node& node);
    void drawNumbers(Node& node, int output);
    void drawLibraryCard(int type);
    void drawSavedGroups();
    void drawNodeStatus(NodeId id, Node& node);
    bool section(const char* label, bool& open);
    void drawSettings(Node& node);
    void drawToggles(Node& node);
    void drawPorts(NodeId id, Node& node, int roundsPort);
    void drawGroupActions(NodeId group);
    std::string testStatus(NodeId group) const;
    bool testsFail(NodeId group) const;
    void addCurrentTest(NodeId group);
    void drawTests(NodeId group);
    void drawPresets(TableNode& node, bool linked);
    void drawFacts(NodeId id, const TableNode& node);
    void drawGroupTest(NodeId id, GroupTestNode& node);
    void drawGroupCombo(NodeId id, GroupTestNode& node, int i, const char* label);
    void drawTestedPort(GroupTestNode& node, int i, int groupNumber, bool input, const char* label);
    void importTests(NodeId group, const std::string& path);
    bool drawTestCell(int row, const TestPort& port, bool input, std::map<int, Bytes>& values);
    void drawTestTable();
    void drawDiffusion();
    void drawDiffusionMap(const Diffusion& diffusion, const std::vector<std::uint16_t>& changed);
    void drawSboxTables();
    void drawSboxTable(const std::vector<int>& table, bool linear);
    void drawTestDetails(const TestVector& test, const std::vector<TestPort>& outputs, const TestOutcome* outcome);
    void drawRepeat(NodeId id, const RepeatPlan& plan, const Node& in, Node& out);
    std::string actionTarget(NodeId id) const;
    void drawGroupPorts(Node& end);
    void drawHexGrid(NodeId id, bool input, int port, const Bytes& data, bool editable, float height);
    void drawStateGrid(NodeId id, int output, const Bytes& value, bool editable, float height);
    void drawCanvas();
    void handleCanvasClick(ImVec2 origin);
    void handleContextClick(ImVec2 origin);
    void drawContextMenu();
    void drawAddMenu();
    void drawWireMenu();
    void drawPortMenu();
    void toggleWatch(const PortRef& port);
    bool comparable(const PortRef& a, const PortRef& b) const;
    void comparePorts(const PortRef& a, const PortRef& b);
    void insertInto(NodeId id, const Link& link);
    bool addMenuItem(int type, const char* shortcut);
    void addFromMenu(int type);
    void offerTypes(NodeId id);
    void drawFooter();
    void drawProjectMenu(ImVec2 corner);
    void drawSettings();
    void drawSlowNodes(ImVec2 corner);
    void drawHistory(ImVec2 corner);
    void goToStep(std::size_t step);
    void restoreStep(std::size_t step);
    void showShortcuts();
    void openPalette();
    void drawWelcome(ImVec2 canvasMin, ImVec2 size);
    void drawPalette();
    void drawFindData();
    std::vector<int> matchingItems() const;
    std::string addQuery() const;
    void goTo(NodeId id);
    std::vector<NodeId> failingNodes() const;
    void goToNextError();
    void openViewer(Viewer viewer, BytesPage page = BytesPage::Bytes);
    void drawViewer();
    std::string viewerTitle() const;
    void drawRounds();
    void drawRoundTable(GroupEndNode& end, bool failures);
    void drawRoundChart(GroupEndNode& end, bool failures);
    void showRound(GroupEndNode& end, std::int64_t round);
    void drawByteViewer();
    void drawBytesPage(const Bytes& data);
    void drawStatisticsPage(const Bytes& data);
    void drawBlocksPage(const Bytes& data);
    void drawPicturePage(const Bytes& data);
    void drawColumnsPage(const Bytes& data);
    void drawStructurePage(const Bytes& data);
    void drawTextPage(const Bytes& data);
    SharedBytes keepViewed(const Bytes& data) const;
    void drawDiffViewer();
    void drawSharesPage(const char* nameA, const char* nameB);
    std::vector<PortRef> comparable() const;
    void openCompare();
    void drawCompare();
    void drawCribViewer();
    void drawCribGuess(Node& node, const Bytes& data);
    void drawCribTexts(const Bytes& data, const CribNotes& notes, float height);
    void typeCrib(Node& node, const Bytes& data, CribNotes& notes);
    void moveByteCaret(std::size_t length);
    // other: dữ liệu bên cạnh, xếp theo bytes_.lines; second: data là bên thứ hai. nullptr = không so.
    // Output mà port đang xem lấy dữ liệu từ đó; không có nếu là input chưa nối.
    std::optional<PortRef> viewedOutput() const;
    NodeId addBehind(const PortRef& source, const char* typeName);
    void sliceSelection(std::size_t begin, std::size_t size);
    void patchSelection(std::size_t begin, const Bytes& selected);
    std::vector<Mark>* viewedMarks(bool create);
    void drawMarks(const Bytes& data, std::size_t begin, std::size_t size);
    void unpackMarks(const std::string& layout);
    void drawByteGrid(const char* name, const Bytes& data, const Bytes* other, bool second, ImVec2 size);
    const Bytes& portData(NodeId id, bool input, int port) const;
    const SharedBytes& plainValue(NodeId id, bool input, int port) const;
    void jumpTo(std::size_t begin, std::size_t size);
    void applyTheme();
    void drawProjectPrompt();
    void drawQuestion();
    void drawRestorePrompt();
    void drawNotice(ImVec2 canvasMin, ImVec2 size);
    // Hai đầu dây trên màn hình, theo node và port nhận.
    using LinkEnds = std::map<std::pair<NodeId, int>, WireEnds>;
    LinkEnds linkEnds(const std::map<NodeId, NodeLayout>& layouts) const;
    std::unique_ptr<Picture> makePicture() const;
    void drawLinks(const LinkEnds& ends, const std::optional<Link>& lit);
    std::optional<Link> linkNear(const LinkEnds& ends, ImVec2 point, float radius) const;
    std::optional<std::pair<int, int>> insertPorts(NodeId id, const Link& link) const;
    void drawLinkTooltip(const Link& link);
    void drawPortTooltip(const PortHover& hover);
    void drawValue(ValueType type, const Bytes& data, OutputState state);
    void toggleLibrary();
    void setZoom(float zoom, ImVec2 anchor);
    float worldScale() const { return scale_ * zoom_; }  // số pixel trên một đơn vị world
    void drawMinimap(ImVec2 canvasMin, ImVec2 size, const std::map<NodeId, ImVec2>& sizes);
    std::optional<PortRef> wireTarget(ImVec2 origin) const;
    bool acceptsWire(NodeId node, int port) const;
    void finishWireDrag(ImVec2 origin);
    void offerNodes(ImVec2 origin);
    void offerNodes(const WireDrag& wire, ImVec2 pos);
    void updatePropertiesVisibility(float canvasWidth);
    void drawPanelEdge(const char* name, ImVec2 corner, float height, bool leftSide);

    bool shown(const Placed& p) const { return p.group == view_; }
    const Placed& placedOf(NodeId id) const;
    // purpose tốn thời gian khi có nhiều dây, nên canvas chỉ tính cho những node đang nhìn thấy.
    NodeView viewOf(const Placed& p, bool purpose = true) const;
    std::string groupError(NodeId group) const;
    bool touches(const Link& link, const std::set<NodeId>& boxes) const;
    void showGroup(NodeId group);
    void fitView();
    std::vector<NodeId> groupPath() const;
    void drawGroupPath(ImVec2 canvasMin);
    bool watchable(const NodeView& view, int port) const;
    void drawWatchMenu(NodeId id);
    std::vector<PortRef> watchedNow() const;
    void drawWatched(ImVec2 canvasMin, ImVec2 size);
    bool overGroupPath(ImVec2 canvasMin, ImVec2 mouse) const;
    enum class Align {
        Left,
        Right,
        Top,
        Bottom,
        SpaceAcross,
        SpaceDown,
    };
    void alignSelected(Align how);
    void arrangeNodes();
    void groupSelected();
    void ungroupSelected();
    bool canGroup() const;

    // query: câu tìm đã dùng để chọn loại node, để đặt sẵn lựa chọn mà nó nói tới.
    void addNode(int type, ImVec2 pos, const std::string& query = "");
    void addFiles(const std::vector<std::string>& paths);
    void removeSelected(bool reconnect = false);
    void duplicateSelected();
    void nudgeSelected();
    void walk(ImGuiDir direction);
    bool nudging() const;
    void copySelected();
    void paste();
    void insertNodes(const Project& source, const std::set<NodeId>& ids, ImVec2 move);
    void saveSelectedGroup();
    void insertGroup(const std::filesystem::path& file, ImVec2 pos);
    void selectAll();
    void disconnectSelected();
    int typeOf(NodeId id) const;
    int typeNamed(const std::string& name) const;
    void moveSelected(ImVec2 origin);
    ImVec2 snapped(const Placed& node, ImVec2 pos);
    void startDrag(NodeId id);
    void resizeNote(ImVec2 origin);
    void resizeNode(ImVec2 origin);
    bool allCollapsed() const;
    void collapseSelected();
    std::vector<Node*> bypassable();  // các node đang chọn có thể bỏ qua
    void bypassSelected();
    void selectConnected(bool after);
    void selectSameType();  // thêm mọi node phía trước hoặc phía sau vào lựa chọn
    void keepValue(const PortRef& source);  // tạo node Hex hoặc Text giữ giá trị hiện tại của output
    bool isNote(NodeId id) const { return graph_.nodes().at(id)->body() == BodyKind::Note; }
    void runAction(NodeId id);
    void evaluateAll();
    std::vector<ProjectNode> projectNodes() const;
    void recordHistory();
    void undo();
    void redo();
    void restorePlaced(const std::vector<ProjectNode>& nodes);
    void handleKeys();
    void handleHexKeys(Node& node);
    void handleStateKeys(Node& node);

    // Node Function, xem function_panel.cpp.
    void drawCode(NodeId id, Node& node);
    void drawFunctionPorts(NodeId id, Node& node, bool inputs);
    void drawFunctionValue(NodeId id, Node& node, bool input, const FunctionPort& port);
    void setFunction(Node& node, const FunctionSetup& setup);
    void runCodeNow(Node& node);
    void applyCode();
    void setCode(NodeId id, const std::string& code);
    void editOutside(NodeId id);
    void stopOutside(NodeId id);
    void checkOutside();
    void insertExample(NodeId id, const FunctionSetup& setup);
    void drawPythonSettings();
    std::set<std::string> unknownCode() const;
    void askCode(const std::set<std::string>& asked);
    void allowCode(const std::set<std::string>& keys);
    void drawCross(ImVec2 min, float size) const;
    void clickHex(NodeId id, int input, std::size_t index, bool follow, int columns);
    void openDialog(NodeId id, int input);
    void pollDialog();
    void setPath(const std::string& path);
    bool openProjectDialog(DialogPurpose purpose);
    void finishDialog(const std::string& path);
    std::string projectName() const;
    std::string reportText() const;  // các node đang chọn, hoặc cả project
    void copyReport();
    void saveReport(const std::string& path);  // kèm ảnh sơ đồ ở file bên cạnh
    void askPicture(bool forReport) { wantPicture_ = true; wantReport_ = forReport; }
    void saveExport(DialogPurpose purpose, std::string data);
    bool isModified() const { return !history_.isSaved(graph_, projectNodes()) || marked_ != savedMarks_; }
    void runCommand(ProjectCommand command);
    std::optional<Project> readProject(const std::filesystem::path& path);
    void openFrom(const std::string& path);
    void openSample(int index);
    std::string projectText();
    bool saveTo(const std::filesystem::path& path);
    void rememberProject();
    void updateDraft();
    bool saveDraft();
    void restoreDraft();
    void leaveProject(ProjectCommand command);
    bool needsPrompt() const;
    void savePending();
    void finishPending();
    void cancelPending();
    bool otherWires(const Project& project) const;
    void applyProject(Project project);
    void notify(std::string text, bool failed);
    void storeSettings();

    Theme theme_{};
    const std::vector<NodeType>& types_;
    NodeSearch finder_;
    float scale_ = 1.0f;

    Graph graph_;
    std::vector<Placed> placed_;
    std::vector<NodeId> queue_;  // node trong nhóm chờ chạy hành động, xem runQueued()
    std::set<NodeId> selection_;
    History history_;
    std::optional<std::pair<NodeId, std::string>> draftCode_;  // code đang gõ, node chưa dùng
    std::optional<std::pair<std::tuple<NodeId, bool, int>, std::string>> draftName_;  // tên port đang gõ: node, là input, slot
    // Code đang mở bằng editor ngoài: file, nội dung đã dùng gần nhất, và giờ ghi của file lúc đó.
    struct Outside {
        std::filesystem::path file;
        std::string code;
        std::filesystem::file_time_type time;
    };
    std::map<NodeId, Outside> outside_;
    std::future<std::string> pythonTest_;  // nút Test trong settings
    std::string pythonTested_;
    int codeLine_ = 0;         // đưa con trỏ trong ô code tới dòng này, 0 = không
    bool keepTyping_ = false;  // quay lại ô code sau Ctrl+Enter

    float fixedHeight_ = 0;  // các phần không co giãn của INPUTS và OUTPUTS, đo ở frame trước
    std::tuple<NodeId, int, int> portsShape_{};  // node, số mục co giãn và số hàng khi đo fixedHeight_
    std::pair<NodeId, float> statusHeight_{};
    std::set<std::pair<NodeId, int>> openInputs_;  // input đã nối đang được mở ra xem
    HexFocus hex_;

    NodeId view_ = 0;  // nhóm đang mở, 0 = ngoài cùng
    std::optional<NodeId> openGroup_;  // chuyển sang nhóm này ở đầu frame sau
    std::map<NodeId, ViewPlace> places_;  // chỗ đang xem của những nhóm đã mở
    ImVec2 canvasSize_;
    ImVec2 groupPathSize_;

    ImVec2 pan_;  // độ dời của gốc world so với góc canvas, tọa độ world
    float zoom_ = 1.0f;
    bool panning_ = false;
    std::optional<ImVec4> minimapDrag_;  // vùng world minimap đang thể hiện, giữ cố định trong lúc kéo
    bool contextClick_ = false;          // click phải của frame trước, chờ xử lý
    ImVec2 pointer_;                     // con trỏ chuột, hoặc giữa canvas nếu chuột ở ngoài, tọa độ world
    std::optional<Link> wireUnder_;    // dây dưới con trỏ ở frame trước
    std::optional<Link> menuWire_;     // dây đang mở menu
    std::optional<PortHover> menuPort_;   // port đang mở menu
    // Dữ liệu của các state đang xem, đã bỏ phần ghi hình dạng: giá trị gốc rồi tới dữ liệu. Xem plainValue().
    mutable std::map<std::tuple<NodeId, bool, int>, std::pair<SharedBytes, SharedBytes>> plainStates_;
    std::map<std::pair<NodeId, int>, SharedBytes> remembered_;  // giá trị đã nhớ của output, để xem sau đó nó đổi gì
    std::optional<PortRef> compareWith_;  // output đã chọn để so với một output khác
    NodeId changing_ = 0;              // node sẽ đổi sang loại chọn từ menu
    std::optional<Link> addInto_;      // dây sẽ nhận node sắp thêm từ menu vào giữa
    std::optional<WireDrag> addWire_;  // dây chờ nối vào node sắp thêm từ menu
    std::vector<int> addPorts_;        // với addWire_, addInto_ và changing_: port nối được của từng loại node, -1 = không có
    ImVec2 addPos_;                      // chỗ đặt node chọn từ menu trên nền canvas, tọa độ world

    bool propertiesCollapsed_ = false;  // người dùng đã đóng panel bằng nút
    bool propertiesShown_ = false;
    float libraryPixels_ = 0;           // bề rộng panel trái ở frame này, kể cả khi đang đóng
    int edgeFrom_ = 0;                  // bề rộng panel lúc bắt đầu kéo mép của nó
    bool resizingLibrary_ = false;

    NodeId resizeNode_ = 0;             // đang kéo mép phải của node này
    NodeId dropped_ = 0;                // node vừa được thả xuống, có thể trúng một dây
    std::optional<WireDrag> wireDrag_;
    std::optional<PortHover> portHover_;
    std::vector<MarkedPort> marked_;  // đánh dấu trên dữ liệu; node bị xóa thì chỉ ẩn, vì có thể hoàn tác
    std::vector<MarkedPort> savedMarks_;  // như trong file project
    std::vector<MarkedPort> draftMarks_;  // như trong bản nháp gần nhất
    std::vector<PortRef> watched_;  // output được ghim, theo node hiện trên canvas; node bị xóa thì chỉ ẩn, vì có thể hoàn tác
    ImVec2 watchedSize_;            // khung ghim ở frame trước
    NodeId dragNode_ = 0;
    std::optional<ImVec2> marquee_;  // góc bắt đầu của vùng khoanh chọn, tọa độ world
    std::set<NodeId> carried_;  // những node nằm gọn trong ghi chú đang kéo, đi theo nó
    NodeId resizeNote_ = 0;     // ghi chú đang được kéo góc
    std::vector<std::pair<ImVec2, ImVec2>> guides_;  // đường chỉ chỗ node đang được hút vào, tọa độ world
    ImVec2 grab_;  // khoảng cách từ góc node tới điểm cầm, tọa độ world

    NodeId rename_ = 0;    // node đang được đổi tên ngay trên tiêu đề
    bool renameFocus_ = false;
    NodeId textEdit_ = 0;  // node Text đang được nhập ngay trên canvas
    bool textFocus_ = false;

    std::string search_;
    std::string addSearch_;  // ô tìm kiếm trong menu thêm node
    std::set<std::string> collapsedGroups_;

    std::filesystem::path settingsFile_;
    std::filesystem::path groupsFolder_;
    std::vector<SavedGroup> savedGroups_;
    std::optional<Question> question_;

    std::filesystem::path draftFile_;  // bản nháp của app này
    bool drafted_ = false;             // draftFile_ đang có trên đĩa
    unsigned draftVersion_ = 0;        // history_.version() lúc ghi
    double draftTime_ = -1000;         // lúc thử ghi gần nhất
    bool draftFailed_ = false;
    std::vector<LeftDraft> leftDrafts_;  // việc chưa lưu của lần chạy trước, chờ người dùng trả lời
    std::filesystem::path recentPath_;               // cho ProjectCommand::OpenRecent
    Settings settings_;
    std::map<std::pair<NodeId, int>, Flow> flows_;  // theo node và port nhận
    bool animating_ = false;  // frame vừa rồi có chấm sáng chạy trên dây
    float frameTime_ = 0;     // thời gian mỗi frame, lấy trung bình và bỏ qua những lúc app nghỉ

    std::filesystem::path projectFile_;  // rỗng = chưa lưu lần nào
    bool modified_ = false;              // tính một lần mỗi frame, để hiển thị
    std::optional<ProjectCommand> command_;  // chạy ở cuối frame, khi ô đang nhập đã kịp ghi giá trị
    std::optional<ProjectCommand> pending_;  // New, Open hoặc Quit, chờ người dùng trả lời
    bool savingPending_ = false;             // đang chọn chỗ lưu trước khi làm tiếp pending_
    std::optional<Project> pendingProject_;  // project sắp mở
    std::filesystem::path pendingFile_;
    bool importWires_ = false;  // dùng cả cách hiện dây lưu trong project đó
    bool closed_ = false;
    int settingsPage_ = 0;
    std::optional<Viewer> viewer_;
    bool openViewer_ = false;
    Palette palette_;
    std::function<void()> paletteRun_;  // mục vừa chọn, chạy ở đầu frame sau
    bool openSettings_ = false;
    bool openSlowNodes_ = false;
    bool openHistory_ = false;
    bool openFind_ = false;
    std::string findText_;
    std::vector<DataMatch> found_;  // kết quả của findText_, chỉ có khi bảng tìm đang mở
    std::uint64_t findTime_ = 0;    // mốc của lần tính mới nhất lúc tìm
    std::vector<std::string> historyTexts_;  // của history_ ở lần đổi historyVersion_
    unsigned historyVersion_ = 0;
    RoundsShown rounds_;
    TestsShown tests_;
    int diffusionRound_ = -1;  // vòng đang xem, -1 = vòng cuối
    struct SboxShown {
        std::uint64_t computed = 0;  // lần tính của node lúc lập bảng, 0 = chưa có
        std::size_t size = 0;
        std::vector<int> ddt;
        std::vector<int> lat;
    } sboxShown_;
    TestRunner tester_;
    std::pair<std::pair<NodeId, std::uint64_t>, std::vector<std::array<std::string, 3>>> facts_;  // của node nào, ở lần tính nào
    BytesShown bytes_;
    CribShown crib_;
    ComparedShown compared_;
    bool wantPicture_ = false;
    bool wantReport_ = false;  // ảnh sắp vẽ là của báo cáo
    std::unique_ptr<Picture> picture_;
    std::string exported_;  // ảnh, bảng hoặc dữ liệu chờ người dùng chọn chỗ lưu
    std::string report_;    // báo cáo chờ lưu cùng ảnh trong exported_
    int copyFormat_ = 0;    // CopyFormat, giữ nguyên khi mở cửa sổ khác
    std::vector<std::string> droppedFiles_;
    bool redraw_ = false;  // canvas vừa đổi mà không có phím hay chuột, cần vẽ thêm một frame
    NodeId errorSeen_ = 0;  // lỗi vừa nhảy tới, lần sau sang lỗi kế tiếp
    std::string notice_;
    bool noticeFailed_ = false;
    double nextCheck_ = 0;  // lúc xem lại những thứ ngoài app, xem Node::checkOutside()
    double noticeUntil_ = 0;

    std::unique_ptr<pfd::open_file> openFile_;
    std::unique_ptr<pfd::save_file> saveFile_;
    DialogPurpose dialogPurpose_ = DialogPurpose::NodePath;
    NodeId dialogNode_ = 0;
    int dialogInput_ = 0;
    std::string dialogMessage_;
};
