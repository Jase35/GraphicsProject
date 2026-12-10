SRCS := $(wildcard src/*.c src/*/*.cpp libs/fastgltf-main/src/*.cpp libs/imgui-master/imgui*.cpp) \
  libs/imgui-master/backends/imgui_impl_glfw.cpp libs/imgui-master/backends/imgui_impl_opengl3.cpp
OBJS := $(patsubst %,build/%.o,$(basename $(notdir $(SRCS))))
vpath %.c $(sort $(dir $(SRCS)))
vpath %.cpp $(sort $(dir $(SRCS)))

CPPFLAGS := -O2 -MMD -MP -DGLFW_INCLUDE_NONE -Iinclude -Isrc -Ilibs/entt-main/single_include \
  -Ilibs/fastgltf-main/include -Ilibs/stb-master -Ilibs/imgui-master -Ilibs/imgui-master/backends

build/app.exe: $(OBJS)
	g++ $^ -o $@ -lglfw3 -lopengl32 -lgdi32 -lsimdjson

build/%.o: %.c | build
	gcc $(CPPFLAGS) -c $< -o $@

build/%.o: %.cpp | build
	g++ $(CPPFLAGS) -std=c++20 -c $< -o $@

build:
	mkdir build

-include $(OBJS:.o=.d)