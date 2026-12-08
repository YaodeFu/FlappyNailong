#ifndef FONT_H
#define FONT_H

/* 5x7 点阵字体：用于在屏幕上画分数、标题等文字。
   每个字符 5 列，每列 1 个字节，bit0 是最上面一行。 */

extern const unsigned char FONT_5X7[][5];
extern const char FONT_CHARS[];
extern const int  FONT_COUNT;

#endif
