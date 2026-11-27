/* config.h —— 全局常量。关卡尺寸、瓦片大小、步长都在这里改。 */
#ifndef CONFIG_H
#define CONFIG_H

#define TILE        32          /* 一个瓦片多少像素 */
#define LEVEL_COLS  20          /* 关卡宽（瓦片数） */
#define LEVEL_ROWS  15          /* 关卡高（瓦片数） */

#define WINDOW_W    (LEVEL_COLS * TILE)   /* 640 */
#define WINDOW_H    (LEVEL_ROWS * TILE)   /* 480 */

#define FIXED_DT    (1.0f / 60.0f)        /* 物理固定步长：60Hz */
#define MAX_ENEMIES 16

#endif
