# Target executable name
TARGET = TIMEPIECE_Editor.exe

# --- [ VIRTUAL SEARCH PATHS ] ---
vpath %.c ../../SHARED/src
vpath %.cpp . ./imgui ./imgui/backends

# Include paths targeting SHARED/include directory and local shims
INCLUDES = -I../../SHARED/include -I./host_compat -I./imgui -I./imgui/backends -I/usr/x86_64-w64-mingw32/include/SDL2

# Compiler configurations (MinGW-w64 cross compiler for Windows 11 64-bit)
CC = x86_64-w64-mingw32-gcc
CXX = x86_64-w64-mingw32-g++

# Host compilation flags (injects shims globally with C++17 standard)
COMMON_FLAGS = $(INCLUDES) -include ./host_compat/desktop_shim.h -DHOST_BUILD -O2
CFLAGS = $(COMMON_FLAGS) -std=c11
CXXFLAGS = $(COMMON_FLAGS) -std=c++17
LIBS = -L/usr/x86_64-w64-mingw32/lib -static-libgcc -static-libstdc++ -lmingw32 -lSDL2main -lSDL2 -lopengl32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 -lversion -luuid

# Local object files list
OBJS = frog_math_3d.o \
       frog_matrix.o \
       frog_collision_3d.o \
       frog_physics.o \
       frog_math.o \
       frog_state.o \
       frog_util.o \
       frog_air_signal.o \
       imgui.o \
       imgui_draw.o \
       imgui_tables.o \
       imgui_widgets.o \
       imgui_impl_sdl2.o \
       imgui_impl_opengl2.o \
       timepiece_clock.o \
       timepiece_assets.o \
       main.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) -o $@ $(OBJS) $(LIBS)

# Compiles parent C sources locally
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Compiles C++ sources locally
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f *.o $(TARGET)

.PHONY: all clean
