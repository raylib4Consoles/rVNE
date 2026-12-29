#
# Raylib + cimgui + rlImGui + cimnodes_editor (macOS)
#

TARGET = rVNE

# Rutas a las dependencias
CIMGUI_DIR  = cimgui
RLIMGUI_DIR = rlImGui
EDITOR_DIR  = cimnodes_editor

# Compiladores
CC  = clang
CXX = clang++

# Includes y Defines
INCLUDES = -I. -I../include \
           -I$(CIMGUI_DIR) -I$(CIMGUI_DIR)/imgui \
           -I$(RLIMGUI_DIR) \
           -I$(EDITOR_DIR) -I$(EDITOR_DIR)/imgui-node-editor

DEFINES  = -DCIMGUI_DEFINE_ENUMS_AND_STRUCTS -DNO_FONT_AWESOME

# Flags
CFLAGS   += -std=c11 -O2 $(INCLUDES) $(DEFINES)
CXXFLAGS += -std=c++14 -O2 $(INCLUDES) -DNO_FONT_AWESOME -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS=1

# Archivos objeto
C_OBJS   = main.o
CXX_OBJS = $(RLIMGUI_DIR)/rlImGui.o \
           $(CIMGUI_DIR)/cimgui.o \
           $(CIMGUI_DIR)/imgui/imgui.o \
           $(CIMGUI_DIR)/imgui/imgui_draw.o \
           $(CIMGUI_DIR)/imgui/imgui_demo.o \
           $(CIMGUI_DIR)/imgui/imgui_tables.o \
           $(CIMGUI_DIR)/imgui/imgui_widgets.o \
           $(EDITOR_DIR)/cimnodes_editor.o \
           $(EDITOR_DIR)/imgui-node-editor/crude_json.o \
           $(EDITOR_DIR)/imgui-node-editor/imgui_canvas.o \
           $(EDITOR_DIR)/imgui-node-editor/imgui_node_editor.o \
           $(EDITOR_DIR)/imgui-node-editor/imgui_node_editor_api.o

OBJS = $(C_OBJS) $(CXX_OBJS)

# Enlazado
LDFLAGS = -L../lib -lraylib -lc++ \
          -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo -framework QuartzCore

all: raylib_nodes_gen.inc rm-elf $(TARGET)

raylib_nodes_gen.inc: gen_nodes.py
	python3 gen_nodes.py

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean: rm-elf
	rm -f $(OBJS)

rm-elf:
	rm -f $(TARGET)

$(TARGET): $(OBJS)
	$(CC) -o $(TARGET) $(OBJS) $(LDFLAGS)

