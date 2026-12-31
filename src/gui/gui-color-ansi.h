/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WEECHAT_GUI_COLOR_ANSI_H
#define WEECHAT_GUI_COLOR_ANSI_H

/*
 * Regex to search ANSI escape sequences:
 *   - chars SI and SO (shift in/out, select a character set): "\17" and
 *     "\16";
 *   - control sequence (CSI): "\33[", then parameter bytes (0x30-0x3F),
 *     intermediate bytes (0x20-0x2F) and a final byte (0x40-0x7E) or the
 *     char CAN or SUB, which cancel the sequence; the final byte is optional
 *     (sequence cut or cancelled by another escape sequence), and DEL is
 *     ignored inside the sequence;
 *   - operating system command (OSC): "\33]" and text (it can contain
 *     newlines) until BEL or "\33\\", or until CAN or SUB on the same line;
 *   - device control string (DCS) and other strings: "\33P", "\33X", "\33^"
 *     or "\33_" and text (it can contain newlines and BEL) until "\33\\", or
 *     until BEL, CAN or SUB on the same line;
 *   - other escape sequences: "\33", then intermediate bytes (0x20-0x2F) and
 *     a final byte (0x30-0x7E), for example "\337", "\33=", "\33#8" or
 *     "\33(B"; the final byte is optional (sequence cut), so that "\33"
 *     alone is matched too; for an unterminated string (OSC, DCS, ...), only
 *     these first two chars are matched, so that text is never lost.
 * DEL after "\33" is ignored too, for example "\33\177[1m" is "\33[1m".
 * Chars are listed one by one instead of ranges like "[0-?]", which are
 * invalid in some locales (for example "en_US.UTF-8"); the final bytes "[",
 * "\\" and "]" are outside brackets and "/" is escaped, so that the regex
 * (returned by info "color_ansi_regex") can be used in other regex engines
 * (for example in JavaScript, Ruby, and PHP with "/" as delimiter); the
 * alternatives are ordered so that regex engines which use the first
 * matching alternative find the same match.
 */
#define GUI_COLOR_REGEX_ANSI_DECODE                                      \
    "\16|\17|"                                                           \
    "\33\177*("                                                          \
    "(\\["                                                               \
    "[0123456789:;<=>?\177]*"                                            \
    "([ !\"#$%&'()*+,.\177-]|\\/)*"                                      \
    "(([@ABCDEFGHIJKLMNOPQRSTUVWXYZ^_`abcdefghijklmnopqrstuvwxyz{|}~]|"  \
    "\\[|\\\\|\\])|\30|\32)?"                                            \
    ")|"                                                                 \
    "(\\][^\a\30\32\33]*(\a|\33\\\\))|"                                  \
    "(\\][^\a\n\30\32\33]*(\30|\32))|"                                  \
    "([PX^_][^\30\32\33]*\33\\\\)|"                                      \
    "([PX^_][^\a\n\30\32\33]*(\a|\30|\32))|"                            \
    "(([ !\"#$%&'()*+,.\177-]|\\/)*"                                     \
    "([0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ^_`abcdefghijklmnopqr" \
    "stuvwxyz{|}~]|\\[|\\\\|\\]|\30|\32)?)"                              \
    ")"

/* RGB color in the result of ANSI color parsing: flag + 0xRRGGBB */
#define GUI_COLOR_ANSI_RGB_FLAG               0x1000000

/* Parameter given to the callback after the last parameter of a sequence */
#define GUI_COLOR_ANSI_PARAM_END              -1

#define GUI_COLOR_ANSI_DEFAULT_FG 39
#define GUI_COLOR_ANSI_DEFAULT_BG 49

/* Callback for each parameter of an ANSI escape sequence */
typedef void (t_gui_color_ansi_param_cb)(char **output, int value,
                                         int color);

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
