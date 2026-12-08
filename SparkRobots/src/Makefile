CC=g++
CCFLAGS=-c -MMD -MP -std=c++20 -O3 -Wall -Wno-reorder -Wno-sign-compare -I../raylib/include
LDFLAGS=-L../raylib/lib -lm

ifeq ($(OS), Windows_NT)
	# objetos separados por plataforma: Windows e WSL/Linux não misturam .o
	# -static: não depende das DLLs do compilador (evita pegar um libstdc++ de outra instalação)
	LDFLAGS+=-lraylib -lgdi32 -lwinmm -static
	EXE=main.exe
	BUILD=../build/windows
else
	LDFLAGS+=-lraylib_linux -lGL -lm -lpthread -ldl -lrt -lX11
	EXE=main
	BUILD=../build/linux
endif

# funciona tanto em sh (Linux, MSYS2, w64devkit) quanto no cmd/PowerShell do Windows:
# no cmd, "echo %OS%" vira "Windows_NT"; num shell POSIX fica literal
ifeq ($(shell echo %OS%),Windows_NT)
	MKDIR_BUILD = if not exist $(subst /,\,$(BUILD)) mkdir $(subst /,\,$(BUILD))
	CLEAN       = if exist ..\build rmdir /S /Q ..\build & if exist $(EXE) del /Q $(EXE) & if exist main_debug.exe del /Q main_debug.exe
else
	MKDIR_BUILD = mkdir -p $(BUILD)
	CLEAN       = rm -rf ../build $(EXE) main_debug main_debug.exe
endif

SRC = $(wildcard *.cpp)
OBJ = $(patsubst %.cpp, $(BUILD)/%.o, $(SRC))

all: $(EXE)

run: $(EXE)
	"$(CURDIR)/$(EXE)"

$(EXE): $(OBJ)
	$(CC) -o $@ $^ $(LDFLAGS)

$(BUILD)/%.o: %.cpp | $(BUILD)
	$(CC) $(CCFLAGS) -o $@ $<

$(BUILD):
	$(MKDIR_BUILD)

# build com sanitizers (vazamentos / UB): make debug && ./main_debug
debug: $(SRC)
	$(CC) -std=c++20 -O1 -g -fsanitize=address,undefined -I../raylib/include -o main_debug $(SRC) $(LDFLAGS)

clean:
	$(CLEAN)

.PHONY: all run debug clean

-include $(OBJ:.o=.d)
