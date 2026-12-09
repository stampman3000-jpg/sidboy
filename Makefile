BUILD ?= build/native
MPC_SDK ?=
CFLAGS += -std=c11 -O3 -fPIC -fvisibility=hidden -MMD -MP $(TARGET_FLAGS)
CXXFLAGS += -std=c++20 -O3 -fPIC -fvisibility=hidden -MMD -MP -DNDEBUG $(TARGET_FLAGS)
CPPFLAGS += -Isrc -D_FILE_OFFSET_BITS=64
LDLIBS += -pthread

RDIR := vendor/resid
FPDIR := vendor/residfp/src
RESID := $(addprefix $(RDIR)/,sid.cc voice.cc wave.cc envelope.cc filter.cc dac.cc extfilt.cc pot.cc version.cc)
RESIDFP := $(wildcard $(FPDIR)/*.cpp) $(FPDIR)/version.cc $(FPDIR)/resample/SincResampler.cpp $(FPDIR)/residfp/residfp.cpp
CHIP := $(addprefix $(BUILD)/,$(addsuffix .o,src/chip.cpp $(RESID) $(RESIDFP)))
$(addprefix $(BUILD)/,$(addsuffix .o,$(RESIDFP) src/chip.cpp)): CPPFLAGS += -I$(FPDIR)
$(addprefix $(BUILD)/,$(addsuffix .o,$(RESID))): CPPFLAGS += -DVERSION='"1.0"'
$(addprefix $(BUILD)/,$(addsuffix .o,$(RESID))): CXXFLAGS += -std=c++11

.PHONY: bench
bench: $(BUILD)/bench_chip

$(BUILD)/bench_chip: $(CHIP) $(BUILD)/tests/bench_chip.cpp.o
	$(CXX) $(TARGET_FLAGS) $^ $(LDLIBS) -o $@

$(BUILD)/%.c.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD)/%.cc.o: %.cc
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.cpp.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

-include $(CHIP:.o=.d) $(BUILD)/tests/bench_chip.cpp.d

ifeq ($(shell uname -s),Darwin)
LIB ?= $(BUILD)/sidboy.dylib
SHARED := -dynamiclib
else
LIB ?= $(BUILD)/sidboy.so
SHARED := -shared -Wl,--no-undefined -Wl,--exclude-libs,ALL \
          -static-libgcc -static-libstdc++ -ldl
endif

SYNTH := $(BUILD)/src/synth.c.o
PLUGIN := $(BUILD)/plugins/sidboy/src/SidboyPlugin.cpp.o
$(PLUGIN): CPPFLAGS += -I$(MPC_SDK)/framework

.PHONY: plugin
plugin: $(LIB)

$(LIB): $(SYNTH) $(CHIP) $(PLUGIN)
	$(CXX) $(TARGET_FLAGS) $^ $(SHARED) $(LDLIBS) -o $@

-include $(SYNTH:.o=.d) $(PLUGIN:.o=.d)

.PHONY: test
test: $(BUILD)/test_registers $(BUILD)/test_banks
	$(BUILD)/test_registers
	$(BUILD)/test_banks

$(BUILD)/test_registers: $(SYNTH) $(BUILD)/tests/test_registers.c.o
	$(CC) $(TARGET_FLAGS) $^ -lm -o $@

$(BUILD)/test_banks: $(BUILD)/tests/test_banks.cpp.o
	$(CXX) $(TARGET_FLAGS) $^ $(LDLIBS) -o $@

-include $(BUILD)/tests/test_registers.c.d $(BUILD)/tests/test_banks.cpp.d

$(BUILD)/tests/test_plugin.cpp.o: CPPFLAGS += -I$(MPC_SDK)/framework
$(BUILD)/test_plugin: $(BUILD)/tests/test_plugin.cpp.o
	$(CXX) $(TARGET_FLAGS) $^ -ldl $(LDLIBS) -o $@

.PHONY: test-plugin
test-plugin: plugin $(BUILD)/test_plugin
	$(BUILD)/test_plugin ./$(LIB)

-include $(BUILD)/tests/test_plugin.cpp.d
