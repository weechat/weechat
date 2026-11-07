/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* ANSI color functions (used by all GUI) */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <regex.h>

#include "../core/weechat.h"
#include "../core/core-config.h"
#include "../core/core-string.h"
#include "../core/core-utf8.h"
#include "../core/core-util.h"
#include "../plugins/plugin.h"
#include "gui-color.h"
#include "gui-color-ansi.h"


/* ANSI colors */
regex_t *gui_color_regex_ansi = NULL;
char *gui_color_ansi[16] =
{
    /* 0-7 */
    "black", "red", "green", "brown", "blue", "magenta", "cyan", "gray",
    /* 8-15 */
    "darkgray", "lightred", "lightgreen", "yellow", "lightblue", "lightmagenta",
    "lightcyan", "white",
};


/*
 * Check if an ANSI escape sequence (for example built with terminfo
 * capability "setaf") sets a terminal palette color, and not a RGB color.
 *
 * Return:
 *   1: sequence sets a palette color (for example "\e[97m" or "\e[38;5;214m")
 *   0: sequence sets a RGB color (for example "\e[38:2::0:0:255m") or is NULL
 */

int
gui_color_ansi_is_indexed (const char *sequence)
{
    if (!sequence)
        return 0;

    return (strstr (sequence, "38:2") || strstr (sequence, "38;2")
            || strstr (sequence, "48:2") || strstr (sequence, "48;2")) ?
        0 : 1;
}

/*
 * Convert the components of an ANSI RGB color (strings with a decimal number
 * between 0 and 255) to an RGB color (between 0x000000 and 0xFFFFFF).
 *
 * Return -1 if a component is invalid.
 */

int
gui_color_convert_ansi_rgb (const char *red, const char *green,
                            const char *blue)
{
    int r, g, b;

    if (!util_parse_int (red, 10, &r) || (r < 0) || (r > 255)
        || !util_parse_int (green, 10, &g) || (g < 0) || (g > 255)
        || !util_parse_int (blue, 10, &b) || (b < 0) || (b > 255))
    {
        return -1;
    }

    return (r << 16) | (g << 8) | b;
}

/*
 * Convert ANSI color codes to WeeChat colors (or removes them).
 *
 * This callback is called by gui_color_decode_ansi, it must not be called
 * directly.
 */

char *
gui_color_decode_ansi_cb (void *data, const char *text)
{
    char *text2, **items, *output, str_color[128];
    int i, keep_colors, length, num_items, value, rgb;

    keep_colors = (data) ? 1 : 0;;

    /* If we don't keep colors or if text is empty, just return empty string. */
    if (!keep_colors || !text || !text[0])
        return strdup ("");

    /* Only sequences ending with 'm' are used, the others are discarded. */
    length = strlen (text);
    if (text[length - 1] != 'm')
        return strdup ("");

    /* Sequence "\33[m" resets color. */
    if (length < 4)
        return strdup (gui_color_get_custom ("reset"));

    text2 = NULL;
    items = NULL;
    output = NULL;

    /* Extract text between "\33[" and "m". */
    text2 = string_strndup (text + 2, length - 3);
    if (!text2)
        goto end;

    items = string_split (text2, ";", NULL,
                          WEECHAT_STRING_SPLIT_STRIP_LEFT
                          | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                          | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                          0, &num_items);
    if (!items)
        goto end;

    output = malloc ((32 * num_items) + 1);
    if (!output)
        goto end;
    output[0] = '\0';

    for (i = 0; i < num_items; i++)
    {
        value = atoi (items[i]);
        switch (value)
        {
            case 0: /* Reset */
                strcat (output, gui_color_get_custom ("reset"));
                break;
            case 1: /* Bold */
                strcat (output, gui_color_get_custom ("bold"));
                break;
            case 2: /* Dim */
                strcat (output, gui_color_get_custom ("dim"));
                break;
            case 3: /* Italic */
                strcat (output, gui_color_get_custom ("italic"));
                break;
            case 4: /* Underline */
                strcat (output, gui_color_get_custom ("underline"));
                break;
            case 5: /* Blink */
                strcat (output, gui_color_get_custom ("blink"));
                break;
            case 7: /* Reverse */
                strcat (output, gui_color_get_custom ("reverse"));
                break;
            case 21: /* Remove bold */
                strcat (output, gui_color_get_custom ("-bold"));
                break;
            case 22: /* Remove dim */
                strcat (output, gui_color_get_custom ("-dim"));
                break;
            case 23: /* Remove italic */
                strcat (output, gui_color_get_custom ("-italic"));
                break;
            case 24: /* Remove underline */
                strcat (output, gui_color_get_custom ("-underline"));
                break;
            case 25: /* Remove blink */
                strcat (output, gui_color_get_custom ("-blink"));
                break;
            case 27: /* Remove reverse */
                strcat (output, gui_color_get_custom ("-reverse"));
                break;
            case 30: /* Text color */
            case 31:
            case 32:
            case 33:
            case 34:
            case 35:
            case 36:
            case 37:
                snprintf (str_color, sizeof (str_color),
                          "|%s",
                          gui_color_ansi[value - 30]);
                strcat (output, gui_color_get_custom (str_color));
                break;
            case 38: /* Text color */
                if (i + 1 < num_items)
                {
                    switch (atoi (items[i + 1]))
                    {
                        case 2: /* RGB color */
                            if (i + 4 < num_items)
                            {
                                rgb = gui_color_convert_ansi_rgb (
                                    items[i + 2], items[i + 3], items[i + 4]);
                                if (rgb >= 0)
                                {
                                    snprintf (
                                        str_color, sizeof (str_color),
                                        "|#%06x", rgb);
                                    strcat (output,
                                            gui_color_get_custom (str_color));
                                }
                                i += 4;
                            }
                            break;
                        case 5: /* Terminal color (0-255) */
                            if (i + 2 < num_items)
                            {
                                snprintf (str_color, sizeof (str_color),
                                          "|%d", atoi (items[i + 2]));
                                strcat (output, gui_color_get_custom (str_color));
                                i += 2;
                            }
                            break;
                    }
                }
                break;
            case 39: /* Default text color */
                strcat (output, gui_color_get_custom ("default"));
                break;
            case 40: /* Background color */
            case 41:
            case 42:
            case 43:
            case 44:
            case 45:
            case 46:
            case 47:
                snprintf (str_color, sizeof (str_color),
                          "|,%s",
                          gui_color_ansi[value - 40]);
                strcat (output, gui_color_get_custom (str_color));
                break;
            case 48: /* Background color */
                if (i + 1 < num_items)
                {
                    switch (atoi (items[i + 1]))
                    {
                        case 2: /* RGB color */
                            if (i + 4 < num_items)
                            {
                                rgb = gui_color_convert_ansi_rgb (
                                    items[i + 2], items[i + 3], items[i + 4]);
                                if (rgb >= 0)
                                {
                                    snprintf (
                                        str_color, sizeof (str_color),
                                        "|,#%06x", rgb);
                                    strcat (output,
                                            gui_color_get_custom (str_color));
                                }
                                i += 4;
                            }
                            break;
                        case 5: /* Terminal color (0-255) */
                            if (i + 2 < num_items)
                            {
                                snprintf (str_color, sizeof (str_color),
                                          "|,%d", atoi (items[i + 2]));
                                strcat (output, gui_color_get_custom (str_color));
                                i += 2;
                            }
                            break;
                    }
                }
                break;
            case 49: /* Default background color */
                strcat (output, gui_color_get_custom (",default"));
                break;
            case 90: /* Text color (bright) */
            case 91:
            case 92:
            case 93:
            case 94:
            case 95:
            case 96:
            case 97:
                snprintf (str_color, sizeof (str_color),
                          "|%s",
                          gui_color_ansi[value - 90 + 8]);
                strcat (output, gui_color_get_custom (str_color));
                break;
            case 100: /* Background color (bright) */
            case 101:
            case 102:
            case 103:
            case 104:
            case 105:
            case 106:
            case 107:
                snprintf (str_color, sizeof (str_color),
                          "|,%s",
                          gui_color_ansi[value - 100 + 8]);
                strcat (output, gui_color_get_custom (str_color));
                break;
        }
    }

end:
    string_free_split (items);
    free (text2);

    return (output) ? output : strdup ("");
}

/*
 * Convert ANSI color codes to WeeChat colors (or removes them).
 *
 * Note: result must be freed after use.
 */

char *
gui_color_decode_ansi (const char *string, int keep_colors)
{
    /* Allocate/compile regex if needed (first call). */
    if (!gui_color_regex_ansi)
    {
        gui_color_regex_ansi = malloc (sizeof (*gui_color_regex_ansi));
        if (!gui_color_regex_ansi)
            return NULL;
        if (string_regcomp (gui_color_regex_ansi,
                            GUI_COLOR_REGEX_ANSI_DECODE,
                            REG_EXTENDED) != 0)
        {
            free (gui_color_regex_ansi);
            gui_color_regex_ansi = NULL;
            return NULL;
        }
    }

    return string_replace_regex (string, gui_color_regex_ansi,
                                 "$0", '$',
                                 &gui_color_decode_ansi_cb,
                                 (void *)((unsigned long)keep_colors));
}

/*
 * Add an ANSI color code with a WeeChat attribute flag.
 */

void
gui_color_add_ansi_flag (char **output, int flag)
{
    switch (flag)
    {
        case GUI_COLOR_EXTENDED_BLINK_FLAG:
            string_dyn_concat (output, "\x1B[5m", -1);
            break;
        case GUI_COLOR_EXTENDED_DIM_FLAG:
            string_dyn_concat (output, "\x1B[2m", -1);
            break;
        case GUI_COLOR_EXTENDED_BOLD_FLAG:
            string_dyn_concat (output, "\x1B[1m", -1);
            break;
        case GUI_COLOR_EXTENDED_REVERSE_FLAG:
            string_dyn_concat (output, "\x1B[7m", -1);
            break;
        case GUI_COLOR_EXTENDED_ITALIC_FLAG:
            string_dyn_concat (output, "\x1B[3m", -1);
            break;
        case GUI_COLOR_EXTENDED_UNDERLINE_FLAG:
            string_dyn_concat (output, "\x1B[4m", -1);
            break;
        case GUI_COLOR_EXTENDED_KEEPATTR_FLAG:
            /* Nothing to do here (really? not sure). */
            break;
    }
}

/*
 * Convert a WeeChat color number to an ANSI color number.
 *
 * Return -1 if the color is not found.
 */

int
gui_color_weechat_to_ansi (int color)
{
    const char *ptr_color_name;
    int i;

    ptr_color_name = gui_color_search_index (color);
    if (!ptr_color_name)
        return -1;

    for (i = 0; i < 16; i++)
    {
        if (strcmp (gui_color_ansi[i], ptr_color_name) == 0)
            return i;
    }

    /* Color not found */
    return -1;
}

/*
 * Build an ANSI color code for a RGB color (if "rgb" >= 0) or a terminal
 * color "term" (0-255), for foreground or background.
 *
 * If "rgb_colors" is 0, a RGB color is replaced by the nearest color of the
 * 256-color palette (otherwise a 24-bit ANSI color code is used).
 */

void
gui_color_encode_ansi_rgb_term (char *buffer, int size, int rgb, int term,
                                int background, int rgb_colors)
{
    if ((rgb >= 0) && rgb_colors)
    {
        snprintf (buffer, size,
                  "\x1B[%d;2;%d;%d;%dm",
                  (background) ? 48 : 38,
                  (rgb >> 16) & 0xFF,
                  (rgb >> 8) & 0xFF,
                  rgb & 0xFF);
    }
    else
    {
        snprintf (buffer, size,
                  "\x1B[%d;5;%dm",
                  (background) ? 48 : 38,
                  (rgb >= 0) ? gui_color_downgrade_rgb_term (rgb) : term);
    }
}

/*
 * Convert a WeeChat color number at the beginning of "string" to an ANSI
 * color, and add it to "output": as foreground color with attributes if
 * "foreground" is 1, otherwise as background color. A RGB color "@#rrggbb"
 * is added as ANSI RGB color.
 *
 * Nothing is added if the color number is incomplete.
 *
 * Return the size (in bytes) of the color number in "string" (see function
 * gui_color_code_size_number_rgb).
 *
 * If "number" is not NULL, it is set to the color (see function
 * gui_color_code_size_number_rgb, with "rgb" not NULL).
 *
 * If "rgb_colors" is 0, a RGB color is replaced by the nearest color of the
 * 256-color palette (otherwise a 24-bit ANSI color code is used).
 */

int
gui_color_encode_ansi_number (char **output, const char *string,
                              int foreground, int *number, int rgb_colors)
{
    const char *ptr_string;
    char str_concat[128];
    int size, color, rgb, value, flag, ansi_color;

    size = gui_color_code_size_number_rgb (string, foreground, &color, &rgb);

    if (number)
        *number = color;

    if (color < 0)
        return size;

    if (foreground)
    {
        /* add attributes, in the same order as in string */
        ptr_string = string;
        if (ptr_string[0] == GUI_COLOR_EXTENDED_CHAR)
            ptr_string++;
        while ((flag = gui_color_attr_get_flag (ptr_string[0])) > 0)
        {
            gui_color_add_ansi_flag (output, flag);
            ptr_string++;
        }
    }

    value = color & GUI_COLOR_EXTENDED_MASK;

    if ((rgb >= 0) || (color & GUI_COLOR_EXTENDED_FLAG))
    {
        gui_color_encode_ansi_rgb_term (str_concat, sizeof (str_concat),
                                        rgb, value, !foreground, rgb_colors);
    }
    else
    {
        ansi_color = gui_color_weechat_to_ansi (value);
        if (foreground)
        {
            snprintf (str_concat, sizeof (str_concat),
                      "\x1B[%dm",
                      (ansi_color < 0) ?
                      GUI_COLOR_ANSI_DEFAULT_FG :
                      ((ansi_color < 8) ?
                       ansi_color + 30 : ansi_color - 8 + 90));
        }
        else
        {
            snprintf (str_concat, sizeof (str_concat),
                      "\x1B[%dm",
                      (ansi_color < 0) ?
                      GUI_COLOR_ANSI_DEFAULT_BG :
                      ((ansi_color < 8) ?
                       ansi_color + 40 : ansi_color - 8 + 100));
        }
    }
    string_dyn_concat (output, str_concat, -1);

    return size;
}

/*
 * Update an ANSI state with ANSI codes (SGR sequences, like "\x1B[1m") found
 * in a string.
 */

void
gui_color_ansi_state_update (struct t_gui_color_ansi_state *state,
                             const char *string)
{
    const char *ptr_string;
    int params[16], num_params, value, i;

    if (!state || !string)
        return;

    ptr_string = string;
    while ((ptr_string = strstr (ptr_string, "\x1B[")) != NULL)
    {
        ptr_string += 2;

        /* Read parameters, separated by ";" and ending with "m". */
        num_params = 0;
        value = 0;
        while (1)
        {
            if (isdigit ((unsigned char)ptr_string[0]))
            {
                if (value < 1000000)
                    value = (value * 10) + (ptr_string[0] - '0');
            }
            else if ((ptr_string[0] == ';') || (ptr_string[0] == 'm'))
            {
                if (num_params < (int)(sizeof (params) / sizeof (params[0])))
                    params[num_params++] = value;
                value = 0;
                if (ptr_string[0] == 'm')
                {
                    ptr_string++;
                    break;
                }
            }
            else
            {
                /* Not a SGR sequence: ignore it. */
                num_params = 0;
                break;
            }
            ptr_string++;
        }

        /* Apply parameters. */
        for (i = 0; i < num_params; i++)
        {
            value = params[i];
            if (value == 0)
            {
                state->fg[0] = '\0';
                state->bg[0] = '\0';
                state->attrs = 0;
            }
            else if ((value >= 1) && (value <= 7))
            {
                state->attrs |= (1 << value);
            }
            else if (value == 22)
            {
                /* Normal intensity: neither bold nor dim. */
                state->attrs &= ~((1 << 1) | (1 << 2));
            }
            else if ((value >= 21) && (value <= 27))
            {
                state->attrs &= ~(1 << (value - 20));
            }
            else if (((value >= 30) && (value <= 37))
                     || ((value >= 90) && (value <= 97)))
            {
                snprintf (state->fg, sizeof (state->fg), "%d", value);
            }
            else if (value == 39)
            {
                state->fg[0] = '\0';
            }
            else if (((value >= 40) && (value <= 47))
                     || ((value >= 100) && (value <= 107)))
            {
                snprintf (state->bg, sizeof (state->bg), "%d", value);
            }
            else if (value == 49)
            {
                state->bg[0] = '\0';
            }
            else if (((value == 38) || (value == 48))
                     && (i + 2 < num_params) && (params[i + 1] == 5))
            {
                snprintf ((value == 38) ? state->fg : state->bg,
                          sizeof (state->fg),
                          "%d;5;%d", value, params[i + 2]);
                i += 2;
            }
            else if (((value == 38) || (value == 48))
                     && (i + 4 < num_params) && (params[i + 1] == 2))
            {
                snprintf ((value == 38) ? state->fg : state->bg,
                          sizeof (state->fg),
                          "%d;2;%d;%d;%d",
                          (value == 38) ? 38 : 48,
                          params[i + 2] & 0xFF,
                          params[i + 3] & 0xFF,
                          params[i + 4] & 0xFF);
                i += 4;
            }
        }
    }
}

/*
 * Add ANSI codes to output to restore an ANSI state: full reset, then
 * attributes, foreground and background colors.
 */

void
gui_color_ansi_state_restore (char **output,
                              struct t_gui_color_ansi_state *state)
{
    char str_concat[64];
    int i;

    if (!output || !state)
        return;

    string_dyn_concat (output, "\x1B[0m", -1);
    for (i = 1; i <= 7; i++)
    {
        if (state->attrs & (1 << i))
        {
            snprintf (str_concat, sizeof (str_concat), "\x1B[%dm", i);
            string_dyn_concat (output, str_concat, -1);
        }
    }
    if (state->fg[0])
    {
        snprintf (str_concat, sizeof (str_concat), "\x1B[%sm", state->fg);
        string_dyn_concat (output, str_concat, -1);
    }
    if (state->bg[0])
    {
        snprintf (str_concat, sizeof (str_concat), "\x1B[%sm", state->bg);
        string_dyn_concat (output, str_concat, -1);
    }
}

/*
 * Build an ANSI color code for a terminal color (0-255) or a RGB color
 * number (24-bit ANSI color code), for foreground or background.
 *
 * If "rgb_colors" is 0, a RGB color is replaced by the nearest color of the
 * 256-color palette.
 */

void
gui_color_encode_ansi_color (char *buffer, int size, int color,
                             int background, int rgb_colors)
{
    gui_color_encode_ansi_rgb_term (buffer, size,
                                    gui_color_rgb_from_number (color), color,
                                    background, rgb_colors);
}

/*
 * Add an ANSI color code for a color of a color pair (see function
 * gui_color_get_pair_colors), text color or background: a terminal color
 * (0-255), -1 for the default color, or a RGB color with flag
 * GUI_COLOR_PAIR_RGB_FLAG.
 *
 * If "rgb_colors" is 0, a RGB color is replaced by the nearest color of the
 * 256-color palette (otherwise a 24-bit ANSI color code is used).
 */

void
gui_color_ansi_add_pair_color (char **output, int color, int background,
                               int rgb_colors)
{
    char str_concat[64];

    if ((color >= 0) && (color & GUI_COLOR_PAIR_RGB_FLAG) && !rgb_colors)
    {
        snprintf (str_concat, sizeof (str_concat), "\x1B[%d;5;%dm",
                  (background) ? 48 : 38,
                  gui_color_downgrade_rgb_term (color & 0xFFFFFF));
    }
    else if ((color >= 0) && (color & GUI_COLOR_PAIR_RGB_FLAG))
    {
        snprintf (str_concat, sizeof (str_concat),
                  "\x1B[%d;2;%d;%d;%dm",
                  (background) ? 48 : 38,
                  (color >> 16) & 0xFF,
                  (color >> 8) & 0xFF,
                  color & 0xFF);
    }
    else if (color < 0)
    {
        snprintf (str_concat, sizeof (str_concat), "\x1B[%dm",
                  (background) ?
                  GUI_COLOR_ANSI_DEFAULT_BG : GUI_COLOR_ANSI_DEFAULT_FG);
    }
    else
    {
        snprintf (str_concat, sizeof (str_concat), "\x1B[%d;5;%dm",
                  (background) ? 48 : 38, color);
    }
    string_dyn_concat (output, str_concat, -1);
}

/*
 * Replace WeeChat colors by ANSI colors.
 *
 * Color codes "save" and "restore" are emulated: the ANSI state (colors and
 * attributes) is tracked, saved on a stack (up to GUI_COLOR_MAX_SAVED_STYLES
 * levels) and sent again on restore, after a full reset.
 *
 * If "rgb_colors" is 0, RGB colors are replaced by the nearest color of the
 * 256-color palette (otherwise 24-bit ANSI color codes are used).
 *
 * Note: result must be freed after use.
 */

char *
gui_color_encode_ansi_rgb (const char *string, int rgb_colors)
{
    const unsigned char *ptr_string;
    char **out, str_concat[128];
    int color, length, ansi_color, fg, bg, attrs, is_text, depth;
    struct t_gui_color_ansi_state state;
    struct t_gui_color_ansi_state saved_states[GUI_COLOR_MAX_SAVED_STYLES];
    string_dyn_size_t size_before;

    if (!string)
        return NULL;

    out = string_dyn_alloc (((strlen (string) * 3) / 2) + 1);
    if (!out)
        return NULL;

    memset (&state, 0, sizeof (state));
    depth = 0;

    ptr_string = (unsigned char *)string;
    while (ptr_string && ptr_string[0])
    {
        size_before = ((struct t_string_dyn *)out)->size;
        is_text = 0;
        switch (ptr_string[0])
        {
            case GUI_COLOR_COLOR_CHAR:
                ptr_string++;
                switch (ptr_string[0])
                {
                    case GUI_COLOR_FG_CHAR:
                        ptr_string++;
                        ptr_string += gui_color_encode_ansi_number (
                            out, (const char *)ptr_string, 1, NULL, rgb_colors);
                        break;
                    case GUI_COLOR_BG_CHAR:
                        ptr_string++;
                        ptr_string += gui_color_encode_ansi_number (
                            out, (const char *)ptr_string, 0, NULL, rgb_colors);
                        break;
                    case GUI_COLOR_FG_BG_CHAR:
                        ptr_string++;
                        ptr_string += gui_color_encode_ansi_number (
                            out, (const char *)ptr_string, 1, &fg, rgb_colors);
                        /*
                         * Note: the comma is an old separator not used any
                         * more (since WeeChat 2.6), but we still use it here
                         * so in case of/upgrade this will not break colors in
                         * old messages.
                         */
                        if ((fg >= 0)
                            && ((ptr_string[0] == ',') || (ptr_string[0] == '~')))
                        {
                            ptr_string++;
                            ptr_string += gui_color_encode_ansi_number (
                                out, (const char *)ptr_string, 0, NULL,
                                rgb_colors);
                        }
                        break;
                    case GUI_COLOR_EXTENDED_CHAR:
                        ptr_string++;
                        ptr_string += gui_color_parse_digits (
                            (const char *)ptr_string, 5, &color);
                        /*
                         * Colors of the pair (the pair number is not a
                         * color), like on screen.
                         */
                        if ((color >= 0)
                            && (gui_color_get_pair_colors (color, &fg, &bg) > 0))
                        {
                            gui_color_ansi_add_pair_color (out, fg, 0,
                                                           rgb_colors);
                            gui_color_ansi_add_pair_color (out, bg, 1,
                                                           rgb_colors);
                        }
                        break;
                    case GUI_COLOR_EMPHASIS_CHAR:
                        ptr_string++;
                        break;
                    case GUI_COLOR_SAVE_CHAR:
                        ptr_string++;
                        if (depth < GUI_COLOR_MAX_SAVED_STYLES)
                            saved_states[depth] = state;
                        depth++;
                        break;
                    case GUI_COLOR_RESTORE_CHAR:
                        ptr_string++;
                        if (depth > 0)
                        {
                            depth--;
                            if (depth < GUI_COLOR_MAX_SAVED_STYLES)
                            {
                                gui_color_ansi_state_restore (
                                    out, &saved_states[depth]);
                            }
                        }
                        break;
                    case GUI_COLOR_BAR_CHAR:
                        ptr_string++;
                        switch (ptr_string[0])
                        {
                            case GUI_COLOR_BAR_FG_CHAR:
                                snprintf (str_concat, sizeof (str_concat),
                                          "\x1B[%dm",
                                          GUI_COLOR_ANSI_DEFAULT_FG);
                                string_dyn_concat (out, str_concat, -1);
                                ptr_string++;
                                break;
                            case GUI_COLOR_BAR_BG_CHAR:
                                snprintf (str_concat, sizeof (str_concat),
                                          "\x1B[%dm",
                                          GUI_COLOR_ANSI_DEFAULT_BG);
                                string_dyn_concat (out, str_concat, -1);
                                ptr_string++;
                                break;
                            case GUI_COLOR_BAR_DELIM_CHAR:
                                color = CONFIG_COLOR(config_color_chat_delimiters);
                                if (color & GUI_COLOR_EXTENDED_FLAG)
                                {
                                    gui_color_encode_ansi_color (
                                        str_concat, sizeof (str_concat),
                                        color & GUI_COLOR_EXTENDED_MASK, 0,
                                        rgb_colors);
                                }
                                else
                                {
                                    ansi_color = gui_color_weechat_to_ansi (
                                        CONFIG_COLOR(config_color_chat_delimiters));
                                    snprintf (str_concat, sizeof (str_concat),
                                              "\x1B[%dm",
                                              (ansi_color < 0) ?
                                              GUI_COLOR_ANSI_DEFAULT_FG :
                                              ((ansi_color < 8) ?
                                               ansi_color + 30 : ansi_color - 8 + 90));
                                }
                                string_dyn_concat (out, str_concat, -1);
                                ptr_string++;
                                break;
                            case GUI_COLOR_BAR_START_INPUT_CHAR:
                            case GUI_COLOR_BAR_START_INPUT_HIDDEN_CHAR:
                            case GUI_COLOR_BAR_MOVE_CURSOR_CHAR:
                            case GUI_COLOR_BAR_START_ITEM:
                            case GUI_COLOR_BAR_START_LINE_ITEM:
                            case GUI_COLOR_BAR_SPACER:
                                ptr_string++;
                                break;
                        }
                        break;
                    case GUI_COLOR_RESET_CHAR:
                        ptr_string++;
                        string_dyn_concat (out, "\x1B[39m\x1B[49m", -1);
                        break;
                    default:
                        ptr_string += gui_color_parse_digits (
                            (const char *)ptr_string, 2, &color);
                        if ((color >= 0) && (color < GUI_COLOR_NUM_COLORS))
                        {
                            fg = gui_color[color]->foreground;
                            bg = gui_color[color]->background;
                            attrs = gui_color_get_extended_flags (
                                gui_color[color]->attributes);
                            string_dyn_concat (out, "\x1B[0m", -1);
                            if (attrs & GUI_COLOR_EXTENDED_BLINK_FLAG)
                                string_dyn_concat (out, "\x1B[5m", -1);
                            if (attrs & GUI_COLOR_EXTENDED_DIM_FLAG)
                                string_dyn_concat (out, "\x1B[2m", -1);
                            if (attrs & GUI_COLOR_EXTENDED_BOLD_FLAG)
                                string_dyn_concat (out, "\x1B[1m", -1);
                            if (attrs & GUI_COLOR_EXTENDED_REVERSE_FLAG)
                                string_dyn_concat (out, "\x1B[7m", -1);
                            if (attrs & GUI_COLOR_EXTENDED_ITALIC_FLAG)
                                string_dyn_concat (out, "\x1B[3m", -1);
                            if (attrs & GUI_COLOR_EXTENDED_UNDERLINE_FLAG)
                                string_dyn_concat (out, "\x1B[4m", -1);
                            if ((fg > 0) && (fg & GUI_COLOR_EXTENDED_FLAG))
                                fg &= GUI_COLOR_EXTENDED_MASK;
                            if ((bg > 0) && (bg & GUI_COLOR_EXTENDED_FLAG))
                                bg &= GUI_COLOR_EXTENDED_MASK;
                            if (fg < 0)
                            {
                                string_dyn_concat (out, "\x1B[39m", -1);
                            }
                            else
                            {
                                gui_color_encode_ansi_color (
                                    str_concat, sizeof (str_concat), fg, 0,
                                    rgb_colors);
                                string_dyn_concat (out, str_concat, -1);
                            }
                            if (bg < 0)
                            {
                                string_dyn_concat (out, "\x1B[49m", -1);
                            }
                            else
                            {
                                gui_color_encode_ansi_color (
                                    str_concat, sizeof (str_concat), bg, 1,
                                    rgb_colors);
                                string_dyn_concat (out, str_concat, -1);
                            }
                        }
                        break;
                }
                break;
            case GUI_COLOR_SET_ATTR_CHAR:
                ptr_string++;
                if (gui_color_is_attr_char (ptr_string[0]))
                {
                    switch (ptr_string[0])
                    {
                        case GUI_COLOR_ATTR_BLINK_CHAR:
                            string_dyn_concat (out, "\x1B[5m", -1);
                            break;
                        case GUI_COLOR_ATTR_DIM_CHAR:
                            string_dyn_concat (out, "\x1B[2m", -1);
                            break;
                        case GUI_COLOR_ATTR_BOLD_CHAR:
                            string_dyn_concat (out, "\x1B[1m", -1);
                            break;
                        case GUI_COLOR_ATTR_REVERSE_CHAR:
                            string_dyn_concat (out, "\x1B[7m", -1);
                            break;
                        case GUI_COLOR_ATTR_ITALIC_CHAR:
                            string_dyn_concat (out, "\x1B[3m", -1);
                            break;
                        case GUI_COLOR_ATTR_UNDERLINE_CHAR:
                            string_dyn_concat (out, "\x1B[4m", -1);
                            break;
                    }
                    ptr_string++;
                }
                break;
            case GUI_COLOR_REMOVE_ATTR_CHAR:
                ptr_string++;
                if (gui_color_is_attr_char (ptr_string[0]))
                {
                    switch (ptr_string[0])
                    {
                        case GUI_COLOR_ATTR_BLINK_CHAR:
                            string_dyn_concat (out, "\x1B[25m", -1);
                            break;
                        case GUI_COLOR_ATTR_DIM_CHAR:
                            string_dyn_concat (out, "\x1B[22m", -1);
                            break;
                       case GUI_COLOR_ATTR_BOLD_CHAR:
                            string_dyn_concat (out, "\x1B[21m", -1);
                            break;
                        case GUI_COLOR_ATTR_REVERSE_CHAR:
                            string_dyn_concat (out, "\x1B[27m", -1);
                            break;
                        case GUI_COLOR_ATTR_ITALIC_CHAR:
                            string_dyn_concat (out, "\x1B[23m", -1);
                            break;
                        case GUI_COLOR_ATTR_UNDERLINE_CHAR:
                            string_dyn_concat (out, "\x1B[24m", -1);
                            break;
                    }
                    ptr_string++;
                }
                break;
            case GUI_COLOR_RESET_CHAR:
                string_dyn_concat (out, "\x1B[0m", -1);
                ptr_string++;
                break;
            default:
                length = utf8_char_size ((char *)ptr_string);
                if (length == 0)
                    length = 1;
                string_dyn_concat (out, (const char *)ptr_string, length);
                ptr_string += length;
                is_text = 1;
                break;
        }
        /* Update ANSI state with the codes just added. */
        if (!is_text)
            gui_color_ansi_state_update (&state, *out + size_before - 1);
    }

    return string_dyn_free (out, 0);
}

/*
 * Replace WeeChat colors by ANSI colors (with 24-bit ANSI color codes for
 * RGB colors).
 *
 * Note: result must be freed after use.
 */

char *
gui_color_encode_ansi (const char *string)
{
    return gui_color_encode_ansi_rgb (string, 1);
}

/*
 * End ANSI colors.
 */

void
gui_color_ansi_end (void)
{
    if (gui_color_regex_ansi)
    {
        regfree (gui_color_regex_ansi);
        free (gui_color_regex_ansi);
        gui_color_regex_ansi = NULL;
    }
}
