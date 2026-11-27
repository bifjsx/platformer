/* game.h —— 玩法层。只依赖 platform.h 和 level.h，不认识 Windows。 */
#ifndef GAME_H
#define GAME_H

#include "config.h"
#include "level.h"
#include "platform.h"

typedef struct {
    float x, y;          /* 左上角，像素 */
    float vx, vy;        /* 速度，像素/秒 */
    float w, h;

    int   on_ground;
    float coyote;        /* 土狼时间：刚离开地面还能跳的剩余时间 */
    float jump_buffer;   /* 跳跃缓冲：落地前提前按跳的剩余时间 */
    int   facing;        /* 1 右，-1 左 */

    int   dead;
    float dead_timer;
} Player;

typedef struct {
    Level  level;
    int    level_index;
    int    level_count;

    Player player;
    int    coins;
    int    deaths;
    int    paused;
    int    finished;

    float  time;         /* 累计时间，用来做动画 */
} Game;

void game_init(Game *g);
/* 跳到第 index 关（从 0 开始），同时清零金币/死亡计数 */
void game_set_level(Game *g, int index);
void game_update(Game *g, const Input *in, float dt);
void game_render(const Game *g);

/* 无窗口自检：不打开窗口，直接跑物理/碰撞/关卡解析的断言。
 * 返回 0 表示全部通过。命令行加 --selftest 使用。 */
int  game_selftest(void);

#endif
