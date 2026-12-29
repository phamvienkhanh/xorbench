cmake_minimum_required(VERSION 3.24)
project(XorBench LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenSSL 3.0 REQUIRED)
find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)
find_package(glfw3 3.3 REQUIRED)

set(IMGUI_DIR ${PROJECT_SOURCE_DIR}/3rd/imgui)
set(PFD_DIR ${PROJECT_SOURCE_DIR}/3rd/portable-file-dialogs)
set(JSON_DIR ${PROJECT_SOURCE_DIR}/3rd/json/single_include)
if(NOT EXISTS ${IMGUI_DIR}/imgui.cpp OR NOT EXISTS ${PFD_DIR}/portable-file-dialogs.h
   OR NOT EXISTS ${JSON_DIR}/nlohmann/json.hpp)
    message(FATAL_ERROR "Thiếu submodule. Chạy: git submodule update --init")
endif()

add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
    ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp
)
target_include_directories(imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

set(WARNINGS $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>)

# core không phụ thuộc ImGui hay OpenSSL; nodes phụ thuộc core và OpenSSL.
add_library(xorbench_core STATIC
    src/core/graph.cpp
    src/core/value.cpp
    src/core/evaluator.cpp
    src/core/group_end.cpp
    src/core/round.cpp
    src/core/matrix.cpp
    src/core/bit_trails.cpp
    src/core/sbox.cpp
    src/core/group_test.cpp
    src/core/state.cpp
    src/core/function.cpp
    src/core/function_examples.cpp
    src/core/open_outside.cpp
    src/core/python.cpp
    src/core/code_trust.cpp
    src/core/port_help.cpp
    src/core/node_search.cpp
    src/core/registry.cpp
    src/core/round_table.cpp
    src/core/crib.cpp
    src/core/der.cpp
    src/core/find_data.cpp
    src/core/inspect.cpp
    src/core/marks.cpp
    src/core/png.cpp
    src/core/align.cpp
    src/core/statistics.cpp
    src/core/test_vectors.cpp
)
target_include_directories(xorbench_core PUBLIC src)
target_link_libraries(xorbench_core PUBLIC Threads::Threads)
target_compile_options(xorbench_core PRIVATE ${WARNINGS})

add_library(xorbench_nodes STATIC
    src/nodes/io.cpp
    src/nodes/gates.cpp
    src/nodes/hex.cpp
    src/nodes/text.cpp
    src/nodes/random.cpp
    src/nodes/compare.cpp
    src/nodes/logic.cpp
    src/nodes/slice.cpp
    src/nodes/number.cpp
    src/nodes/search.cpp
    src/nodes/detect.cpp
    src/nodes/randomness.cpp
    src/nodes/math.cpp
    src/nodes/encode.cpp
    src/nodes/kdf.cpp
    src/nodes/layout.cpp
    src/nodes/unpack.cpp
    src/nodes/pack.cpp
    src/nodes/pad.cpp
    src/nodes/patch.cpp
    src/nodes/note.cpp
    src/nodes/analyze.cpp
    src/nodes/xor_crack.cpp
    src/nodes/flip.cpp
    src/nodes/group.cpp
    src/nodes/hash.cpp
    src/nodes/aes.cpp
    src/nodes/chacha.cpp
    src/nodes/pkey.cpp
    src/nodes/rsa.cpp
    src/nodes/sbox.cpp
    src/nodes/matrix.cpp
    src/nodes/permutation.cpp
    src/nodes/state.cpp
    src/nodes/function.cpp
    src/nodes/ec.cpp
    src/nodes/curve25519.cpp
    src/nodes/registry.cpp
)
target_link_libraries(xorbench_nodes PUBLIC xorbench_core PRIVATE OpenSSL::Crypto)
target_compile_options(xorbench_nodes PRIVATE ${WARNINGS})

# Lưu và nạp project, undo/redo, settings. Không phụ thuộc ImGui.
add_library(xorbench_project STATIC
    src/project/project.cpp
    src/project/history.cpp
    src/project/arrange.cpp
    src/project/change_type.cpp
    src/project/group.cpp
    src/project/repeat.cpp
    src/project/group_test.cpp
    src/project/report.cpp
    src/project/library.cpp
    src/project/drafts.cpp
    src/project/samples.cpp
    src/project/test_runner.cpp
    src/project/settings.cpp
)
target_include_directories(xorbench_project SYSTEM PRIVATE ${JSON_DIR})
target_link_libraries(xorbench_project PUBLIC xorbench_core)
target_compile_options(xorbench_project PRIVATE ${WARNINGS})

# Giao diện, tách khỏi app để công cụ khác dùng lại được mà không phải biên dịch lần nữa.
add_library(xorbench_editor STATIC
    src/editor/editor.cpp
    src/editor/editor_edit.cpp
    src/editor/editor_files.cpp
    src/editor/canvas.cpp
    src/editor/canvas_input.cpp
    src/editor/canvas_menu.cpp
    src/editor/canvas_overlay.cpp
    src/editor/function_panel.cpp
    src/editor/node_view.cpp
    src/editor/palette.cpp
    src/editor/picture.cpp
    src/editor/wire_draw.cpp
    src/editor/find_data.cpp
    src/editor/footer.cpp
    src/editor/library_panel.cpp
    src/editor/panel_fields.cpp
    src/editor/panel_group_test.cpp
    src/editor/panels.cpp
    src/editor/plot.cpp
    src/editor/theme.cpp
    src/editor/viewer.cpp
    src/editor/viewer_bytes.cpp
    src/editor/viewer_compare.cpp
    src/editor/viewer_crib.cpp
    src/editor/viewer_pages.cpp
    src/editor/viewer_rounds.cpp
    src/editor/viewer_tests.cpp
    src/editor/viewer_diffusion.cpp
    src/editor/viewer_sbox.cpp
    src/editor/widgets.cpp
)
target_include_directories(xorbench_editor SYSTEM PRIVATE ${PFD_DIR})
target_link_libraries(xorbench_editor PUBLIC xorbench_project imgui)
target_compile_options(xorbench_editor PRIVATE ${WARNINGS})

add_executable(xorbench
    src/app/main.cpp
    src/app/render_picture.cpp
)
target_link_libraries(xorbench PRIVATE xorbench_editor xorbench_nodes)
target_compile_options(xorbench PRIVATE ${WARNINGS})

install(TARGETS xorbench RUNTIME DESTINATION bin)
install(FILES data/xorbench.svg DESTINATION share/icons/hicolor/scalable/apps)
# Chỉ lúc cài mới biết thư mục cài, mà file này cần đường dẫn đầy đủ tới app.
install(CODE "configure_file(\"${PROJECT_SOURCE_DIR}/data/xorbench.desktop.in\"
    \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/share/applications/xorbench.desktop\" @ONLY)")

include(CTest)
if(BUILD_TESTING)
    add_executable(xorbench_tests
        tests/main.cpp
        tests/analysis_tests.cpp
        tests/bytes_tests.cpp
        tests/canvas_tests.cpp
        tests/core_tests.cpp
        tests/crypto_tests.cpp
        tests/design_tests.cpp
        tests/function_tests.cpp
        tests/group_tests.cpp
        tests/history_tests.cpp
        tests/logic_tests.cpp
        tests/project_tests.cpp
        tests/repeat_tests.cpp
        tests/state_tests.cpp
    )
    target_include_directories(xorbench_tests SYSTEM PRIVATE ${JSON_DIR})
    target_link_libraries(xorbench_tests PRIVATE xorbench_nodes xorbench_project)
    target_compile_options(xorbench_tests PRIVATE ${WARNINGS})
    # Mỗi nhóm là một test riêng: `ctest -j` chạy chúng song song, `ctest -R state` chạy một nhóm.
    foreach(group core crypto bytes logic analysis group repeat project history canvas state function design)
        add_test(NAME ${group} COMMAND xorbench_tests ${group})
    endforeach()
endif()
