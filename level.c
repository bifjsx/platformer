/* level.c —— txt 关卡文件的解析。 */
#include "level.h"

#include <stdio.h>
#include <string.h>

#define ENEMY_W 26.0f
#define ENEMY_H 26.0f
#define ENEMY_SPEED (2.5f * TILE)

static int is_known_char(char c)
{
    return c == '#' || c == '.' || c == 'P' || c == 'G' ||
           c == '^' || c == 'o' || c == 'E';
}

int level_count(void)
{
    char  path[256];
    int   n = 0;
    FILE *f;

    for (n = 0; n < 99; n++) {
        snprintf(path, sizeof path, "levels/level%02d.txt", n + 1);
        f = fopen(path, "r");
        if (!f) break;
        fclose(f);
    }
    return n;
}

int level_load(Level *lv, const char *path)
{
    FILE *f;
    char  line[512];
    int   row = 0, r, c, len;

    memset(lv, 0, sizeof *lv);
    lv->spawn_col = -1;
    lv->goal_col  = -1;

    f = fopen(path, "r");
    if (!f) return 0;

    while (row < LEVEL_ROWS && fgets(line, sizeof line, f)) {
        len = (int)strlen(line);
        /* 去掉行尾 \r\n，兼容 Windows 记事本 */
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len == 0) continue;               /* 跳过空行 */
        if (len != LEVEL_COLS) { fclose(f); return -1; }

        for (c = 0; c < LEVEL_COLS; c++) {
            if (!is_known_char(line[c])) { fclose(f); return -1; }
            lv->tiles[row][c] = line[c];
        }
        lv->tiles[row][LEVEL_COLS] = '\0';
        row++;
    }
    fclose(f);
    if (row != LEVEL_ROWS) return -1;

    /* 把实体从地形里摘出来 */
    for (r = 0; r < LEVEL_ROWS; r++) {
        for (c = 0; c < LEVEL_COLS; c++) {
            char ch = lv->tiles[r][c];

            if (ch == 'P') {
                lv->spawn_col = c;
                lv->spawn_row = r;
                lv->tiles[r][c] = '.';
            } else if (ch == 'G') {
                lv->goal_col = c;
                lv->goal_row = r;
                lv->tiles[r][c] = '.';
            } else if (ch == 'o') {
                lv->coin_count++;
            } else if (ch == 'E') {
                lv->tiles[r][c] = '.';
                if (lv->enemy_count < MAX_ENEMIES) {
                    Enemy *e = &lv->enemies[lv->enemy_count++];
                    e->w     = ENEMY_W;
                    e->h     = ENEMY_H;
                    e->x     = (float)c * TILE + (TILE - ENEMY_W) * 0.5f;
                    e->y     = (float)(r + 1) * TILE - ENEMY_H;  /* 脚踩在下一行上 */
                    e->vx    = ((r + c) % 2 == 0) ? ENEMY_SPEED : -ENEMY_SPEED;
                    e->alive = 1;
                }
            }
        }
    }

    if (lv->spawn_col < 0 || lv->goal_col < 0) return -1;
    return 1;
}

int level_load_index(Level *lv, int index)
{
    char path[256];
    snprintf(path, sizeof path, "levels/level%02d.txt", index + 1);
    return level_load(lv, path);
}
