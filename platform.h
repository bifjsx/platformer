/* platform.h —— 平台抽象层。
 *
 * 这一层是"脏活"：开窗口、收消息、拿键盘、画图、算时间。
 * 游戏逻辑（game.c）一行 Windows API 都不许出现，只准调用这里的函数。
 *
 * 好处：哪天想换成 raylib / SDL2 / 网页，只要再写一个 platform_xxx.c，
 *       游戏代码一个字都不用改。答辩时这也是一句很好的"设计说明"。
 */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdint.h>

/* 颜色统一用 0xRRGGBB（不带透明度） */
#define RGB_RED(c)   ((int)(((c) >> 16) & 0xFF))
#define RGB(r, g, b) ((uint32_t)(((r) & 0xFF) << 16 | ((g) & 0xFF) << 8 | ((b) & 0xFF)))

typedef struct {
    int left;          /* 按住：左 */
    int right;         /* 按住：右 */
    int jump;          /* 按住：跳 */
    int jump_pressed;  /* 本帧刚按下跳（边沿信号，只在一帧为 1） */
    int restart;       /* 本帧刚按下 R */
    int pause;         /* 本帧刚按下 P */
} Input;

/* 建窗口。成功返回 1；失败返回 0。 */
int  platform_open(const char *title, int w, int h);
void platform_close(void);

/* 处理系统消息、填充 Input。
 * 返回 0 表示玩家要退出（关窗口或按 ESC）。 */
int  platform_poll(Input *in);

/* 双缓冲：begin 之后画的东西都在后备缓冲里，end 时一次性贴到窗口，
 * 这样不会闪烁。 */
void platform_begin_frame(void);
void platform_end_frame(void);

/* 绘图（坐标单位：像素，原点在窗口左上角） */
void draw_rect(float x, float y, float w, float h, uint32_t color);
void draw_rect_outline(float x, float y, float w, float h, uint32_t color, float thickness);
void draw_triangle(float x1, float y1, float x2, float y2,
                   float x3, float y3, uint32_t color);
/* text 用 UTF-8 编码，可以直接写中文 */
void draw_text(float x, float y, const char *text, uint32_t color, int pixel_size);

/* 秒级高精度时间 */
double platform_time(void);
void   platform_sleep_ms(int ms);

/* 离屏渲染：不开窗口也能画，用来批量出图（报告截图 / 回归测试）。
 * 打开后 platform_poll 不可用，platform_end_frame 什么都不做。 */
int  platform_open_offscreen(int w, int h);
/* 把当前后备缓冲存成 BMP 文件。成功返回 1。 */
int  platform_save_bmp(const char *path);

#endif
