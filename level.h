/* level.h —— 关卡数据结构与 txt 加载。
 *
 * 关卡格式：每关一个 txt，20 列 x 15 行，一个字符 = 一个 32px 瓦片。
 *   #  墙/地面        .  空气
 *   P  玩家出生点      G  终点门
 *   ^  尖刺（碰到就死） o  金币
 *   E  巡逻敌人（可踩死）
 * 改关卡只要改 txt，不用重新编译 —— 负责关卡的人不用碰 C 代码。
 */
#ifndef LEVEL_H
#define LEVEL_H

#include "config.h"

typedef struct {
    float x, y;      /* 左上角，像素 */
    float w, h;
    float vx;        /* 左右巡逻速度 */
    int   alive;
} Enemy;

typedef struct {
    char  tiles[LEVEL_ROWS][LEVEL_COLS + 1];  /* 存字符，方便直接画/查 */
    int   spawn_col, spawn_row;
    int   goal_col, goal_row;
    Enemy enemies[MAX_ENEMIES];
    int   enemy_count;
    int   coin_count;      /* 本关金币总数 */
    int   max_row_loaded;
} Level;

/* 加载成功返回 1；文件不存在返回 0；格式错误返回 -1 */
int  level_load(Level *lv, const char *path);
/* 加载第 index 关（从 0 开始），路径 levels/levelNN.txt */
int  level_load_index(Level *lv, int index);
/* 场景里一共有多少个关卡文件（level01.txt ~ levelNN.txt，必须连续编号） */
int  level_count(void);

#endif
