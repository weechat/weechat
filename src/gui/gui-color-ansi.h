/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WEECHAT_GUI_COLOR_ANSI_H
#define WEECHAT_GUI_COLOR_ANSI_H

#define GUI_COLOR_REGEX_ANSI_DECODE             \
    "\33("                                      \
    "([()].)|"                                  \
    "([<>])|"                                   \
    "(\\[[0-9;?]*[A-Za-z]))"

/* RGB color in the result of ANSI color parsing: flag + 0xRRGGBB */
#define GUI_COLOR_ANSI_RGB_FLAG               0x1000000

/* Parameter given to the callback after the last parameter of a sequence */
#define GUI_COLOR_ANSI_PARAM_END              -1

#define GUI_COLOR_ANSI_DEFAULT_FG 39
#define GUI_COLOR_ANSI_DEFAULT_BG 49

/* Callback for each parameter of an ANSI escape sequence */
typedef void (t_gui_color_ansi_param_cb)(char **output, int value,
                                         int color);

/* Data for function gui_color_ansi_replace */
struct t_gui_color_ansi_replace
{
    int keep_colors;                     /* 1 to keep colors               */
    t_gui_color_ansi_param_cb *callback; /* callback for each parameter    */
};

/* ANSI state (colors and attributes), used to encode WeeChat colors to ANSI */

struct t_gui_color_ansi_state
{
    char fg[32];                   /* ANSI foreground ("31", "38;5;214",    */
                                   /* "38;2;255;136;0"), empty string for   */
                                   /* default color                         */
    char bg[32];                   /* ANSI background ("41", "48;5;214",    */
                                   /* "48;2;0;0;128"), empty string for     */
                                   /* default color                         */
    int attrs;                     /* ANSI attributes: bit N set if SGR     */
                                   /* attribute N (1 to 7) is set           */
};

/* ANSI color functions */

extern int gui_color_ansi_is_indexed (const char *sequence);
extern char *gui_color_decode_ansi (const char *string, int keep_colors);
extern char *gui_color_normalize_ansi (const char *string, int keep_colors);
extern char *gui_color_encode_ansi_rgb (const char *string, int rgb_colors);
extern char *gui_color_encode_ansi (const char *string);
extern void gui_color_ansi_end (void);

#endif /* WEECHAT_GUI_COLOR_ANSI_H */
