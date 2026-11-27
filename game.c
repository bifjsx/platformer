/* game.c —— 全部玩法逻辑。
 *
 * 这个文件不认识 Windows、不 include <windows.h>、没有一行绘图 API。
 * 它只做三件事：改状态（update）、画状态（render）、自检（selftest）。
 *
 * 分工建议：一个人从头到尾负责本文件里的"物理 + 碰撞"部分（下面标了
 * [手感区]），因为手感必须由同一个人的手来调。
 */
#include "game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ==================================================================
 * [手感区] 所有数值单位都是"瓦片/秒"，想调手感只改这一段。
 * 1 瓦片 = 32 像素，所以 6.0 表示每秒跑 6 个瓦片的距离。
 * ================================================================== */
#define MAX_VX        (6.0f  * TILE)   /* 最大水平速度 */
#define ACCEL_GROUND  (40.0f * TILE)   /* 地面加速度 */
#define ACCEL_AIR     (24.0f * TILE)   /* 空中加速度（比地面小，更"飘"） */
#define FRICTION      (60.0f * TILE)   /* 松手后的地面刹车 */
#define AIR_DRAG      (8.0f  * TILE)   /* 空中的微弱阻力 */
#define JUMP_SPEED    (17.0f * TILE)   /* 起跳初速度 → 约 2.95 瓦片高 */
#define GRAVITY       (49.0f * TILE)   /* 重力 → 到顶点约 0.35 秒 */
#define MAX_FALL      (30.0f * TILE)   /* 下落速度上限，防止穿过瓦片 */
#define JUMP_CUT      (7.0f  * TILE)   /* 早松手时的速度截断 = 可变跳高 */
#define COYOTE_TIME   0.10f            /* 土狼时间：离开地面后 0.1 秒内还能跳 */
#define BUFFER_TIME   0.10f            /* 跳跃缓冲：落地前 0.1 秒按跳也算数 */
#define DEAD_DELAY    0.45f            /* 死亡停顿多久后重生 */

#define PLAYER_W      20.0f
#define PLAYER_H      30.0f
#define STOMP_BOUNCE  (JUMP_SPEED * 0.55f)

/* ------------------------------------------------------------------ */
/* 小工具                                                              */
/* ------------------------------------------------------------------ */
static int overlap(float ax, float ay, float aw, float ah,
                   float bx, float by, float bw, float bh)
{
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

/* 左右越界当墙，防止走出屏幕；上下越界当空气，掉出去就死 */
static int solid_at(const Level *lv, int c, int r)
{
    if (c < 0 || c >= LEVEL_COLS) return 1;
    if (r < 0 || r >= LEVEL_ROWS) return 0;
    return lv->tiles[r][c] == '#';
}

static int spike_at(const Level *lv, int c, int r)
{
    if (c < 0 || c >= LEVEL_COLS || r < 0 || r >= LEVEL_ROWS) return 0;
    return lv->tiles[r][c] == '^';
}

/* ------------------------------------------------------------------ */
/* 状态转移                                                            */
/* ------------------------------------------------------------------ */
static void respawn(Game *g)
{
    Player *p = &g->player;

    p->x = (float)g->level.spawn_col * TILE + (TILE - PLAYER_W) * 0.5f;
    p->y = (float)(g->level.spawn_row + 1) * TILE - PLAYER_H;
    p->vx = 0.0f;
    p->vy = 0.0f;
    p->on_ground = 1;
    p->coyote = COYOTE_TIME;
    p->jump_buffer = 0.0f;
    p->facing = 1;
    p->dead = 0;
    p->dead_timer = 0.0f;
}

static int load_level(Game *g, int index)
{
    Level tmp;
    int   rc = level_load_index(&tmp, index);

    if (rc <= 0) return 0;
    g->level       = tmp;
    g->level_index = index;
    respawn(g);
    return 1;
}

static void kill_player(Game *g)
{
    Player *p = &g->player;
    if (p->dead) return;
    p->dead       = 1;
    p->dead_timer = DEAD_DELAY;
    p->vx = 0.0f;
    p->vy = 0.0f;
    g->deaths++;
}

static void next_level(Game *g)
{
    if (g->level_index + 1 >= g->level_count) {
        g->finished = 1;
        return;
    }
    load_level(g, g->level_index + 1);
}

void game_init(Game *g)
{
    memset(g, 0, sizeof *g);
    g->player.w = PLAYER_W;
    g->player.h = PLAYER_H;
    g->level_count = level_count();
    if (g->level_count <= 0) {
        fprintf(stderr, "错误：找不到关卡文件 levels/level01.txt\n");
        g->level_count = 1;
    }
    if (!load_level(g, 0)) {
        fprintf(stderr, "错误：第 1 关加载失败（检查文件是否存在、是否 20 列 x 15 行）\n");
    }
}

void game_set_level(Game *g, int index)
{
    if (index < 0) index = 0;
    if (g->level_count > 0 && index >= g->level_count) index = g->level_count - 1;
    if (!load_level(g, index)) return;

    g->coins    = 0;
    g->deaths   = 0;
    g->finished = 0;
    g->paused   = 0;
}

/* ------------------------------------------------------------------ */
/* 移动与碰撞：先水平解算，再垂直解算。
 * 千万别把两个方向一起算，否则沿地面跑会卡瓦片接缝、斜撞墙会穿过去。
 * ------------------------------------------------------------------ */
static void move_x(Game *g, float dt)
{
    Player *p = &g->player;
    int     r0, r1, c0, c1, r, c;

    p->x += p->vx * dt;

    r0 = (int)floorf(p->y / TILE);
    r1 = (int)floorf((p->y + p->h - 0.01f) / TILE);
    c0 = (int)floorf(p->x / TILE);
    c1 = (int)floorf((p->x + p->w - 0.01f) / TILE);

    for (r = r0; r <= r1; r++) {
        if (p->vx > 0) {
            for (c = c1; c >= c0; c--) {
                if (!solid_at(&g->level, c, r)) continue;
                p->x  = (float)c * TILE - p->w;
                p->vx = 0.0f;
                return;
            }
        } else if (p->vx < 0) {
            for (c = c0; c <= c1; c++) {
                if (!solid_at(&g->level, c, r)) continue;
                p->x  = (float)(c + 1) * TILE;
                p->vx = 0.0f;
                return;
            }
        }
    }
}

static void move_y(Game *g, float dt)
{
    Player *p = &g->player;
    int     r0, r1, c0, c1, r, c;

    p->y += p->vy * dt;

    r0 = (int)floorf(p->y / TILE);
    r1 = (int)floorf((p->y + p->h - 0.01f) / TILE);
    c0 = (int)floorf(p->x / TILE);
    c1 = (int)floorf((p->x + p->w - 0.01f) / TILE);

    p->on_ground = 0;

    for (c = c0; c <= c1; c++) {
        if (p->vy > 0) {
            for (r = r1; r >= r0; r--) {
                if (!solid_at(&g->level, c, r)) continue;
                p->y         = (float)r * TILE - p->h;
                p->vy        = 0.0f;
                p->on_ground = 1;
                return;
            }
        } else if (p->vy < 0) {
            for (r = r0; r <= r1; r++) {
                if (!solid_at(&g->level, c, r)) continue;
                p->y  = (float)(r + 1) * TILE;
                p->vy = 0.0f;
                return;
            }
        }
    }
}

static void update_enemies(Game *g, float dt)
{
    Level *lv = &g->level;
    int    i;

    for (i = 0; i < lv->enemy_count; i++) {
        Enemy *e = &lv->enemies[i];
        float  nx;
        int    dir, front_col, head_row, feet_row;

        if (!e->alive) continue;

        dir = (e->vx > 0.0f) ? 1 : -1;
        nx  = e->x + e->vx * dt;

        /* 前面那一格：撞墙 or 前面悬空（平台边缘）就掉头 */
        front_col = (dir > 0) ? (int)((nx + e->w) / TILE) : (int)(nx / TILE);
        head_row  = (int)((e->y + e->h * 0.5f) / TILE);
        feet_row  = (int)((e->y + e->h + 2.0f) / TILE);

        if (solid_at(lv, front_col, head_row) || !solid_at(lv, front_col, feet_row)) {
            e->vx = -e->vx;
            continue;
        }
        e->x = nx;
    }
}

/* ------------------------------------------------------------------ */
/* 每帧更新                                                            */
/* ------------------------------------------------------------------ */
void game_update(Game *g, const Input *in, float dt)
{
    Player *p = &g->player;
    int     was_ground, r, c;
    float   target, accel;

    g->time += dt;

    /* ---- 界面状态 ---- */
    if (in->pause && !g->finished) {
        g->paused = !g->paused;
    }
    if (g->finished) {
        if (in->restart) {
            g->finished = 0;
            g->coins    = 0;
            g->deaths   = 0;
            load_level(g, 0);
        }
        return;
    }
    if (g->paused) return;

    if (in->restart) {
        load_level(g, g->level_index);
        return;
    }

    /* ---- 死亡停顿 ---- */
    if (p->dead) {
        p->dead_timer -= dt;
        if (p->dead_timer <= 0.0f) respawn(g);
        return;
    }

    /* ---- 水平输入 ---- */
    target = 0.0f;
    if (in->left && !in->right)  target = -MAX_VX;
    if (in->right && !in->left)  target =  MAX_VX;

    accel = p->on_ground ? ACCEL_GROUND : ACCEL_AIR;

    if (target != 0.0f) {
        if (p->vx < target)      p->vx = fminf(target, p->vx + accel * dt);
        else if (p->vx > target) p->vx = fmaxf(target, p->vx - accel * dt);
        p->facing = (target > 0.0f) ? 1 : -1;
    } else {
        float d = (p->on_ground ? FRICTION : AIR_DRAG) * dt;
        if (p->vx > 0.0f)      p->vx = fmaxf(0.0f, p->vx - d);
        else if (p->vx < 0.0f) p->vx = fminf(0.0f, p->vx + d);
    }

    /* ---- 跳跃（土狼时间 + 缓冲 + 可变跳高） ---- */
    was_ground = p->on_ground;

    if (in->jump_pressed) p->jump_buffer = BUFFER_TIME;
    p->jump_buffer = fmaxf(0.0f, p->jump_buffer - dt);
    p->coyote      = was_ground ? COYOTE_TIME : fmaxf(0.0f, p->coyote - dt);

    if (p->jump_buffer > 0.0f && p->coyote > 0.0f) {
        p->vy          = -JUMP_SPEED;
        p->jump_buffer = 0.0f;
        p->coyote      = 0.0f;
        p->on_ground   = 0;
    }
    /* 提前松开跳键就截断上升速度 —— 这就是"按得越久跳得越高" */
    if (!in->jump && p->vy < -JUMP_CUT) p->vy = -JUMP_CUT;

    /* ---- 重力 ---- */
    p->vy = fminf(p->vy + GRAVITY * dt, MAX_FALL);

    /* ---- 移动 + 碰撞 ---- */
    move_x(g, dt);
    move_y(g, dt);

    /* ---- 掉出屏幕 ---- */
    if (p->y > (float)LEVEL_ROWS * TILE + TILE) {
        kill_player(g);
        return;
    }

    /* ---- 尖刺 / 金币 ---- */
    {
        int pc0 = (int)floorf((p->x + 4.0f) / TILE);
        int pc1 = (int)floorf((p->x + p->w - 4.0f) / TILE);
        int pr0 = (int)floorf((p->y + 4.0f) / TILE);
        int pr1 = (int)floorf((p->y + p->h - 4.0f) / TILE);

        for (r = pr0; r <= pr1; r++) {
            for (c = pc0; c <= pc1; c++) {
                if (c < 0 || c >= LEVEL_COLS || r < 0 || r >= LEVEL_ROWS) continue;
                if (spike_at(&g->level, c, r)) {
                    kill_player(g);
                    return;
                }
                if (g->level.tiles[r][c] == 'o') {
                    g->level.tiles[r][c] = '.';
                    g->coins++;
                }
            }
        }
    }

    /* ---- 终点 ---- */
    if (g->level.goal_col >= 0 &&
        overlap(p->x, p->y, p->w, p->h,
                (float)g->level.goal_col * TILE + 4.0f,
                (float)g->level.goal_row * TILE + 2.0f,
                TILE - 8.0f, TILE - 2.0f)) {
        next_level(g);
        return;
    }

    /* ---- 敌人 ---- */
    update_enemies(g, dt);

    for (r = 0; r < g->level.enemy_count; r++) {
        Enemy *e = &g->level.enemies[r];
        if (!e->alive) continue;
        if (!overlap(p->x + 2.0f, p->y + 2.0f, p->w - 4.0f, p->h - 4.0f,
                     e->x + 2.0f, e->y + 2.0f, e->w - 4.0f, e->h - 4.0f)) {
            continue;
        }
        /* 从上方踩下来：玩家在往下掉，且脚底差不多在敌人头顶 */
        if (p->vy > 0.0f && (p->y + p->h) - e->y < 14.0f) {
            e->alive = 0;
            p->vy    = -STOMP_BOUNCE;
        } else {
            kill_player(g);
        }
        break;
    }
}

/* ------------------------------------------------------------------ */
/* 渲染                                                                */
/* ------------------------------------------------------------------ */
static void draw_tile_block(float x, float y)
{
    draw_rect(x, y, TILE, TILE, RGB(0x2E, 0x3A, 0x48));
    draw_rect(x, y, TILE, 4.0f, RGB(0x46, 0x58, 0x6E));
    draw_rect(x + 2.0f, y + TILE - 3.0f, TILE - 4.0f, 2.0f, RGB(0x20, 0x29, 0x34));
}

static void draw_spikes(float x, float y)
{
    const float step = TILE / 3.0f;
    int k;
    for (k = 0; k < 3; k++) {
        float sx = x + step * (float)k;
        draw_triangle(sx + 1.0f, y + TILE - 1.0f,
                      sx + step * 0.5f, y + 9.0f,
                      sx + step - 1.0f, y + TILE - 1.0f,
                      RGB(0xC8, 0x5A, 0x5A));
    }
    draw_rect(x, y + TILE - 3.0f, TILE, 3.0f, RGB(0x8E, 0x3E, 0x3E));
}

static void draw_coin(float x, float y, float t)
{
    float bob = sinf(t * 4.0f) * 2.0f;
    draw_rect(x + 9.0f, y + 9.0f + bob, 14.0f, 14.0f, RGB(0xE8, 0xC4, 0x6A));
    draw_rect(x + 13.0f, y + 12.0f + bob, 6.0f, 8.0f, RGB(0xB8, 0x94, 0x3E));
}

static void draw_goal(float x, float y)
{
    draw_rect(x + 2.0f, y + 2.0f, TILE - 4.0f, TILE - 2.0f, RGB(0x3C, 0x8C, 0x52));
    draw_rect(x + 6.0f, y + 9.0f, TILE - 12.0f, TILE - 9.0f, RGB(0x1B, 0x4A, 0x2A));
    draw_rect(x + 18.0f, y + 18.0f, 3.0f, 3.0f, RGB(0xE8, 0xC4, 0x6A));
}

static void draw_player(const Player *p, float t)
{
    float squash;
    int   eye_x;

    if (p->dead) {
        draw_rect(p->x, p->y, p->w, p->h, RGB(0xE0, 0x50, 0x50));
        return;
    }

    /* 起跳/下落时轻微拉伸，落地前压扁一点点，看着更有重量 */
    squash = 1.0f + fmaxf(-0.15f, fminf(0.15f, -p->vy / (40.0f * TILE)));
    if (p->on_ground) squash = 1.0f;
    {
        float h  = p->h * squash;
        float y  = p->y + (p->h - h);
        float w  = p->w / squash;
        float x  = p->x + (p->w - w) * 0.5f;

        draw_rect(x, y, w, h, RGB(0xF0, 0xC0, 0x60));
        draw_rect_outline(x, y, w, h, RGB(0x6B, 0x4A, 0x1E), 2.0f);

        eye_x = (p->facing > 0) ? (int)(x + w - 8.0f) : (int)(x + 4.0f);
        draw_rect((float)eye_x, y + 7.0f, 4.0f, 6.0f, RGB(0x2A, 0x1E, 0x0E));
    }
    (void)t;
}

static void draw_enemy(const Enemy *e, float t)
{
    float wob = sinf(t * 8.0f) * 1.5f;
    if (!e->alive) return;
    draw_rect(e->x, e->y + wob, e->w, e->h, RGB(0x9A, 0x5A, 0xC8));
    draw_rect_outline(e->x, e->y + wob, e->w, e->h, RGB(0x4A, 0x22, 0x6A), 2.0f);
    draw_rect(e->x + 6.0f, e->y + 8.0f + wob, 4.0f, 5.0f, RGB(0xF0, 0xF0, 0xF0));
    draw_rect(e->x + e->w - 10.0f, e->y + 8.0f + wob, 4.0f, 5.0f, RGB(0xF0, 0xF0, 0xF0));
}

void game_render(const Game *g)
{
    const Level *lv = &g->level;
    int          r, c;
    char         buf[160];

    /* ---- 地形 ---- */
    for (r = 0; r < LEVEL_ROWS; r++) {
        for (c = 0; c < LEVEL_COLS; c++) {
            char  ch = lv->tiles[r][c];
            float x  = (float)c * TILE;
            float y  = (float)r * TILE;

            if (ch == '#')      draw_tile_block(x, y);
            else if (ch == '^') draw_spikes(x, y);
            else if (ch == 'o') draw_coin(x, y, g->time + (float)c * 0.35f);
        }
    }

    /* ---- 终点 ---- */
    if (lv->goal_col >= 0) {
        draw_goal((float)lv->goal_col * TILE, (float)lv->goal_row * TILE);
    }

    /* ---- 敌人 ---- */
    for (r = 0; r < lv->enemy_count; r++) {
        draw_enemy(&lv->enemies[r], g->time);
    }

    /* ---- 玩家 ---- */
    draw_player(&g->player, g->time);

    /* ---- HUD ---- */
    snprintf(buf, sizeof buf, "关卡 %d/%d    金币 %d/%d    死亡 %d",
             g->level_index + 1, g->level_count,
             g->coins, lv->coin_count, g->deaths);
    draw_text(10.0f, 5.0f, buf, RGB(0xD6, 0xDE, 0xE8), 16);

    draw_text(10.0f, (float)WINDOW_H - 21.0f,
              "← → 移动   空格 跳   R 重开   P 暂停   ESC 退出",
              RGB(0x8E, 0x9A, 0xAA), 14);

    /* ---- 覆盖层 ---- */
    if (g->paused) {
        draw_rect(0.0f, (float)WINDOW_H * 0.5f - 42.0f, (float)WINDOW_W, 84.0f,
                  RGB(0x10, 0x14, 0x1A));
        draw_text(250.0f, (float)WINDOW_H * 0.5f - 15.0f, "暂停中", RGB(0xF0, 0xE0, 0xB0), 28);
    }
    if (g->finished) {
        draw_rect(0.0f, (float)WINDOW_H * 0.5f - 60.0f, (float)WINDOW_W, 120.0f,
                  RGB(0x10, 0x14, 0x1A));
        snprintf(buf, sizeof buf, "全部通关！死亡 %d 次", g->deaths);
        draw_text(150.0f, (float)WINDOW_H * 0.5f - 40.0f, buf, RGB(0xF0, 0xD0, 0x70), 30);
        draw_text(190.0f, (float)WINDOW_H * 0.5f + 5.0f, "按 R 重新开始",
                  RGB(0xD0, 0xD8, 0xE0), 22);
    }
}

/* ==================================================================
 * 自检：不用开窗口就能验证物理和关卡是否正常。
 * 每次改完代码跑一次 `game.exe --selftest`，能省掉大量"跑起来才发现"。
 * ================================================================== */
static int g_fail = 0;

static void check(int cond, const char *what)
{
    printf("  [%s] %s\n", cond ? "通过" : "失败", what);
    if (!cond) g_fail++;
}

static void build_test_level(Game *g)
{
    Level *lv;
    int    r, c;

    memset(g, 0, sizeof *g);
    lv = &g->level;

    for (r = 0; r < LEVEL_ROWS; r++) {
        for (c = 0; c < LEVEL_COLS; c++) lv->tiles[r][c] = '.';
        lv->tiles[r][LEVEL_COLS] = '\0';
    }
    for (c = 0; c < LEVEL_COLS; c++) {
        lv->tiles[0][c]  = '#';
        lv->tiles[13][c] = '#';
        lv->tiles[14][c] = '#';
    }
    for (r = 0; r < LEVEL_ROWS; r++) {
        lv->tiles[r][0]            = '#';
        lv->tiles[r][LEVEL_COLS - 1] = '#';
    }

    lv->spawn_col = 3;
    lv->spawn_row = 12;
    lv->goal_col  = 17;
    lv->goal_row  = 12;

    g->level_count = 1;
    g->player.w    = PLAYER_W;
    g->player.h    = PLAYER_H;
    respawn(g);
}

static void test_level_file(int idx)
{
    Level lv;
    char  msg[192];
    int   rc, i;

    rc = level_load_index(&lv, idx);

    snprintf(msg, sizeof msg, "level%02d 能解析（20x15、有出生点、有终点）", idx + 1);
    check(rc == 1, msg);
    if (rc != 1) return;

    snprintf(msg, sizeof msg, "level%02d 出生点脚下是实地", idx + 1);
    check(lv.spawn_row + 1 < LEVEL_ROWS &&
          lv.tiles[lv.spawn_row + 1][lv.spawn_col] == '#', msg);

    snprintf(msg, sizeof msg, "level%02d 终点脚下是实地", idx + 1);
    check(lv.goal_row + 1 < LEVEL_ROWS &&
          lv.tiles[lv.goal_row + 1][lv.goal_col] == '#', msg);

    for (i = 0; i < lv.enemy_count; i++) {
        const Enemy *e  = &lv.enemies[i];
        int          ec = (int)((e->x + e->w * 0.5f) / TILE);
        int          er = (int)((e->y + e->h + 2.0f) / TILE);
        snprintf(msg, sizeof msg, "level%02d 敌人 %d 站在实地上（不会浮空）", idx + 1, i + 1);
        check(ec >= 0 && ec < LEVEL_COLS && er < LEVEL_ROWS &&
              lv.tiles[er][ec] == '#', msg);
    }
}

int game_selftest(void)
{
    Game  g;
    Input in;
    int   n, i;

    printf("=== 平台跳跃骨架 自检 ===\n");

    /* ---- 1. 关卡文件 ---- */
    n = level_count();
    printf("\n[1] 关卡文件：找到 %d 关\n", n);
    check(n >= 1, "至少有一个关卡文件");
    for (i = 0; i < n; i++) test_level_file(i);

    /* ---- 2. 下落与落地 ---- */
    printf("\n[2] 物理\n");
    build_test_level(&g);
    memset(&in, 0, sizeof in);
    g.player.x  = 5.0f * TILE + 6.0f;
    g.player.y  = 2.0f * TILE;   /* 从第 2 行高的地方自由落体（别放进顶部墙里） */
    g.player.vy = 0.0f;
    g.player.on_ground = 0;
    for (i = 0; i < 180; i++) game_update(&g, &in, FIXED_DT);
    check(g.player.on_ground &&
          fabsf(g.player.y - (13.0f * TILE - PLAYER_H)) < 0.6f,
          "从空中下落能稳稳站在瓦片顶面（不穿地、不抖动）");

    /* ---- 3. 跳跃高度 ---- */
    build_test_level(&g);
    {
        float start_y = g.player.y;
        float min_y   = start_y;
        in.jump = 1;
        in.jump_pressed = 1;
        for (i = 0; i < 120; i++) {
            game_update(&g, &in, FIXED_DT);
            in.jump_pressed = 0;
            if (g.player.y < min_y) min_y = g.player.y;
        }
        {
            float h = (start_y - min_y) / (float)TILE;
            printf("      实测跳跃高度：%.2f 瓦片\n", h);
            check(h > 2.4f && h < 3.2f, "满跳高度约 3 瓦片（能上 2 层台阶）");
        }
        check(g.player.on_ground, "跳完能回到地面");
    }

    /* ---- 4. 可变跳高 ---- */
    build_test_level(&g);
    {
        float start_y = g.player.y;
        float min_y   = start_y;
        memset(&in, 0, sizeof in);
        in.jump = 1;
        in.jump_pressed = 1;
        for (i = 0; i < 5; i++) { game_update(&g, &in, FIXED_DT); in.jump_pressed = 0; }
        in.jump = 0;                       /* 第 5 帧就松手 */
        for (i = 0; i < 115; i++) {
            game_update(&g, &in, FIXED_DT);
            if (g.player.y < min_y) min_y = g.player.y;
        }
        {
            float h = (start_y - min_y) / (float)TILE;
            printf("      轻点一下的跳跃高度：%.2f 瓦片\n", h);
            check(h > 0.3f && h < 2.0f, "轻点跳明显低于满跳（可变跳高生效）");
        }
    }

    /* ---- 5. 撞墙不穿模 ---- */
    printf("\n[3] 碰撞\n");
    build_test_level(&g);
    {
        int rr;
        for (rr = 8; rr < 13; rr++) g.level.tiles[rr][10] = '#';
        g.player.x = 6.0f * TILE;
        g.player.y = 13.0f * TILE - PLAYER_H;
        memset(&in, 0, sizeof in);
        in.right = 1;
        for (i = 0; i < 120; i++) game_update(&g, &in, FIXED_DT);
        check(g.player.x + g.player.w <= 10.0f * TILE + 0.5f,
              "一直往右撞墙不会穿过去");
    }

    /* ---- 6. 尖刺 ---- */
    build_test_level(&g);
    g.level.tiles[12][8] = '^';
    g.player.x = 8.0f * TILE;
    g.player.y = 13.0f * TILE - PLAYER_H;
    memset(&in, 0, sizeof in);
    for (i = 0; i < 3; i++) game_update(&g, &in, FIXED_DT);
    check(g.player.dead, "碰到尖刺会死");

    /* ---- 7. 踩敌人 ---- */
    build_test_level(&g);
    {
        Enemy *e = &g.level.enemies[g.level.enemy_count++];
        e->w = 26.0f; e->h = 26.0f; e->vx = 0.0f; e->alive = 1;
        e->x = 6.0f * TILE + 3.0f;
        e->y = 13.0f * TILE - 26.0f;

        g.player.x  = 6.0f * TILE + 6.0f;
        g.player.y  = e->y - PLAYER_H - 6.0f;
        g.player.vy = 120.0f;
        g.player.on_ground = 0;
        for (i = 0; i < 6; i++) game_update(&g, &in, FIXED_DT);
        check(!e->alive, "从上方踩敌人能踩死它");
        check(g.player.vy < 0.0f || !g.player.dead, "踩完会弹起来（不会一起死）");
    }

    /* ---- 8. 长时间乱按不崩 ---- */
    printf("\n[4] 稳定性\n");
    game_init(&g);
    if (level_count() >= 2) load_level(&g, 1);
    memset(&in, 0, sizeof in);
    for (i = 0; i < 1200; i++) {
        in.right = 1;
        in.jump  = (i % 40) < 20;
        in.jump_pressed = (i % 40) == 0;
        game_update(&g, &in, FIXED_DT);
    }
    check(!isnan(g.player.x) && !isnan(g.player.y), "运行 20 秒后坐标仍然有效（没有 NaN）");
    check(g.player.x > -64.0f && g.player.x < (float)WINDOW_W + 64.0f,
          "玩家没有被甩出关卡范围");

    printf("\n=== 结果：%s ===\n", g_fail == 0 ? "全部通过" : "有失败项，见上面");
    return g_fail == 0 ? 0 : 1;
}
