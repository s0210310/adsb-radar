# make -C tools/preview -j3    checks the radar code and writes screenshots to .pio/preview
# Run "pio run" once first: it downloads LovyanGFX.
ROOT := ../..
OUT  := $(ROOT)/.pio/preview
LGFX := $(ROOT)/.pio/libdeps/radar/LovyanGFX/src
JSON := $(ROOT)/.pio/libdeps/radar/ArduinoJson/src
CXXFLAGS := -std=c++17 -O1 -g -DLGFX_LINUX_FB -I$(LGFX) -isystem $(JSON) -MMD
CFLAGS := -O1 -DLGFX_LINUX_FB -I$(LGFX)

LIB_CPP := $(shell find $(LGFX)/lgfx/v1 -name '*.cpp' -not -path '*/platforms/*') \
           $(shell find $(LGFX)/lgfx/v1/platforms/framebuffer -name '*.cpp')
LIB_C   := $(shell find $(LGFX)/lgfx/utility $(LGFX)/lgfx/Fonts -name '*.c')
APP     := main.cpp $(addprefix $(ROOT)/src/,radar.cpp aircraft.cpp simulator.cpp \
           feed_parser.cpp settings.cpp screens.cpp \
           tracks.cpp trace.cpp palette.cpp photo.cpp outline.cpp)

LIB_OBJ := $(patsubst $(LGFX)/%,$(OUT)/obj/lib/%.o,$(LIB_CPP) $(LIB_C))
APP_OBJ := $(patsubst %,$(OUT)/obj/app/%.o,$(notdir $(APP)))

run: $(OUT)/preview
	$(OUT)/preview $(OUT)
$(OUT)/preview: $(APP_OBJ) $(LIB_OBJ)
	$(CXX) -fsanitize=address,undefined -o $@ $^ -lpthread
$(OUT)/obj/lib/%.cpp.o: $(LGFX)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -w -c $< -o $@
$(OUT)/obj/lib/%.c.o: $(LGFX)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -w -c $< -o $@
# The JPEG decoder moves rows down inside one buffer with memcpy. Copying forwards, as the ESP32
# does, is harmless, but the memory checker stops at it.
$(OUT)/obj/lib/lgfx/utility/lgfx_tjpgd.c.o: CFLAGS += -Dmemcpy=memmove
vpath %.cpp . $(ROOT)/src
$(OUT)/obj/app/%.cpp.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -c $< -o $@
-include $(APP_OBJ:.o=.d)
.PHONY: run
