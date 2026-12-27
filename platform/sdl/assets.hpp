// Files that are part of the program itself (platform/sdl/assets.S).
#pragma once
extern "C" { extern const char f400l[], f400l_end[], f400c[], f400c_end[], f600l[], f600l_end[], f600c[], f600c_end[], f800l[], f800l_end[], f800c[], f800c_end[]; }
struct FontFile { int weight; const char *begin, *end; };
static const FontFile FONT_FILES[] = { { 0, f400l, f400l_end }, { 0, f400c, f400c_end }, { 1, f600l, f600l_end }, { 1, f600c, f600c_end }, { 2, f800l, f800l_end }, { 2, f800c, f800c_end } };
