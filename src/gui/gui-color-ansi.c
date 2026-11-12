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
 * Get the value of a parameter of an ANSI escape sequence (an empty parameter
 * is 0); sub-parameters after the value (separated by ":") are ignored.
 *
 * Return the value, -1 if the parameter is not a number or is greater than
 * 65535.
 */

int
gui_color_ansi_param_value (const char *param)
{
    char *error;
    long value;

    if (!param || !param[0])
        return 0;

    value = strtol (param, &error, 10);
    if ((error[0] && (error[0] != ':')) || (value < 0) || (value > 65535))
        return -1;

    return (int)value;
}

/*
 * Convert the components of an ANSI RGB color (strings with a decimal number
 * between 0 and 255, an empty string is 0) to an RGB color (between 0x000000
 * and 0xFFFFFF).
 *
 * Return -1 if a component is invalid.
 */

int
gui_color_convert_ansi_rgb (const char *red, const char *green,
                            const char *blue)
{
    int r, g, b;

    r = gui_color_ansi_param_value (red);
    g = gui_color_ansi_param_value (green);
    b = gui_color_ansi_param_value (blue);

    if ((r < 0) || (r > 255) || (g < 0) || (g > 255) || (b < 0) || (b > 255))
        return -1;

    return (r << 16) | (g << 8) | b;
}

/*
 * Get a color in arguments of a color of an ANSI escape sequence: type of
 * color and its values: 5 and N (terminal color) or 2 and R, G, B (RGB color).
 *
 * Return the terminal color (0-255), the RGB color with flag
 * GUI_COLOR_ANSI_RGB_FLAG (GUI_COLOR_ANSI_RGB_FLAG | 0xRRGGBB), -1 if the
 * color is invalid, -2 if the color is incomplete or has an unknown type.
 */

int
gui_color_ansi_color (int type, char **values, int num_values)
{
    int color;

    switch (type)
    {
        case 2: /* RGB color */
            if (num_values < 3)
                return -2;
            color = gui_color_convert_ansi_rgb (values[0], values[1],
                                                values[2]);
            return (color >= 0) ? (GUI_COLOR_ANSI_RGB_FLAG | color) : -1;
        case 5: /* Terminal color (0-255) */
            if (num_values < 1)
                return -2;
            color = gui_color_ansi_param_value (values[0]);
            return ((color >= 0) && (color <= 255)) ? color : -1;
    }

    return -2;
}

/*
 * Parse the color in sub-parameters of a parameter 38 (text color), 48
 * (background color) or 58 (underline color) of an ANSI escape sequence
 * (sub-parameters are separated by ":"): "38:5:N" (terminal color),
 * "38:2:R:G:B" or "38:2:<color space>:R:G:B" (RGB color).
 *
 * Return the color (see function gui_color_ansi_color), -1 if the color is
 * invalid or incomplete.
 */

int
gui_color_ansi_parse_color_sub_params (char **sub_params, int num_sub_params)
{
    int type, first_value, color;

    type = (num_sub_params >= 2) ?
        gui_color_ansi_param_value (sub_params[1]) : -1;
    first_value = ((type == 2) && (num_sub_params >= 6)) ? 3 : 2;
    color = gui_color_ansi_color (type, sub_params + first_value,
                                  num_sub_params - first_value);

    return (color >= 0) ? color : -1;
}

/*
 * Parse the color after a parameter 38 (text color), 48 (background color)
 * or 58 (underline color) of an ANSI escape sequence: "5;N" (terminal color)
 * or "2;R;G;B" (RGB color).
 *
 * On input, *index is the index of parameter 38/48/58 in items; on output, it
 * is the index of the last parameter of the color. If the color is incomplete
 * or has an unknown type, all the remaining parameters are ignored.
 *
 * Return the terminal color (0-255), the RGB color with flag
 * GUI_COLOR_ANSI_RGB_FLAG (GUI_COLOR_ANSI_RGB_FLAG | 0xRRGGBB), -1 if the
 * color is invalid.
 */

int
gui_color_ansi_parse_color (char **items, int num_items, int *index)
{
    int type, color;

    type = (*index + 1 < num_items) ?
        gui_color_ansi_param_value (items[*index + 1]) : -1;
    color = gui_color_ansi_color (type, items + *index + 2,
                                  num_items - *index - 2);
    if (color == -2)
    {
        /* Incomplete color or unknown type: ignore remaining parameters. */
        *index = num_items - 1;
        return -1;
    }
    *index += (type == 2) ? 4 : 2;

    return color;
}

/*
 * Build the name of a color returned by function gui_color_ansi_parse_color,
 * with a prefix (for example "|" or "|,"): terminal color ("|208") or RGB
 * color ("|#ff8800").
 */

void
gui_color_ansi_color_name (char *buffer, int size, const char *prefix,
                           int color)
{
    if (color & GUI_COLOR_ANSI_RGB_FLAG)
    {
        snprintf (buffer, size, "%s#%06x",
                  prefix, color & 0xFFFFFF);
    }
    else
    {
        snprintf (buffer, size, "%s%d", prefix, color);
    }
}

/*
 * Parse an ANSI escape sequence: for each parameter of a SGR sequence
 * ("\33[" + parameters + "m"), call the callback with the value of the
 * parameter and its color (for 38 and 48: terminal color 0-255, or RGB color
 * with flag GUI_COLOR_ANSI_RGB_FLAG; -1 for other parameters), then call it
 * with GUI_COLOR_ANSI_PARAM_END; the callback adds its result in "output".
 *
 * The other escape sequences are removed (empty result).
 *
 * Note: result must be freed after use.
 */

char *
gui_color_ansi_parse_sequence (const char *sequence,
                               t_gui_color_ansi_param_cb *callback)
{
    char *text2, **items, **sub_params, **output, *result;
    int i, length, num_items, num_sub_params, value, color;

    if (!sequence || !sequence[0])
        return strdup ("");

    /* DEL is ignored inside a control sequence. */
    if (strchr (sequence, '\177'))
    {
        text2 = string_replace (sequence, "\177", "");
        result = (text2) ?
            gui_color_ansi_parse_sequence (text2, callback) :
            strdup ("");
        free (text2);
        return result;
    }

    /*
     * Only SGR sequences are used: "\33[" + parameters + "m", where parameters
     * contain only digits, ";" and ":" (no private marker like "<", "=", ">"
     * or "?" and no intermediate bytes); the others are discarded.
     */
    length = strlen (sequence);
    if ((length < 3)
        || (sequence[1] != '[')
        || (sequence[length - 1] != 'm')
        || ((int)strspn (sequence + 2, "0123456789:;") != length - 3))
    {
        return strdup ("");
    }

    output = string_dyn_alloc (32);
    if (!output)
        return strdup ("");

    /* Sequence "\33[m" resets attributes and colors. */
    if (length < 4)
    {
        (callback) (output, 0, -1);
        (callback) (output, GUI_COLOR_ANSI_PARAM_END, -1);
        return string_dyn_free (output, 0);
    }

    text2 = NULL;
    items = NULL;

    /* Extract text between "\33[" and "m". */
    text2 = string_strndup (sequence + 2, length - 3);
    if (!text2)
        goto end;

    /*
     * Keep empty parameters: an empty parameter is 0 (see function
     * gui_color_ansi_param_value), for example "\33[;1m" is "\33[0;1m".
     */
    items = string_split (text2, ";", NULL, 0, 0, &num_items);
    if (!items)
        goto end;

    for (i = 0; i < num_items; i++)
    {
        /*
         * Sub-parameters (separated by ":"): at most 6 are used, for example
         * "38:2:<color space>:R:G:B".
         */
        sub_params = NULL;
        num_sub_params = 0;
        if (strchr (items[i], ':'))
        {
            sub_params = string_split (items[i], ":", NULL, 0, 7,
                                       &num_sub_params);
            if (!sub_params)
                continue;
        }
        value = gui_color_ansi_param_value (items[i]);
        color = -1;
        if ((value == 38) || (value == 48) || (value == 58))
        {
            color = (sub_params) ?
                gui_color_ansi_parse_color_sub_params (sub_params,
                                                       num_sub_params) :
                gui_color_ansi_parse_color (items, num_items, &i);
            /* Invalid color, or underline color (not supported): ignored. */
            if ((color < 0) || (value == 58))
                value = -1;
        }
        else if ((value == 4) && sub_params && (num_sub_params >= 2)
                 && (gui_color_ansi_param_value (sub_params[1]) == 0))
        {
            /* "4:0" is no underline. */
            value = 24;
        }
        /* Invalid value (not a number or out of range) is ignored. */
        if (value >= 0)
            (callback) (output, value, color);
        string_free_split (sub_params);
    }
    (callback) (output, GUI_COLOR_ANSI_PARAM_END, -1);

end:
    string_free_split (items);
    free (text2);

    return string_dyn_free (output, 0);
}

/*
 * Callback for each parameter of an ANSI escape sequence, to convert ANSI
 * colors to WeeChat colors (see function gui_color_ansi_parse_sequence).
 */

void
gui_color_decode_ansi_param_cb (char **output, int value, int color)
{
    char str_color[128];

    switch (value)
    {
        case 0: /* Reset */
            string_dyn_concat (output, gui_color_get_custom ("reset"), -1);
            break;
        case 1: /* Bold */
            string_dyn_concat (output, gui_color_get_custom ("bold"), -1);
            break;
        case 2: /* Dim */
            string_dyn_concat (output, gui_color_get_custom ("dim"), -1);
            break;
        case 3: /* Italic */
            string_dyn_concat (output, gui_color_get_custom ("italic"), -1);
            break;
        case 4: /* Underline */
            string_dyn_concat (output, gui_color_get_custom ("underline"), -1);
            break;
        case 5: /* Blink */
        case 6: /* Rapid blink */
            string_dyn_concat (output, gui_color_get_custom ("blink"), -1);
            break;
        case 7: /* Reverse */
            string_dyn_concat (output, gui_color_get_custom ("reverse"), -1);
            break;
        case 21: /* Remove bold */
            string_dyn_concat (output, gui_color_get_custom ("-bold"), -1);
            break;
        case 22: /* Normal intensity: remove bold and dim */
            string_dyn_concat (output, gui_color_get_custom ("-bold"), -1);
            string_dyn_concat (output, gui_color_get_custom ("-dim"), -1);
            break;
        case 23: /* Remove italic */
            string_dyn_concat (output, gui_color_get_custom ("-italic"), -1);
            break;
        case 24: /* Remove underline */
            string_dyn_concat (output, gui_color_get_custom ("-underline"), -1);
            break;
        case 25: /* Remove blink */
            string_dyn_concat (output, gui_color_get_custom ("-blink"), -1);
            break;
        case 27: /* Remove reverse */
            string_dyn_concat (output, gui_color_get_custom ("-reverse"), -1);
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
            string_dyn_concat (output, gui_color_get_custom (str_color), -1);
            break;
        case 38: /* Text color */
        case 48: /* Background color */
            gui_color_ansi_color_name (str_color, sizeof (str_color),
                                       (value == 38) ? "|" : "|,", color);
            string_dyn_concat (output, gui_color_get_custom (str_color), -1);
            break;
        case 39: /* Default text color */
            string_dyn_concat (output, gui_color_get_custom ("|default"), -1);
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
            string_dyn_concat (output, gui_color_get_custom (str_color), -1);
            break;
        case 49: /* Default background color */
            string_dyn_concat (output, gui_color_get_custom (",default"), -1);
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
            string_dyn_concat (output, gui_color_get_custom (str_color), -1);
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
            string_dyn_concat (output, gui_color_get_custom (str_color), -1);
            break;
    }
}

/*
 * Callback for each parameter of an ANSI escape sequence, to build the
 * normalized ANSI escape sequence (see function gui_color_normalize_ansi).
 */

void
gui_color_normalize_ansi_param_cb (char **output, int value, int color)
{
    char str_param[64];

    if (value == GUI_COLOR_ANSI_PARAM_END)
    {
        if ((*output)[0])
            string_dyn_concat (output, "m", -1);
        return;
    }

    if ((value == 38) || (value == 48))
    {
        if (color & GUI_COLOR_ANSI_RGB_FLAG)
        {
            snprintf (str_param, sizeof (str_param), "%d;2;%d;%d;%d",
                      value,
                      (color >> 16) & 0xFF,
                      (color >> 8) & 0xFF,
                      color & 0xFF);
        }
        else
        {
            snprintf (str_param, sizeof (str_param), "%d;5;%d", value, color);
        }
    }
    else
    {
        snprintf (str_param, sizeof (str_param), "%d", value);
    }
    string_dyn_concat (output, ((*output)[0]) ? ";" : "\33[", -1);
    string_dyn_concat (output, str_param, -1);
}

/*
 * Get a copy of a string to search ANSI escape sequences in: chars which are
 * not ASCII are replaced by "\x01" (the copy has the same length).
 *
 * Escape sequences contain only ASCII chars and the text between them is
 * copied from the original string, so this does not change the result, but
 * the regex then matches with any locale and any C library, even when the
 * string contains bytes which are not valid UTF-8 (for example a window title
 * in ISO-8859-1).
 *
 * Note: result must be freed after use.
 */

char *
gui_color_ansi_string_ascii (const char *string)
{
    char *result, *ptr_result;

    result = strdup (string);
    if (!result)
        return NULL;

    for (ptr_result = result; ptr_result[0]; ptr_result++)
    {
        if ((unsigned char)ptr_result[0] >= 0x80)
            ptr_result[0] = '\x01';
    }

    return result;
}

/*
 * Search for an ANSI escape sequence in a string of the given length.
 *
 * If possible (flag REG_STARTEND), the length is given to regexec, so that
 * regexec does not compute the length of the string at each call (a string
 * with many escape sequences is decoded in a linear time).
 *
 * Return the value returned by regexec.
 */

int
gui_color_ansi_regexec (regex_t *regex, const char *string, size_t length,
                        regmatch_t *regex_match)
{
#ifdef REG_STARTEND
    regex_match->rm_so = 0;
    regex_match->rm_eo = (regoff_t)length;
    return regexec (regex, string, 1, regex_match, REG_STARTEND);
#else
    /* Make C compiler happy. */
    (void) length;
    return regexec (regex, string, 1, regex_match, 0);
#endif
}

/*
 * Replace ANSI escape sequences in a string: each SGR sequence is replaced by
 * the output of the callback called for each of its parameters (if
 * keep_colors is 1), the other escape sequences are removed.
 *
 * The WeeChat color codes "remove attribute" (char ESC and a char for the
 * attribute) are kept as-is, unless keep_shift_in is 1: the string is then a
 * text for IRC, where the chars used for attributes are IRC codes (for example
 * "\x02" is bold), so the char ESC is alone; the codes "set attribute" are
 * also kept after a sequence which is cut (they start with the char SUB, which
 * cancels a sequence).
 *
 * The char SI (shift in) is kept if keep_shift_in is 1 (it is also the IRC
 * reset code), otherwise it is removed; the char SO (shift out) is always
 * removed.
 *
 * Note: result must be freed after use.
 */

char *
gui_color_ansi_replace (const char *string, int keep_colors,
                        int keep_shift_in,
                        t_gui_color_ansi_param_cb *callback)
{
    char **output, *sequence, *code, *string_ascii;
    const char *ptr_string, *ptr_ascii;
    regmatch_t regex_match;
    regoff_t pos;
    size_t length;

    if (!string)
        return NULL;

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

    /* Without ESC, SI and SO, there is nothing to replace. */
    if (!strpbrk (string, "\33\16\17"))
        return strdup (string);

    /*
     * Sequences are searched in a copy with only ASCII chars, if the string
     * has other chars.
     */
    string_ascii = NULL;
    if (utf8_has_8bits (string))
    {
        string_ascii = gui_color_ansi_string_ascii (string);
        if (!string_ascii)
            return NULL;
    }

    length = strlen (string);
    output = string_dyn_alloc (length + 1);
    if (!output)
    {
        free (string_ascii);
        return NULL;
    }

    /* Replace each ANSI escape sequence. */
    ptr_string = string;
    ptr_ascii = (string_ascii) ? string_ascii : string;
    while ((length > 0)
           && (gui_color_ansi_regexec (gui_color_regex_ansi, ptr_ascii,
                                       length, &regex_match) == 0)
           && (regex_match.rm_eo > regex_match.rm_so))
    {
        string_dyn_concat (output, ptr_string, regex_match.rm_so);
        if (!keep_shift_in
            && (regex_match.rm_eo - regex_match.rm_so == 1)
            && (ptr_string[regex_match.rm_so] == GUI_COLOR_REMOVE_ATTR_CHAR)
            && (ptr_string[regex_match.rm_eo] >= GUI_COLOR_ATTR_BOLD_CHAR)
            && (ptr_string[regex_match.rm_eo] <= GUI_COLOR_ATTR_DIM_CHAR))
        {
            /*
             * WeeChat color code "remove attribute" (same char as the
             * beginning of an escape sequence): kept as-is.
             */
            string_dyn_concat (output, ptr_string + regex_match.rm_so, 2);
            ptr_string += regex_match.rm_eo + 1;
            ptr_ascii += regex_match.rm_eo + 1;
            length -= regex_match.rm_eo + 1;
            continue;
        }
        if (!keep_shift_in
            && (regex_match.rm_eo - regex_match.rm_so > 1)
            && (ptr_string[regex_match.rm_eo - 1] == GUI_COLOR_SET_ATTR_CHAR)
            && (ptr_string[regex_match.rm_eo] >= GUI_COLOR_ATTR_BOLD_CHAR)
            && (ptr_string[regex_match.rm_eo] <= GUI_COLOR_ATTR_DIM_CHAR))
        {
            /*
             * Sequence cut before a WeeChat color code "set attribute" (same
             * char as SUB, which cancels a sequence): the code is kept, and
             * a string (OSC, DCS, ...) is unterminated: only its first two
             * chars are removed (DEL is ignored after ESC).
             */
            regex_match.rm_eo--;
            pos = regex_match.rm_so + 1;
            while ((pos < regex_match.rm_eo) && (ptr_string[pos] == '\177'))
            {
                pos++;
            }
            if ((pos < regex_match.rm_eo) && strchr ("]PX^_", ptr_string[pos]))
                regex_match.rm_eo = pos + 1;
        }
        if ((ptr_string[regex_match.rm_so] == '\16')
            || (ptr_string[regex_match.rm_so] == '\17'))
        {
            if (keep_shift_in && (ptr_string[regex_match.rm_so] == '\17'))
                string_dyn_concat (output, ptr_string + regex_match.rm_so, 1);
        }
        /* Only SGR sequences (ending with "m") are used. */
        else if (keep_colors && (ptr_string[regex_match.rm_eo - 1] == 'm'))
        {
            sequence = string_strndup (ptr_string + regex_match.rm_so,
                                       regex_match.rm_eo - regex_match.rm_so);
            if (sequence)
            {
                code = gui_color_ansi_parse_sequence (sequence, callback);
                if (code)
                {
                    string_dyn_concat (output, code, -1);
                    free (code);
                }
                free (sequence);
            }
        }
        ptr_string += regex_match.rm_eo;
        ptr_ascii += regex_match.rm_eo;
        length -= regex_match.rm_eo;
    }
    string_dyn_concat (output, ptr_string, -1);

    free (string_ascii);

    return string_dyn_free (output, 0);
}

/*
 * Replace ANSI colors by WeeChat colors.
 *
 * If keep_colors == 0: removes any color/style in message otherwise keeps
 * colors.
 *
 * Note: result must be freed after use.
 */

char *
gui_color_decode_ansi (const char *string, int keep_colors)
{
    return gui_color_ansi_replace (string, keep_colors, 0,
                                   &gui_color_decode_ansi_param_cb);
}

/*
 * Normalize ANSI escape sequences: each SGR sequence is replaced by a SGR
 * sequence with only the parameters which are used, in a canonical form
 * ("\33[" + parameters separated by ";" + "m"), where each parameter is a
 * number, and colors are "38;5;N", "48;5;N" (terminal color) or
 * "38;2;R;G;B", "48;2;R;G;B" (RGB color, components in range 0-255); a
 * sequence without parameter used is removed, and the other escape sequences
 * are removed, like char SO (shift out); char SI (shift in) is kept, because
 * it is also the IRC reset code ("^O") in text already formatted for IRC.
 *
 * If keep_colors == 0, all escape sequences are removed (SI is kept).
 *
 * Note: result must be freed after use.
 */

char *
gui_color_normalize_ansi (const char *string, int keep_colors)
{
    return gui_color_ansi_replace (string, keep_colors, 1,
                                   &gui_color_normalize_ansi_param_cb);
}

/*
 * Update attributes enabled in output of gui_color_encode_ansi before a text
 * color with the given attribute flags: without flag "keep attributes", the
 * text color removes all attributes on screen, so the attributes enabled in
 * output are removed (the attributes of the color are added after).
 */

void
gui_color_ansi_update_attrs (char **output, int *attrs_on, int flags)
{
    int remove;

    if (flags & GUI_COLOR_EXTENDED_KEEPATTR_FLAG)
    {
        *attrs_on |= flags & GUI_COLOR_EXTENDED_ATTR_FLAGS;
        return;
    }

    remove = *attrs_on;
    if (remove & (GUI_COLOR_EXTENDED_BOLD_FLAG | GUI_COLOR_EXTENDED_DIM_FLAG))
        string_dyn_concat (output, "\x1B[22m", -1);
    if (remove & GUI_COLOR_EXTENDED_ITALIC_FLAG)
        string_dyn_concat (output, "\x1B[23m", -1);
    if (remove & GUI_COLOR_EXTENDED_UNDERLINE_FLAG)
        string_dyn_concat (output, "\x1B[24m", -1);
    if (remove & GUI_COLOR_EXTENDED_BLINK_FLAG)
        string_dyn_concat (output, "\x1B[25m", -1);
    if (remove & GUI_COLOR_EXTENDED_REVERSE_FLAG)
        string_dyn_concat (output, "\x1B[27m", -1);
    *attrs_on = flags & GUI_COLOR_EXTENDED_ATTR_FLAGS;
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
 * Add ANSI color codes for the attribute flags of a WeeChat color (integer
 * with flags like GUI_COLOR_EXTENDED_BOLD_FLAG), and update attributes
 * enabled in output of gui_color_encode_ansi: without flag "keep attributes",
 * the attributes enabled before are removed first (see
 * gui_color_ansi_update_attrs).
 */

void
gui_color_add_ansi_attrs (char **output, int color, int *attrs_on)
{
    int flags[] = { GUI_COLOR_EXTENDED_BLINK_FLAG, GUI_COLOR_EXTENDED_DIM_FLAG,
                    GUI_COLOR_EXTENDED_BOLD_FLAG, GUI_COLOR_EXTENDED_REVERSE_FLAG,
                    GUI_COLOR_EXTENDED_ITALIC_FLAG,
                    GUI_COLOR_EXTENDED_UNDERLINE_FLAG, 0 };
    int i;

    gui_color_ansi_update_attrs (output, attrs_on, color);
    for (i = 0; flags[i]; i++)
    {
        if (color & flags[i])
            gui_color_add_ansi_flag (output, flags[i]);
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
 * color "term" (0-255), for foreground or background; like on screen, a
 * terminal color greater than 255 is the default color.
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
    else if ((rgb < 0) && (term > 255))
    {
        snprintf (buffer, size,
                  "\x1B[%dm",
                  (background) ?
                  GUI_COLOR_ANSI_DEFAULT_BG : GUI_COLOR_ANSI_DEFAULT_FG);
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
 * Add ANSI color code for a WeeChat color, text color or background:
 * extended color (with flag GUI_COLOR_EXTENDED_FLAG, terminal color or RGB
 * color number) or basic WeeChat color; attribute flags in color are ignored.
 *
 * If "rgb_colors" is 0, a RGB color is replaced by the nearest color of the
 * 256-color palette.
 */

void
gui_color_add_ansi_color (char **output, int color, int background,
                          int rgb_colors)
{
    char str_concat[64];
    int ansi_color, base;

    if ((color >= 0) && (color & GUI_COLOR_EXTENDED_FLAG))
    {
        gui_color_encode_ansi_color (str_concat, sizeof (str_concat),
                                     color & GUI_COLOR_EXTENDED_MASK,
                                     background, rgb_colors);
    }
    else
    {
        /* Basic colors: 30-37 or 90-97 (text), 40-47 or 100-107 (background). */
        base = (background) ? 40 : 30;
        ansi_color = gui_color_weechat_to_ansi (
            color & GUI_COLOR_EXTENDED_MASK);
        snprintf (str_concat, sizeof (str_concat),
                  "\x1B[%dm",
                  (ansi_color < 0) ?
                  ((background) ?
                   GUI_COLOR_ANSI_DEFAULT_BG : GUI_COLOR_ANSI_DEFAULT_FG) :
                  ((ansi_color < 8) ?
                   base + ansi_color : base + 60 + ansi_color - 8));
    }
    string_dyn_concat (output, str_concat, -1);
}

/*
 * Add ANSI color codes for a WeeChat color number read by function
 * gui_color_code_size_number_rgb (with "rgb" not NULL): as foreground color
 * with its attributes if "foreground" is 1 (and update attributes enabled in
 * output, see function gui_color_add_ansi_attrs), otherwise as background
 * color.
 *
 * Like on screen, an incomplete color or an invalid basic color is ignored
 * with its attributes, and a terminal color greater than 255 is the default
 * color.
 *
 * If "rgb_colors" is 0, a RGB color is replaced by the nearest color of the
 * 256-color palette (otherwise a 24-bit ANSI color code is used).
 */

void
gui_color_encode_ansi_add_number (char **output, int color, int rgb,
                                  int foreground, int *attrs_on,
                                  int rgb_colors)
{
    char str_concat[64];

    if (color < 0)
        return;

    if ((rgb < 0) && !(color & GUI_COLOR_EXTENDED_FLAG)
        && !gui_color_search_index (color & GUI_COLOR_EXTENDED_MASK))
    {
        return;
    }

    if (foreground)
        gui_color_add_ansi_attrs (output, color, attrs_on);

    if ((rgb >= 0) || (color & GUI_COLOR_EXTENDED_FLAG))
    {
        gui_color_encode_ansi_rgb_term (str_concat, sizeof (str_concat),
                                        rgb, color & GUI_COLOR_EXTENDED_MASK,
                                        !foreground, rgb_colors);
        string_dyn_concat (output, str_concat, -1);
    }
    else
    {
        gui_color_add_ansi_color (output, color, !foreground, rgb_colors);
    }
}

/*
 * Convert a WeeChat color number at the beginning of "string" to an ANSI
 * color, and add it to "output": as foreground color with attributes if
 * "foreground" is 1, otherwise as background color (see function
 * gui_color_encode_ansi_add_number).
 *
 * Return the size (in bytes) of the color number in "string" (see function
 * gui_color_code_size_number_rgb).
 */

int
gui_color_encode_ansi_number (char **output, const char *string,
                              int foreground, int *attrs_on, int rgb_colors)
{
    int size, color, rgb;

    size = gui_color_code_size_number_rgb (string, foreground, &color, &rgb);

    gui_color_encode_ansi_add_number (output, color, rgb, foreground,
                                      attrs_on, rgb_colors);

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
 * Get the attributes of an ANSI state, as flags of a WeeChat color (like
 * GUI_COLOR_EXTENDED_BOLD_FLAG).
 */

int
gui_color_ansi_state_attr_flags (struct t_gui_color_ansi_state *state)
{
    int flags;

    flags = 0;

    if (!state)
        return flags;

    if (state->attrs & (1 << 1))
        flags |= GUI_COLOR_EXTENDED_BOLD_FLAG;
    if (state->attrs & (1 << 2))
        flags |= GUI_COLOR_EXTENDED_DIM_FLAG;
    if (state->attrs & (1 << 3))
        flags |= GUI_COLOR_EXTENDED_ITALIC_FLAG;
    if (state->attrs & (1 << 4))
        flags |= GUI_COLOR_EXTENDED_UNDERLINE_FLAG;
    if (state->attrs & (1 << 5))
        flags |= GUI_COLOR_EXTENDED_BLINK_FLAG;
    if (state->attrs & (1 << 7))
        flags |= GUI_COLOR_EXTENDED_REVERSE_FLAG;

    return flags;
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
 * Add ANSI color codes for a WeeChat text and background color code (after
 * "*"): text color with attributes, then background color after "~" (or ","
 * in old strings).
 *
 * Like on screen (see function gui_window_string_apply_color_fg_bg), the code
 * is ignored with its attributes if the text color or the background is
 * incomplete; an invalid basic color is ignored (with the attributes for an
 * invalid basic text color).
 *
 * Return pointer to the string after the color code.
 */

const unsigned char *
gui_color_encode_ansi_fg_bg_code (char **output, const unsigned char *string,
                                  int *attrs_on, int rgb_colors)
{
    int fg, fg_rgb, bg, bg_rgb;

    bg = -1;
    bg_rgb = -1;
    string += gui_color_code_size_number_rgb ((const char *)string, 1,
                                              &fg, &fg_rgb);
    /*
     * Note: the comma is an old separator not used any more
     * (since WeeChat 2.6), but we still use it here so in case of /upgrade
     * this will not break colors in old messages.
     */
    if ((fg >= 0) && ((string[0] == ',') || (string[0] == '~')))
    {
        string++;
        string += gui_color_code_size_number_rgb ((const char *)string, 0,
                                                  &bg, &bg_rgb);
    }

    if ((fg < 0) || (bg < 0))
        return string;

    gui_color_encode_ansi_add_number (output, fg, fg_rgb, 1, attrs_on,
                                      rgb_colors);
    gui_color_encode_ansi_add_number (output, bg, bg_rgb, 0, NULL,
                                      rgb_colors);

    return string;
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
    int color, length, fg, bg, attrs, attrs_on, pair_rc, is_text, depth;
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

    /*
     * Attributes currently enabled in output (flags like
     * GUI_COLOR_EXTENDED_BOLD_FLAG): a text color without "keep attributes"
     * removes them, and ANSI code 22 removes both bold and dim, so the other
     * one must be enabled again when only one is removed.
     */
    attrs_on = 0;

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
                            out, (const char *)ptr_string, 1, &attrs_on,
                            rgb_colors);
                        break;
                    case GUI_COLOR_BG_CHAR:
                        ptr_string++;
                        ptr_string += gui_color_encode_ansi_number (
                            out, (const char *)ptr_string, 0, NULL,
                            rgb_colors);
                        break;
                    case GUI_COLOR_FG_BG_CHAR:
                        ptr_string++;
                        ptr_string = gui_color_encode_ansi_fg_bg_code (
                            out, ptr_string, &attrs_on, rgb_colors);
                        break;
                    case GUI_COLOR_EXTENDED_CHAR:
                        ptr_string++;
                        ptr_string += gui_color_parse_digits (
                            (const char *)ptr_string, 5, &color);
                        if (color >= 0)
                        {
                            /*
                             * Colors of the pair (the pair number is not a
                             * color), like on screen: the attributes are
                             * removed, an invalid pair is ignored.
                             */
                            pair_rc = gui_color_get_pair_colors (color,
                                                                 &fg, &bg);
                            if (pair_rc >= 0)
                                gui_color_ansi_update_attrs (out, &attrs_on, 0);
                            if (pair_rc > 0)
                            {
                                gui_color_ansi_add_pair_color (out, fg, 0,
                                                               rgb_colors);
                                gui_color_ansi_add_pair_color (out, bg, 1,
                                                               rgb_colors);
                            }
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
                                attrs_on = gui_color_ansi_state_attr_flags (
                                    &saved_states[depth]);
                            }
                        }
                        break;
                    case GUI_COLOR_BAR_CHAR:
                        ptr_string++;
                        switch (ptr_string[0])
                        {
                            case GUI_COLOR_BAR_FG_CHAR:
                                /*
                                 * Text color of bar: attributes are removed,
                                 * like in bars.
                                 */
                                gui_color_ansi_update_attrs (out, &attrs_on, 0);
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
                                /*
                                 * The delimiter is a text color, with the
                                 * attributes of its color.
                                 */
                                color = CONFIG_COLOR(config_color_chat_delimiters);
                                gui_color_add_ansi_attrs (out, color,
                                                          &attrs_on);
                                gui_color_add_ansi_color (out, color, 0,
                                                          rgb_colors);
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
                            /*
                             * Light color displayed with bold: use the
                             * light color (bold is not an attribute of
                             * the color).
                             */
                            if (gui_color[color]->bold_light
                                && (fg >= 0) && (fg < 8))
                            {
                                fg += 8;
                            }
                            string_dyn_concat (out, "\x1B[0m", -1);
                            attrs_on = 0;
                            gui_color_add_ansi_attrs (out, attrs, &attrs_on);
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
                            attrs_on |= GUI_COLOR_EXTENDED_BLINK_FLAG;
                            break;
                        case GUI_COLOR_ATTR_DIM_CHAR:
                            string_dyn_concat (out, "\x1B[2m", -1);
                            attrs_on |= GUI_COLOR_EXTENDED_DIM_FLAG;
                            break;
                        case GUI_COLOR_ATTR_BOLD_CHAR:
                            string_dyn_concat (out, "\x1B[1m", -1);
                            attrs_on |= GUI_COLOR_EXTENDED_BOLD_FLAG;
                            break;
                        case GUI_COLOR_ATTR_REVERSE_CHAR:
                            string_dyn_concat (out, "\x1B[7m", -1);
                            attrs_on |= GUI_COLOR_EXTENDED_REVERSE_FLAG;
                            break;
                        case GUI_COLOR_ATTR_ITALIC_CHAR:
                            string_dyn_concat (out, "\x1B[3m", -1);
                            attrs_on |= GUI_COLOR_EXTENDED_ITALIC_FLAG;
                            break;
                        case GUI_COLOR_ATTR_UNDERLINE_CHAR:
                            string_dyn_concat (out, "\x1B[4m", -1);
                            attrs_on |= GUI_COLOR_EXTENDED_UNDERLINE_FLAG;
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
                            attrs_on &= ~GUI_COLOR_EXTENDED_BLINK_FLAG;
                            break;
                        case GUI_COLOR_ATTR_DIM_CHAR:
                            string_dyn_concat (out, "\x1B[22m", -1);
                            attrs_on &= ~GUI_COLOR_EXTENDED_DIM_FLAG;
                            if (attrs_on & GUI_COLOR_EXTENDED_BOLD_FLAG)
                                string_dyn_concat (out, "\x1B[1m", -1);
                            break;
                        case GUI_COLOR_ATTR_BOLD_CHAR:
                            string_dyn_concat (out, "\x1B[22m", -1);
                            attrs_on &= ~GUI_COLOR_EXTENDED_BOLD_FLAG;
                            if (attrs_on & GUI_COLOR_EXTENDED_DIM_FLAG)
                                string_dyn_concat (out, "\x1B[2m", -1);
                            break;
                        case GUI_COLOR_ATTR_REVERSE_CHAR:
                            string_dyn_concat (out, "\x1B[27m", -1);
                            attrs_on &= ~GUI_COLOR_EXTENDED_REVERSE_FLAG;
                            break;
                        case GUI_COLOR_ATTR_ITALIC_CHAR:
                            string_dyn_concat (out, "\x1B[23m", -1);
                            attrs_on &= ~GUI_COLOR_EXTENDED_ITALIC_FLAG;
                            break;
                        case GUI_COLOR_ATTR_UNDERLINE_CHAR:
                            string_dyn_concat (out, "\x1B[24m", -1);
                            attrs_on &= ~GUI_COLOR_EXTENDED_UNDERLINE_FLAG;
                            break;
                    }
                    ptr_string++;
                }
                break;
            case GUI_COLOR_RESET_CHAR:
                string_dyn_concat (out, "\x1B[0m", -1);
                attrs_on = 0;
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
