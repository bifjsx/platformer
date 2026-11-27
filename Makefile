CC      = gcc
CFLAGS  = -std=c11 -O2 -Wall -Wextra
LDFLAGS = -lgdi32 -lwinmm
SRC     = main.c game.c level.c platform_win32.c
HDR     = config.h level.h game.h platform.h

all: game.exe

game.exe: $(SRC) $(HDR)
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDFLAGS)

# 跑自检：不开窗口，验证物理、碰撞、关卡文件是否正常
test: game.exe
	./game.exe --selftest

run: game.exe
	./game.exe

# 交作业用的版本：不带黑色控制台窗口
gui:
	$(CC) $(CFLAGS) $(SRC) -o game_gui.exe -mwindows $(LDFLAGS)

clean:
	-rm -f *.exe *.o

.PHONY: all test run gui clean
