# Chạy qua run.sh; mọi thứ sinh ra nằm trong build/local/sims.
SRC := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
R := $(abspath $(SRC)/../..)
I := $(R)/3rd/imgui
FLAGS := -std=c++20 -O1 -D_GLIBCXX_ASSERTIONS -I$(R)/src -I$(I) -I$(I)/backends -isystem $(R)/3rd/json/single_include -isystem $(R)/3rd/portable-file-dialogs -MMD -MP
LIBIMGUI := $(R)/build/debug/libimgui.a
ifdef BENCH
FLAGS := $(filter-out -O1 -D_GLIBCXX_ASSERTIONS,$(FLAGS)) -O2 -g
LIBIMGUI := $(R)/build/release/libimgui.a
endif
# Các bài interact gộp thành một chương trình, dùng lại thư viện của bản debug nên src không bị biên dịch thêm lần nữa.
SIMFLAGS := -std=c++20 -O0 -D_GLIBCXX_ASSERTIONS -I$(R)/src -I$(I) -I$(I)/backends -isystem $(R)/3rd/json/single_include -isystem $(R)/3rd/portable-file-dialogs -MMD -MP
DEBUGLIBS := $(foreach l,editor project nodes core,$(R)/build/debug/libxorbench_$(l).a) $(LIBIMGUI)
SIMS := $(patsubst $(SRC)%.cpp,%,$(wildcard $(SRC)interact*.cpp))
LIB := $(foreach d,core nodes project editor,$(patsubst $(R)/src/$(d)/%.cpp,inc/$(d)_%.o,$(wildcard $(R)/src/$(d)/*.cpp))) inc/null.o
$(foreach d,core nodes project editor,$(eval inc/$(d)_%.o: $(R)/src/$(d)/%.cpp ; g++ $$(FLAGS) -c $$< -o $$@))
inc/null.o: $(I)/backends/imgui_impl_null.cpp ; g++ $(FLAGS) -c $< -o $@
inc/pch.h: $(SRC)pch.h ; cp $< $@
inc/pch.h.gch: inc/pch.h ; g++ $(FLAGS) -x c++-header $< -o $@
inc/sim_%.o: $(SRC)%.cpp inc/pch.h.gch ; g++ $(FLAGS) -include inc/pch.h -Winvalid-pch -c $< -o $@
%.bin: inc/sim_%.o $(LIB) $(LIBIMGUI) ; g++ $^ -lcrypto -lglfw -lGL -o $@
sim/pch.h: $(SRC)pch.h $(SRC)Makefile ; cp $< $@
sim/pch.h.gch: sim/pch.h ; g++ $(SIMFLAGS) -x c++-header $< -o $@
sim/%.o: $(SRC)%.cpp sim/pch.h.gch ; g++ $(SIMFLAGS) -include sim/pch.h -Winvalid-pch -c $< -o $@ && objcopy --redefine-sym main=run_$* $@
sim/main.cpp: $(SRC)gen_main.sh $(wildcard $(SRC)interact*.cpp) ; bash $< $(SIMS) > $@
sims.bin: sim/main.cpp $(SIMS:%=sim/%.o) inc/null.o $(DEBUGLIBS) ; g++ -std=c++20 $^ -lcrypto -lglfw -lGL -o $@
.SECONDARY:
-include $(wildcard inc/*.d sim/*.d)
