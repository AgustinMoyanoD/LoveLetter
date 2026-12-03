CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -MMD -MP -Iinclude -Ithird_party/raylib/include
LDFLAGS  := -Lthird_party/raylib/lib
LDLIBS   := -lraylib -lopengl32 -lgdi32 -lwinmm -lshell32 -luser32 -lws2_32 -mwindows

TARGET   := build/LoveLetter.exe
OBJ_DIR  := build/obj

SRCS     := $(wildcard src/*.cpp)
OBJS     := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(SRCS))
DEPS     := $(OBJS:.o=.d)

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJS)
	@if not exist "build" mkdir "build"
	$(CXX) $(OBJS) -o $@ $(LDFLAGS) $(LDLIBS)

$(OBJ_DIR)/%.o: src/%.cpp
	@if not exist "$(subst /,\,$(OBJ_DIR))" mkdir "$(subst /,\,$(OBJ_DIR))"
	$(CXX) $(CXXFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	@if exist "$(subst /,\,$(OBJ_DIR))" rmdir /s /q "$(subst /,\,$(OBJ_DIR))"
	@if exist "$(subst /,\,$(TARGET))" del /q "$(subst /,\,$(TARGET))"

-include $(DEPS)
