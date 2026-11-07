/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WEECHAT_GUI_CURSES_COLOR_H
#define WEECHAT_GUI_CURSES_COLOR_H

#define GUI_CURSES_NUM_WEECHAT_COLORS 17

/* Number of RGB colors displayed on each line of color buffer */
#define GUI_COLOR_BUFFER_RGB_COUNT 64

#ifndef A_ITALIC /* A_ITALIC is defined in ncurses >= 5.9 patch 20130831 */
#define A_ITALIC 0
#endif /* A_ITALIC */

/* Color of a pair which is not allocated (or allocated before a reset) */
#define GUI_COLOR_PAIR_COLOR_UNKNOWN -2

#define A_ALL_ATTR A_BLINK | A_DIM | A_BOLD | A_UNDERLINE | A_REVERSE | A_ITALIC

extern struct t_gui_color *gui_weechat_colors;
extern int gui_color_term_colors;
extern int gui_color_term_direct_colors;
extern int gui_color_term_direct_indexed;
extern int gui_color_use_term_colors;
extern int gui_color_pairs_used;
extern struct t_hashtable *gui_color_pairs_direct;
extern int gui_color_num_pairs;
extern int gui_color_pairs_auto_reset;
extern int gui_color_pairs_auto_reset_pending;
extern time_t gui_color_pairs_auto_reset_last;
extern int gui_color_buffer_refresh_needed;
extern int gui_color_buffer_sample_rgb;

extern int gui_color_get_gui_attrs (int color);
extern void gui_color_init_pair (int number, int fg, int bg);
extern int gui_color_get_pair (int fg, int bg);
extern int gui_color_weechat_get_pair (int weechat_color);
extern void gui_color_alloc (void);

#endif /* WEECHAT_GUI_CURSES_COLOR_H */
