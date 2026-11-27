/* main.c —— 程序入口 + 固定时间步主循环。
 *
 * 这个文件唯一的作用是"把平台层和玩法层接起来"。
 * 它不含任何玩法规则，也不含任何绘图细节。
 */
#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h>

int main(int argc, char **argv)
{
    Game   game;
    Input  in;
    double prev, now, acc;

    /* --selftest：不开窗口，只跑物理/关卡断言，用于改完代码后的回归测试 */
    if (argc > 1 && strcmp(argv[1], "--selftest") == 0) {
        SetConsoleOutputCP(CP_UTF8);
        return game_selftest();
    }

    /* --shot 输出.bmp [关卡序号]
     * 离屏渲染一张图，不开窗口。写报告/做 PPT 时直接拿来当截图。 */
    if (argc > 2 && strcmp(argv[1], "--shot") == 0) {
        int idx = (argc > 3) ? atoi(argv[3]) : 1;

        SetConsoleOutputCP(CP_UTF8);
        game_init(&game);
        if (!platform_open_offscreen(WINDOW_W, WINDOW_H)) {
            fprintf(stderr, "创建离屏缓冲失败\n");
            return 1;
        }
        game_set_level(&game, idx - 1);
        game.time = 0.7f;                 /* 让金币、敌人的动画有点相位差 */
        platform_begin_frame();
        game_render(&game);
        if (!platform_save_bmp(argv[2])) {
            fprintf(stderr, "保存失败：%s\n", argv[2]);
            platform_close();
            return 1;
        }
        platform_close();
        printf("已保存 %s（第 %d 关）\n", argv[2], idx);
        return 0;
    }

    game_init(&game);

    if (!platform_open("跳跃小游戏（简化版）", WINDOW_W, WINDOW_H)) {
        fprintf(stderr, "创建窗口失败\n");
        return 1;
    }

    memset(&in, 0, sizeof in);
    prev = platform_time();
    acc  = 0.0;

    while (platform_poll(&in)) {
        int steps = 0;
        int first = 1;

        /* ---------------- 固定时间步 ----------------
         * 物理永远按 1/60 秒推进，和显卡帧率无关。
         * 这一条能保证"在谁的电脑上速度都一样"，答辩时不会翻车。
         */
        now  = platform_time();
        acc += now - prev;
        prev = now;

        if (acc > 0.25) acc = 0.25;      /* 切窗口回来时别一次补太多帧 */

        while (acc >= FIXED_DT && steps < 5) {
            game_update(&game, &in, FIXED_DT);
            acc -= FIXED_DT;
            steps++;

            /* 边沿信号只允许被消费一次，否则一帧里跑 3 步会按 3 次暂停 */
            if (first) {
                in.jump_pressed = 0;
                in.restart      = 0;
                in.pause        = 0;
                first = 0;
            }
        }
        if (steps == 5) acc = 0.0;       /* 实在追不上就丢帧，不要雪崩 */

        /* ---------------- 渲染 ---------------- */
        platform_begin_frame();
        game_render(&game);
        platform_end_frame();

        platform_sleep_ms(1);            /* 别把 CPU 跑满 */
    }

    platform_close();
    return 0;
}
