#ifndef ASSETS_H
#define ASSETS_H

#include "canvas.h"
#include "fb.h"

/* ======================================================================
   贴图仓库。
   图片本身被打包成自定义的 FBI1 格式（4 字节魔数 + 宽高 + BGRA 像素），
   Windows 版放在 exe 的资源段里，Linux 测试版直接读同目录的 .bin 文件。
   两条路读出来的字节完全一样，所以画面也就完全一样。
   ====================================================================== */

extern Sprite assets[ASSET_COUNT];

/* 由平台层提供：把第 id 号资源整块读进内存，返回字节数，失败返回 0 */
const unsigned char *platform_asset(int id, int *size);

/* 解析全部资源，返回成功加载的数量 */
int  assets_load_all(void);

/* 取某个编号的贴图，没加载成功返回一个 0 尺寸的空图 */
const Sprite *asset(int id);

/* 六套皮肤的名字，界面里显示用 */
const char *skin_name(int index);

#endif /* ASSETS_H */
