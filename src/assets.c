/* ======================================================================
   贴图仓库的实现：只负责把内存里的 FBI1 字节解析成 Sprite。
   真正的"字节从哪来"由平台层实现 platform_asset() 决定。
   ====================================================================== */

#include "assets.h"

#include <string.h>

Sprite assets[ASSET_COUNT];

const Sprite *asset(int id)
{
    static Sprite empty;
    if (id < 0 || id >= ASSET_COUNT)
        return &empty;
    return &assets[id];
}

/* FBI1: "FBI1" + uint32 width + uint32 height + BGRA...（小端） */
static int parse_one(int id, const unsigned char *data, int size)
{
    unsigned int w, h;
    unsigned long need;

    if (data == NULL || size < 12)
        return 0;
    if (data[0] != 'F' || data[1] != 'B' || data[2] != 'I' || data[3] != '1')
        return 0;

    w = (unsigned int)data[4] | ((unsigned int)data[5] << 8) |
        ((unsigned int)data[6] << 16) | ((unsigned int)data[7] << 24);
    h = (unsigned int)data[8] | ((unsigned int)data[9] << 8) |
        ((unsigned int)data[10] << 16) | ((unsigned int)data[11] << 24);

    need = 12UL + (unsigned long)w * (unsigned long)h * 4UL;
    if (w == 0 || h == 0 || need > (unsigned long)size)
        return 0;

    assets[id].w    = (int)w;
    assets[id].h    = (int)h;
    assets[id].bgra = data + 12;
    return 1;
}

int assets_load_all(void)
{
    int i, ok = 0;
    memset(assets, 0, sizeof(assets));
    for (i = 0; i < ASSET_COUNT; i++) {
        int size = 0;
        const unsigned char *p = platform_asset(i, &size);
        if (p != NULL && parse_one(i, p, size))
            ok++;
    }
    return ok;
}

const char *skin_name(int index)
{
    static const char *names[SKIN_COUNT] = {
        "CLASSIC", "MINT", "OCEAN", "SAKURA", "GRAPE", "CARAMEL"
    };
    if (index < 0 || index >= SKIN_COUNT)
        return "?";
    return names[index];
}
