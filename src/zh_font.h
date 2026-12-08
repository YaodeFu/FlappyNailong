#ifndef ZH_FONT_H
#define ZH_FONT_H

#include <stdint.h>

#define ZH_FONT_SIZE 16

enum {
    ZH_STYLE_REGULAR   = 0,  /* 思源黑体 Regular 15px 4-bit AA */
    ZH_STYLE_BOLD      = 1,  /* 思源黑体 Bold 16px 4-bit AA */
    ZH_STYLE_BOLD_ITAL = 2,  /* 思源黑体 Bold Italic 17px 4-bit AA */
    ZH_STYLE_COUNT     = 3
};

typedef struct {
    uint32_t cp;
    uint8_t  w;
    uint8_t  h;
    int8_t   xoff;
    int8_t   yoff;
    uint8_t  adv;
    uint32_t offset; /* 在 4-bit alpha 数据池中的 nibble 偏移 */
} ZhGlyph;

const ZhGlyph *zh_font_find(uint32_t cp, int style);
const uint8_t *zh_font_alpha_buf(void);

#endif /* ZH_FONT_H */
