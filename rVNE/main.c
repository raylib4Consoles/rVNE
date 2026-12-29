/*
 * QUICK GUIDE TO ADD A NEW HEADER (.h) AND CATEGORY:
 * 1. Add #include "my_lib.h" below.
 * 2. In gen_nodes.py: register ("../include/my_lib.h", "MyCategory") in HEADERS and run python3 gen_nodes.py.
 * 3. In Part 8 of this main.c: add "MyCategory" to the cats[] array in the context menu.
 */
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "cimgui.h"
#include "rlImGui.h"
#include "cimnodes_editor.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

#define MAX_NODES 256
#define MAX_LINKS 512
#define MAX_PINS  8
#define MAX_DEFS  1024

#define NODE_ID(x) ((NodeId_c){ .value_c = (uintptr_t)(x) })
#define PIN_ID(x)  ((PinId_c) { .value_c = (uintptr_t)(x) })
#define LINK_ID(x) ((LinkId_c){ .value_c = (uintptr_t)(x) })

typedef enum
{
	TYPE_EXEC, TYPE_INT, TYPE_FLOAT, TYPE_BOOL,
	TYPE_VEC2, TYPE_VEC3, TYPE_COLOR, TYPE_RECT,
	TYPE_TEX, TYPE_FONT, TYPE_CAM2D, TYPE_CAM3D, TYPE_STRING
} PinType;

typedef union
{
	int       i;
	float     f;
	bool      b;
	Vector2   v2;
	Vector3   v3;
	Color     col;
	Rectangle rect;
	Texture2D tex;
	Font      font;
	Camera2D  cam2d;
	Camera3D  cam3d;
	char      str[128];
} PinVal;

typedef struct
{
	const char *name;
	PinType     type;
	PinVal      def;
} PinDesc;

typedef struct
{
	PinId_c     id;
	const char *name;
	PinType     type;
	bool        is_out;
	PinVal      val;
} Pin;

typedef struct Node Node;
typedef struct Graph Graph;

typedef struct
{
	const char *name;
	const char *cat;
	bool        is_exec;
	void (*fn)(Node *n, Graph *g);
	PinDesc     in_desc[MAX_PINS];
	int         in_count;
	PinDesc     out_desc[MAX_PINS];
	int         out_count;
} NodeDef;

struct Node
{
	NodeId_c       id;
	const NodeDef *def;
	Pin            in[MAX_PINS];
	int            in_count;
	Pin            out[MAX_PINS];
	int            out_count;
	ImVec2         pos;
	bool           needs_pos;
	bool           is_group;
};

typedef struct
{
	LinkId_c id;
	PinId_c start;
	PinId_c end;
} Link;

struct Graph
{
	Node nodes[MAX_NODES];
	int n_count;
	Link links[MAX_LINKS];
	int l_count;
	uintptr_t next_id;
};

static NodeDef NODE_DEFS[MAX_DEFS];
static int NUM_DEFS = 0;
static int g_active_target = 0;

static void AddNodeDef(NodeDef d)
{
	if (NUM_DEFS < MAX_DEFS)
	{
		NODE_DEFS[NUM_DEFS++] = d;
	}
}

static ImVec4 GetPinColor(PinType t)
{
	switch (t)
	{
		case TYPE_EXEC:   return (ImVec4){ 1.0f, 1.0f, 1.0f, 1.0f };
		case TYPE_INT:    return (ImVec4){ 0.2f, 0.8f, 0.6f, 1.0f };
		case TYPE_FLOAT:  return (ImVec4){ 0.3f, 0.9f, 0.3f, 1.0f };
		case TYPE_BOOL:   return (ImVec4){ 0.9f, 0.2f, 0.2f, 1.0f };
		case TYPE_VEC2:   return (ImVec4){ 0.9f, 0.8f, 0.2f, 1.0f };
		case TYPE_VEC3:   return (ImVec4){ 1.0f, 0.6f, 0.2f, 1.0f };
		case TYPE_COLOR:  return (ImVec4){ 0.9f, 0.4f, 0.9f, 1.0f };
		case TYPE_RECT:   return (ImVec4){ 0.4f, 0.8f, 0.9f, 1.0f };
		case TYPE_TEX:    return (ImVec4){ 0.9f, 0.5f, 0.3f, 1.0f };
		case TYPE_STRING: return (ImVec4){ 0.3f, 0.6f, 1.0f, 1.0f };
		default:          return (ImVec4){ 0.7f, 0.7f, 0.9f, 1.0f };
	}
}

static Pin *FindPin(Graph *g, PinId_c pid, Node **owner)
{
	for (int i = 0; i < g->n_count; i++)
	{
		Node *n = &g->nodes[i];
		for (int j = 0; j < n->in_count; j++)
		{
			if (n->in[j].id.value_c == pid.value_c)
			{
				if (owner) *owner = n;
				return &n->in[j];
			}
		}
		for (int j = 0; j < n->out_count; j++)
		{
			if (n->out[j].id.value_c == pid.value_c)
			{
				if (owner) *owner = n;
				return &n->out[j];
			}
		}
	}
	return NULL;
}

static bool IsPinConnected(Graph *g, PinId_c pid)
{
	for (int i = 0; i < g->l_count; i++)
	{
		if (g->links[i].start.value_c == pid.value_c || g->links[i].end.value_c == pid.value_c)
		{
			return true;
		}
	}
	return false;
}

static void EvalInputs(Node *n, Graph *g)
{
	for (int i = 0; i < n->in_count; i++)
	{
		if (n->in[i].type == TYPE_EXEC) continue;
		for (int l = 0; l < g->l_count; l++)
		{
			if (g->links[l].end.value_c == n->in[i].id.value_c)
			{
				Node *src = NULL;
				Pin *sp = FindPin(g, g->links[l].start, &src);
				if (src && sp)
				{
					if (!src->def->is_exec && src->def->fn)
					{
						EvalInputs(src, g);
						src->def->fn(src, g);
					}
					n->in[i].val = sp->val;
				}
				break;
			}
		}
	}
}

static void Fn_OnFrame(Node *n, Graph *g)
{
	(void)n;
	(void)g;
}

static void Fn_IfDefined(Node *n, Graph *g)
{
	(void)n;
	(void)g;
}

#include "raylib_nodes_gen.inc"
static Node *SpawnNodeByName(Graph *g, const char *name, ImVec2 pos)
{
	for (int d = 0; d < NUM_DEFS; d++)
	{
		if (strcmp(NODE_DEFS[d].name, name) == 0)
		{
			if (g->n_count >= MAX_NODES) return NULL;
			Node *n = &g->nodes[g->n_count++];
			memset(n, 0, sizeof(Node));
			n->id = NODE_ID(g->next_id++);
			n->def = &NODE_DEFS[d];
			n->pos = pos;
			n->needs_pos = true;
			for (int i = 0; i < n->def->in_count; i++)
			{
				n->in[n->in_count++] = (Pin){ PIN_ID(g->next_id++), n->def->in_desc[i].name, n->def->in_desc[i].type, false, n->def->in_desc[i].def };
			}
			for (int i = 0; i < n->def->out_count; i++)
			{
				n->out[n->out_count++] = (Pin){ PIN_ID(g->next_id++), n->def->out_desc[i].name, n->def->out_desc[i].type, true, {0} };
			}
			return n;
		}
	}
	return NULL;
}

static Node *SpawnGroup(Graph *g, ImVec2 pos)
{
	if (g->n_count >= MAX_NODES) return NULL;
	Node *n = &g->nodes[g->n_count++];
	memset(n, 0, sizeof(Node));
	n->id = NODE_ID(g->next_id++);
	n->pos = pos;
	n->needs_pos = true;
	n->is_group = true;
	return n;
}

static bool StrContainsCI(const char *hay, const char *needle)
{
	if (!needle[0]) return true;
	for (; *hay; hay++)
	{
		const char *h = hay, *n = needle;
		while (*h && *n && tolower((unsigned char)*h) == tolower((unsigned char)*n))
		{
			h++;
			n++;
		}
		if (!*n) return true;
	}
	return false;
}

static void ClearGraph(Graph *g, bool spawn_onframe)
{
	g->n_count = 0;
	g->l_count = 0;
	g->next_id = 1;
	if (spawn_onframe)
	{
		SpawnNodeByName(g, "OnFrame", (ImVec2){ 60.0f, 140.0f });
	}
}

static void BuildGraphPath(const char *filename, char *out_path, size_t max_len)
{
	if (strchr(filename, '/') != NULL) snprintf(out_path, max_len, "%s", filename);
	else snprintf(out_path, max_len, "graphs/%s", filename);
}

static bool SaveGraph(Graph *g, const char *filename)
{
	MakeDirectory("graphs");
	char path[256];
	BuildGraphPath(filename, path, sizeof(path));

	FILE *f = fopen(path, "w");
	if (!f) return false;

	fprintf(f, "RAYLIB_GRAPH_V1 %llu %d %d\n", (unsigned long long)g->next_id, g->n_count, g->l_count);

	for (int i = 0; i < g->n_count; i++)
	{
		Node *n = &g->nodes[i];
		ImVec2 pos = ax_NodeEditor_GetNodePosition(n->id);
		if (n->is_group)
		{
			fprintf(f, "GROUP %llu %.2f %.2f\n", (unsigned long long)n->id.value_c, pos.x, pos.y);
			continue;
		}
		fprintf(f, "NODE %s %llu %.2f %.2f %d %d\n",
				n->def->name, (unsigned long long)n->id.value_c, pos.x, pos.y, n->in_count, n->out_count);

		for (int j = 0; j < n->in_count; j++)
		{
			Pin *p = &n->in[j];
			fprintf(f, "\tIN %llu %d ", (unsigned long long)p->id.value_c, (int)p->type);
			switch (p->type)
			{
				case TYPE_INT:   fprintf(f, "%d\n", p->val.i); break;
				case TYPE_FLOAT: fprintf(f, "%f\n", p->val.f); break;
				case TYPE_BOOL:  fprintf(f, "%d\n", p->val.b ? 1 : 0); break;
				case TYPE_VEC2:  fprintf(f, "%f %f\n", p->val.v2.x, p->val.v2.y); break;
				case TYPE_VEC3:  fprintf(f, "%f %f %f\n", p->val.v3.x, p->val.v3.y, p->val.v3.z); break;
				case TYPE_RECT:  fprintf(f, "%f %f %f %f\n", p->val.rect.x, p->val.rect.y, p->val.rect.width, p->val.rect.height); break;
				case TYPE_COLOR: fprintf(f, "%d %d %d %d\n", p->val.col.r, p->val.col.g, p->val.col.b, p->val.col.a); break;
				case TYPE_STRING:
				{
					char safe[128];
					strncpy(safe, p->val.str, sizeof(safe) - 1);
					safe[sizeof(safe) - 1] = '\0';
					for (char *c = safe; *c; c++)
					{
						if (*c == ' ' || *c == '\n') *c = '_';
					}
					fprintf(f, "%s\n", safe[0] ? safe : "_");
					break;
				}
				default: fprintf(f, "0\n"); break;
			}
		}
		for (int j = 0; j < n->out_count; j++)
		{
			fprintf(f, "\tOUT %llu\n", (unsigned long long)n->out[j].id.value_c);
		}
	}

	for (int i = 0; i < g->l_count; i++)
	{
		fprintf(f, "LINK %llu %llu %llu\n",
				(unsigned long long)g->links[i].id.value_c,
				(unsigned long long)g->links[i].start.value_c,
				(unsigned long long)g->links[i].end.value_c);
	}

	fclose(f);
	return true;
}

static bool LoadGraph(Graph *g, const char *filename)
{
	char path[256];
	BuildGraphPath(filename, path, sizeof(path));

	FILE *f = fopen(path, "r");
	if (!f) return false;

	char header[32];
	unsigned long long saved_next_id = 1;
	int saved_n = 0, saved_l = 0;
	if (fscanf(f, "%31s %llu %d %d", header, &saved_next_id, &saved_n, &saved_l) != 4 ||
		strcmp(header, "RAYLIB_GRAPH_V1") != 0)
	{
		fclose(f);
		return false;
	}

	ClearGraph(g, false);

	for (int i = 0; i < saved_n; i++)
	{
		char kind[16];
		if (fscanf(f, "%15s", kind) != 1) break;

		if (strcmp(kind, "GROUP") == 0)
		{
			unsigned long long gid;
			float px, py;
			fscanf(f, "%llu %f %f", &gid, &px, &py);
			Node *n = SpawnGroup(g, (ImVec2){ px, py });
			if (n) n->id = NODE_ID(gid);
		}
		else if (strcmp(kind, "NODE") == 0)
		{
			char name[128];
			unsigned long long nid;
			float px, py;
			int ic, oc;
			fscanf(f, "%127s %llu %f %f %d %d", name, &nid, &px, &py, &ic, &oc);
			Node *n = SpawnNodeByName(g, name, (ImVec2){ px, py });
			if (n) n->id = NODE_ID(nid);

			for (int j = 0; j < ic; j++)
			{
				char tag[8];
				unsigned long long pid;
				int ptype;
				fscanf(f, "%7s %llu %d", tag, &pid, &ptype);
				Pin *p = (n && j < n->in_count) ? &n->in[j] : NULL;
				if (p) p->id = PIN_ID(pid);

				switch ((PinType)ptype)
				{
					case TYPE_INT:   { int v; fscanf(f, "%d", &v); if (p) p->val.i = v; break; }
					case TYPE_FLOAT: { float v; fscanf(f, "%f", &v); if (p) p->val.f = v; break; }
					case TYPE_BOOL:  { int v; fscanf(f, "%d", &v); if (p) p->val.b = (v != 0); break; }
					case TYPE_VEC2:  { float x, y; fscanf(f, "%f %f", &x, &y); if (p) p->val.v2 = (Vector2){x, y}; break; }
					case TYPE_VEC3:  { float x, y, z; fscanf(f, "%f %f %f", &x, &y, &z); if (p) p->val.v3 = (Vector3){x, y, z}; break; }
					case TYPE_RECT:  { float x, y, w, h; fscanf(f, "%f %f %f %f", &x, &y, &w, &h); if (p) p->val.rect = (Rectangle){x, y, w, h}; break; }
					case TYPE_COLOR: { int r, gr, b, a; fscanf(f, "%d %d %d %d", &r, &gr, &b, &a); if (p) p->val.col = (Color){r, gr, b, a}; break; }
					case TYPE_STRING:
					{
						char buf[128];
						fscanf(f, "%127s", buf);
						if (p)
						{
							for (char *c = buf; *c; c++)
							{
								if (*c == '_') *c = ' ';
							}
							strncpy(p->val.str, buf, sizeof(p->val.str) - 1);
						}
						break;
					}
					default: { int d; fscanf(f, "%d", &d); break; }
				}
			}
			for (int j = 0; j < oc; j++)
			{
				char tag[8];
				unsigned long long pid;
				fscanf(f, "%7s %llu", tag, &pid);
				if (n && j < n->out_count) n->out[j].id = PIN_ID(pid);
			}
		}
	}

	for (int i = 0; i < saved_l; i++)
	{
		char tag[8];
		unsigned long long lid, sid, eid;
		if (fscanf(f, "%7s %llu %llu %llu", tag, &lid, &sid, &eid) == 4 && g->l_count < MAX_LINKS)
		{
			g->links[g->l_count++] = (Link){ LINK_ID(lid), PIN_ID(sid), PIN_ID(eid) };
		}
	}

	g->next_id = (uintptr_t)saved_next_id;
	fclose(f);
	return true;
}
typedef struct
{
	const char *label;
	const char *platform_define;
	int         width;
	int         height;
} ConsoleTargetInfo;

static const ConsoleTargetInfo CONSOLE_TARGETS[] =
{
	{ "PLATFORM_DESKTOP (macOS)", "PLATFORM_DESKTOP",      800,  600  },
	{ "PLATFORM_DREAMCAST",       "PLATFORM_DREAMCAST",    640,  480  },
	{ "PLATFORM_NINTENDO64",      "PLATFORM_NINTENDO64",   320,  240  },
	{ "PLATFORM_GAMECUBE",        "PLATFORM_GAMECUBE",     640,  480  },
	{ "PLATFORM_PLAYSTATION2",    "PLATFORM_PLAYSTATION2", 640,  448  },
	{ "PLATFORM_PSP",             "PLATFORM_PSP",          480,  272  },
	{ "PLATFORM_PSP_SDL",         "PLATFORM_PSP_SDL",      480,  272  },
	{ "PLATFORM_VITA",            "PLATFORM_VITA",         960,  544  },
	{ "PLATFORM_ORBIS (PS4)",     "PLATFORM_ORBIS",        1920, 1080 },
	{ "PLATFORM_PROSPERO (PS5)",  "PLATFORM_PROSPERO",     1920, 1080 }
};
#define NUM_CONSOLE_TARGETS (int)(sizeof(CONSOLE_TARGETS)/sizeof(CONSOLE_TARGETS[0]))

static void Fn_IsPlatformDefined(Node *n, Graph *g)
{
	(void)g;
	const char *cur = CONSOLE_TARGETS[g_active_target].platform_define;
	n->out[0].val.b = (strcmp(n->in[0].val.str, cur) == 0);
}

static void WriteConsoleProjectFiles(const char *plat_dir, const char *base, int t)
{
	char mk_path[256];
	snprintf(mk_path, sizeof(mk_path), "%s/Makefile", plat_dir);
	FILE *mf = fopen(mk_path, "w");
	if (!mf) return;

	fprintf(mf, "# Auto-generated raylib4Consoles 6.0 Makefile (%s -> %s)\n\n", base, CONSOLE_TARGETS[t].label);

	switch (t)
	{
		case 0: // PLATFORM_DESKTOP (macOS)
			fprintf(mf, "TARGET = %s.elf\nOBJS = main.o\nCFLAGS += -I../../../../include -DPLATFORM_DESKTOP\n\n", base);
			fprintf(mf, "all: rm-elf $(TARGET)\nclean: rm-elf\n\trm -f $(OBJS)\nrm-elf:\n\trm -f $(TARGET)\n\n");
			fprintf(mf, "$(TARGET): $(OBJS)\n\tclang -o $(TARGET) $(OBJS) -I. -I../../../../include -L../../../../lib -lraylib -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo -framework QuartzCore\n");
			break;

		case 1: // PLATFORM_DREAMCAST
			fprintf(mf, "TARGET = %s.elf\nOBJS = main.o\n\n", base);
			fprintf(mf, "KOS_CFLAGS += -I${KOS_PORTS}/include/raylib -I../../../../include -DPLATFORM_DREAMCAST\n\n");
			fprintf(mf, "all: rm-elf $(TARGET)\n\ninclude $(KOS_BASE)/Makefile.rules\n\n");
			fprintf(mf, "clean: rm-elf\n\t-rm -f $(OBJS)\nrm-elf:\n\t-rm -f $(TARGET)\n\n");
			fprintf(mf, "$(TARGET): $(OBJS)\n\tkos-cc -o $(TARGET) $(OBJS) -L../../../../lib -lraylib -lGL -lkosutils\n\n");
			fprintf(mf, "run: $(TARGET)\n\t$(KOS_LOADER) $(TARGET)\ndist: $(TARGET)\n\t-rm -f $(OBJS)\n\t$(KOS_STRIP) $(TARGET)\n");
			break;

		case 2: // PLATFORM_NINTENDO64
			fprintf(mf, "BUILD_DIR=build\ninclude $(N64_INST)/include/n64.mk\n\n");
			fprintf(mf, "src = main.c\nCFLAGS += -I../../../../include -DPLATFORM_NINTENDO64\nLDFLAGS += -L../../../../lib -lraylib\n\n");
			fprintf(mf, "all: %s.z64\n$(BUILD_DIR)/%s.elf: $(src:%%.c=$(BUILD_DIR)/%%.o)\n", base, base);
			fprintf(mf, "%s.z64: N64_ROM_TITLE=\"%s\"\n%s.z64: $(BUILD_DIR)/%s.elf\n", base, base, base, base);
			fprintf(mf, "clean:\n\trm -rf $(BUILD_DIR) %s.z64\n-include $(wildcard $(BUILD_DIR)/*.d)\n.PHONY: all clean\n", base);
			break;

		case 3: // PLATFORM_GAMECUBE
			fprintf(mf, ".SUFFIXES:\n.SECONDARY:\nifeq ($(strip $(DEVKITPPC)),)\n$(error \"Please set DEVKITPPC\")\nendif\n");
			fprintf(mf, "include $(DEVKITPRO)/libogc2/gamecube_rules\n\n");
			fprintf(mf, "TARGET := %s\nBUILD := build\nSOURCES := .\nINCLUDES := ../../../../include\n", base);
			fprintf(mf, "CFLAGS = -g -O2 -Wall $(MACHDEP) $(INCLUDE) -DPLATFORM_GAMECUBE\nCXXFLAGS = $(CFLAGS)\n");
			fprintf(mf, "LDFLAGS = -g $(MACHDEP) -Wl,-Map,$(notdir $@).map\nLIBS := -L../../../../lib -lraylib -ldb -lopengx -lfat -ldvm -logc -lm\n");
			fprintf(mf, "export OUTPUT := $(CURDIR)/$(TARGET)\nexport VPATH := $(CURDIR)\nexport DEPSDIR := $(CURDIR)/$(BUILD)\n");
			fprintf(mf, "export OFILES := main.o\nexport INCLUDE := -I$(CURDIR)/../../../../include -I$(LIBOGC_INC)\nexport LIBPATHS := -L$(CURDIR)/../../../../lib -L$(LIBOGC_LIB)\n");
			fprintf(mf, "all: $(OUTPUT).dol\n$(OUTPUT).dol: $(OUTPUT).elf\n$(OUTPUT).elf: $(OFILES)\nclean:\n\t@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).dol\n");
			break;

		case 4: // PLATFORM_PLAYSTATION2
			fprintf(mf, "EE_BIN = %s.elf\nEE_OBJS = main.o\n", base);
			fprintf(mf, "EE_LIBS = -lraylib -lps2gl -lps2stuff -lpad -ldma\n");
			fprintf(mf, "EE_CFLAGS = -I../../../../include -I$(PS2SDK)/ports/include -Wno-strict-aliasing -Wno-conversion-null -DNO_VU0_VECTORS -DNO_ASM -DPLATFORM_PLAYSTATION2\n");
			fprintf(mf, "EE_CXXFLAGS := $(EE_CFLAGS)\nEE_LDFLAGS = -s -L../../../../lib -L$(PS2SDK)/ports/lib\n\n");
			fprintf(mf, "all:\n\t$(MAKE) $(EE_BIN)\nclean:\n\trm -f *.elf *.o *.a *.s\n");
			fprintf(mf, "run: $(EE_BIN)\n\tps2client -h 192.168.1.10 execee host:$(EE_BIN)\n\n");
			fprintf(mf, "include $(PS2SDK)/samples/Makefile.pref\ninclude $(PS2SDK)/samples/Makefile.eeglobal_cpp\n");
			break;
		case 5: // PLATFORM_PSP
			fprintf(mf, "BUILD_PRX = 1\nTARGET = %s\nOBJS = main.o\nINCDIR = ../../../../include\n", base);
			fprintf(mf, "CFLAGS = -O2 -G0 -Wall -DPLATFORM_PSP\nCXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti\nASFLAGS = $(CFLAGS)\n");
			fprintf(mf, "LIBDIR = ../../../../lib\nLIBS = -lraylib -lpng -lz -lglut -lGLU -lGL -lpspvfpu\n");
			fprintf(mf, "EXTRA_TARGETS = EBOOT.PBP\nPSP_EBOOT_TITLE = %s\nPSPSDK = $(shell psp-config --pspsdk-path)\ninclude $(PSPSDK)/lib/build.mak\n", base);
			break;

		case 6: // PLATFORM_PSP_SDL
			fprintf(mf, "BUILD_PRX = 1\nTARGET = %s\nOBJS = main.o\nINCDIR = ../../../../include\n", base);
			fprintf(mf, "CFLAGS = -O2 -G0 -Wall -DPLATFORM_PSP_SDL\nCXXFLAGS = $(CFLAGS) -fno-exceptions -fno-rtti\nASFLAGS = $(CFLAGS)\n");
			fprintf(mf, "LIBDIR = ../../../../lib\nLIBS = -lraylib -lpng -lz -lSDL2 -lGL -lpspgu -lpspvfpu -lpspaudio -lpspvram -lpsphprm\n");
			fprintf(mf, "EXTRA_TARGETS = EBOOT.PBP\nPSP_EBOOT_TITLE = %s\nPSPSDK = $(shell psp-config --pspsdk-path)\ninclude $(PSPSDK)/lib/build.mak\n", base);
			break;

		case 7: // PLATFORM_VITA (Makefile wrapper + CMakeLists.txt)
		{
			fprintf(mf, "all:\n\tmkdir -p build && cd build && cmake .. && $(MAKE)\nclean:\n\trm -rf build\n");
			char cm_path[256];
			snprintf(cm_path, sizeof(cm_path), "%s/CMakeLists.txt", plat_dir);
			FILE *cf = fopen(cm_path, "w");
			if (cf)
			{
				fprintf(cf, "cmake_minimum_required(VERSION 3.10)\nset(CMAKE_TOOLCHAIN_FILE \"$ENV{VITASDK}/share/vita.toolchain.cmake\" CACHE PATH \"\")\n");
				fprintf(cf, "project(%s)\ninclude(\"$ENV{VITASDK}/share/vita.cmake\" REQUIRED)\n", base);
				fprintf(cf, "set(CMAKE_C_FLAGS \"${CMAKE_C_FLAGS} -DVITA -DPLATFORM_VITA -DGRAPHICS_API_OPENGL_ES2\")\n");
				fprintf(cf, "include_directories(../../../../include)\nlink_directories(../../../../lib)\nadd_executable(${PROJECT_NAME} main.c)\n");
				fprintf(cf, "target_link_libraries(${PROJECT_NAME} raylib pib libScePiglet_stub SceShaccCg_stub SceGxm_stub SceDisplay_stub SceCtrl_stub SceTouch_stub pthread m)\n");
				fprintf(cf, "vita_create_self(eboot.bin ${PROJECT_NAME} UNSAFE NOSTRIP)\nvita_create_vpk(${PROJECT_NAME}.vpk RYLB00001 eboot.bin NAME \"%s\")\n", base);
				fclose(cf);
			}
			break;
		}

		case 8: // PLATFORM_ORBIS (PS4)
			fprintf(mf, "target ?= ps4_elf_sce\nTargetFile = %s.elf\ninclude $(ORBISDEV)/make/ps4sdk.mk\n", base);
			fprintf(mf, "IncludePath += -I../../../../include -I$(ORBISDEV)/usr/include/orbis\n");
			fprintf(mf, "LinkerFlags += -L../../../../lib -lraylib -lorbisLink -lScePigletv2VSH_stub -lSceVideoOut_stub -lScePad_stub -lSceAudioOut_stub -lSceSystemService_stub -lSceSysmodule_stub -lkernel_stub -lSceLibcInternal_stub\n");
			break;

		case 9: // PLATFORM_PROSPERO (PS5)
			fprintf(mf, "target ?= prospero_elf\nTargetFile = %s.elf\ninclude $(PROSPERODEV)/make/prosperosdk.mk\n", base);
			fprintf(mf, "IncludePath += -I../../../../include\n");
			fprintf(mf, "LinkerFlags += -L../../../../lib -lraylib -lprospero -lkernel_sys_stub -lSceLibcInternal_stub -lSceSysmodule_stub -lSceSystemService_stub -lScePad_stub -lSceVideoOut_stub -lSceAudioOut_stub\n");
			break;
	}

	fclose(mf);
}

static const char *CTypeName(PinType t)
{
	switch (t)
	{
		case TYPE_INT:    return "int";
		case TYPE_FLOAT:  return "float";
		case TYPE_BOOL:   return "bool";
		case TYPE_VEC2:   return "Vector2";
		case TYPE_VEC3:   return "Vector3";
		case TYPE_COLOR:  return "Color";
		case TYPE_RECT:   return "Rectangle";
		case TYPE_TEX:    return "Texture2D";
		case TYPE_FONT:   return "Font";
		case TYPE_CAM2D:  return "Camera2D";
		case TYPE_CAM3D:  return "Camera3D";
		case TYPE_STRING: return "const char *";
		default:          return "int";
	}
}

static void EmitLiteral(FILE *f, Pin *p)
{
	switch (p->type)
	{
		case TYPE_INT:    fprintf(f, "%d", p->val.i); break;
		case TYPE_FLOAT:  fprintf(f, "%.3ff", p->val.f); break;
		case TYPE_BOOL:   fprintf(f, "%s", p->val.b ? "true" : "false"); break;
		case TYPE_VEC2:   fprintf(f, "(Vector2){ %.2ff, %.2ff }", p->val.v2.x, p->val.v2.y); break;
		case TYPE_VEC3:   fprintf(f, "(Vector3){ %.2ff, %.2ff, %.2ff }", p->val.v3.x, p->val.v3.y, p->val.v3.z); break;
		case TYPE_RECT:   fprintf(f, "(Rectangle){ %.2ff, %.2ff, %.2ff, %.2ff }", p->val.rect.x, p->val.rect.y, p->val.rect.width, p->val.rect.height); break;
		case TYPE_COLOR:  fprintf(f, "(Color){ %d, %d, %d, %d }", p->val.col.r, p->val.col.g, p->val.col.b, p->val.col.a); break;
		case TYPE_STRING: fprintf(f, "\"%s\"", p->val.str); break;
		default:          fprintf(f, "(%s){0}", CTypeName(p->type)); break;
	}
}

static void EmitDataNode(FILE *f, Graph *g, Node *n, bool *emitted)
{
	int idx = (int)(n - g->nodes);
	if (emitted[idx]) return;
	emitted[idx] = true;

	for (int i = 0; i < n->in_count; i++)
	{
		if (n->in[i].type == TYPE_EXEC) continue;
		for (int l = 0; l < g->l_count; l++)
		{
			if (g->links[l].end.value_c == n->in[i].id.value_c)
			{
				Node *src = NULL;
				FindPin(g, g->links[l].start, &src);
				if (src && !src->def->is_exec) EmitDataNode(f, g, src, emitted);
				break;
			}
		}
	}

	if (n->out_count > 0)
	{
		fprintf(f, "\t\t%s v_%llu = %s(",
				CTypeName(n->out[0].type),
				(unsigned long long)n->id.value_c,
				n->def->name);

		for (int i = 0; i < n->in_count; i++)
		{
			if (i > 0) fprintf(f, ", ");
			Node *src = NULL;
			for (int l = 0; l < g->l_count; l++)
			{
				if (g->links[l].end.value_c == n->in[i].id.value_c)
				{
					FindPin(g, g->links[l].start, &src);
					break;
				}
			}
			if (src) fprintf(f, "v_%llu", (unsigned long long)src->id.value_c);
			else EmitLiteral(f, &n->in[i]);
		}
		fprintf(f, ");\n");
	}
}

static void EmitExecChain(FILE *f, Graph *g, Node *curr, bool *emitted, int indent)
{
	char pad[16];
	int tabs = indent;
	if (tabs > 14) tabs = 14;
	memset(pad, '\t', tabs);
	pad[tabs] = '\0';

	while (curr)
	{
		if (strcmp(curr->def->name, "IfDefined") == 0)
		{
			Node *true_node = NULL;
			Node *false_node = NULL;
			for (int l = 0; l < g->l_count; l++)
			{
				if (g->links[l].start.value_c == curr->out[0].id.value_c)
				{
					FindPin(g, g->links[l].end, &true_node);
				}
				if (curr->out_count > 1 && g->links[l].start.value_c == curr->out[1].id.value_c)
				{
					FindPin(g, g->links[l].end, &false_node);
				}
			}
			fprintf(f, "%s#if defined(%s)\n", pad, curr->in[1].val.str);
			if (true_node) EmitExecChain(f, g, true_node, emitted, indent + 1);
			if (false_node)
			{
				fprintf(f, "%s#else\n", pad);
				EmitExecChain(f, g, false_node, emitted, indent + 1);
			}
			fprintf(f, "%s#endif\n", pad);
			return;
		}

		if (strcmp(curr->def->name, "OnFrame") != 0)
		{
			for (int in_i = 0; in_i < curr->in_count; in_i++)
			{
				if (curr->in[in_i].type == TYPE_EXEC) continue;
				for (int l = 0; l < g->l_count; l++)
				{
					if (g->links[l].end.value_c == curr->in[in_i].id.value_c)
					{
						Node *src = NULL;
						FindPin(g, g->links[l].start, &src);
						if (src && !src->def->is_exec) EmitDataNode(f, g, src, emitted);
						break;
					}
				}
			}
			fprintf(f, "%s%s(", pad, curr->def->name);
			int arg_idx = 0;
			for (int in_i = 0; in_i < curr->in_count; in_i++)
			{
				if (curr->in[in_i].type == TYPE_EXEC) continue;
				if (arg_idx++ > 0) fprintf(f, ", ");
				Node *src = NULL;
				for (int l = 0; l < g->l_count; l++)
				{
					if (g->links[l].end.value_c == curr->in[in_i].id.value_c)
					{
						FindPin(g, g->links[l].start, &src);
						break;
					}
				}
				if (src) fprintf(f, "v_%llu", (unsigned long long)src->id.value_c);
				else EmitLiteral(f, &curr->in[in_i]);
			}
			fprintf(f, ");\n");
		}

		Node *next = NULL;
		for (int o = 0; o < curr->out_count; o++)
		{
			if (curr->out[o].type != TYPE_EXEC) continue;
			for (int l = 0; l < g->l_count; l++)
			{
				if (g->links[l].start.value_c == curr->out[o].id.value_c)
				{
					FindPin(g, g->links[l].end, &next);
					break;
				}
			}
		}
		curr = next;
	}
}
static void EmitCCodeToStream(FILE *f, Graph *g, const char *base, int target_idx)
{
	const ConsoleTargetInfo *tinfo = &CONSOLE_TARGETS[target_idx];
	fprintf(f, "/* Auto-generated raylib4Consoles 6.0 C code (%s - %s) */\n", base, tinfo->platform_define);

	switch (target_idx)
	{
		case 2: // PLATFORM_NINTENDO64
			fprintf(f, "#include <libdragon.h>\n#include <GL/gl.h>\n#include <GL/glu.h>\n#include <raylib.h>\n#include <raymath.h>\n#include <rlgl.h>\n\n");
			fprintf(f, "static bool flag = true;\n\n");
			fprintf(f, "static void updateController(void)\n");
			fprintf(f, "{\n");
			fprintf(f, "\tjoypad_poll();\n");
			fprintf(f, "\tjoypad_buttons_t pressed = joypad_get_buttons_pressed(JOYPAD_PORT_1);\n");
			fprintf(f, "\tif (pressed.start)\n");
			fprintf(f, "\t{\n");
			fprintf(f, "\t\tflag = false;\n");
			fprintf(f, "\t}\n");
			fprintf(f, "}\n\n");
			break;

		case 5: // PLATFORM_PSP
		case 6: // PLATFORM_PSP_SDL
			fprintf(f, "#include <pspkernel.h>\n#include <pspdisplay.h>\n#include <pspdebug.h>\n#include <pspctrl.h>\n#include <stdlib.h>\n#include <stdio.h>\n#include <raylib.h>\n#include <raymath.h>\n\n");
			fprintf(f, "PSP_MODULE_INFO(\"%s\", 0, 1, 1);\nPSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);\n\n", base);
			fprintf(f, "static SceCtrlData pad;\nstatic bool flag = true;\n\n");
			fprintf(f, "static void updateController(void)\n");
			fprintf(f, "{\n");
			fprintf(f, "\tsceCtrlReadBufferPositive(&pad, 1);\n");
			fprintf(f, "\tif (pad.Buttons & PSP_CTRL_START)\n");
			fprintf(f, "\t{\n");
			fprintf(f, "\t\tflag = false;\n");
			fprintf(f, "\t}\n");
			fprintf(f, "}\n\n");
			break;

		case 7: // PLATFORM_VITA
			fprintf(f, "#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <vitasdk.h>\n#include <pib.h>\n#include <raylib.h>\n#include <raymath.h>\n\n");
			fprintf(f, "extern uint32_t sceLibcHeapSize = 2194304;\nstatic SceCtrlData pad;\nstatic bool flag = true;\n\n");
			fprintf(f, "static void updateController(void)\n");
			fprintf(f, "{\n");
			fprintf(f, "\tmemset(&pad, 0, sizeof(SceCtrlData));\n");
			fprintf(f, "\tsceCtrlPeekBufferPositive(0, &pad, 1);\n");
			fprintf(f, "\tif (pad.buttons & SCE_CTRL_START)\n");
			fprintf(f, "\t{\n");
			fprintf(f, "\t\tflag = false;\n");
			fprintf(f, "\t}\n");
			fprintf(f, "}\n\n");
			break;

		case 8: // PLATFORM_ORBIS (PS4)
			fprintf(f, "#include <orbisdev.h>\n#include <orbislink.h>\n#include <signal.h>\n#include <unistd.h>\n#include <raylib.h>\n#include <raymath.h>\n\n");
			fprintf(f, "static bool flag = true;\nstatic OrbisPadConfig *confPad;\n\n");
			fprintf(f, "static void updateController(void)\n");
			fprintf(f, "{\n");
			fprintf(f, "\tif (orbisPadUpdate() == 0)\n");
			fprintf(f, "\t{\n");
			fprintf(f, "\t\tif (orbisPadGetButtonPressed(ORBISPAD_TRIANGLE))\n");
			fprintf(f, "\t\t{\n");
			fprintf(f, "\t\t\tflag = false;\n");
			fprintf(f, "\t\t}\n");
			fprintf(f, "\t}\n");
			fprintf(f, "}\n\n");
			fprintf(f, "static bool initApp(void)\n");
			fprintf(f, "{\n");
			fprintf(f, "\tif (orbisLinkLoadModule(SCE_SYSMODULE_INTERNAL_PAD) == ORBISLINK_OK)\n");
			fprintf(f, "\t{\n");
			fprintf(f, "\t\tif (orbisPadInit() == 1)\n");
			fprintf(f, "\t\t{\n");
			fprintf(f, "\t\t\tconfPad = orbisPadGetConf();\n");
			fprintf(f, "\t\t\treturn true;\n");
			fprintf(f, "\t\t}\n");
			fprintf(f, "\t}\n");
			fprintf(f, "\treturn false;\n");
			fprintf(f, "}\n\n");
			fprintf(f, "static void finishApp(void)\n");
			fprintf(f, "{\n");
			fprintf(f, "\torbisPadFinish();\n");
			fprintf(f, "\tfinishOrbisLinkApp();\n");
			fprintf(f, "\tkill(getpid(), SIGTERM);\n");
			fprintf(f, "}\n\n");
			break;

		case 1: // PLATFORM_DREAMCAST
		case 3: // PLATFORM_GAMECUBE
		case 4: // PLATFORM_PLAYSTATION2
			fprintf(f, "#include <raylib.h>\n#include <raymath.h>\n\n");
			fprintf(f, "static bool flag = true;\n\n");
			fprintf(f, "static void updateController(void)\n");
			fprintf(f, "{\n");
			fprintf(f, "\tif (!IsGamepadAvailable(0))\n");
			fprintf(f, "\t{\n");
			fprintf(f, "\t\treturn;\n");
			fprintf(f, "\t}\n");
			fprintf(f, "\tif (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT))\n");
			fprintf(f, "\t{\n");
			fprintf(f, "\t\tflag = false;\n");
			fprintf(f, "\t}\n");
			fprintf(f, "}\n\n");
			break;

		default: // PLATFORM_DESKTOP / PLATFORM_PROSPERO
			fprintf(f, "#include <raylib.h>\n#include <raymath.h>\n\n");
			break;
	}

	fprintf(f, "int main(void)\n");
	fprintf(f, "{\n");
	fprintf(f, "\tconst int screenWidth = %d;\n", tinfo->width);
	fprintf(f, "\tconst int screenHeight = %d;\n\n", tinfo->height);
	if (target_idx == 7)
	{
		fprintf(f, "\tsceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);\n");
	}
	fprintf(f, "\tInitWindow(screenWidth, screenHeight, \"%s - %s\");\n", base, tinfo->platform_define);
	if (target_idx == 8)
	{
		fprintf(f, "\tflag = initApp();\n");
		fprintf(f, "\tif (!flag)\n");
		fprintf(f, "\t{\n");
		fprintf(f, "\t\tfinishApp();\n");
		fprintf(f, "\t}\n");
	}
	fprintf(f, "\tSetTargetFPS(60);\n\n");

	if (target_idx == 0 || target_idx == 9)
	{
		fprintf(f, "\twhile (!WindowShouldClose())\n");
		fprintf(f, "\t{\n");
	}
	else
	{
		fprintf(f, "\twhile (flag)\n");
		fprintf(f, "\t{\n");
		fprintf(f, "\t\tupdateController();\n");
	}

	fprintf(f, "\t\tBeginDrawing();\n");

	bool emitted[MAX_NODES] = { false };
	for (int i = 0; i < g->n_count; i++)
	{
		if (!g->nodes[i].is_group && strcmp(g->nodes[i].def->name, "OnFrame") == 0)
		{
			EmitExecChain(f, g, &g->nodes[i], emitted, 2);
		}
	}

	fprintf(f, "\t\tEndDrawing();\n");
	fprintf(f, "\t}\n\n");
	fprintf(f, "\tCloseWindow();\n");
	if (target_idx == 7)
	{
		fprintf(f, "\tsceKernelExitProcess(0);\n");
	}
	if (target_idx == 8)
	{
		fprintf(f, "\tfinishApp();\n");
	}
	fprintf(f, "\treturn 0;\n");
	fprintf(f, "}\n");
}

static bool ExportToC(Graph *g, const char *graph_filename, int target_idx)
{
	if (target_idx < 0 || target_idx >= NUM_CONSOLE_TARGETS) target_idx = 0;
	const ConsoleTargetInfo *tinfo = &CONSOLE_TARGETS[target_idx];
	const char *raw_base = GetFileNameWithoutExt(graph_filename);
	const char *base = (raw_base && raw_base[0]) ? raw_base : "exported_scene";

	char scene_dir[256];
	char plat_dir[256];
	char c_path[256];
	MakeDirectory("export");
	snprintf(scene_dir, sizeof(scene_dir), "export/%s", base);
	MakeDirectory(scene_dir);
	snprintf(plat_dir, sizeof(plat_dir), "%s/%s", scene_dir, tinfo->platform_define);
	MakeDirectory(plat_dir);
	snprintf(c_path, sizeof(c_path), "%s/main.c", plat_dir);

	FILE *f = fopen(c_path, "w");
	if (!f) return false;
	EmitCCodeToStream(f, g, base, target_idx);
	fclose(f);

	WriteConsoleProjectFiles(plat_dir, base, target_idx);
	return true;
}

static void RunChain(Graph *g, Node *curr)
{
	while (curr)
	{
		EvalInputs(curr, g);
		if (curr->def && curr->def->fn) curr->def->fn(curr, g);

		int out_pin_idx = 0;
		if (strcmp(curr->def->name, "IfDefined") == 0)
		{
			const char *cur = CONSOLE_TARGETS[g_active_target].platform_define;
			bool cond = (strcmp(curr->in[1].val.str, cur) == 0);
			out_pin_idx = cond ? 0 : 1;
		}

		Node *next = NULL;
		if (out_pin_idx < curr->out_count && curr->out[out_pin_idx].type == TYPE_EXEC)
		{
			for (int l = 0; l < g->l_count; l++)
			{
				if (g->links[l].start.value_c == curr->out[out_pin_idx].id.value_c)
				{
					FindPin(g, g->links[l].end, &next);
					break;
				}
			}
		}
		curr = next;
	}
}
int main(void)
{
	SetConfigFlags(FLAG_WINDOW_RESIZABLE);
	InitWindow(1440, 820, "raylib4Consoles 6.0 - Node Engine");
	SetTargetFPS(60);

	AddNodeDef((NodeDef){ "OnFrame", "Core", true, Fn_OnFrame, {{0}}, 0, {{ "Exec", TYPE_EXEC, {0} }}, 1 });

	NodeDef def_ifdef =
	{
		"IfDefined", "Preprocessor", true, Fn_IfDefined,
		{{ "Exec", TYPE_EXEC, {0} }, { "Define", TYPE_STRING, {0} }}, 2,
		{{ "True", TYPE_EXEC, {0} }, { "False", TYPE_EXEC, {0} }}, 2
	};
	strcpy(def_ifdef.in_desc[1].def.str, "PLATFORM_PSP");
	AddNodeDef(def_ifdef);

	NodeDef def_isdef =
	{
		"IsPlatformDefined", "Preprocessor", false, Fn_IsPlatformDefined,
		{{ "Define", TYPE_STRING, {0} }}, 1,
		{{ "Defined", TYPE_BOOL, {0} }}, 1
	};
	strcpy(def_isdef.in_desc[0].def.str, "PLATFORM_PSP");
	AddNodeDef(def_isdef);

	RegisterGeneratedNodes();

	rlImGuiSetup(true);
	ImGuiIO *io = igGetIO_Nil();
	ImFontAtlas_Clear(io->Fonts);
	ImFontAtlas_AddFontDefaultVector(io->Fonts, NULL);

	Config *cfg = ax_NodeEditor_Config_Config_Config();
	EditorContext *editor = ax_NodeEditor_CreateEditor(cfg);
	ax_NodeEditor_SetCurrentEditor(editor);

	int export_target = 0;
	g_active_target = 0;
	RenderTexture2D viewport = LoadRenderTexture(CONSOLE_TARGETS[0].width, CONSOLE_TARGETS[0].height);
	Graph g = { .next_id = 1 };

	Node *n_frame = SpawnNodeByName(&g, "OnFrame", (ImVec2){ 40, 120 });
	Node *n_clear = SpawnNodeByName(&g, "ClearBackground", (ImVec2){ 220, 120 });
	Node *n_circ  = SpawnNodeByName(&g, "DrawCircleV", (ImVec2){ 460, 120 });

	if (n_clear) n_clear->in[1].val.col = DARKGRAY;
	if (n_circ)
	{
		n_circ->in[1].val.v2 = (Vector2){ 400.0f, 300.0f };
		n_circ->in[2].val.f = 45.0f;
		n_circ->in[3].val.col = SKYBLUE;
	}

	if (n_frame && n_clear) g.links[g.l_count++] = (Link){ LINK_ID(g.next_id++), n_frame->out[0].id, n_clear->in[0].id };
	if (n_clear && n_circ)  g.links[g.l_count++] = (Link){ LINK_ID(g.next_id++), n_clear->out[0].id, n_circ->in[0].id };

	ImVec2 pop_pos = { 0, 0 };
	NodeId_c ctx_node = { 0 };
	LinkId_c ctx_link = { 0 };
	char search_buf[64] = "";
	bool focus_search = false;
	char file_name[64] = "scene1.graph";
	char status_msg[128] = "";

	while (!WindowShouldClose())
	{
		g_active_target = export_target;
		BeginTextureMode(viewport);
		for (int i = 0; i < g.n_count; i++)
		{
			if (!g.nodes[i].is_group && strcmp(g.nodes[i].def->name, "OnFrame") == 0)
			{
				RunChain(&g, &g.nodes[i]);
			}
		}
		EndTextureMode();

		BeginDrawing();
		ClearBackground((Color){ 18, 18, 22, 255 });
		rlImGuiBegin();

		igSetNextWindowPos((ImVec2){ 920, 20 }, ImGuiCond_FirstUseEver, (ImVec2){0,0});
		igSetNextWindowSize((ImVec2){ 500, 760 }, ImGuiCond_FirstUseEver);
		char vp_title[96];
		snprintf(vp_title, sizeof(vp_title), "Preview (%dx%d - %s)",
				 CONSOLE_TARGETS[export_target].width, CONSOLE_TARGETS[export_target].height,
				 CONSOLE_TARGETS[export_target].platform_define);
		igBegin(vp_title, NULL, 0);
		if (igBeginTabBar("PreviewTabs", 0))
		{
			if (igBeginTabItem("Viewport", NULL, 0))
			{
				rlImGuiImageRenderTextureFit(&viewport, true);
				igEndTabItem();
			}

			if (igBeginTabItem("main.c", NULL, 0))
			{
				char *c_buf = NULL;
				size_t c_sz = 0;
				FILE *mem = open_memstream(&c_buf, &c_sz);
				if (mem)
				{
					const char *raw_base = GetFileNameWithoutExt(file_name);
					const char *base = (raw_base && raw_base[0]) ? raw_base : "exported_scene";
					EmitCCodeToStream(mem, &g, base, export_target);
					fclose(mem);
				}
				if (c_buf)
				{
					if (igButton("Copy C Code", (ImVec2){ 0, 0 }))
					{
						SetClipboardText(c_buf);
						snprintf(status_msg, sizeof(status_msg), "Copied main.c to clipboard");
					}
					igInputTextMultiline("##c_preview", c_buf, c_sz + 1, (ImVec2){ -1.0f, -1.0f },
										 ImGuiInputTextFlags_ReadOnly, NULL, NULL);
					free(c_buf);
				}
				igEndTabItem();
			}

			if (igBeginTabItem("Makefile / CMake", NULL, 0))
			{
				static int cached_target = -1;
				static char cached_base[64] = "";
				static char cached_build_text[8192] = "";

				const char *raw_base = GetFileNameWithoutExt(file_name);
				const char *base = (raw_base && raw_base[0]) ? raw_base : "exported_scene";

				if (cached_target != export_target || strcmp(cached_base, base) != 0)
				{
					cached_target = export_target;
					snprintf(cached_base, sizeof(cached_base), "%s", base);
					cached_build_text[0] = '\0';

					SetTraceLogLevel(LOG_WARNING);
					MakeDirectory("export/.tmp_preview");
					WriteConsoleProjectFiles("export/.tmp_preview", base, export_target);

					const char *f_to_read = (export_target == 7)
						? "export/.tmp_preview/CMakeLists.txt"
						: "export/.tmp_preview/Makefile";
					char *mk_txt = LoadFileText(f_to_read);
					if (mk_txt)
					{
						snprintf(cached_build_text, sizeof(cached_build_text), "%s", mk_txt);
						UnloadFileText(mk_txt);
					}
					SetTraceLogLevel(LOG_INFO);
				}

				if (igButton("Copy Build File", (ImVec2){ 0, 0 }))
				{
					SetClipboardText(cached_build_text);
					snprintf(status_msg, sizeof(status_msg), "Copied %s to clipboard",
							 (export_target == 7) ? "CMakeLists.txt" : "Makefile");
				}
				igInputTextMultiline("##mk_preview", cached_build_text, sizeof(cached_build_text),
									 (ImVec2){ -1.0f, -1.0f }, ImGuiInputTextFlags_ReadOnly, NULL, NULL);
				igEndTabItem();
			}

			igEndTabBar();
		}
		igEnd();

		igSetNextWindowPos((ImVec2){ 20, 20 }, ImGuiCond_FirstUseEver, (ImVec2){0,0});
		igSetNextWindowSize((ImVec2){ 880, 760 }, ImGuiCond_FirstUseEver);
		char win_title[128];
		snprintf(win_title, sizeof(win_title), "raylib4Consoles 6.0 Node Graph (%d nodes) - Right Click", NUM_DEFS);
		igBegin(win_title, NULL, 0);

		if (igButton("Clear", (ImVec2){ 0, 0 }))
		{
			ClearGraph(&g, true);
			snprintf(status_msg, sizeof(status_msg), "Graph cleared");
		}
		igSameLine(0, 6);
		igPushItemWidth(130.0f);
		igInputText("##fname", file_name, sizeof(file_name), 0, NULL, NULL);
		igPopItemWidth();
		igSameLine(0, 6);
		if (igButton("Save", (ImVec2){ 0, 0 }))
		{
			if (SaveGraph(&g, file_name)) snprintf(status_msg, sizeof(status_msg), "Saved: graphs/%s", file_name);
			else snprintf(status_msg, sizeof(status_msg), "Failed to save");
		}
		igSameLine(0, 6);
		if (igButton("Load", (ImVec2){ 0, 0 }))
		{
			if (LoadGraph(&g, file_name)) snprintf(status_msg, sizeof(status_msg), "Loaded: graphs/%s", file_name);
			else snprintf(status_msg, sizeof(status_msg), "Not found: graphs/%s", file_name);
		}
		igSameLine(0, 6);
		if (igButton("Files...", (ImVec2){ 0, 0 }))
		{
			MakeDirectory("graphs");
			igOpenPopup_Str("GraphFilesPopup", 0);
		}
		igSameLine(0, 8);
		igPushItemWidth(185.0f);
		if (igBeginCombo("##target", CONSOLE_TARGETS[export_target].label, 0))
		{
			for (int t = 0; t < NUM_CONSOLE_TARGETS; t++)
			{
				if (igSelectable_Bool(CONSOLE_TARGETS[t].label, export_target == t, 0, (ImVec2){0,0}))
				{
					export_target = t;
					g_active_target = t;
					UnloadRenderTexture(viewport);
					viewport = LoadRenderTexture(CONSOLE_TARGETS[t].width, CONSOLE_TARGETS[t].height);
				}
			}
			igEndCombo();
		}
		igPopItemWidth();
		igSameLine(0, 6);
		if (igButton("Export C", (ImVec2){ 0, 0 }))
		{
			if (ExportToC(&g, file_name, export_target))
			{
				snprintf(status_msg, sizeof(status_msg), "Exported: export/%s/%s/",
						 GetFileNameWithoutExt(file_name), CONSOLE_TARGETS[export_target].platform_define);
			}
			else
			{
				snprintf(status_msg, sizeof(status_msg), "Failed to export");
			}
		}

		if (igBeginPopup("GraphFilesPopup", 0))
		{
			FilePathList files = LoadDirectoryFiles("graphs");
			if (files.count == 0) igTextDisabled("(graphs/ is empty)");
			else
			{
				for (unsigned int i = 0; i < files.count; i++)
				{
					const char *base = GetFileName(files.paths[i]);
					if (igMenuItem_Bool(base, NULL, false, true))
					{
						snprintf(file_name, sizeof(file_name), "%s", base);
						if (LoadGraph(&g, file_name)) snprintf(status_msg, sizeof(status_msg), "Loaded: graphs/%s", file_name);
					}
				}
			}
			UnloadDirectoryFiles(files);
			igEndPopup();
		}

		if (status_msg[0])
		{
			igSameLine(0, 10);
			igTextColored((ImVec4){ 0.4f, 0.9f, 0.5f, 1.0f }, "%s", status_msg);
		}

		ax_NodeEditor_Begin("RaylibGraph", (ImVec2){ 0, 0 });
		for (int i = 0; i < g.n_count; i++)
		{
			Node *n = &g.nodes[i];
			if (n->needs_pos)
			{
				ax_NodeEditor_SetNodePosition(n->id, n->pos);
				n->needs_pos = false;
			}

			if (n->is_group)
			{
				ax_NodeEditor_BeginNode(n->id);
				igText("Resizable Group");
				ax_NodeEditor_Group((ImVec2){ 320.0f, 220.0f });
				ax_NodeEditor_EndNode();
				continue;
			}

			ax_NodeEditor_BeginNode(n->id);
			char title[96];
			snprintf(title, sizeof(title), "[%s] %s", n->def->cat, n->def->name);
			igTextColored(n->def->is_exec ? (ImVec4){0.4f,0.8f,1,1} : (ImVec4){0.5f,1,0.6f,1}, "%s", title);

			float max_out_w = 0.0f;
			for (int j = 0; j < n->out_count; j++)
			{
				char lbl[64];
				snprintf(lbl, sizeof(lbl), "%s >", n->out[j].name);
				ImVec2 sz = igCalcTextSize(lbl, NULL, false, -1.0f);
				if (sz.x > max_out_w) max_out_w = sz.x;
			}

			if (n->in_count > 0)
			{
				igBeginGroup();
				for (int j = 0; j < n->in_count; j++)
				{
					Pin *p = &n->in[j];
					ax_NodeEditor_BeginPin(p->id, Input);
					igTextColored(GetPinColor(p->type), "o %s", p->name);
					ax_NodeEditor_EndPin();

					if (p->type != TYPE_EXEC && !IsPinConnected(&g, p->id))
					{
						igSameLine(0, 8);
						igPushID_Int((int)p->id.value_c);
						igPushItemWidth(120.0f);
						if (p->type == TYPE_FLOAT)  igDragFloat("##v", &p->val.f, 0.5f, -5000, 5000, "%.2f", 0);
						if (p->type == TYPE_INT)    igDragInt("##v", &p->val.i, 1.0f, -5000, 5000, "%d", 0);
						if (p->type == TYPE_BOOL)   igCheckbox("##v", &p->val.b);
						if (p->type == TYPE_VEC2)   igDragFloat2("##v", (float*)&p->val.v2, 1.0f, -5000, 5000, "%.0f", 0);
						if (p->type == TYPE_VEC3)   igDragFloat3("##v", (float*)&p->val.v3, 0.5f, -5000, 5000, "%.1f", 0);
						if (p->type == TYPE_RECT)   igDragFloat4("##v", (float*)&p->val.rect, 1.0f, -5000, 5000, "%.0f", 0);
						if (p->type == TYPE_STRING) igInputText("##v", p->val.str, 128, 0, NULL, NULL);
						if (p->type == TYPE_COLOR)
						{
							float c[4] = { p->val.col.r/255.f, p->val.col.g/255.f, p->val.col.b/255.f, 1.0f };
							if (igColorEdit4("##v", c, ImGuiColorEditFlags_NoInputs))
							{
								p->val.col = (Color){ c[0]*255, c[1]*255, c[2]*255, 255 };
							}
						}
						igPopItemWidth();
						igPopID();
					}
				}
				igEndGroup();
			}

			ImVec2 title_sz = igCalcTextSize(title, NULL, false, -1.0f);
			ImVec2 in_sz = n->in_count > 0 ? igGetItemRectSize() : (ImVec2){0,0};
			float gap = 28.0f;
			float total_w = in_sz.x + (n->in_count > 0 && n->out_count > 0 ? gap : 0.0f) + max_out_w;
			if (title_sz.x > total_w) gap += (title_sz.x - total_w);

			if (n->in_count > 0 && n->out_count > 0)
			{
				igSameLine(0, gap);
			}
			else if (n->in_count == 0 && n->out_count > 0 && title_sz.x > max_out_w)
			{
				igDummy((ImVec2){ title_sz.x - max_out_w, 0.0f });
				igSameLine(0, 0.0f);
			}

			if (n->out_count > 0)
			{
				igBeginGroup();
				for (int j = 0; j < n->out_count; j++)
				{
					Pin *p = &n->out[j];
					char lbl[64];
					snprintf(lbl, sizeof(lbl), "%s >", p->name);
					ImVec2 sz = igCalcTextSize(lbl, NULL, false, -1.0f);
					if (max_out_w > sz.x)
					{
						igDummy((ImVec2){ max_out_w - sz.x, 0.0f });
						igSameLine(0, 0.0f);
					}
					ax_NodeEditor_BeginPin(p->id, Output);
					igTextColored(GetPinColor(p->type), "%s", lbl);
					ax_NodeEditor_EndPin();
				}
				igEndGroup();
			}
			ax_NodeEditor_EndNode();
		}

		for (int i = 0; i < g.l_count; i++)
		{
			Pin *sp = FindPin(&g, g.links[i].start, NULL);
			ImVec4 col = sp ? GetPinColor(sp->type) : (ImVec4){1,1,1,1};
			ax_NodeEditor_Link(g.links[i].id, g.links[i].start, g.links[i].end, col, sp && sp->type == TYPE_EXEC ? 3.5f : 2.0f);
		}

		if (ax_NodeEditor_BeginCreate((ImVec4){1,1,1,1}, 2.0f))
		{
			PinId_c p1, p2;
			if (ax_NodeEditor_QueryNewLink_Vec4(&p1, &p2, (ImVec4){0.2f,1,0.2f,1}, 3.0f))
			{
				Pin *pin1 = FindPin(&g, p1, NULL);
				Pin *pin2 = FindPin(&g, p2, NULL);
				if (pin1 && pin2 && pin1 != pin2 && pin1->is_out != pin2->is_out && pin1->type == pin2->type)
				{
					if (ax_NodeEditor_AcceptNewItem_Vec4(GetPinColor(pin1->type), 3.0f) && g.l_count < MAX_LINKS)
					{
						g.links[g.l_count++] = (Link){ LINK_ID(g.next_id++), pin1->is_out ? p1 : p2, pin1->is_out ? p2 : p1 };
					}
				}
				else
				{
					ax_NodeEditor_RejectNewItem_Vec4((ImVec4){1,0.2f,0.2f,1}, 3.0f);
				}
			}
		}
		ax_NodeEditor_EndCreate();

		if (ax_NodeEditor_BeginDelete())
		{
			LinkId_c dl;
			NodeId_c dn;
			while (ax_NodeEditor_QueryDeletedLink(&dl, NULL, NULL))
			{
				if (ax_NodeEditor_AcceptDeletedItem(true))
				{
					for (int i = 0; i < g.l_count; i++)
					{
						if (g.links[i].id.value_c == dl.value_c)
						{
							g.links[i] = g.links[--g.l_count];
							break;
						}
					}
				}
			}
			while (ax_NodeEditor_QueryDeletedNode(&dn))
			{
				if (ax_NodeEditor_AcceptDeletedItem(true))
				{
					for (int i = 0; i < g.n_count; i++)
					{
						if (g.nodes[i].id.value_c == dn.value_c)
						{
							g.nodes[i] = g.nodes[--g.n_count];
							break;
						}
					}
				}
			}
		}
		ax_NodeEditor_EndDelete();

		ax_NodeEditor_Suspend();
		if (ax_NodeEditor_ShowNodeContextMenu(&ctx_node)) igOpenPopup_Str("NodeMenu", 0);
		else if (ax_NodeEditor_ShowLinkContextMenu(&ctx_link)) igOpenPopup_Str("LinkMenu", 0);
		else if (ax_NodeEditor_ShowBackgroundContextMenu())
		{
			igOpenPopup_Str("AddNode", 0);
			pop_pos = ax_NodeEditor_ScreenToCanvas(igGetMousePos());
			search_buf[0] = '\0';
			focus_search = true;
		}

		if (igBeginPopup("NodeMenu", 0))
		{
			if (igMenuItem_Bool("Delete Node", NULL, false, true)) ax_NodeEditor_DeleteNode(ctx_node);
			igEndPopup();
		}
		if (igBeginPopup("LinkMenu", 0))
		{
			if (igMenuItem_Bool("Delete Link", NULL, false, true)) ax_NodeEditor_DeleteLink(ctx_link);
			igEndPopup();
		}
		if (igBeginPopup("AddNode", 0))
		{
			if (focus_search)
			{
				igSetKeyboardFocusHere(0);
				focus_search = false;
			}
			igInputText("##search", search_buf, sizeof(search_buf), 0, NULL, NULL);
			igSeparator();
			if (igMenuItem_Bool("Resizable Group", "Layout", false, g.n_count < MAX_NODES)) SpawnGroup(&g, pop_pos);
			igSeparator();

			if (search_buf[0] != '\0')
			{
				igBeginChild_Str("NodeList", (ImVec2){ 310, 260 }, 0, 0);
				for (int d = 0; d < NUM_DEFS; d++)
				{
					if (StrContainsCI(NODE_DEFS[d].name, search_buf) || StrContainsCI(NODE_DEFS[d].cat, search_buf))
					{
						if (igMenuItem_Bool(NODE_DEFS[d].name, NODE_DEFS[d].cat, false, g.n_count < MAX_NODES))
						{
							SpawnNodeByName(&g, NODE_DEFS[d].name, pop_pos);
							igCloseCurrentPopup();
						}
					}
				}
				igEndChild();
			}
			else
			{
				/*
				 * TO ADD A NEW CATEGORY FROM A NEW HEADER (.h):
				 * Add its name ("MyCategory") below and make sure it is registered in gen_nodes.py.
				 */
				const char *cats[] =
				{
					"Preprocessor", "Core", "Shapes", "Textures",
					"Text", "Models", "Audio", "Math", "Rlgl"
				};
				int num_cats = (int)(sizeof(cats) / sizeof(cats[0]));

				for (int c = 0; c < num_cats; c++)
				{
					if (igBeginMenu(cats[c], true))
					{
						for (int d = 0; d < NUM_DEFS; d++)
						{
							if (strcmp(NODE_DEFS[d].cat, cats[c]) == 0)
							{
								if (igMenuItem_Bool(NODE_DEFS[d].name, NULL, false, g.n_count < MAX_NODES))
								{
									SpawnNodeByName(&g, NODE_DEFS[d].name, pop_pos);
									igCloseCurrentPopup();
								}
							}
						}
						igEndMenu();
					}
				}
			}
			igEndPopup();
		}
		ax_NodeEditor_Resume();

		ax_NodeEditor_End();
		igEnd();
		rlImGuiEnd();
		EndDrawing();
	}

	UnloadRenderTexture(viewport);
	ax_NodeEditor_DestroyEditor(editor);
	Config_destroy(cfg);
	rlImGuiShutdown();
	CloseWindow();
	return 0;
}


