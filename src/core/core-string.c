/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* String functions */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <wctype.h>
#include <regex.h>
#include <stdint.h>
#include <gcrypt.h>

#ifdef HAVE_ICONV
#include <iconv.h>
#endif

#ifndef ICONV_CONST
  #ifdef ICONV_2ARG_IS_CONST
    #define ICONV_CONST const
  #else
    #define ICONV_CONST
  #endif
#endif /* ICONV_CONST */

#include "weechat.h"
#include "core-string.h"
#include "core-config.h"
#include "core-eval.h"
#include "core-hashtable.h"
#include "core-utf8.h"
#include "core-util.h"
#include "../gui/gui-chat.h"
#include "../gui/gui-color.h"
#include "../plugins/plugin.h"


#define IS_OCTAL_DIGIT(c) ((c >= '0') && (c <= '7'))
#define HEX2DEC(c) (((c >= 'a') && (c <= 'f')) ? c - 'a' + 10 :         \
                    ((c >= 'A') && (c <= 'F')) ? c - 'A' + 10 :         \
                    c - '0')
#define MIN3(a, b, c) ((a) < (b) ? ((a) < (c) ? (a) : (c)) : ((b) < (c) ? (b) : (c)))

struct t_hashtable *string_hashtable_shared = NULL;
int string_concat_index = 0;
char **string_concat_buffer[STRING_NUM_CONCAT_BUFFERS];


/*
 * Format a message in a string allocated by the function.
 *
 * This function is defined for systems where the GNU function `asprintf()`
 * is not available.
 * The behavior is almost the same except that `*result` is set to NULL on error.
 *
 * Return the number of bytes in the resulting string, negative value in case
 * of error.
 *
 * Value of `*result` is allocated with the result string (NULL if error),
 * it must be freed after use.
 */

int
string_asprintf (char **result, const char *fmt, ...)
{
    va_list argptr;
    int num_bytes;
    size_t size;
    char buffer[1024];

    if (!result)
        return -1;

    *result = NULL;

    if (!fmt)
        return -1;

    /*
     * Format the string in a buffer on the stack, which also gives the
     * required size if the buffer is too small.
     */
    va_start (argptr, fmt);
    num_bytes = vsnprintf (buffer, sizeof (buffer), fmt, argptr);
    va_end (argptr);

    if (num_bytes < 0)
        return num_bytes;

    size = (size_t)num_bytes + 1;
    *result = malloc (size);
    if (!*result)
        return -1;

    /* Most common case: the string fits in the buffer, just copy it. */
    if (size <= sizeof (buffer))
    {
        memcpy (*result, buffer, size);
        return num_bytes;
    }

    /* The string is too long for the buffer: format it again. */
    va_start (argptr, fmt);
    num_bytes = vsnprintf (*result, size, fmt, argptr);
    va_end (argptr);

    if (num_bytes < 0)
    {
        free (*result);
        *result = NULL;
    }

    return num_bytes;
}

/*
 * Define a "strndup" function for systems where this function does not exist
 * (FreeBSD and maybe others).
 *
 * Note: result must be freed after use.
 */

char *
string_strndup (const char *string, int bytes)
{
    char *result;
    size_t length;

    if (!string || (bytes < 0))
        return NULL;

    /* Do not read the string after "bytes" (it can be very long). */
    length = strnlen (string, bytes);

    result = malloc (length + 1);
    if (!result)
        return NULL;

    memcpy (result, string, length);
    result[length] = '\0';

    return result;
}

/*
 * Cut a string after max "length" chars, adds an optional suffix
 * after the string if it is cut.
 *
 * If count_suffix == 1, the length of suffix is counted in the max length.
 *
 * If screen == 1, the cut is based on width of chars displayed.
 *
 * Note: result must be freed after use.
 */

char *
string_cut (const char *string, int length, int count_suffix, int screen,
            const char *cut_suffix)
{
    int length_result, length_cut_suffix;
    char *result;
    const char *ptr_string;

    if (!string)
        return NULL;

    if (screen)
        ptr_string = gui_chat_string_add_offset_screen (string, length);
    else
        ptr_string = gui_chat_string_add_offset (string, length);

    if (!ptr_string || !ptr_string[0])
    {
        /* No cut */
        return strdup (string);
    }

    if (cut_suffix && cut_suffix[0])
    {
        length_cut_suffix = strlen (cut_suffix);
        if (count_suffix)
        {
            if (screen)
                length -= gui_chat_strlen_screen (cut_suffix);
            else
                length -= utf8_strlen (cut_suffix);
            if (length < 0)
                return strdup ("");
            if (screen)
                ptr_string = gui_chat_string_add_offset_screen (string, length);
            else
                ptr_string = gui_chat_string_add_offset (string, length);
            if (!ptr_string || !ptr_string[0])
            {
                /* No cut */
                return strdup (string);
            }
        }
        length_result = (ptr_string - string) + length_cut_suffix + 1;
        result = malloc (length_result);
        if (!result)
            return NULL;
        memcpy (result, string, ptr_string - string);
        memcpy (result + (ptr_string - string), cut_suffix,
                length_cut_suffix + 1);
        return result;
    }
    else
    {
        return string_strndup (string, ptr_string - string);
    }
}

/*
 * Reverse a string.
 *
 * Note: result must be freed after use.
 */

char *
string_reverse (const char *string)
{
    int length, char_size;
    const char *ptr_string;
    char *result, *ptr_result;

    if (!string)
        return NULL;

    if (!string[0])
        return strdup (string);

    length = strlen (string);
    result = malloc (length + 1);
    if (!result)
        return NULL;

    ptr_string = string;
    ptr_result = result + length;
    ptr_result[0] = '\0';

    while (ptr_string && ptr_string[0])
    {
        char_size = utf8_char_size (ptr_string);
        if (char_size < 1)
            break;

        ptr_result -= char_size;
        memcpy (ptr_result, ptr_string, char_size);
        ptr_string += char_size;
    }

    return result;
}

/*
 * Reverse a string for screen: color codes are not reversed.
 * For example: reverse of "<red>test" is "test<red>" where the color code
 * "<red>" is kept as-is, so it is still valid (this is not the case with
 * function string_reverse).
 *
 * Note: result must be freed after use.
 */

char *
string_reverse_screen (const char *string)
{
    int length, color_size, char_size;
    const char *ptr_string, *ptr_next;
    char *result, *ptr_result;

    if (!string)
        return NULL;

    if (!string[0])
        return strdup (string);

    length = strlen (string);
    result = malloc (length + 1);
    if (!result)
        return NULL;

    ptr_string = string;
    ptr_result = result + length;
    ptr_result[0] = '\0';

    while (ptr_string && ptr_string[0])
    {
        ptr_next = gui_chat_string_next_char (NULL, NULL,
                                              (const unsigned char *)ptr_string,
                                              0, 0, 0);
        if (!ptr_next)
            ptr_next = ptr_string + strlen (ptr_string);
        color_size = ptr_next - ptr_string;
        if (color_size > 0)
        {
            /* Add the color code as-is. */
            ptr_result -= color_size;
            memcpy (ptr_result, ptr_string, color_size);
            ptr_string += color_size;
        }

        if (ptr_string[0])
        {
            char_size = utf8_char_size (ptr_string);
            if (char_size < 1)
                break;

            ptr_result -= char_size;
            memcpy (ptr_result, ptr_string, char_size);
            ptr_string += char_size;
        }
    }

    return result;
}

/*
 * Repeat a string a given number of times.
 *
 * Note: result must be freed after use.
 */

char *
string_repeat (const char *string, int count)
{
    int length_string, length_result, i;
    char *result;

    if (!string)
        return NULL;

    if (!string[0] || (count <= 0))
        return strdup ("");

    if (count == 1)
        return strdup (string);

    length_string = strlen (string);

    if (count >= INT_MAX / length_string)
        return NULL;

    length_result = (length_string * count) + 1;
    result = malloc (length_result);
    if (!result)
        return NULL;

    i = 0;
    while (count > 0)
    {
        memcpy (result + i, string, length_string);
        count--;
        i += length_string;
    }
    result[length_result - 1] = '\0';

    return result;
}

/*
 * Convert string to lowercase (locale dependent).
 *
 * Note: result must be freed after use.
 *
 * Return NULL if error.
 */

char *
string_tolower (const char *string)
{
    char **result, utf_char[5];
    const char *ptr_start;
    int length, length_run, i, code_point;

    if (!string)
        return NULL;

    result = string_dyn_alloc (strlen (string) + 1);
    if (!result)
        return NULL;

    length = 0;
    while (string && string[0])
    {
        if (!((unsigned char)(string[0]) & 0x80))
        {
            /*
             * Optimization for single-byte chars: copy all consecutive
             * single-byte chars at once, then convert only letters A-Z
             * to lowercase in the result; this is faster than calling
             * `towlower`.
             */
            ptr_start = string;
            while (string[0] && !((unsigned char)(string[0]) & 0x80))
            {
                string++;
            }
            length_run = string - ptr_start;
            if (!string_dyn_concat (result, ptr_start, length_run))
                goto error;
            for (i = length; i < length + length_run; i++)
            {
                if (((*result)[i] >= 'A') && ((*result)[i] <= 'Z'))
                    (*result)[i] += ('a' - 'A');
            }
            length += length_run;
        }
        else
        {
            /* Char ≥ 2 bytes, use `towlower`. */
            ptr_start = string;
            string = utf8_next_char (string);
            code_point = utf8_char_int (ptr_start);
            if ((utf8_int_string (towlower (code_point), utf_char) == 0)
                && (code_point != 0))
            {
                /* Not a valid Unicode char: keep it unchanged. */
                memcpy (utf_char, ptr_start, string - ptr_start);
                utf_char[string - ptr_start] = '\0';
            }
            if (!string_dyn_concat (result, utf_char, -1))
                goto error;
            length += strlen (utf_char);
        }
    }
    return string_dyn_free (result, 0);

error:
    string_dyn_free (result, 1);
    return NULL;
}

/*
 * Convert string to uppercase (locale dependent).
 *
 * Note: result must be freed after use.
 *
 * Return NULL if error.
 */

char *
string_toupper (const char *string)
{
    char **result, utf_char[5];
    const char *ptr_start;
    int length, length_run, i, code_point;

    if (!string)
        return NULL;

    result = string_dyn_alloc (strlen (string) + 1);
    if (!result)
        return NULL;

    length = 0;
    while (string && string[0])
    {
        if (!((unsigned char)(string[0]) & 0x80))
        {
            /*
             * Optimization for single-byte chars: copy all consecutive
             * single-byte chars at once, then convert only letters a-z
             * to uppercase in the result; this is faster than calling
             * `towupper`.
             */
            ptr_start = string;
            while (string[0] && !((unsigned char)(string[0]) & 0x80))
            {
                string++;
            }
            length_run = string - ptr_start;
            if (!string_dyn_concat (result, ptr_start, length_run))
                goto error;
            for (i = length; i < length + length_run; i++)
            {
                if (((*result)[i] >= 'a') && ((*result)[i] <= 'z'))
                    (*result)[i] -= ('a' - 'A');
            }
            length += length_run;
        }
        else
        {
            /* Char ≥ 2 bytes, use `towupper`. */
            ptr_start = string;
            string = utf8_next_char (string);
            code_point = utf8_char_int (ptr_start);
            if ((utf8_int_string (towupper (code_point), utf_char) == 0)
                && (code_point != 0))
            {
                /* Not a valid Unicode char: keep it unchanged. */
                memcpy (utf_char, ptr_start, string - ptr_start);
                utf_char[string - ptr_start] = '\0';
            }
            if (!string_dyn_concat (result, utf_char, -1))
                goto error;
            length += strlen (utf_char);
        }
    }
    return string_dyn_free (result, 0);

error:
    string_dyn_free (result, 1);
    return NULL;
}

/*
 * Convert string to lower case (using a range of chars).
 *
 * Note: result must be freed after use.
 */

char *
string_tolower_range (const char *string, int range)
{
    char *result, *ptr_result;

    if (!string)
        return NULL;

    if (range <= 0)
        return string_tolower (string);

    result = strdup (string);
    if (!result)
        return NULL;

    ptr_result = result;
    while (ptr_result && ptr_result[0])
    {
        if ((ptr_result[0] >= 'A') && (ptr_result[0] < 'A' + range))
            ptr_result[0] += ('a' - 'A');
        ptr_result = (char *)utf8_next_char (ptr_result);
    }

    return result;
}

/*
 * Convert string to upper case (using a range of char).
 *
 * Note: result must be freed after use.
 */

char *
string_toupper_range (const char *string, int range)
{
    char *result, *ptr_result;

    if (!string)
        return NULL;

    if (range <= 0)
        return string_toupper (string);

    result = strdup (string);
    if (!result)
        return NULL;

    ptr_result = result;
    while (ptr_result && ptr_result[0])
    {
        if ((ptr_result[0] >= 'a') && (ptr_result[0] < 'a' + range))
            ptr_result[0] -= ('a' - 'A');
        ptr_result = (char *)utf8_next_char (ptr_result);
    }

    return result;
}

/*
 * Compare two chars (case-sensitive).
 *
 * Return: arithmetic result of subtracting the first UTF-8 char in string2
 * from the first UTF-8 char in string1:
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_charcmp (const char *string1, const char *string2)
{
    return utf8_char_int (string1) - utf8_char_int (string2);
}

/*
 * Compare two chars (case-insensitive).
 *
 * Return: arithmetic result of subtracting the first UTF-8 char in string2
 * (converted to lowercase) from the first UTF-8 char in string1 (converted
 * to lowercase):
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_charcasecmp (const char *string1, const char *string2)
{
    wint_t wchar1, wchar2;

    /*
     * Optimization for single-byte chars: only letters A-Z must be converted
     * to lowercase; this is faster than calling `towlower`.
     */
    if (string1 && !((unsigned char)(string1[0]) & 0x80)
        && string2 && !((unsigned char)(string2[0]) & 0x80))
    {
        wchar1 = string1[0];
        if ((wchar1 >= 'A') && (wchar1 <= 'Z'))
            wchar1 += ('a' - 'A');
        wchar2 = string2[0];
        if ((wchar2 >= 'A') && (wchar2 <= 'Z'))
            wchar2 += ('a' - 'A');
    }
    else
    {
        wchar1 = towlower (utf8_char_int (string1));
        wchar2 = towlower (utf8_char_int (string2));
    }

    return wchar1 - wchar2;
}

/*
 * Compare two chars (case-insensitive using a range).
 *
 * The range is the number of chars which can be converted from upper to lower
 * case. For example 26 = all letters of alphabet, 29 = all letters + 3 chars.
 *
 * Examples:
 *   - range = 26: A-Z         ==> a-z
 *   - range = 29: A-Z [ \ ]   ==> a-z { | }
 *   - range = 30: A-Z [ \ ] ^ ==> a-z { | } ~
 *   (ranges 29 and 30 are used by some protocols like IRC)
 *
 * Return: arithmetic result of subtracting the last compared UTF-8 char in
 * string2 (converted to lowercase) from the last compared UTF-8 char in
 * string1 (converted to lowercase):
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_charcasecmp_range (const char *string1, const char *string2, int range)
{
    wchar_t wchar1, wchar2;

    wchar1 = utf8_char_int (string1);
    if ((wchar1 >= (wchar_t)'A') && (wchar1 < (wchar_t)('A' + range)))
        wchar1 += ('a' - 'A');

    wchar2 = utf8_char_int (string2);
    if ((wchar2 >= (wchar_t)'A') && (wchar2 < (wchar_t)('A' + range)))
        wchar2 += ('a' - 'A');

    return wchar1 - wchar2;
}

/*
 * Compare two strings (case-sensitive).
 *
 * Return: arithmetic result of subtracting the last compared UTF-8 char in
 * string2 from the last compared UTF-8 char in string1:
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_strcmp (const char *string1, const char *string2)
{
    int diff, char1, char2;

    if (!string1 && string2)
        return -1;

    if (string1 && !string2)
        return 1;

    while (string1 && string1[0] && string2 && string2[0])
    {
        /*
         * Optimization for single-byte chars: compare them here, this is
         * faster than calling string_charcmp and utf8_next_char.
         */
        char1 = (unsigned char)string1[0];
        char2 = (unsigned char)string2[0];
        if (!((char1 | char2) & 0x80))
        {
            if (char1 != char2)
                return char1 - char2;
            string1++;
            string2++;
            continue;
        }

        diff = string_charcmp (string1, string2);
        if (diff != 0)
            return diff;

        string1 = utf8_next_char (string1);
        string2 = utf8_next_char (string2);
    }

    return string_charcmp (string1, string2);
}

/*
 * Compare two strings with max length (case-sensitive).
 *
 * Return: arithmetic result of subtracting the last compared UTF-8 char in
 * string2 from the last compared UTF-8 char in string1:
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_strncmp (const char *string1, const char *string2, int max)
{
    int count, diff, char1, char2;

    if (!string1 && string2)
        return -1;

    if (string1 && !string2)
        return 1;

    count = 0;
    while ((count < max) && string1 && string1[0] && string2 && string2[0])
    {
        /*
         * Optimization for single-byte chars: compare them here, this is
         * faster than calling string_charcmp and utf8_next_char.
         */
        char1 = (unsigned char)string1[0];
        char2 = (unsigned char)string2[0];
        if (!((char1 | char2) & 0x80))
        {
            if (char1 != char2)
                return char1 - char2;
            string1++;
            string2++;
            count++;
            continue;
        }

        diff = string_charcmp (string1, string2);
        if (diff != 0)
            return diff;

        string1 = utf8_next_char (string1);
        string2 = utf8_next_char (string2);
        count++;
    }

    if (count >= max)
        return 0;
    else
        return string_charcmp (string1, string2);
}

/*
 * Compare two strings (case-insensitive).
 *
 * Return: arithmetic result of subtracting the last compared UTF-8 char in
 * string2 (converted to lowercase) from the last compared UTF-8 char in
 * string1 (converted to lowercase):
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_strcasecmp (const char *string1, const char *string2)
{
    int diff, char1, char2;

    if (!string1 && string2)
        return -1;

    if (string1 && !string2)
        return 1;

    while (string1 && string1[0] && string2 && string2[0])
    {
        /*
         * Optimization for single-byte chars: compare them here, this is
         * faster than calling string_charcasecmp and utf8_next_char.
         */
        char1 = (unsigned char)string1[0];
        char2 = (unsigned char)string2[0];
        if (!((char1 | char2) & 0x80))
        {
            if ((char1 >= 'A') && (char1 <= 'Z'))
                char1 += ('a' - 'A');
            if ((char2 >= 'A') && (char2 <= 'Z'))
                char2 += ('a' - 'A');
            if (char1 != char2)
                return char1 - char2;
            string1++;
            string2++;
            continue;
        }

        diff = string_charcasecmp (string1, string2);
        if (diff != 0)
            return diff;

        string1 = utf8_next_char (string1);
        string2 = utf8_next_char (string2);
    }

    return string_charcasecmp (string1, string2);
}

/*
 * Compare two strings (case-insensitive using a range).
 *
 * The range is the number of chars which can be converted from upper to lower
 * case. For example 26 = all letters of alphabet, 29 = all letters + 3 chars.
 *
 * Examples:
 *   - range = 26: A-Z         ==> a-z
 *   - range = 29: A-Z [ \ ]   ==> a-z { | }
 *   - range = 30: A-Z [ \ ] ^ ==> a-z { | } ~
 *   (ranges 29 and 30 are used by some protocols like IRC)
 *
 * Return: arithmetic result of subtracting the last compared UTF-8 char in
 * string2 (converted to lowercase) from the last compared UTF-8 char in
 * string1 (converted to lowercase):
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_strcasecmp_range (const char *string1, const char *string2, int range)
{
    int diff;

    if (!string1 && string2)
        return -1;

    if (string1 && !string2)
        return 1;

    while (string1 && string1[0] && string2 && string2[0])
    {
        diff = string_charcasecmp_range (string1, string2, range);
        if (diff != 0)
            return diff;

        string1 = utf8_next_char (string1);
        string2 = utf8_next_char (string2);
    }

    return string_charcasecmp_range (string1, string2, range);
}

/*
 * Compare two strings with max length (case-insensitive).
 *
 * Return: arithmetic result of subtracting the last compared UTF-8 char in
 * string2 (converted to lowercase) from the last compared UTF-8 char in
 * string1 (converted to lowercase):
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_strncasecmp (const char *string1, const char *string2, int max)
{
    int count, diff, char1, char2;

    if (!string1 && string2)
        return -1;

    if (string1 && !string2)
        return 1;

    count = 0;
    while ((count < max) && string1 && string1[0] && string2 && string2[0])
    {
        /*
         * Optimization for single-byte chars: compare them here, this is
         * faster than calling string_charcasecmp and utf8_next_char.
         */
        char1 = (unsigned char)string1[0];
        char2 = (unsigned char)string2[0];
        if (!((char1 | char2) & 0x80))
        {
            if ((char1 >= 'A') && (char1 <= 'Z'))
                char1 += ('a' - 'A');
            if ((char2 >= 'A') && (char2 <= 'Z'))
                char2 += ('a' - 'A');
            if (char1 != char2)
                return char1 - char2;
            string1++;
            string2++;
            count++;
            continue;
        }

        diff = string_charcasecmp (string1, string2);
        if (diff != 0)
            return diff;

        string1 = utf8_next_char (string1);
        string2 = utf8_next_char (string2);
        count++;
    }

    if (count >= max)
        return 0;
    else
        return string_charcasecmp (string1, string2);
}

/*
 * Compare two strings with max length (case-insensitive using a range).
 *
 * The range is the number of chars which can be converted from upper to lower
 * case. For example 26 = all letters of alphabet, 29 = all letters + 3 chars.
 *
 * Examples:
 *   - range = 26: A-Z         ==> a-z
 *   - range = 29: A-Z [ \ ]   ==> a-z { | }
 *   - range = 30: A-Z [ \ ] ^ ==> a-z { | } ~
 *   (ranges 29 and 30 are used by some protocols like IRC)
 *
 * Return: arithmetic result of subtracting the last compared UTF-8 char in
 * string2 (converted to lowercase) from the last compared UTF-8 char in
 * string1 (converted to lowercase):
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_strncasecmp_range (const char *string1, const char *string2, int max,
                          int range)
{
    int count, diff;

    if (!string1 && string2)
        return -1;

    if (string1 && !string2)
        return 1;

    count = 0;
    while ((count < max) && string1 && string1[0] && string2 && string2[0])
    {
        diff = string_charcasecmp_range (string1, string2, range);
        if (diff != 0)
            return diff;

        string1 = utf8_next_char (string1);
        string2 = utf8_next_char (string2);
        count++;
    }

    if (count >= max)
        return 0;
    else
        return string_charcasecmp_range (string1, string2, range);
}

/*
 * Compare two strings, ignoring some chars.
 *
 * Return: arithmetic result of subtracting the last compared UTF-8 char in
 * string2 (converted to lowercase if case_sensitive is set to 0) from the last
 * compared UTF-8 char in string1 (converted to lowercase if case_sensitive is
 * set to 0):
 *   < 0: string1 < string2
 *     0: string1 == string2
 *   > 0: string1 > string2
 */

int
string_strcmp_ignore_chars (const char *string1, const char *string2,
                            const char *chars_ignored, int case_sensitive)
{
    int diff;

    if (!string1 && string2)
        return -1;

    if (string1 && !string2)
        return 1;

    while (string1 && string1[0] && string2 && string2[0])
    {
        /* Skip ignored chars. */
        while (string1 && string1[0] && strchr (chars_ignored, string1[0]))
        {
            string1 = utf8_next_char (string1);
        }
        while (string2 && string2[0] && strchr (chars_ignored, string2[0]))
        {
            string2 = utf8_next_char (string2);
        }

        /* End of one (or both) string(s)? */
        if (!string1 || !string1[0] || !string2 || !string2[0])
        {
            return (case_sensitive) ?
                string_charcmp (string1, string2) :
                string_charcasecmp (string1, string2);
        }

        /* Look at diff. */
        diff = (case_sensitive) ?
            string_charcmp (string1, string2) :
            string_charcasecmp (string1, string2);
        if (diff != 0)
            return diff;

        string1 = utf8_next_char (string1);
        string2 = utf8_next_char (string2);

        /* Skip ignored chars. */
        while (string1 && string1[0] && strchr (chars_ignored, string1[0]))
        {
            string1 = utf8_next_char (string1);
        }
        while (string2 && string2[0] && strchr (chars_ignored, string2[0]))
        {
            string2 = utf8_next_char (string2);
        }
    }
    return (case_sensitive) ?
        string_charcmp (string1, string2) :
        string_charcasecmp (string1, string2);
}

/*
 * Compare two memory areas of the same size in constant time.
 *
 * Use to compare secrets (e.g. password hashes, MACs) without leaking
 * information through the comparison's running time. The loop always
 * walks the full "size" bytes and uses only bitwise operations on the
 * data, so the execution time depends on "size" alone, not on the
 * position of the first differing byte.
 *
 * If both pointers are NULL, the areas are considered equal; if only one
 * pointer is NULL, the areas are considered different (the NULL check
 * itself is not constant time but does not look at any secret content).
 *
 * Return:
 *   0: areas are equal
 *   1: areas differ
 */

int
string_memcmp_constant_time (const void *area1, const void *area2, size_t size)
{
    const unsigned char *p1, *p2;
    unsigned char diff;
    size_t i;

    if (!area1 || !area2)
        return (area1 == area2) ? 0 : 1;

    p1 = (const unsigned char *)area1;
    p2 = (const unsigned char *)area2;
    diff = 0;
    for (i = 0; i < size; i++)
        diff |= p1[i] ^ p2[i];

    return (diff == 0) ? 0 : 1;
}

/*
 * Search for a string in another string (locale and case independent).
 *
 * Return pointer to string found, or NULL if not found.
 */

const char *
string_strcasestr (const char *string, const char *search)
{
    int length_search, first_char, char1;

    length_search = utf8_strlen (search);

    if (!string || !search || (length_search == 0))
        return NULL;

    /* First char of search in lowercase if single-byte, otherwise -1. */
    first_char = (unsigned char)search[0];
    if (first_char & 0x80)
        first_char = -1;
    else if ((first_char >= 'A') && (first_char <= 'Z'))
        first_char += ('a' - 'A');

    while (string && string[0])
    {
        /*
         * Optimization for single-byte chars: skip quickly the chars which
         * are different from the first char of search; this is faster than
         * calling string_strncasecmp on each char.
         */
        char1 = (unsigned char)string[0];
        if ((first_char >= 0) && !(char1 & 0x80))
        {
            if ((char1 >= 'A') && (char1 <= 'Z'))
                char1 += ('a' - 'A');
            if (char1 != first_char)
            {
                string++;
                continue;
            }
        }

        if (string_strncasecmp (string, search, length_search) == 0)
            return (char *)string;

        string = utf8_next_char (string);
    }

    return NULL;
}

/*
 * Check if a string starts with a word, the word is the first "length_word"
 * bytes of "word" (it is not NUL-terminated, so it can be a part of a mask).
 *
 * Return the number of bytes in string matching the word, 0 if the string does
 * not start with the word.
 *
 * Note: if the comparison is case-insensitive, the number of bytes returned
 * can be different from "length_word", because some chars do not have the same
 * size in upper and lower case.
 */

int
string_match_word (const char *string, const char *word, int length_word,
                   int case_sensitive)
{
    const char *ptr_string, *end_word;
    int char1, char2;

    if (case_sensitive)
        return (strncmp (string, word, length_word) == 0) ?
            length_word : 0;

    ptr_string = string;
    end_word = word + length_word;
    while (word < end_word)
    {
        if (!ptr_string[0])
            return 0;
        /*
         * Optimization for single-byte chars: compare them here, this is
         * faster than calling string_charcasecmp and utf8_next_char.
         */
        char1 = (unsigned char)ptr_string[0];
        char2 = (unsigned char)word[0];
        if (!((char1 | char2) & 0x80))
        {
            if ((char1 >= 'A') && (char1 <= 'Z'))
                char1 += ('a' - 'A');
            if ((char2 >= 'A') && (char2 <= 'Z'))
                char2 += ('a' - 'A');
            if (char1 != char2)
                return 0;
            ptr_string++;
            word++;
            continue;
        }
        if (string_charcasecmp (ptr_string, word) != 0)
            return 0;
        ptr_string = utf8_next_char (ptr_string);
        word = utf8_next_char (word);
    }

    return ptr_string - string;
}

/*
 * Search a word in a string, the word is the first "length_word" bytes of
 * "word" (it is not NUL-terminated, so it can be a part of a mask).
 *
 * Return pointer to the word found in string, NULL if not found.
 */

const char *
string_match_search_word (const char *string, const char *word,
                          int length_word, int case_sensitive)
{
    if (case_sensitive)
    {
        while ((string = strchr (string, word[0])) != NULL)
        {
            if (strncmp (string, word, length_word) == 0)
                return string;
            string++;
        }
        return NULL;
    }

    while (string[0])
    {
        if (string_match_word (string, word, length_word, 0))
            return string;
        string = utf8_next_char (string);
    }

    return NULL;
}

/*
 * Check if a string ends with a word.
 *
 * Return:
 *   1: string ends with the word
 *   0: string does not end with the word
 */

int
string_match_end (const char *string, const char *word, int case_sensitive)
{
    int offset;

    if (case_sensitive)
    {
        offset = strlen (string) - strlen (word);
        return ((offset >= 0) && (strcmp (string + offset, word) == 0)) ? 1 : 0;
    }

    /* Use a number of chars: size in bytes can depend on the case. */
    offset = utf8_strlen (string) - utf8_strlen (word);
    if (offset < 0)
        return 0;
    return (string_strcasecmp (string + utf8_real_pos (string, offset),
                               word) == 0) ? 1 : 0;
}

/*
 * Check if a string matches a mask.
 *
 * The mask can contain wildcards ("*"), each wildcard matches 0 or more chars
 * in the string.
 *
 * Return:
 *   1: string matches mask
 *   0: string does not match mask
 */

int
string_match (const char *string, const char *mask, int case_sensitive)
{
    const char *ptr_string, *ptr_mask, *pos_word, *pos_end;
    int wildcard, length_word, length_match;

    if (!string || !mask || !mask[0])
        return 0;

    ptr_string = string;
    ptr_mask = mask;

    while (ptr_mask[0])
    {
        wildcard = 0;

        /* If we are on a wildcard, set the wildcard flag and skip it. */
        if (ptr_mask[0] == '*')
        {
            wildcard = 1;
            ptr_mask++;
            while (ptr_mask[0] == '*')
            {
                ptr_mask++;
            }
            if (!ptr_mask[0])
                return 1;
        }

        /* No match if some mask without string. */
        if (!string[0])
            return 0;

        /* Search the next wildcard (after the word). */
        pos_end = strchr (ptr_mask, '*');

        /* The word is between ptr_mask and the wildcard (or end of mask). */
        if (pos_end)
        {
            length_word = pos_end - ptr_mask;
        }
        else
        {
            /* Last word after a wildcard: it must be at the end of string. */
            if (wildcard)
                return string_match_end (ptr_string, ptr_mask, case_sensitive);
            length_word = strlen (ptr_mask);
            pos_end = ptr_mask + length_word;
        }

        /* Check if the word is matching. */
        if (wildcard)
        {
            /*
             * Search the word anywhere in the string (from current position);
             * the first occurrence is enough: the word is followed by a
             * wildcard, which matches any chars, including the next
             * occurrences.
             */
            pos_word = string_match_search_word (ptr_string, ptr_mask,
                                                 length_word, case_sensitive);
            if (!pos_word)
                return 0;
            ptr_string = pos_word + string_match_word (
                pos_word, ptr_mask, length_word, case_sensitive);
        }
        else
        {
            /* Check if word is at beginning of string. */
            length_match = string_match_word (ptr_string, ptr_mask,
                                              length_word, case_sensitive);
            if (length_match == 0)
                return 0;
            ptr_string += length_match;
        }

        ptr_mask = pos_end;
    }

    /* Match if no more string/mask */
    if (!ptr_string[0] && !ptr_mask[0])
        return 1;

    /* No match in other cases */
    return 0;
}

/*
 * Check if a string matches a list of masks. Negative masks are allowed
 * with "!mask" to exclude this mask and have higher priority than standard
 * masks.
 *
 * Each mask is compared with the function string_match.
 *
 * Example of masks to allow anything by default, but "toto" and "abc" are
 * forbidden:
 *   "*", "!toto", "!abc"
 *
 * Return:
 *   1: string matches list of masks
 *   0: string does not match list of masks
 */

int
string_match_list (const char *string, const char **masks, int case_sensitive)
{
    int match;
    const char **ptr_mask, *ptr_mask2;

    if (!string || !masks)
        return 0;

    match = 0;

    for (ptr_mask = masks; *ptr_mask; ptr_mask++)
    {
        ptr_mask2 = ((*ptr_mask)[0] == '!') ? *ptr_mask + 1 : *ptr_mask;
        if (string_match (string, ptr_mask2, case_sensitive))
        {
            if ((*ptr_mask)[0] == '!')
                return 0;
            else
                match = 1;
        }
    }

    return match;
}

/*
 * Expand home in a path.
 *
 * Example: "~/file.txt" => "/home/user/file.txt"
 *
 * Note: result must be freed after use.
 */

char *
string_expand_home (const char *path)
{
    char *ptr_home, *str;

    if (!path)
        return NULL;

    if (!path[0] || (path[0] != '~')
        || ((path[1] && path[1] != DIR_SEPARATOR_CHAR)))
    {
        return strdup (path);
    }

    ptr_home = getenv ("HOME");
    if (!ptr_home)
        return NULL;

    string_asprintf (&str, "%s%s", ptr_home, path + 1);

    return str;
}

/*
 * Evaluate a path by replacing (in this order):
 *   1. "%h" (at beginning of string) by WeeChat home directory (deprecated)
 *   2. "~" by user home directory (call to string_expand_home)
 *   3. evaluated variables (see /help eval)
 *
 * Return the evaluated path, NULL if error.
 *
 * Note: result must be freed after use.
 */

char *
string_eval_path_home (const char *path,
                       struct t_hashtable *pointers,
                       struct t_hashtable *extra_vars,
                       struct t_hashtable *options)
{
    char *path1, *path2, *path3;
    const char *ptr_option_directory, *ptr_directory;

    if (!path)
        return NULL;

    path1 = NULL;
    path2 = NULL;
    path3 = NULL;

    /*
     * Replace "%h" by WeeChat home
     * (deprecated: "%h" should not be used anymore with WeeChat ≥ 3.2).
     */
    if (strncmp (path, "%h", 2) == 0)
    {
        ptr_directory = weechat_data_dir;
        ptr_option_directory = hashtable_get (options, "directory");
        if (ptr_option_directory)
        {
            if (strcmp (ptr_option_directory, "config") == 0)
                ptr_directory = weechat_config_dir;
            else if (strcmp (ptr_option_directory, "data") == 0)
                ptr_directory = weechat_data_dir;
            else if (strcmp (ptr_option_directory, "state") == 0)
                ptr_directory = weechat_state_dir;
            else if (strcmp (ptr_option_directory, "cache") == 0)
                ptr_directory = weechat_cache_dir;
            else if (strcmp (ptr_option_directory, "runtime") == 0)
                ptr_directory = weechat_runtime_dir;
        }
        string_asprintf (&path1, "%s%s", ptr_directory, path + 2);
    }
    else
    {
        path1 = strdup (path);
    }
    if (!path1)
        goto end;

    /* Replace "~" by user home. */
    path2 = string_expand_home (path1);
    if (!path2)
        goto end;

    /* Evaluate content of path. */
    path3 = eval_expression (path2, pointers, extra_vars, options);

end:
    free (path1);
    free (path2);

    return path3;
}

/*
 * Remove quotes at beginning/end of string (ignores spaces if there are before
 * first quote or after last quote).
 *
 * Note: result must be freed after use.
 */

char *
string_remove_quotes (const char *string, const char *quotes)
{
    int length;
    const char *pos_start, *pos_end;

    if (!string || !quotes)
        return NULL;

    if (!string[0])
        return strdup (string);

    pos_start = string;
    while (pos_start[0] == ' ')
    {
        pos_start++;
    }
    length = strlen (string);
    pos_end = string + length - 1;
    while ((pos_end[0] == ' ') && (pos_end > pos_start))
    {
        pos_end--;
    }
    if (!pos_start[0] || !pos_end[0] || (pos_end <= pos_start))
        return strdup (string);

    if (strchr (quotes, pos_start[0]) && (pos_end[0] == pos_start[0]))
    {
        if (pos_end == (pos_start + 1))
            return strdup ("");
        return string_strndup (pos_start + 1, pos_end - pos_start - 1);
    }

    return strdup (string);
}

/*
 * Strip chars at beginning/end of string.
 *
 * Note: result must be freed after use.
 */

char *
string_strip (const char *string, int left, int right, const char *chars)
{
    const char *ptr_start, *ptr_end;

    if (!string)
        return NULL;

    if (!string[0] || !chars)
        return strdup (string);

    ptr_start = string;
    ptr_end = string + strlen (string) - 1;

    if (left)
    {
        while (ptr_start[0] && strchr (chars, ptr_start[0]))
        {
            ptr_start++;
        }
        if (!ptr_start[0])
            return strdup (ptr_start);
    }

    if (right)
    {
        while ((ptr_end >= ptr_start) && strchr (chars, ptr_end[0]))
        {
            ptr_end--;
        }
        if (ptr_end < ptr_start)
            return strdup ("");
    }

    return string_strndup (ptr_start, ptr_end - ptr_start + 1);
}

/*
 * Convert escaped chars to their values.
 *
 * Following escaped chars are supported:
 *   \"         double quote
 *   \\         backslash
 *   \a         alert (BEL)
 *   \b         backspace
 *   \e         escape
 *   \f         form feed
 *   \n         new line
 *   \r         carriage return
 *   \t         horizontal tab
 *   \v         vertical tab
 *   \0ooo      char as octal value (ooo is 0 to 3 digits)
 *   \xhh       char as hexadecimal value (hh is 1 to 2 digits)
 *   \uhhhh     unicode char as hexadecimal value (hhhh is 1 to 4 digits)
 *   \Uhhhhhhhh unicode char as hexadecimal value (hhhhhhhh is 1 to 8 digits)
 *
 * Note: result must be freed after use.
 */

char *
string_convert_escaped_chars (const char *string)
{
    const unsigned char *ptr_string;
    char *output, utf_char[16];
    int pos_output, i, length;
    unsigned int value;

    if (!string)
        return NULL;

    /* The output length is always <= to string length. */
    output = malloc (strlen (string) + 1);
    if (!output)
        return NULL;

    pos_output = 0;
    ptr_string = (const unsigned char *)string;
    while (ptr_string && ptr_string[0])
    {
        if (ptr_string[0] == '\\')
        {
            ptr_string++;
            switch (ptr_string[0])
            {
                case '"':  /* Double quote */
                    output[pos_output++] = '"';
                    ptr_string++;
                    break;
                case '\\':  /* Backslash */
                    output[pos_output++] = '\\';
                    ptr_string++;
                    break;
                case 'a':  /* Alert */
                    output[pos_output++] = 7;
                    ptr_string++;
                    break;
                case 'b':  /* Backspace */
                    output[pos_output++] = 8;
                    ptr_string++;
                    break;
                case 'e':  /* Escape */
                    output[pos_output++] = 27;
                    ptr_string++;
                    break;
                case 'f':  /* Form feed */
                    output[pos_output++] = 12;
                    ptr_string++;
                    break;
                case 'n':  /* New line */
                    output[pos_output++] = 10;
                    ptr_string++;
                    break;
                case 'r':  /* Carriage return */
                    output[pos_output++] = 13;
                    ptr_string++;
                    break;
                case 't':  /* Horizontal tab */
                    output[pos_output++] = 9;
                    ptr_string++;
                    break;
                case 'v':  /* Vertical tab */
                    output[pos_output++] = 11;
                    ptr_string++;
                    break;
                case '0':  /* Char as octal value (0 to 3 digits) */
                    value = 0;
                    for (i = 0; (i < 3) && IS_OCTAL_DIGIT(ptr_string[i + 1]); i++)
                    {
                        value = (value * 8) + (ptr_string[i + 1] - '0');
                    }
                    output[pos_output++] = value;
                    ptr_string += 1 + i;
                    break;
                case 'x':  /* Char as hexadecimal value (1 to 2 digits) */
                case 'X':
                    if (isxdigit (ptr_string[1]))
                    {
                        value = 0;
                        for (i = 0; (i < 2) && isxdigit (ptr_string[i + 1]); i++)
                        {
                            value = (value * 16) + HEX2DEC(ptr_string[i + 1]);
                        }
                        output[pos_output++] = value;
                        ptr_string += 1 + i;
                    }
                    else
                    {
                        output[pos_output++] = ptr_string[0];
                        ptr_string++;
                    }
                    break;
                case 'u':  /* Unicode char as hexadecimal (1 to 4 digits) */
                case 'U':  /* Unicode char as hexadecimal (1 to 8 digits) */
                    if (isxdigit (ptr_string[1]))
                    {
                        value = 0;
                        for (i = 0;
                             (i < ((ptr_string[0] == 'u') ? 4 : 8))
                                 && isxdigit (ptr_string[i + 1]);
                             i++)
                        {
                            value = (value * 16) + HEX2DEC(ptr_string[i + 1]);
                        }
                        length = utf8_int_string (value, utf_char);
                        if (utf_char[0])
                        {
                            memcpy (output + pos_output, utf_char, length);
                            pos_output += length;
                        }
                        ptr_string += 1 + i;
                    }
                    else
                    {
                        output[pos_output++] = ptr_string[0];
                        ptr_string++;
                    }
                    break;
                default:
                    if (ptr_string[0])
                    {
                        output[pos_output++] = '\\';
                        output[pos_output++] = ptr_string[0];
                        ptr_string++;
                    }
                    break;
            }
        }
        else
        {
            output[pos_output++] = ptr_string[0];
            ptr_string++;
        }
    }
    output[pos_output] = '\0';

    return output;
}

/*
 * Check if first char of string is a whitespace (space, tab, newline or carriage return).
 *
 * Return:
 *   1: first char is whitespace
 *   0: first char is not whitespace
 */

int
string_is_whitespace_char (const char *string)
{
    return (string && (
            (string[0] == ' ')
            || (string[0] == '\t')
            || (string[0] == '\n')
            || (string[0] == '\r'))) ? 1 : 0;
}

/*
 * Check if first char of string is a "word char".
 *
 * The word chars are customizable with options "weechat.look.word_chars_*".
 *
 * Return:
 *   1: first char is a word char
 *   0: first char is not a word char
 */

int
string_is_word_char (const char *string,
                     struct t_config_look_word_char_item *word_chars,
                     int word_chars_count)
{
    wint_t c;
    int i, match;

    if (!string || !string[0])
        return 0;

    c = utf8_char_int (string);

    for (i = 0; i < word_chars_count; i++)
    {
        if (word_chars[i].any)
        {
            match = 1;
        }
        else if (word_chars[i].wc_class != (wctype_t)0)
        {
            match = iswctype (c, word_chars[i].wc_class);
        }
        else
        {
            match = ((c >= word_chars[i].char1) &&
                     (c <= word_chars[i].char2));
        }
        if (match)
            return (word_chars[i].exclude) ? 0 : 1;
    }

    /* Not a word char */
    return 0;
}

/*
 * Check if first char of string is a "word char" (for highlight).
 *
 * The word chars for highlights are customizable with option
 * "weechat.look.word_chars_highlight".
 *
 * Return:
 *   1: first char is a word char
 *   0: first char is not a word char
 */

int
string_is_word_char_highlight (const char *string)
{
    return string_is_word_char (string,
                                config_word_chars_highlight,
                                config_word_chars_highlight_count);
}

/*
 * Check if first char of string is a "word char" (for input).
 *
 * The word chars for input are customizable with option
 * "weechat.look.word_chars_input".
 *
 * Return:
 *   1: first char is a word char
 *   0: first char is not a word char
 */

int
string_is_word_char_input (const char *string)
{
    return string_is_word_char (string,
                                config_word_chars_input,
                                config_word_chars_input_count);
}

/*
 * Convert a mask (string with only "*" as wildcard) to a regex, paying
 * attention to special chars in a regex.
 *
 * Note: result must be freed after use.
 */

char *
string_mask_to_regex (const char *mask)
{
    char *result;
    const char *ptr_mask;
    int index_result;
    char *regex_special_char = ".[]{}()?+|^$\\";

    if (!mask)
        return NULL;

    result = malloc ((strlen (mask) * 2) + 1);
    if (!result)
        return NULL;

    result[0] = '\0';
    index_result = 0;
    ptr_mask = mask;
    while (ptr_mask[0])
    {
        /* '*' In string ? then replace by '.*'. */
        if (ptr_mask[0] == '*')
        {
            result[index_result++] = '.';
            result[index_result++] = '*';
        }
        /* Special regex char in string ? Escape it with '\'. */
        else if (strchr (regex_special_char, ptr_mask[0]))
        {
            result[index_result++] = '\\';
            result[index_result++] = ptr_mask[0];
        }
        /* Standard char, just copy it. */
        else
            result[index_result++] = ptr_mask[0];

        ptr_mask++;
    }

    /* Add final '\0'. */
    result[index_result] = '\0';

    return result;
}

/*
 * Extract flags and regex from a string.
 *
 * Format of flags is: (?eins-eins)string
 * Flags are:
 *   e: POSIX extended regex (REG_EXTENDED)
 *   i: case-insensitive (REG_ICASE)
 *   n: match-any-character operators don't match a newline (REG_NEWLINE)
 *   s: support for substring addressing of matches is not required (REG_NOSUB)
 *
 * Examples (with default_flags = REG_EXTENDED):
 *   "(?i)toto"  : regex "toto", flags = REG_EXTENDED | REG_ICASE
 *   "(?i)toto"  : regex "toto", flags = REG_EXTENDED | REG_ICASE
 *   "(?i-e)toto": regex "toto", flags = REG_ICASE
 */

const char *
string_regex_flags (const char *regex, int default_flags, int *flags)
{
    const char *ptr_regex, *ptr_flags, *pos;
    int set_flag, flag;

    if (flags)
        *flags = default_flags;

    if (!regex)
        return NULL;

    ptr_regex = regex;
    while (strncmp (ptr_regex, "(?", 2) == 0)
    {
        pos = strchr (ptr_regex, ')');
        if (!pos)
            break;
        if (!isalpha ((unsigned char)ptr_regex[2]) && (ptr_regex[2] != '-'))
            break;
        if (flags)
        {
            set_flag = 1;
            for (ptr_flags = ptr_regex + 2; ptr_flags < pos; ptr_flags++)
            {
                flag = 0;
                switch (ptr_flags[0])
                {
                    case '-':
                        set_flag = 0;
                        break;
                    case 'e':
                        flag = REG_EXTENDED;
                        break;
                    case 'i':
                        flag = REG_ICASE;
                        break;
                    case 'n':
                        flag = REG_NEWLINE;
                        break;
                    case 's':
                        flag = REG_NOSUB;
                        break;
                }
                if (flag > 0)
                {
                    if (set_flag)
                        *flags |= flag;
                    else
                        *flags &= ~flag;
                }
            }
        }
        ptr_regex = pos + 1;
    }

    return ptr_regex;
}

/*
 * Compile a regex using optional flags at beginning of string (for format of
 * flags in regex, see string_regex_flags()).
 *
 * Return:
 *   0: successful compilation
 *   other value: compilation failed
 *
 * Note: regex must be freed with regfree after use.
 */

int
string_regcomp (void *preg, const char *regex, int default_flags)
{
    const char *ptr_regex;
    int flags;

    if (!regex)
        return -1;

    ptr_regex = string_regex_flags (regex, default_flags, &flags);

    return regcomp ((regex_t *)preg,
                    (ptr_regex && ptr_regex[0]) ? ptr_regex : "^",
                    flags);
}

/*
 * Execute a regex on a string, starting the search at a given offset.
 *
 * Unlike regexec on "string + offset", the anchor "^" does not match at the
 * offset (if offset > 0), unless the regex was compiled with REG_NEWLINE and
 * the char before the offset is a newline.
 *
 * Limitation: if the char before the offset is a newline and the regex
 * matches at this newline, "^" never matches at the offset.
 *
 * All the "nmatch" items in "pmatch" are initialized (rm_so set to -1 if not
 * matching) and offsets are relative to the beginning of string.
 *
 * Return the value returned by regexec.
 */

int
string_regexec_offset (regex_t *regex, const char *string, int offset,
                       size_t nmatch, regmatch_t *pmatch)
{
    size_t i;
    int rc, start;

    if (!pmatch)
        nmatch = 0;

    start = offset;
    for (i = 0; i < nmatch; i++)
    {
        pmatch[i].rm_so = -1;
    }

    if (offset <= 0)
    {
        start = 0;
        rc = regexec (regex, string, nmatch, pmatch, 0);
    }
    else if ((nmatch > 0) && (string[offset - 1] == '\n'))
    {
        /*
         * Search from the newline before the offset, so that "^" matches at
         * the offset if REG_NEWLINE is set; a match starting at the newline
         * is not allowed, so in this case the search is done again from the
         * offset.
         */
        start = offset - 1;
        rc = regexec (regex, string + start, nmatch, pmatch, REG_NOTBOL);
        if ((rc == 0) && (pmatch[0].rm_so == 0))
        {
            start = offset;
            for (i = 0; i < nmatch; i++)
            {
                pmatch[i].rm_so = -1;
            }
            rc = regexec (regex, string + start, nmatch, pmatch, REG_NOTBOL);
        }
    }
    else
    {
        rc = regexec (regex, string + start, nmatch, pmatch, REG_NOTBOL);
    }

    if ((rc == 0) && (start > 0))
    {
        for (i = 0; i < nmatch; i++)
        {
            if (pmatch[i].rm_so >= 0)
            {
                pmatch[i].rm_so += start;
                pmatch[i].rm_eo += start;
            }
        }
    }

    return rc;
}

/*
 * Check if a string has a highlight (using list of words to highlight).
 *
 * Return:
 *   1: string has a highlight
 *   0: string has no highlight
 */

int
string_has_highlight (const char *string, const char *highlight_words)
{
    const char *match, *match_pre, *match_post, *msg_pos;
    char *msg, *highlight, *pos, *pos_end;
    int end, length, startswith, endswith, wildcard_start, wildcard_end, flags;

    if (!string || !string[0] || !highlight_words || !highlight_words[0])
        return 0;

    msg = strdup (string);
    if (!msg)
        return 0;

    highlight = strdup (highlight_words);
    if (!highlight)
    {
        free (msg);
        return 0;
    }

    pos = highlight;
    end = 0;
    while (!end)
    {
        flags = 0;
        pos = (char *)string_regex_flags (pos, REG_ICASE, &flags);

        pos_end = strchr (pos, ',');
        if (!pos_end)
        {
            pos_end = strchr (pos, '\0');
            end = 1;
        }
        /* Error parsing string! */
        if (!pos_end)
        {
            free (msg);
            free (highlight);
            return 0;
        }

        length = pos_end - pos;
        pos_end[0] = '\0';
        if (length > 0)
        {
            if ((wildcard_start = (pos[0] == '*')))
            {
                pos++;
                length--;
            }
            if ((wildcard_end = (*(pos_end - 1) == '*')))
            {
                *(pos_end - 1) = '\0';
                length--;
            }
        }

        if (length > 0)
        {
            msg_pos = msg;
            while (1)
            {
                match = (flags & REG_ICASE) ?
                    string_strcasestr (msg_pos, pos) : strstr (msg_pos, pos);
                if (!match)
                    break;
                match_pre = utf8_prev_char (msg, match);
                if (!match_pre)
                    match_pre = match - 1;
                /* Chars can have a different size in upper and lower case. */
                match_post = match + ((flags & REG_ICASE) ?
                                      utf8_real_pos (match, utf8_strlen (pos)) :
                                      length);
                startswith = ((match == msg) || (!string_is_word_char_highlight (match_pre)));
                endswith = ((!match_post[0]) || (!string_is_word_char_highlight (match_post)));
                if ((wildcard_start && wildcard_end) ||
                    (!wildcard_start && !wildcard_end &&
                     startswith && endswith) ||
                    (wildcard_start && endswith) ||
                    (wildcard_end && startswith))
                {
                    /* Highlight found! */
                    free (msg);
                    free (highlight);
                    return 1;
                }
                /* Search again from the next char (occurrences can overlap). */
                msg_pos = utf8_next_char (match);
            }
        }

        if (!end)
            pos = pos_end + 1;
    }

    free (msg);
    free (highlight);

    /* No highlight found */
    return 0;
}

/*
 * Check if a string has a highlight using a compiled regular expression (any
 * match in string must be surrounded by delimiters).
 */

int
string_has_highlight_regex_compiled (const char *string, regex_t *regex)
{
    int rc, startswith, endswith, offset;
    regmatch_t regex_match;
    const char *match_pre;

    if (!string || !regex)
        return 0;

    offset = 0;
    while (string[offset])
    {
        rc = string_regexec_offset (regex, string, offset, 1, &regex_match);

        /*
         * No match found: exit the loop (if rm_eo == offset, it is an empty
         * match at the search position: we consider there is no match, to
         * prevent an infinite loop).
         */
        if ((rc != 0) || (regex_match.rm_so < 0)
            || (regex_match.rm_eo <= offset))
        {
            break;
        }

        startswith = (regex_match.rm_so == offset);
        if (!startswith)
        {
            match_pre = utf8_prev_char (string + offset,
                                        string + regex_match.rm_so);
            startswith = !string_is_word_char_highlight (match_pre);
        }
        endswith = 0;
        if (startswith)
        {
            endswith = (!string[regex_match.rm_eo]
                        || !string_is_word_char_highlight (string + regex_match.rm_eo));
        }
        if (startswith && endswith)
            return 1;

        offset = regex_match.rm_eo;
    }

    /* No highlight found */
    return 0;
}

/*
 * Check if a string has a highlight using a regular expression (any match in
 * string must be surrounded by delimiters).
 */

int
string_has_highlight_regex (const char *string, const char *regex)
{
    regex_t reg;
    int rc;

    if (!string || !regex || !regex[0])
        return 0;

    if (string_regcomp (&reg, regex, REG_EXTENDED | REG_ICASE) != 0)
        return 0;

    rc = string_has_highlight_regex_compiled (string, &reg);

    regfree (&reg);

    return rc;
}

/*
 * Replace a string by new one in a string.
 *
 * Note: result must be freed after use.
 */

char *
string_replace (const char *string, const char *search, const char *replace)
{
    const char *pos;
    char *new_string, *ptr_new_string;
    int length1, length2, length_new, length, count;

    if (!string || !search || !replace)
        return NULL;

    if (!search[0])
        return strdup (string);

    length1 = strlen (search);
    length2 = strlen (replace);

    /* Count number of strings to replace. */
    count = 0;
    pos = string;
    while (pos && pos[0] && (pos = strstr (pos, search)))
    {
        count++;
        pos += length1;
    }

    /* Easy: no string to replace! */
    if (count == 0)
        return strdup (string);

    /* Compute needed memory for new string. */
    length_new = strlen (string) - (count * length1) + (count * length2) + 1;

    /* Allocate new string. */
    new_string = malloc (length_new);
    if (!new_string)
        return strdup (string);

    /*
     * Replace all occurrences (the new string is built with a pointer to
     * its end, which is much faster than strcat on a long string).
     */
    ptr_new_string = new_string;
    while (string && string[0])
    {
        pos = strstr (string, search);
        if (pos)
        {
            memcpy (ptr_new_string, string, pos - string);
            ptr_new_string += pos - string;
            memcpy (ptr_new_string, replace, length2);
            ptr_new_string += length2;
            pos += length1;
        }
        else
        {
            length = strlen (string);
            memcpy (ptr_new_string, string, length);
            ptr_new_string += length;
        }
        string = pos;
    }
    ptr_new_string[0] = '\0';
    return new_string;
}

/*
 * Get replacement string for a regex, using array of "match"
 * (for more info, see function "string_replace_regex").
 *
 * Note: result must be freed after use.
 */

char *
string_replace_regex_get_replace (const char *string, regmatch_t *regex_match,
                                  int last_match, const char *replace,
                                  const char reference_char,
                                  char *(*callback)(void *data, const char *text),
                                  void *callback_data)
{
    int length, length_current, length_add, match;
    const char *ptr_replace, *ptr_add;
    char *result, *result2, *modified_replace, *temp, char_replace;

    /* Default length is length*2, it will grow later if needed. */
    length = (strlen (string) * 2);
    result = malloc (length + 1);
    if (!result)
        return NULL;

    result[0] = '\0';
    length_current = 0;
    ptr_replace = replace;
    while (ptr_replace && ptr_replace[0])
    {
        ptr_add = NULL;
        length_add = 0;
        modified_replace = NULL;

        if ((ptr_replace[0] == '\\') && (ptr_replace[1] == reference_char))
        {
            /* Escaped reference char */
            ptr_add = ptr_replace + 1;
            length_add = 1;
            ptr_replace += 2;
        }
        else if (ptr_replace[0] == reference_char)
        {
            if ((ptr_replace[1] == '+') || isdigit ((unsigned char)ptr_replace[1]))
            {
                if (ptr_replace[1] == '+')
                {
                    /* Reference to last match */
                    match = last_match;
                    ptr_replace += 2;
                }
                else
                {
                    /* Reference to match 0 .. 99 */
                    if (isdigit ((unsigned char)ptr_replace[2]))
                    {
                        match = ((ptr_replace[1] - '0') * 10) + (ptr_replace[2] - '0');
                        ptr_replace += 3;
                    }
                    else
                    {
                        match = ptr_replace[1] - '0';
                        ptr_replace += 2;
                    }
                }
                if (regex_match[match].rm_so >= 0)
                {
                    if (callback)
                    {
                        temp = string_strndup (string + regex_match[match].rm_so,
                                               regex_match[match].rm_eo - regex_match[match].rm_so);
                        if (temp)
                        {
                            modified_replace = (*callback) (callback_data, temp);
                            if (modified_replace)
                            {
                                ptr_add = modified_replace;
                                length_add = strlen (modified_replace);
                            }
                            free (temp);
                        }
                    }
                    if (!ptr_add)
                    {
                        ptr_add = string + regex_match[match].rm_so;
                        length_add = regex_match[match].rm_eo - regex_match[match].rm_so;
                    }
                }
            }
            else if ((ptr_replace[1] == '.')
                     && (ptr_replace[2] >= 32) && (ptr_replace[2] <= 126)
                     && ((ptr_replace[3] == '+') || isdigit ((unsigned char)ptr_replace[3])))
            {
                char_replace = ptr_replace[2];
                if (ptr_replace[3] == '+')
                {
                    /* Reference to last match */
                    match = last_match;
                    ptr_replace += 4;
                }
                else
                {
                    /* Reference to match 0 .. 99 */
                    if (isdigit ((unsigned char)ptr_replace[4]))
                    {
                        match = ((ptr_replace[3] - '0') * 10) + (ptr_replace[4] - '0');
                        ptr_replace += 5;
                    }
                    else
                    {
                        match = ptr_replace[3] - '0';
                        ptr_replace += 4;
                    }
                }
                if (regex_match[match].rm_so >= 0)
                {
                    temp = string_strndup (string + regex_match[match].rm_so,
                                           regex_match[match].rm_eo - regex_match[match].rm_so);
                    if (temp)
                    {
                        length_add = utf8_strlen (temp);
                        modified_replace = malloc (length_add + 1);
                        if (modified_replace)
                        {
                            memset (modified_replace, char_replace, length_add);
                            modified_replace[length_add] = '\0';
                            ptr_add = modified_replace;
                        }
                        free (temp);
                    }
                }
            }
            else
            {
                /* Just ignore the reference char. */
                ptr_replace++;
            }
        }
        else
        {
            ptr_add = ptr_replace;
            length_add = utf8_char_size (ptr_replace);
            ptr_replace += length_add;
        }

        if (ptr_add)
        {
            if (length_current + length_add > length)
            {
                length = (length * 2 >= length_current + length_add) ?
                    length * 2 : length_current + length_add;
                result2 = realloc (result, length + 1);
                if (!result2)
                {
                    free (modified_replace);
                    free (result);
                    return NULL;
                }
                result = result2;
            }
            memcpy (result + length_current, ptr_add, length_add);
            length_current += length_add;
            result[length_current] = '\0';
        }
        free (modified_replace);
    }

    return result;
}

/*
 * Replace text in a string using a regular expression and replacement text.
 *
 * The argument "regex" is a pointer to a regex compiled with WeeChat function
 * string_regcomp (or function regcomp).
 *
 * The argument "replace" can contain references to matches:
 *   $0 .. $99  match 0 to 99 (0 is whole match, 1 .. 99 are groups captured)
 *   $+         the last match (with highest number)
 *   $.*N       match N (can be '+' or 0 to 99), with all chars replaced by '*'
 *              (the char '*' can be replaced by any char between space (32)
 *              and '~' (126))
 *
 * If the callback is not NULL, it is called for every reference to a match
 * (except for matches replaced by a char).
 * If not NULL, the string returned by the callback (which must have been newly
 * allocated) is used and freed after use.
 *
 * Examples:
 *
 *    string   | regex         | replace  | result
 *   ----------+---------------+----------+-------------
 *    test foo | test          | Z        | Z foo
 *    test foo | ^(test +)(.*) | $2       | foo
 *    test foo | ^(test +)(.*) | $1/ $.*2 | test / ***
 *    test foo | ^(test +)(.*) | $.%+     | %%%
 *
 * Note: result must be freed after use.
 */

char *
string_replace_regex (const char *string, void *regex, const char *replace,
                      const char reference_char,
                      char *(*callback)(void *data, const char *text),
                      void *callback_data)
{
    char **result, *str_replace;
    int offset, offset_copy, i, rc, last_match;
    regmatch_t regex_match[100];

    if (!string || !regex)
        return NULL;

    result = string_dyn_alloc (strlen (string) + 1);
    if (!result)
        return NULL;

    /* Matches are searched in the original string, not in the result. */
    offset = 0;
    offset_copy = 0;
    while (string[offset])
    {
        rc = string_regexec_offset ((regex_t *)regex, string, offset,
                                    100, regex_match);

        /* No match found: exit the loop. */
        if ((rc != 0) || (regex_match[0].rm_so < 0))
            break;

        /*
         * Empty match at the search position: it is ignored and the search
         * continues on next char (to prevent an infinite loop).
         */
        if (regex_match[0].rm_eo <= offset)
        {
            offset = utf8_next_char (string + offset) - string;
            continue;
        }

        last_match = 0;
        for (i = 0; i < 100; i++)
        {
            if (regex_match[i].rm_so >= 0)
                last_match = i;
        }

        str_replace = string_replace_regex_get_replace (string,
                                                        regex_match,
                                                        last_match,
                                                        replace,
                                                        reference_char,
                                                        callback,
                                                        callback_data);

        if (!string_dyn_concat (result, string + offset_copy,
                                regex_match[0].rm_so - offset_copy)
            || (str_replace && !string_dyn_concat (result, str_replace, -1)))
        {
            free (str_replace);
            string_dyn_free (result, 1);
            return NULL;
        }

        free (str_replace);

        offset = regex_match[0].rm_eo;
        offset_copy = offset;
    }

    if (!string_dyn_concat (result, string + offset_copy, -1))
    {
        string_dyn_free (result, 1);
        return NULL;
    }

    return string_dyn_free (result, 0);
}

/*
 * Translate chars by other ones in a string.
 *
 * Note: result must be freed after use.
 */

char *
string_translate_chars (const char *string,
                        const char *chars1, const char *chars2)
{
    int length, length2, translated;
    const char *ptr_string, *ptr_chars1, *ptr_chars2;
    char **result;

    if (!string)
        return NULL;

    length = (chars1) ? utf8_strlen (chars1) : 0;
    length2 = (chars2) ? utf8_strlen (chars2) : 0;

    if (!chars1 || !chars2 || (length != length2))
        return strdup (string);

    result = string_dyn_alloc (strlen (string) + 1);
    if (!result)
        return strdup (string);

    ptr_string = string;
    while (ptr_string && ptr_string[0])
    {
        translated = 0;
        ptr_chars1 = chars1;
        ptr_chars2 = chars2;
        while (ptr_chars1 && ptr_chars1[0] && ptr_chars2 && ptr_chars2[0])
        {
            if (string_charcmp (ptr_chars1, ptr_string) == 0)
            {
                string_dyn_concat (result, ptr_chars2, utf8_char_size (ptr_chars2));
                translated = 1;
                break;
            }
            ptr_chars1 = utf8_next_char (ptr_chars1);
            ptr_chars2 = utf8_next_char (ptr_chars2);
        }
        if (!translated)
            string_dyn_concat (result, ptr_string, utf8_char_size (ptr_string));
        ptr_string = utf8_next_char (ptr_string);
    }

    return string_dyn_free (result, 0);
}

/*
 * Split a string according to separators.
 *
 * This function must not be called directly (call string_split or
 * string_split_shared instead).
 *
 * Arguments:
 *   string: the string to split
 *   separators: the separators to split on (commonly just one char like " "
 *               or ",")
 *   strip_items: chars to strip from extracted items (left/right),
 *                for example " " when "separators" does not contain a space;
 *                this argument can be NULL (nothing is stripped)
 *   flags: combination of flags (see below)
 *   num_items_max: the max number of items to return (0 = no limit)
 *   num_items: if not NULL, the variable is set with the number of items
 *              returned
 *   shared: 1 if the strings are "shared strings" (created with the function
 *           string_shared_get), otherwise 0 for allocated strings
 *
 * The flags is a combination of flags:
 *   - WEECHAT_STRING_SPLIT_STRIP_LEFT: strip separators on the left
 *     (beginning of string)
 *   - WEECHAT_STRING_SPLIT_STRIP_RIGHT: strip separators on the right
 *     (end of string)
 *   - WEECHAT_STRING_SPLIT_COLLAPSE_SEPS: collapse multiple consecutive
 *     separators into a single one
 *   - WEECHAT_STRING_SPLIT_KEEP_EOL: keep end of line for each value
 *
 * Examples:
 *
 *   string_split ("abc de  fghi ", " ", NULL, 0, 0, &argc)
 *     ==> array[0] == "abc"
 *         array[1] == "de"
 *         array[2] == ""
 *         array[3] == "fghi"
 *         array[4] == ""
 *         array[5] == NULL
 *         argc == 5
 *
 *   string_split ("abc de  fghi ", " ", NULL,
 *                 WEECHAT_STRING_SPLIT_STRIP_LEFT
 *                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
 *                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
 *                 0, &argc)
 *     ==> array[0] == "abc"
 *         array[1] == "de"
 *         array[2] == "fghi"
 *         array[3] == NULL
 *         argc == 3
 *
 *   string_split ("abc de  fghi ", " ", NULL,
 *                 WEECHAT_STRING_SPLIT_STRIP_LEFT
 *                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
 *                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS
 *                 | WEECHAT_STRING_SPLIT_KEEP_EOL,
 *                 0, &argc)
 *     ==> array[0] == "abc de  fghi"
 *         array[1] == "de  fghi"
 *         array[2] == "fghi"
 *         array[3] == NULL
 *         argc == 3
 *
 *   string_split ("abc de  fghi ", " ", NULL,
 *                 WEECHAT_STRING_SPLIT_STRIP_LEFT
 *                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS
 *                 | WEECHAT_STRING_SPLIT_KEEP_EOL,
 *                 0, &argc)
 *     ==> array[0] == "abc de  fghi "
 *         array[1] == "de  fghi "
 *         array[2] == "fghi "
 *         array[3] == NULL
 *         argc == 3
 *
 *   string_split (",abc , de , fghi,", ",", NULL,
 *                 WEECHAT_STRING_SPLIT_STRIP_LEFT
 *                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
 *                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS
 *                 | WEECHAT_STRING_SPLIT_KEEP_EOL,
 *                 0, &argc)
 *     ==> array[0] == "abc "
 *         array[1] == " de "
 *         array[2] == " fghi "
 *         array[3] == NULL
 *         argc == 3
 *
 *   string_split (",abc ,, de , fghi,", ",", " ",
 *                 WEECHAT_STRING_SPLIT_STRIP_LEFT
 *                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
 *                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
 *                 0, &argc)
 *     ==> array[0] == "abc"
 *         array[1] == "de"
 *         array[2] == "fghi"
 *         array[3] == NULL
 *         argc == 3
 */

char **
string_split_internal (const char *string, const char *separators,
                       const char *strip_items, int flags,
                       int num_items_max, int *num_items, int shared)
{
    int i, j, count_items;
    char *string2, **array, *temp_str, *ptr, *ptr1, *ptr2;
    const char *str_shared;

    if (num_items)
        *num_items = 0;

    if (!string || !string[0] || !separators || !separators[0])
        return NULL;

    string2 = string_strip (
        string,
        (flags & WEECHAT_STRING_SPLIT_STRIP_LEFT) ? 1 : 0,
        (flags & WEECHAT_STRING_SPLIT_STRIP_RIGHT) ? 1 : 0,
        separators);
    if (!string2)
        return NULL;
    if (!string2[0])
    {
        free (string2);
        return NULL;
    }

    /* Calculate number of items. */
    ptr = string2;
    i = 1;
    while ((ptr = strpbrk (ptr, separators)))
    {
        if (flags & WEECHAT_STRING_SPLIT_COLLAPSE_SEPS)
        {
            while (ptr[0] && strchr (separators, ptr[0]))
            {
                ptr++;
            }
            if (ptr[0])
                i++;
        }
        else
        {
            ptr++;
            i++;
        }
    }
    count_items = i;

    if ((num_items_max != 0) && (count_items > num_items_max))
        count_items = num_items_max;

    array = malloc ((count_items + 1) * sizeof (array[0]));
    if (!array)
    {
        free (string2);
        return NULL;
    }
    for (i = 0; i < count_items + 1; i++)
    {
        array[i] = NULL;
    }

    ptr1 = string2;

    for (i = 0; i < count_items; i++)
    {
        if (flags & WEECHAT_STRING_SPLIT_COLLAPSE_SEPS)
        {
            /* Skip separators to find the beginning of item. */
            while (ptr1[0] && strchr (separators, ptr1[0]))
            {
                ptr1++;
            }
        }
        /* Search the end of item. */
        if (i == (count_items - 1))
        {
            ptr2 = strpbrk (ptr1, separators);
            if (!ptr2)
                ptr2 = strchr (ptr1, '\0');
        }
        else
        {
            if ((ptr2 = strpbrk (ptr1, separators)) == NULL)
            {
                if ((ptr2 = strchr (ptr1, '\r')) == NULL)
                {
                    if ((ptr2 = strchr (ptr1, '\n')) == NULL)
                    {
                        ptr2 = strchr (ptr1, '\0');
                    }
                }
            }
        }

        if (!ptr1 || !ptr2)
        {
            array[i] = NULL;
        }
        else
        {
            if (ptr2 > ptr1)
            {
                if (flags & WEECHAT_STRING_SPLIT_KEEP_EOL)
                {
                    if (shared)
                    {
                        if (strip_items && strip_items[0])
                        {
                            temp_str = string_strip (ptr1, 1, 1, strip_items);
                            if (!temp_str)
                                goto error;
                            array[i] = (char *)string_shared_get (temp_str);
                            free (temp_str);
                        }
                        else
                        {
                            array[i] = (char *)string_shared_get (ptr1);
                        }
                    }
                    else
                    {
                        array[i] = (strip_items && strip_items[0]) ?
                            string_strip (ptr1, 1, 1, strip_items) :
                            strdup (ptr1);
                    }
                    if (!array[i])
                        goto error;
                }
                else
                {
                    array[i] = malloc (ptr2 - ptr1 + 1);
                    if (!array[i])
                        goto error;
                    strncpy (array[i], ptr1, ptr2 - ptr1);
                    array[i][ptr2 - ptr1] = '\0';
                    if (strip_items && strip_items[0])
                    {
                        temp_str = string_strip (array[i], 1, 1, strip_items);
                        if (!temp_str)
                            goto error;
                        free (array[i]);
                        array[i] = temp_str;
                    }
                    if (shared)
                    {
                        str_shared = string_shared_get (array[i]);
                        if (!str_shared)
                            goto error;
                        free (array[i]);
                        array[i] = (char *)str_shared;
                    }
                }
                if (!(flags & WEECHAT_STRING_SPLIT_COLLAPSE_SEPS)
                    && strchr (separators, ptr2[0]))
                {
                    ptr2++;
                }
                ptr1 = ptr2;
            }
            else
            {
                array[i] = (shared) ? (char *)string_shared_get ("") : strdup ("");
                if (ptr1[0] != '\0')
                    ptr1++;
            }
        }
    }

    array[i] = NULL;
    if (num_items)
        *num_items = i;

    free (string2);

    return array;

error:
    for (j = 0; j < count_items; j++)
    {
        if (array[j])
        {
            if (shared)
                string_shared_free (array[j]);
            else
                free (array[j]);
        }
    }
    free (array);
    free (string2);
    return NULL;
}

/*
 * Split a string according to separators.
 *
 * For full description, see function string_split_internal.
 */

char **
string_split (const char *string, const char *separators,
              const char *strip_items, int flags,
              int num_items_max, int *num_items)
{
    return string_split_internal (string, separators, strip_items, flags,
                                  num_items_max, num_items, 0);
}

/*
 * Split a string according to separators, and use shared strings for the
 * strings in the array returned.
 *
 * For full description, see function string_split_internal.
 */

char **
string_split_shared (const char *string, const char *separators,
                     const char *strip_items, int flags,
                     int num_items_max, int *num_items)
{
    return string_split_internal (string, separators, strip_items, flags,
                                  num_items_max, num_items, 1);
}

/*
 * Split a string like the shell does for a command with arguments.
 *
 * This function is a C conversion of Python class "shlex"
 * (file: Lib/shlex.py in Python repository)
 * Doc: https://docs.python.org/3/library/shlex.html
 *
 * Copyrights in shlex.py:
 *   Module and documentation by Eric S. Raymond, 21 Dec 1998
 *   Input stacking and error message cleanup added by ESR, March 2000
 *   push_source() and pop_source() made explicit by ESR, January 2001.
 *   Posix compliance, split(), string arguments, and
 *   iterator interface by Gustavo Niemeyer, April 2003.
 *
 * Note: result must be freed after use with function string_free_split().
 */

char **
string_split_shell (const char *string, int *num_items)
{
    int temp_len, num_args, add_char_to_temp, add_temp_to_args, quoted;
    char *string2, *temp, **args, **args2, state, escapedstate;
    char *ptr_string, *ptr_next, saved_char;

    if (num_items)
        *num_items = 0;

    if (!string)
        return NULL;

    string2 = strdup (string);
    if (!string2)
        return NULL;

    /*
     * Prepare "args" with one pointer to NULL, the "args" will be reallocated
     * later, each time a new argument is added.
     */
    num_args = 0;
    args = malloc ((num_args + 1) * sizeof (args[0]));
    if (!args)
    {
        free (string2);
        return NULL;
    }
    args[0] = NULL;

    /* Prepare a temp string for working (adding chars one by one). */
    temp = malloc ((2 * strlen (string)) + 1);
    if (!temp)
    {
        free (string2);
        free (args);
        return NULL;
    }
    temp[0] = '\0';
    temp_len = 0;

    state = ' ';
    escapedstate = ' ';
    quoted = 0;
    ptr_string = string2;
    while (ptr_string[0])
    {
        add_char_to_temp = 0;
        add_temp_to_args = 0;
        ptr_next = (char *)utf8_next_char (ptr_string);
        saved_char = ptr_next[0];
        ptr_next[0] = '\0';
        if (state == ' ')
        {
            if ((ptr_string[0] == ' ') || (ptr_string[0] == '\t')
                || (ptr_string[0] == '\r') || (ptr_string[0] == '\n'))
            {
                if (temp[0] || quoted)
                    add_temp_to_args = 1;
            }
            else if (ptr_string[0] == '\\')
            {
                escapedstate = 'a';
                state = ptr_string[0];
            }
            else if ((ptr_string[0] == '\'') || (ptr_string[0] == '"'))
            {
                state = ptr_string[0];
            }
            else
            {
                add_char_to_temp = 1;
                state = 'a';
            }
        }
        else if ((state == '\'') || (state == '"'))
        {
            quoted = 1;
            if (ptr_string[0] == state)
            {
                state = 'a';
            }
            else if ((state == '"') && (ptr_string[0] == '\\'))
            {
                escapedstate = state;
                state = ptr_string[0];
            }
            else
            {
                add_char_to_temp = 1;
            }
        }
        else if (state == '\\')
        {
            if (((escapedstate == '\'') || (escapedstate == '"'))
                && (ptr_string[0] != state) && (ptr_string[0] != escapedstate))
            {
                temp[temp_len] = state;
                temp_len++;
                temp[temp_len] = '\0';
            }
            add_char_to_temp = 1;
            state = escapedstate;
        }
        else if (state == 'a')
        {
            if ((ptr_string[0] == ' ') || (ptr_string[0] == '\t')
                || (ptr_string[0] == '\r') || (ptr_string[0] == '\n'))
            {
                state = ' ';
                if (temp[0] || quoted)
                    add_temp_to_args = 1;
            }
            else if (ptr_string[0] == '\\')
            {
                escapedstate = 'a';
                state = ptr_string[0];
            }
            else if ((ptr_string[0] == '\'') || (ptr_string[0] == '"'))
            {
                state = ptr_string[0];
            }
            else
            {
                add_char_to_temp = 1;
            }
        }
        if (add_char_to_temp)
        {
            memcpy (temp + temp_len, ptr_string, ptr_next - ptr_string);
            temp_len += (ptr_next - ptr_string);
            temp[temp_len] = '\0';
        }
        if (add_temp_to_args)
        {
            num_args++;
            args2 = realloc (args, (num_args + 1) * sizeof (args[0]));
            if (!args2)
            {
                free (string2);
                free (temp);
                return args;
            }
            args = args2;
            args[num_args - 1] = strdup (temp);
            args[num_args] = NULL;
            temp[0] = '\0';
            temp_len = 0;
            escapedstate = ' ';
            quoted = 0;
        }
        ptr_next[0] = saved_char;
        ptr_string = ptr_next;
    }

    if (temp[0] || (state != ' '))
    {
        num_args++;
        args2 = realloc (args, (num_args + 1) * sizeof (args[0]));
        if (!args2)
        {
            free (string2);
            free (temp);
            return args;
        }
        args = args2;
        args[num_args - 1] = strdup (temp);
        args[num_args] = NULL;
        temp[0] = '\0';
        /*temp_len = 0;*/
    }

    free (string2);
    free (temp);

    if (num_items)
        *num_items = num_args;

    return args;
}

/*
 * Free a split string.
 */

void
string_free_split (char **split_string)
{
    char **ptr;

    if (split_string)
    {
        for (ptr = split_string; *ptr; ptr++)
            free (*ptr);
        free (split_string);
    }
}

/*
 * Free a split string (using shared strings).
 */

void
string_free_split_shared (char **split_string)
{
    char **ptr;

    if (split_string)
    {
        for (ptr = split_string; *ptr; ptr++)
            string_shared_free (*ptr);
        free (split_string);
    }
}

/*
 * Rebuild a split string using a delimiter and optional index of start/end
 * string.
 *
 * If index_end < 0, then all arguments are used until NULL is found.
 * If NULL is found before index_end, then the build stops there (at NULL).
 *
 * Note: result must be freed after use.
 */

char *
string_rebuild_split_string (const char **split_string,
                             const char *separator,
                             int index_start, int index_end)
{
    const char **ptr_string;
    char **result;
    int i;

    if (!split_string || (index_start < 0)
        || ((index_end >= 0) && (index_end < index_start)))
    {
        return NULL;
    }

    result = string_dyn_alloc (256);

    for (ptr_string = split_string, i = 0; *ptr_string; ptr_string++, i++)
    {
        if ((index_end >= 0) && (i > index_end))
            break;
        if (i >= index_start)
        {
            if (i > index_start)
                string_dyn_concat (result, separator, -1);
            string_dyn_concat (result, *ptr_string, -1);
        }
        if (i == INT_MAX)
            break;
    }

    return string_dyn_free (result, 0);
}

/*
 * Split a list of commands separated by 'separator' and escaped with '\'.
 * Empty commands are removed, spaces on the left of each commands are stripped.
 *
 * Note: result must be freed after use with function
 * string_free_split_command().
 */

char **
string_split_command (const char *command, char separator)
{
    int nb_substr, arr_idx, str_idx, type;
    const char *p;
    char **array, **array2;
    char *buffer;
    const char *ptr;

    if (!command || !command[0])
        return NULL;

    nb_substr = 1;
    ptr = command;
    while ((p = strchr (ptr, separator)) != NULL)
    {
        nb_substr++;
        ptr = ++p;
    }

    array = malloc ((nb_substr + 1) * sizeof (array[0]));
    if (!array)
        return NULL;

    buffer = malloc (strlen (command) + 1);
    if (!buffer)
    {
        free (array);
        return NULL;
    }

    ptr = command;
    str_idx = 0;
    arr_idx = 0;
    while (*ptr != '\0')
    {
        type = 0;
        if (*ptr == separator)
        {
            if (ptr == command)
                type = 1;
            else if ( *(ptr-1) != '\\')
                type = 1;
            else if ( *(ptr-1) == '\\')
                type = 2;
        }
        if (type == 1)
        {
            buffer[str_idx] = '\0';
            str_idx = -1;
            p = buffer;
            /* Strip white spaces at the beginning of the line. */
            while (p[0] == ' ') p++;
            if (p[0])
                array[arr_idx++] = strdup (p);
        }
        else if (type == 2)
            buffer[--str_idx] = *ptr;
        else
            buffer[str_idx] = *ptr;
        str_idx++;
        ptr++;
    }

    buffer[str_idx] = '\0';
    p = buffer;
    while (p[0] == ' ') p++;
    if (p[0])
        array[arr_idx++] = strdup (p);

    array[arr_idx] = NULL;

    free (buffer);

    array2 = realloc (array, (arr_idx + 1) * sizeof (array[0]));
    if (!array2)
    {
        free (array);
        return NULL;
    }

    return array2;
}

/*
 * Free a command split.
 */

void
string_free_split_command (char **split_command)
{
    char **ptr;

    if (split_command)
    {
        for (ptr = split_command; *ptr; ptr++)
            free (*ptr);
        free (split_command);
    }
}

/*
 * Split tags in an array of tags.
 *
 * The format of tags is a list of tags separated by commas (logical OR),
 * and for each item, multiple tags can be separated by "+" (logical AND).
 *
 * For example:
 *   irc_join
 *   irc_join,irc_quit
 *   irc_join+nick_toto,irc_quit
 */

char ***
string_split_tags (const char *tags, int *num_tags)
{
    char ***tags_array, **tags_array_temp;
    int i, tags_count;

    tags_array = NULL;
    tags_count = 0;

    if (tags)
    {
        tags_array_temp = string_split (tags, ",", NULL,
                                        WEECHAT_STRING_SPLIT_STRIP_LEFT
                                        | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                        | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                        0, &tags_count);
        if (tags_array_temp && (tags_count > 0))
        {
            tags_array = malloc ((tags_count + 1) * sizeof (*tags_array));
            if (tags_array)
            {
                for (i = 0; i < tags_count; i++)
                {
                    tags_array[i] = string_split_shared (tags_array_temp[i],
                                                         "+", NULL,
                                                         0, 0,
                                                         NULL);
                }
                tags_array[tags_count] = NULL;
            }
        }
        string_free_split (tags_array_temp);
    }

    if (num_tags)
        *num_tags = tags_count;

    return tags_array;
}

/*
 * Free tags split.
 */

void
string_free_split_tags (char ***split_tags)
{
    char ***ptr;

    if (split_tags)
    {
        for (ptr = split_tags; *ptr; ptr++)
            string_free_split_shared (*ptr);
        free (split_tags);
    }
}

/*
 * Convert a string to another charset.
 *
 * Invalid chars are replaced by "?", and an incomplete multibyte sequence
 * at the end of string is discarded.
 *
 * Note: result must be freed after use.
 */

char *
string_iconv (int from_utf8, const char *from_code, const char *to_code,
              const char *string)
{
    char *outbuf;

#ifdef HAVE_ICONV
    iconv_t cd;
    char *inbuf, *ptr_outbuf, buffer[4096], **result;
    const char *ptr_inbuf, *next_char;
    int done;
    size_t err, inbytesleft, outbytesleft;
#endif /* HAVE_ICONV */

    if (!string)
        return NULL;

#ifdef HAVE_ICONV
    if (from_code && from_code[0] && to_code && to_code[0]
        && (string_strcasecmp (from_code, to_code) != 0))
    {
        cd = iconv_open (to_code, from_code);
        if (cd == (iconv_t)(-1))
            outbuf = strdup (string);
        else
        {
            inbuf = strdup (string);
            if (!inbuf)
            {
                iconv_close (cd);
                return NULL;
            }
            ptr_inbuf = inbuf;
            inbytesleft = strlen (inbuf);
            result = string_dyn_alloc (inbytesleft + 1);
            if (!result)
            {
                iconv_close (cd);
                return inbuf;
            }
            done = 0;
            while (!done)
            {
                /*
                 * Convert into a fixed size buffer, which is then appended to
                 * the result: there is no assumption on the size of output.
                 */
                ptr_outbuf = buffer;
                outbytesleft = sizeof (buffer);
                if (inbytesleft > 0)
                {
                    err = iconv (cd, (ICONV_CONST char **)(&ptr_inbuf),
                                 &inbytesleft, &ptr_outbuf, &outbytesleft);
                }
                else
                {
                    /* Reset the shift state at the end of string. */
                    err = iconv (cd, NULL, NULL, &ptr_outbuf, &outbytesleft);
                    done = 1;
                }
                string_dyn_concat (result, buffer, ptr_outbuf - buffer);
                if (done)
                    break;
                if (err == (size_t)(-1))
                {
                    switch (errno)
                    {
                        case EINVAL:
                            /* Incomplete multibyte sequence at the end. */
                            inbytesleft = 0;
                            break;
                        case E2BIG:
                            /* Buffer is full: continue the conversion. */
                            break;
                        case EILSEQ:
                            if (from_utf8)
                            {
                                next_char = utf8_next_char (ptr_inbuf);
                                if (next_char)
                                {
                                    inbytesleft -= next_char - ptr_inbuf;
                                    ptr_inbuf = next_char;
                                }
                                else
                                {
                                    inbytesleft--;
                                    ptr_inbuf++;
                                }
                            }
                            else
                            {
                                ptr_inbuf++;
                                inbytesleft--;
                            }
                            string_dyn_concat (result, "?", -1);
                            break;
                        default:
                            done = 1;
                            break;
                    }
                }
            }
            outbuf = string_dyn_free (result, 0);
            free (inbuf);
            iconv_close (cd);
        }
    }
    else
        outbuf = strdup (string);
#else
    /* Make C compiler happy. */
    (void) from_utf8;
    (void) from_code;
    (void) to_code;
    outbuf = strdup (string);
#endif /* HAVE_ICONV */

    return outbuf;
}

/*
 * Convert a string to WeeChat internal storage charset (UTF-8).
 *
 * Note: result must be freed after use.
 */

char *
string_iconv_to_internal (const char *charset, const char *string)
{
    char *input, *output;

    if (!string)
        return NULL;

    input = strdup (string);
    if (!input)
        return NULL;

    /*
     * Optimized for UTF-8: if charset is NULL => we use term charset => if
     * this charset is already UTF-8, then no iconv is needed.
     */
    if (local_utf8 && (!charset || !charset[0]))
        return input;

    if (utf8_has_8bits (input) && utf8_is_valid (input, -1, NULL))
        return input;

    output = string_iconv (0,
                           (charset && charset[0]) ?
                           charset : weechat_local_charset,
                           WEECHAT_INTERNAL_CHARSET,
                           input);
    if (!output)
        return input;
    utf8_normalize (output, '?');
    free (input);
    return output;
}

/*
 * Convert internal string to terminal charset, for display or write of
 * configuration files.
 *
 * Note: result must be freed after use.
 */

char *
string_iconv_from_internal (const char *charset, const char *string)
{
    char *input, *output;

    if (!string)
        return NULL;

    input = strdup (string);
    if (!input)
        return NULL;

    /* If the locale is wrong, we keep UTF-8. */
    if (!weechat_locale_ok)
        return input;

    /*
     * Optimized for UTF-8: if charset is NULL => we use term charset => if
     * this charset is already UTF-8, then no iconv is needed.
     */
    if (local_utf8 && (!charset || !charset[0]))
        return input;

    utf8_normalize (input, '?');
    output = string_iconv (1,
                           WEECHAT_INTERNAL_CHARSET,
                           (charset && charset[0]) ?
                           charset : weechat_local_charset,
                           input);
    if (!output)
        return input;
    free (input);
    return output;
}

/*
 * Encode a string to terminal charset and calls fprintf.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
string_fprintf (FILE *file, const char *data, ...)
{
    char *buf2;
    int rc, num_written;

    rc = 0;

    if (!data)
        return rc;

    weechat_va_format (data);
    if (vbuffer)
    {
        buf2 = string_iconv_from_internal (NULL, vbuffer);
        num_written = fprintf (file, "%s", (buf2) ? buf2 : vbuffer);
        rc = (num_written == (int)strlen ((buf2) ? buf2 : vbuffer)) ? 1 : 0;
        free (buf2);
        free (vbuffer);
    }

    return rc;
}

/*
 * Format a string with size and unit name (bytes, KB, MB, GB).
 *
 * Note: result must be freed after use.
 */

char *
string_format_size (unsigned long long size)
{
    char *unit_name[] = { "",
                          /* TRANSLATORS: file size unit "kilobyte". */
                          N_("KB"),
                          /* TRANSLATORS: file size unit "megabyte". */
                          N_("MB"),
                          /* TRANSLATORS: file size unit "gigabyte". */
                          N_("GB"),
                          /* TRANSLATORS: file size unit "terabyte". */
                          N_("TB") };
    char *unit_format[] = { "%.0f", "%.1f", "%.02f", "%.02f", "%.02f" };
    float unit_divide[] = { 1.0,
                            1000.0,
                            1000.0 * 1000.0,
                            1000.0 * 1000.0 * 1000.0,
                            1000.0 * 1000.0 * 1000.0 * 1000.0 };
    char format_size[128], str_size[128];
    int num_unit;
    float size_float;

    str_size[0] = '\0';

    if (size < 10ULL * 1000ULL)
        num_unit = 0;
    else if (size < 1000ULL * 1000ULL)
        num_unit = 1;
    else if (size < 1000ULL * 1000ULL * 1000ULL)
        num_unit = 2;
    else if (size < 1000ULL * 1000ULL * 1000ULL * 1000ULL)
        num_unit = 3;
    else
        num_unit = 4;

    snprintf (format_size, sizeof (format_size),
              "%s %%s",
              unit_format[num_unit]);
    size_float = ((float)size) / ((float)(unit_divide[num_unit]));
    snprintf (str_size, sizeof (str_size),
              format_size,
              size_float,
              (num_unit == 0) ?
              NG_("byte", "bytes", size_float) : _(unit_name[num_unit]));

    return strdup (str_size);
}

/*
 * Parse a string with a size and return the size in bytes.
 *
 * The format is "123" or "123x" or "123 x"  where "123" is any positive
 * integer number and "x" the unit, which can be one of (lower or upper case
 * are accepted):
 *
 *   b  bytes (default if unit is missing)
 *   k  kilobytes (1k = 1000 bytes)
 *   m  megabytes (1m = 1000k = 1,000,000 bytes)
 *   g  gigabytes (1g = 1000m = 1,000,000,000 bytes)
 *   t  terabytes (1t = 1000g = 1,000,000,000,000 bytes)
 *
 * Return the parsed size, 0 if error.
 */

unsigned long long
string_parse_size (const char *size)
{
    const char *pos;
    char *str_number;
    long long number;
    unsigned long long result;

    str_number = NULL;
    result = 0;

    if (!size || !size[0])
        goto end;

    pos = size;
    while (isdigit ((unsigned char)pos[0]))
    {
        pos++;
    }

    if (pos == size)
        goto end;

    str_number = string_strndup (size, pos - size);
    if (!str_number)
        goto end;

    if (!util_parse_longlong (str_number, 10, &number) || (number < 0))
        goto end;

    while (pos[0] == ' ')
    {
        pos++;
    }

    if (pos[0] && pos[1])
        goto end;

    switch (pos[0])
    {
        case '\0':
            result = number;
            break;
        case 'b':
        case 'B':
            result = number;
            break;
        case 'k':
        case 'K':
            result = number * 1000ULL;
            break;
        case 'm':
        case 'M':
            result = number * 1000ULL * 1000ULL;
            break;
        case 'g':
        case 'G':
            result = number * 1000ULL * 1000ULL * 1000ULL;
            break;
        case 't':
        case 'T':
            result = number * 1000ULL * 1000ULL * 1000ULL * 1000ULL;
            break;
    }

end:
    free (str_number);
    return result;
}

/*
 * Encode a string in base16 (hexadecimal).
 *
 * Argument "length" is number of bytes in "from" to convert (commonly
 * strlen(from)).
 *
 * Return length of string in "*to" (it does not count final \0),
 * -1 if error.
 */

int
string_base16_encode (const char *from, int length, char *to)
{
    int i, count;
    const char *hexa = "0123456789ABCDEF";

    if (!from || !to)
        return -1;

    count = 0;

    for (i = 0; i < length; i++)
    {
        to[count++] = hexa[((unsigned char)from[i]) / 16];
        to[count++] = hexa[((unsigned char)from[i]) % 16];
    }
    to[count] = '\0';

    return count;
}

/*
 * Decode a base16 string (hexadecimal).
 *
 * If the string to decode is invalid (invalid char or odd number of chars),
 * "*to" is set to an empty string and -1 is returned.
 *
 * Return length of string in "*to" (it does not count final \0),
 * -1 if error.
 */

int
string_base16_decode (const char *from, char *to)
{
    int length, i, pos, count;
    unsigned char value;

    if (!from || !to)
        return -1;

    count = 0;

    length = strlen (from);
    if (length % 2 != 0)
    {
        /* Truncated base16 string: a char is missing at the end. */
        to[0] = '\0';
        return -1;
    }
    length /= 2;

    for (i = 0; i < length; i++)
    {
        pos = i * 2;
        value = 0;
        /* 4 bits on the left */
        if ((from[pos] >= '0') && (from[pos] <= '9'))
            value |= (from[pos] - '0') << 4;
        else if ((from[pos] >= 'a') && (from[pos] <= 'f'))
            value |= (from[pos] - 'a' + 10) << 4;
        else if ((from[pos] >= 'A') && (from[pos] <= 'F'))
            value |= (from[pos] - 'A' + 10) << 4;
        else
        {
            /* Invalid base16 char */
            to[0] = '\0';
            return -1;
        }
        /* 4 bits on the right */
        pos++;
        if ((from[pos] >= '0') && (from[pos] <= '9'))
            value |= from[pos] - '0';
        else if ((from[pos] >= 'a') && (from[pos] <= 'f'))
            value |= from[pos] - 'a' + 10;
        else if ((from[pos] >= 'A') && (from[pos] <= 'F'))
            value |= from[pos] - 'A' + 10;
        else
        {
            /* Invalid base16 char */
            to[0] = '\0';
            return -1;
        }

        to[count++] = value;
    }
    to[count] = '\0';

    return count;
}

/*
 * Encode a string in base32.
 *
 * Argument "length" is number of bytes in "from" to convert (commonly
 * strlen(from)).
 *
 * This function is inspired by:
 *   https://github.com/google/google-authenticator-libpam/blob/master/src/base32.c
 *
 * Original copyright:
 *
 *   Copyright 2010 Google Inc.
 *   Author: Markus Gutschke
 *
 *   Licensed under the Apache License, Version 2.0 (the "License");
 *   you may not use this file except in compliance with the License.
 *   You may obtain a copy of the License at
 *
 *        https://www.apache.org/licenses/LICENSE-2.0
 *
 *   Unless required by applicable law or agreed to in writing, software
 *   distributed under the License is distributed on an "AS IS" BASIS,
 *   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *   See the License for the specific language governing permissions and
 *   limitations under the License.
 *
 * Return length of string in "*to" (it does not count final \0),
 * -1 if error.
 */

int
string_base32_encode (const char *from, int length, char *to)
{
    unsigned char base32_table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    unsigned int value;
    int count, next, bits_left, pad, index;
    int length_padding[8] = { 0, 0, 6, 0, 4, 3, 0, 2 };

    if (!from || !to)
        return -1;

    count = 0;

    if (length > 0)
    {
        value = from[0];
        next = 1;
        bits_left = 8;
        while ((bits_left > 0) || (next < length))
        {
            if (bits_left < 5)
            {
                if (next < length)
                {
                    value <<= 8;
                    value |= from[next++] & 0xFF;
                    bits_left += 8;
                }
                else
                {
                    pad = 5 - bits_left;
                    value <<= pad;
                    bits_left += pad;
                }
            }
            index = 0x1F & (value >> (bits_left - 5));
            bits_left -= 5;
            to[count++] = base32_table[index];
        }
    }
    pad = length_padding[count % 8];
    while (pad > 0)
    {
        to[count++] = '=';
        pad--;
    }
    to[count] = '\0';

    return count;
}

/*
 * Decode a base32 string.
 *
 * This function is inspired by:
 *   https://github.com/google/google-authenticator-libpam/blob/master/src/base32.c
 *
 * Original copyright:
 *
 *   Copyright 2010 Google Inc.
 *   Author: Markus Gutschke
 *
 *   Licensed under the Apache License, Version 2.0 (the "License");
 *   you may not use this file except in compliance with the License.
 *   You may obtain a copy of the License at
 *
 *        https://www.apache.org/licenses/LICENSE-2.0
 *
 *   Unless required by applicable law or agreed to in writing, software
 *   distributed under the License is distributed on an "AS IS" BASIS,
 *   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *   See the License for the specific language governing permissions and
 *   limitations under the License.
 *
 * If the string to decode is invalid (invalid char or truncated group of
 * chars), "*to" is set to an empty string and -1 is returned.
 *
 * Missing padding at the end of string is accepted.
 *
 * Return length of string in "*to" (it does not count final \0),
 * -1 if error.
 */

int
string_base32_decode (const char *from, char *to)
{
    const char *ptr_from;
    int bits_left, count;
    unsigned int value;
    unsigned char c;

    if (!from || !to)
        return -1;

    ptr_from = from;
    value = 0;
    bits_left = 0;
    count = 0;

    while (ptr_from[0])
    {
        c = (unsigned char)ptr_from[0];
        value <<= 5;
        if (((c >= 'A') && (c <= 'Z')) || ((c >= 'a') && (c <= 'z')))
        {
            c = (c & 0x1F) - 1;
        }
        else if ((c >= '2') && (c <= '7'))
        {
            c -= '2' - 26;
        }
        else if (c == '=')
        {
            /* Padding */
            break;
        }
        else
        {
            /* Invalid base32 char */
            to[0] = '\0';
            return -1;
        }
        value |= c;
        bits_left += 5;
        if (bits_left >= 8)
        {
            to[count++] = value >> (bits_left - 8);
            bits_left -= 8;
        }
        ptr_from++;
    }

    if (bits_left >= 5)
    {
        /* Truncated base32 string: at least one char is missing */
        to[0] = '\0';
        return -1;
    }

    to[count] = '\0';

    return count;
}

/*
 * Convert 3 bytes of 8 bits in 4 bytes of 6 bits.
 */

void
string_convbase64_8x3_to_6x4 (int url, const char *from, char *to)
{
    unsigned char base64_table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "abcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned char base64_table_url[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "abcdefghijklmnopqrstuvwxyz0123456789-_";
    const unsigned char *ptr_table;

    ptr_table = (url) ? base64_table_url : base64_table;

    to[0] = ptr_table [ (from[0] & 0xfc) >> 2 ];
    to[1] = ptr_table [ ((from[0] & 0x03) << 4) + ((from[1] & 0xf0) >> 4) ];
    to[2] = ptr_table [ ((from[1] & 0x0f) << 2) + ((from[2] & 0xc0) >> 6) ];
    to[3] = ptr_table [ from[2] & 0x3f ];
}

/*
 * Encode a string in base64.
 *
 * If url == 1, base64url is decoded, otherwise standard base64.
 *
 * Base64url is the same as base64 with these chars replaced:
 *   “+” --> “-” (minus)
 *   "/" --> “_” (underline)
 *   no padding char ("=")
 *
 * Argument "length" is number of bytes in "from" to convert (commonly
 * strlen(from)).
 *
 * Return length of string in "*to" (it does not count final \0),
 * -1 if error.
 */

int
string_base64_encode (int url, const char *from, int length, char *to)
{
    const char *ptr_from;
    char rest[3];
    int count;

    if (!from || !to)
        return -1;

    ptr_from = from;
    count = 0;

    while (length >= 3)
    {
        string_convbase64_8x3_to_6x4 (url, ptr_from, to + count);
        ptr_from += 3;
        count += 4;
        length -= 3;
    }

    if (length > 0)
    {
        rest[0] = 0;
        rest[1] = 0;
        rest[2] = 0;
        switch (length)
        {
            case 1 :
                rest[0] = ptr_from[0];
                string_convbase64_8x3_to_6x4 (url, rest, to + count);
                count += 2;
                if (!url)
                {
                    to[count] = '=';
                    count++;
                    to[count] = '=';
                    count++;
                }
                break;
            case 2 :
                rest[0] = ptr_from[0];
                rest[1] = ptr_from[1];
                string_convbase64_8x3_to_6x4 (url, rest, to + count);
                count += 3;
                if (!url)
                {
                    to[count] = '=';
                    count++;
                }
                break;
        }
        to[count] = '\0';
    }
    else
        to[count] = '\0';

    return count;
}

/*
 * Convert 4 bytes of 6 bits to 3 bytes of 8 bits.
 */

void
string_convbase64_6x4_to_8x3 (const unsigned char *from, unsigned char *to)
{
    to[0] = from[0] << 2 | from[1] >> 4;
    to[1] = from[1] << 4 | from[2] >> 2;
    to[2] = from[2] << 6 | from[3];
}

/*
 * Decode a base64 string.
 *
 * If url == 1, base64url is decoded, otherwise standard base64.
 *
 * Base64url is the same as base64 with these chars replaced:
 *   “+” --> “-” (minus)
 *   "/" --> “_” (underline)
 *   no padding char ("=")
 *
 * If the string to decode is invalid (invalid char, truncated group of chars
 * or invalid padding), "*to" is set to an empty string and -1 is returned.
 *
 * Missing padding at the end of string is accepted.
 *
 * Return length of string in "*to" (it does not count final \0),
 * -1 if error.
 */

int
string_base64_decode (int url, const char *from, char *to)
{
    const char *ptr_from;
    int length, to_length, i;
    char *ptr_to;
    unsigned char c, in[4], out[3];
    unsigned char base64_table[] = "|$$$}rstuvwxyz{$$$$$$$>?"
        "@ABCDEFGHIJKLMNOPQRSTUVW$$$$$$XYZ[\\]^_`abcdefghijklmnopq";

    if (!from || !to)
        return -1;

    ptr_from = from;
    ptr_to = to;

    ptr_to[0] = '\0';
    to_length = 0;

    while (ptr_from && ptr_from[0])
    {
        length = 0;
        in[0] = 0;
        in[1] = 0;
        in[2] = 0;
        in[3] = 0;
        for (i = 0; i < 4; i++)
        {
            if (!ptr_from[0] || (ptr_from[0] == '='))
                break;
            c = (unsigned char) ptr_from[0];
            ptr_from++;
            if (url && (c == '-'))
                c = '+';
            else if (url && (c == '_'))
                c = '/';
            c = ((c < 43) || (c > 122)) ? 0 : base64_table[c - 43];
            if (!c || (c == '$'))
            {
                /* Invalid base64 char */
                goto error;
            }
            length++;
            in[i] = c - 62;
        }
        if (length == 1)
        {
            /* Truncated group of chars: only 6 bits */
            goto error;
        }
        if (length > 0)
        {
            string_convbase64_6x4_to_8x3 (in, out);
            for (i = 0; i < length - 1; i++)
            {
                ptr_to[0] = out[i];
                ptr_to++;
                to_length++;
            }
        }
        if (ptr_from[0] == '=')
        {
            /*
             * Padding: it must complete the group of 4 chars and be at the
             * end of string.
             */
            if ((length < 2) || (length > 3))
                goto error;
            for (i = length; i < 4; i++)
            {
                if (ptr_from[0] != '=')
                    goto error;
                ptr_from++;
            }
            if (ptr_from[0])
                goto error;
            break;
        }
    }

    ptr_to[0] = '\0';

    return to_length;

error:
    to[0] = '\0';
    return -1;
}

/*
 * Encode a string, according to "base" parameter:
 *   - "16": base16
 *   - "32": base32
 *   - "64": base64
 *   - "64url": base64url: same as base64 with no padding ("="), chars replaced:
 *              “+” --> “-” and "/" --> “_”
 *
 * Return length of string in "*to" (it does not count final \0),
 * -1 if error.
 */

int
string_base_encode (const char *base, const char *from, int length, char *to)
{
    if (!base || !from || (length <= 0) || !to)
        return -1;

    if (strcmp (base, "16") == 0)
        return string_base16_encode (from, length, to);

    if (strcmp (base, "32") == 0)
        return string_base32_encode (from, length, to);

    if (strcmp (base, "64") == 0)
        return string_base64_encode (0, from, length, to);

    if (strcmp (base, "64url") == 0)
        return string_base64_encode (1, from, length, to);

    return -1;
}

/*
 * Decode a string, according to "base" parameter:
 *   - "16": base16
 *   - "32": base32
 *   - "64": base64
 *   - "64url": base64url: same as base64 with no padding ("="), chars replaced:
 *              “+” --> “-” and "/" --> “_”
 *
 * Return length of string in "*to" (it does not count final \0),
 * -1 if error.
 */

int
string_base_decode (const char *base, const char *from, char *to)
{
    if (!base || !from || !to)
        return -1;

    if (strcmp (base, "16") == 0)
        return string_base16_decode (from, to);

    if (strcmp (base, "32") == 0)
        return string_base32_decode (from, to);

    if (strcmp (base, "64") == 0)
        return string_base64_decode (0, from, to);

    if (strcmp (base, "64url") == 0)
        return string_base64_decode (1, from, to);

    return -1;
}

/*
 * Dump a data buffer as hexadecimal + ascii.
 *
 * Note: result must be freed after use.
 */

char *
string_hex_dump (const char *data, int data_size, int bytes_per_line,
                 const char *prefix, const char *suffix)
{
    char *buf, *str_hexa, *str_ascii, str_format_line[64], *str_line;
    int length_hexa, length_ascii, length_prefix, length_suffix, length_line;
    int hexa_pos, ascii_pos, i;

    if (!data || (data_size < 1) || (bytes_per_line < 1))
        return NULL;

    str_hexa = NULL;
    str_ascii = NULL;
    str_line = NULL;
    buf = NULL;

    length_hexa = bytes_per_line * 3;
    str_hexa = malloc (length_hexa + 1);
    if (!str_hexa)
        goto end;

    length_ascii = bytes_per_line * 2;
    str_ascii = malloc (length_ascii + 1);
    if (!str_ascii)
        goto end;

    length_prefix = (prefix) ? strlen (prefix) : 0;
    length_suffix = (suffix) ? strlen (suffix) : 0;

    length_line = length_prefix + (bytes_per_line * 3) + 2 + length_ascii +
        length_suffix;
    str_line = malloc (length_line + 1);
    if (!str_line)
        goto end;

    buf = malloc ((((data_size / bytes_per_line) + 1) * (length_line + 1)) + 1);
    if (!buf)
        goto end;
    buf[0] = '\0';

    snprintf (str_format_line, sizeof (str_format_line),
              "%%s%%-%ds  %%-%ds%%s",
              length_hexa,
              length_ascii);

    hexa_pos = 0;
    ascii_pos = 0;
    for (i = 0; i < data_size; i++)
    {
        snprintf (str_hexa + hexa_pos, 4,
                  "%02X ", (unsigned char)(data[i]));
        hexa_pos += 3;
        snprintf (str_ascii + ascii_pos, 3, "%c ",
                  ((((unsigned char)data[i]) < 32)
                   || (((unsigned char)data[i]) > 127)) ?
                  '.' : (unsigned char)(data[i]));
        ascii_pos += 2;
        if (ascii_pos == bytes_per_line * 2)
        {
            if (buf[0])
                strcat (buf, "\n");
            str_ascii[ascii_pos - 1] = '\0';
            snprintf (str_line, length_line + 1,
                      str_format_line,
                      (prefix) ? prefix : "",
                      str_hexa,
                      str_ascii,
                      (suffix) ? suffix : "");
            strcat (buf, str_line);
            hexa_pos = 0;
            ascii_pos = 0;
        }
    }
    if (ascii_pos > 0)
    {
        if (buf[0])
            strcat (buf, "\n");
        str_ascii[ascii_pos - 1] = '\0';
        str_ascii[ascii_pos] = '\0';
        snprintf (str_line, length_line + 1,
                  str_format_line,
                  (prefix) ? prefix : "",
                  str_hexa,
                  str_ascii,
                  (suffix) ? suffix : "");
        strcat (buf, str_line);
    }

end:
    free (str_hexa);
    free (str_ascii);
    free (str_line);
    return buf;
}

/*
 * Check if a string is a command.
 *
 * Return:
 *   1: first char of string is a command char
 *   0: string is not a command
 */

int
string_is_command_char (const char *string)
{
    const char *ptr_command_chars;

    if (!string)
        return 0;

    if (string[0] == '/')
        return 1;

    ptr_command_chars = CONFIG_STRING(config_look_command_chars);
    if (!ptr_command_chars || !ptr_command_chars[0])
        return 0;

    while (ptr_command_chars && ptr_command_chars[0])
    {
        if (string_charcmp (ptr_command_chars, string) == 0)
            return 1;
        ptr_command_chars = utf8_next_char (ptr_command_chars);
    }

    return 0;
}

/*
 * Get buffer number in a command, which is one or more command chars,
 * each one followed by digits, for example: "/42" or "/12/34" (the string
 * must not contain anything else, in particular no arguments).
 *
 * When multiple numbers are found, the last one is returned, for example
 * with "/12/34", the pointer to "34" is returned.
 *
 * Return pointer to the last number in string, NULL if the string is not
 * a buffer number command.
 */

const char *
string_get_command_buffer_number (const char *string)
{
    const char *ptr_name, *ptr_number;

    if (!string || !string[0])
        return NULL;

    ptr_name = string;
    ptr_number = NULL;

    while (ptr_name[0])
    {
        if (!string_is_command_char (ptr_name))
            return NULL;
        ptr_name = utf8_next_char (ptr_name);
        if ((ptr_name[0] < '0') || (ptr_name[0] > '9'))
            return NULL;
        ptr_number = ptr_name;
        while ((ptr_name[0] >= '0') && (ptr_name[0] <= '9'))
        {
            ptr_name++;
        }
    }

    return ptr_number;
}

/*
 * Get pointer to input text for buffer.
 *
 * Return pointer inside "string" argument or NULL if it's a command (by
 * default a command starts with a single '/').
 *
 * If option weechat.look.command_buffer_number is enabled, a buffer number
 * command like "/42" or "/12/34" is a command (NULL is returned).
 */

const char *
string_input_for_buffer (const char *string)
{
    const char *pos_slash, *pos_space, *pos_newline, *next_char;

    if (!string)
        return NULL;

    /* Buffer number, for example "/42" or "/12/34" (jump to buffer). */
    if (CONFIG_BOOLEAN(config_look_command_buffer_number)
        && string_get_command_buffer_number (string))
    {
        return NULL;
    }

    /* "/ " Is not a command. */
    if (strncmp (string, "/ ", 2) == 0)
        return string;

    /* Special case for C comments pasted in input line */
    if (strncmp (string, "/*", 2) == 0)
        return string;

    /*
     * Special case if string starts with '/': to allow to paste a path line
     * "/path/to/file.txt", we check if next '/' is after a space/newline
     * or not.
     */
    if (string[0] == '/')
    {
        pos_slash = strchr (string + 1, '/');
        pos_space = strchr (string + 1, ' ');
        pos_newline = strchr (string + 1, '\n');

        /*
         * If there are no other '/' or if '/' is after first space/newline,
         * then it is a command, and return NULL.
         */
        if (!pos_slash
            || (pos_space && (pos_slash > pos_space))
            || (pos_newline && (pos_slash > pos_newline)))
            return NULL;

        return (string[1] == '/') ? string + 1 : string;
    }

    /* If string does not start with a command char, then it's not command. */
    if (!string_is_command_char (string))
        return string;

    next_char = utf8_next_char (string);
    if (!next_char)
        return NULL;

    /* Next char is a space, then it's not a command. */
    if (next_char[0] == ' ')
        return string;

    /* Check if first char is doubled: if yes, then it's not a command. */
    if (string_charcmp (string, next_char) == 0)
        return next_char;

    /* String is a command. */
    return NULL;
}

/*
 * Return the number of bytes in common between two strings (this function
 * works with bytes and not UTF-8 chars).
 */

int
string_get_common_bytes_count (const char *string1, const char *string2)
{
    const char *ptr_str1;
    int found;

    if (!string1 || !string2)
        return 0;

    found = 0;
    ptr_str1 = string1;
    while (ptr_str1[0])
    {
        if (strchr (string2, ptr_str1[0]))
            found++;
        ptr_str1++;
    }
    return found;
}

/*
 * Return the distance between two strings using the Levenshtein algorithm.
 * See: https://en.wikipedia.org/wiki/Levenshtein_distance
 */

int
string_levenshtein (const char *string1, const char *string2,
                    int case_sensitive)
{
    int x, y, length1, length2, last_diag, old_diag;
    wint_t char1, char2;
    const char *ptr_str1, *ptr_str2;

    length1 = (string1) ? utf8_strlen (string1) : 0;
    length2 = (string2) ? utf8_strlen (string2) : 0;

    if (length1 == 0)
        return length2;
    if (length2 == 0)
        return length1;

    int column[length1 + 1];

    for (y = 1; y <= length1; y++)
    {
        column[y] = y;
    }

    ptr_str2 = string2;

    for (x = 1; x <= length2; x++)
    {
        char2 = (case_sensitive) ?
            (wint_t)utf8_char_int (ptr_str2) :
            towlower (utf8_char_int (ptr_str2));
        column[0] = x;
        ptr_str1 = string1;
        for (y = 1, last_diag = x - 1; y <= length1; y++)
        {
            char1 = (case_sensitive) ?
                (wint_t)utf8_char_int (ptr_str1) :
                towlower (utf8_char_int (ptr_str1));
            old_diag = column[y];
            column[y] = MIN3(
                column[y] + 1,
                column[y - 1] + 1,
                last_diag + ((char1 == char2) ? 0 : 1));
            last_diag = old_diag;
            ptr_str1 = utf8_next_char (ptr_str1);
            if (!ptr_str1)
                break;
        }
        ptr_str2 = utf8_next_char (ptr_str2);
        if (!ptr_str2)
            break;
    }

    return column[length1];
}

/*
 * Replace ${vars} using a callback that return replacement value (this value
 * must be newly allocated because it will be freed in this function).
 *
 * Nested variables are supported, for example: "${var1:${var2}}".
 *
 * If allow_escape == 1, the prefix/suffix can be escaped with a backslash
 * (which is then omitted in the result).
 * If allow_escape == 0, the backslash is kept as-is and cannot be
 * used to escape the prefix/suffix.
 *
 * Argument "list_prefix_no_replace" is a list to prevent replacements in
 * string if beginning with one of the prefixes. For example if the list is
 * { "if:", NULL } and string is: "${if:cond?true:false}${test${abc}}"
 * then the "if:cond?true:false" is NOT replaced (via a recursive call) but
 * "test${abc}" will be replaced.
 *
 * Argument "errors" (if not NULL) is set with number of keys not found by
 * callback.
 *
 * Note: result must be freed after use.
 */

char *
string_replace_with_callback (const char *string,
                              const char *prefix,
                              const char *suffix,
                              int allow_escape,
                              const char **list_prefix_no_replace,
                              char *(*callback)(void *data,
                                                const char *prefix,
                                                const char *text,
                                                const char *suffix),
                              void *callback_data,
                              int *errors)
{
    int length_prefix, length_suffix, index_string;
    int sub_count, sub_level, sub_errors, replace, i;
    char **result, *key, *key2, *value, str[128];
    const char *pos_end_name, *ptr_start;

    if (errors)
        *errors = 0;

    if (!string || !prefix || !prefix[0] || !suffix || !suffix[0] || !callback)
        return NULL;

    length_prefix = strlen (prefix);
    length_suffix = strlen (suffix);

    result = string_dyn_alloc (strlen (string) + 1);
    if (!result)
        return NULL;

    index_string = 0;
    while (string[index_string])
    {
        if ((string[index_string] == '\\')
            && (string[index_string + 1] == prefix[0]))
        {
            if (allow_escape)
            {
                index_string++;
                str[0] = string[index_string++];
                str[1] = '\0';
                string_dyn_concat (result, str, -1);
            }
            else
            {
                str[0] = string[index_string++];
                str[1] = string[index_string++];
                str[2] = '\0';
                string_dyn_concat (result, str, -1);
            }
        }
        else if (strncmp (string + index_string, prefix, length_prefix) == 0)
        {
            sub_count = 0;
            sub_level = 0;
            pos_end_name = string + index_string + length_prefix;
            while (pos_end_name[0])
            {
                if (strncmp (pos_end_name, suffix, length_suffix) == 0)
                {
                    if (sub_level == 0)
                        break;
                    sub_level--;
                }
                if (allow_escape
                    && (pos_end_name[0] == '\\')
                    && (pos_end_name[1] == prefix[0]))
                {
                    pos_end_name++;
                }
                else if (strncmp (pos_end_name, prefix, length_prefix) == 0)
                {
                    sub_count++;
                    sub_level++;
                }
                pos_end_name++;
            }
            key = string_strndup (string + index_string + length_prefix,
                                  pos_end_name - (string + index_string + length_prefix));
            if (key)
            {
                if (sub_count > 0)
                {
                    replace = 1;
                    if (list_prefix_no_replace)
                    {
                        for (i = 0; list_prefix_no_replace[i]; i++)
                        {
                            if (strncmp (
                                    key, list_prefix_no_replace[i],
                                    strlen (list_prefix_no_replace[i])) == 0)
                            {
                                replace = 0;
                                break;
                            }
                        }
                    }
                    if (replace)
                    {
                        sub_errors = 0;
                        key2 = string_replace_with_callback (
                            key,
                            prefix,
                            suffix,
                            1,
                            list_prefix_no_replace,
                            callback,
                            callback_data,
                            &sub_errors);
                        if (errors)
                            (*errors) += sub_errors;
                        free (key);
                        key = key2;
                    }
                }
                value = (*callback) (callback_data,
                                     prefix,
                                     (key) ? key : "",
                                     (pos_end_name[0]) ? suffix : "");
                if (value)
                {
                    if (value[0])
                        string_dyn_concat (result, value, -1);
                    if (pos_end_name[0])
                        index_string = pos_end_name - string + length_suffix;
                    else
                        index_string = pos_end_name - string;
                    free (value);
                }
                else
                {
                    str[0] = string[index_string++];
                    str[1] = '\0';
                    string_dyn_concat (result, str, -1);
                    if (errors)
                        (*errors)++;
                }
                free (key);
            }
            else
            {
                str[0] = string[index_string++];
                str[1] = '\0';
                string_dyn_concat (result, str, -1);
            }
        }
        else
        {
            /*
             * Copy all chars until a possible escape or prefix at once (this
             * is much faster than copying chars one by one).
             */
            ptr_start = string + index_string;
            index_string++;
            while (string[index_string]
                   && (string[index_string] != '\\')
                   && (string[index_string] != prefix[0]))
            {
                index_string++;
            }
            string_dyn_concat (result, ptr_start,
                               string + index_string - ptr_start);
        }
    }

    return string_dyn_free (result, 0);
}

/*
 * Extract priority and name from a string.
 *
 * String can be:
 *   - a simple name like "test":
 *       => priority = default_priority, name = "test"
 *   - a priority + "|" + name, like "500|test":
 *       => priority = 500, name = "test"
 */

void
string_get_priority_and_name (const char *string,
                              int *priority, const char **name,
                              int default_priority)
{
    const char *pos;
    char *str_priority;
    int number;

    if (priority)
        *priority = default_priority;
    if (name)
        *name = string;

    if (!string)
        return;

    pos = strchr (string, '|');
    if (pos)
    {
        str_priority = string_strndup (string, pos - string);
        if (str_priority)
        {
            if (util_parse_int (str_priority, 10, &number))
            {
                if (priority)
                    *priority = number;
            }
            free (str_priority);
        }
        if (name)
            *name = pos + 1;
    }
}

/*
 * Hash a shared string.
 * The string starts after the reference count, which is skipped.
 *
 * Return the hash of the shared string.
 */

unsigned long long
string_shared_hash_key (struct t_hashtable *hashtable,
                        const void *key)
{
    /* Make C compiler happy. */
    (void) hashtable;

    return hashtable_hash_key_string (((const char *)key) + sizeof (string_shared_count_t));
}

/*
 * Compare two shared strings.
 * Each string starts after the reference count, which is skipped.
 *
 * Return:
 *   < 0: key1 < key2
 *     0: key1 == key2
 *   > 0: key1 > key2
 */

int
string_shared_keycmp (struct t_hashtable *hashtable,
                      const void *key1, const void *key2)
{
    /* Make C compiler happy. */
    (void) hashtable;

    return strcmp (((const char *)key1) + sizeof (string_shared_count_t),
                   ((const char *)key2) + sizeof (string_shared_count_t));
}

/*
 * Free a shared string.
 */

void
string_shared_free_key (struct t_hashtable *hashtable, void *key)
{
    /* Make C compiler happy. */
    (void) hashtable;

    free (key);
}

/*
 * Get a pointer to a shared string.
 *
 * A shared string is an entry in the hashtable "string_hashtable_shared", with:
 * - key: reference count (unsigned integer on 32 bits) + string
 * - value: NULL pointer (not used)
 *
 * The initial reference count is set to 1 and is incremented each time this
 * function is called for a same string (string content, not the pointer).
 *
 * Return the pointer to the shared string (start of string in key, after the
 * reference count), NULL if error.
 * The string returned has exactly same content as string received in argument,
 * but the pointer to the string is different.
 *
 * IMPORTANT: the returned string must NEVER be changed in any way, because it
 * is used itself as the key of the hashtable.
 */

const char *
string_shared_get (const char *string)
{
    struct t_hashtable_item *ptr_item;
    char *key;
    int length;

    if (!string)
        return NULL;

    if (!string_hashtable_shared)
    {
        /*
         * Use large htable inside hashtable to prevent too many collisions,
         * which would slow down search of a string in the hashtable
         * this is only an initial size: hashtable_new()/hashtable_set()
         * grow the internal array automatically as items are added, so a
         * modest starting size is enough even for buffers with a large
         * number of unique shared strings (eg: many distinct tag
         * combinations restored from an upgrade file).
         */
        string_hashtable_shared = hashtable_new (1024,
                                                 WEECHAT_HASHTABLE_POINTER,
                                                 WEECHAT_HASHTABLE_POINTER,
                                                 &string_shared_hash_key,
                                                 &string_shared_keycmp);
        if (!string_hashtable_shared)
            return NULL;

        string_hashtable_shared->callback_free_key = &string_shared_free_key;
    }

    length = sizeof (string_shared_count_t) + strlen (string) + 1;
    key = malloc (length);
    if (!key)
        return NULL;
    *((string_shared_count_t *)key) = 1;
    strcpy (key + sizeof (string_shared_count_t), string);

    ptr_item = hashtable_get_item (string_hashtable_shared, key, NULL);
    if (ptr_item)
    {
        /*
         * The string already exists in the hashtable, then just increase the
         * reference count on the string.
         */
        (*((string_shared_count_t *)(ptr_item->key)))++;
        free (key);
    }
    else
    {
        /* Add the shared string in the hashtable. */
        ptr_item = hashtable_set (string_hashtable_shared, key, NULL);
        if (!ptr_item)
            free (key);
    }

    return (ptr_item) ?
        ((const char *)ptr_item->key) + sizeof (string_shared_count_t) : NULL;
}

/*
 * Free a shared string.
 *
 * The reference count of the string is decremented. If it becomes 0, then the
 * shared string is removed from the hashtable (and then the string is really
 * destroyed).
 */

void
string_shared_free (const char *string)
{
    string_shared_count_t *ptr_count;

    if (!string)
        return;

    ptr_count = (string_shared_count_t *)(string - sizeof (string_shared_count_t));

    (*ptr_count)--;

    if (*ptr_count == 0)
        hashtable_remove (string_hashtable_shared, ptr_count);
}

/*
 * Allocate a dynamic string (with a variable length).
 *
 * The parameter size_alloc is the initial allocated size, which must be
 * greater than zero.
 *
 * Return the pointer to the allocated string, which is initialized as empty
 * string.
 *
 * The string returned can be used with following restrictions:
 *   - changes are allowed in the string, between the first char and the final
 *     '\0', which must remain at its current location,
 *   - no other '\0' may be added in the string,
 *   - content can be added in the string with function string_dyn_concat(),
 *   - string can be freed with function string_dyn_free() (do NEVER call
 *     directly free() on the string).
 *
 * Note: result must be freed after use with function string_dyn_free().
 */

char **
string_dyn_alloc (int size_alloc)
{
    struct t_string_dyn *string_dyn;

    if (size_alloc <= 0)
        return NULL;

    string_dyn = malloc (sizeof (*string_dyn));
    if (!string_dyn)
        return NULL;

    string_dyn->string = malloc (size_alloc);
    if (!string_dyn->string)
    {
        free (string_dyn);
        return NULL;
    }

    string_dyn->string[0] = '\0';
    string_dyn->size_alloc = size_alloc;
    string_dyn->size = 1;

    return &(string_dyn->string);
}

/*
 * Compute the size to allocate when a dynamic string must be extended:
 * current allocated size + 50%, without exceeding STRING_DYN_SIZE_MAX.
 *
 * Return the new allocated size (at least 2).
 */

string_dyn_size_t
string_dyn_grow_size (string_dyn_size_t size_alloc)
{
    if (size_alloc < 2)
        return 2;

    if (size_alloc / 2 > STRING_DYN_SIZE_MAX - size_alloc)
        return STRING_DYN_SIZE_MAX;

    return size_alloc + (size_alloc / 2);
}

/*
 * Copy "new_string" into a dynamic string and replaces its current content
 * (adjusts its size accordingly).
 *
 * The string pointer (*string) is updated with the new allocated string
 * if the string had to be extended, or the same pointer if there was enough
 * size to copy the new string.
 *
 * Return:
 *   1: OK
 *   0: error (for example if the size would exceed STRING_DYN_SIZE_MAX)
 */

int
string_dyn_copy (char **string, const char *new_string)
{
    struct t_string_dyn *ptr_string_dyn;
    char *string_realloc;
    size_t length;
    string_dyn_size_t length_new, new_size_alloc;

    if (!string || !*string)
        return 0;

    ptr_string_dyn = (struct t_string_dyn *)string;

    length = (new_string) ? strlen (new_string) : 0;

    /* The size of string (with the final '\0') must fit in the size type. */
    if (length >= STRING_DYN_SIZE_MAX)
        return 0;
    length_new = length;

    if (length_new + 1 > ptr_string_dyn->size_alloc)
    {
        /* Compute new size_alloc for the string + add. */
        new_size_alloc = string_dyn_grow_size (ptr_string_dyn->size_alloc);
        if (new_size_alloc < length_new + 1)
            new_size_alloc = length_new + 1;
        string_realloc = realloc (ptr_string_dyn->string, new_size_alloc);
        if (!string_realloc)
            return 0;
        ptr_string_dyn->string = string_realloc;
        ptr_string_dyn->size_alloc = new_size_alloc;
    }

    /* Copy "new_string" in "string". */
    if (new_string)
        memmove (ptr_string_dyn->string, new_string, length_new + 1);
    else
        ptr_string_dyn->string[0] = '\0';
    ptr_string_dyn->size = length_new + 1;

    return 1;
}

/*
 * Concatenate a string to a dynamic string and adjusts its size accordingly.
 *
 * The parameter "bytes" is the max number of bytes to concatenate
 * (a terminating null byte '\0' is automatically added); value -1 means
 * automatic: whole string "add" is concatenated.
 * If "bytes" is >= 0, the string "add" does not need to be null-terminated:
 * at most "bytes" bytes are read.
 *
 * The string pointer (*string) is updated with the new allocated string
 * if the string had to be extended, or the same pointer if there was enough
 * size to concatenate the new string.
 *
 * In case of error, the dynamic string is left unchanged.
 *
 * Return:
 *   1: OK
 *   0: error (for example if the size would exceed STRING_DYN_SIZE_MAX)
 */

int
string_dyn_concat (char **string, const char *add, int bytes)
{
    struct t_string_dyn *ptr_string_dyn;
    char *string_realloc;
    size_t length;
    string_dyn_size_t length_add, new_size_alloc, new_size;

    if (!string || !*string)
        return 0;

    if (!add || !add[0] || (bytes == 0))
        return 1;

    ptr_string_dyn = (struct t_string_dyn *)string;

    length = (bytes >= 0) ? strnlen (add, bytes) : strlen (add);

    /* The new size of string must fit in the size type. */
    if (length > STRING_DYN_SIZE_MAX - ptr_string_dyn->size)
        return 0;
    length_add = length;

    new_size = ptr_string_dyn->size + length_add;

    if (new_size > ptr_string_dyn->size_alloc)
    {
        /* Compute new size_alloc for the string + add. */
        new_size_alloc = string_dyn_grow_size (ptr_string_dyn->size_alloc);
        if (new_size_alloc < new_size)
            new_size_alloc = new_size;
        string_realloc = realloc (ptr_string_dyn->string, new_size_alloc);
        if (!string_realloc)
            return 0;
        ptr_string_dyn->string = string_realloc;
        ptr_string_dyn->size_alloc = new_size_alloc;
    }

    /* Concatenate "add" after "string". */
    memmove (ptr_string_dyn->string + ptr_string_dyn->size - 1,
             add,
             length_add);
    ptr_string_dyn->size = new_size;
    ptr_string_dyn->string[new_size - 1] = '\0';

    return 1;
}

/*
 * Free a dynamic string.
 *
 * The argument "string" is a pointer on a string returned by function
 * string_dyn_alloc or a string pointer modified by string_dyn_concat.
 *
 * If free_string == 1, the string itself is freed in the structure.
 *
 * If free_string == 0, the pointer (*string) remains valid after this call,
 * and the caller must manually free the string with a call to free().
 * Be careful, the pointer in *string may change after this call because
 * the string can be reallocated to its exact size.
 *
 * Return the pointer to the string if "free_string" is 0 (string
 * pointer is still valid), or NULL if "free_string" is 1 (string
 * has been freed).
 */

char *
string_dyn_free (char **string, int free_string)
{
    struct t_string_dyn *ptr_string_dyn;
    char *ptr_string, *string_realloc;

    if (!string || !*string)
        return NULL;

    ptr_string_dyn = (struct t_string_dyn *)string;

    if (free_string)
    {
        free (ptr_string_dyn->string);
        ptr_string = NULL;
    }
    else
    {
        /* If needed, realloc the string to its exact size. */
        if (ptr_string_dyn->size_alloc > ptr_string_dyn->size)
        {
            string_realloc = realloc (ptr_string_dyn->string,
                                      ptr_string_dyn->size);
            if (string_realloc)
                ptr_string_dyn->string = string_realloc;
        }
        ptr_string = ptr_string_dyn->string;
    }

    free (ptr_string_dyn);

    return ptr_string;
}

/*
 * Concatenate strings, using a separator (which can be NULL or empty string
 * to not use any separator).
 *
 * Last argument must be NULL to terminate the variable list of arguments.
 */

const char *
string_concat (const char *separator, ...)
{
    va_list args;
    const char *str;
    int index;

    string_concat_index = (string_concat_index + 1) % 8;

    if (string_concat_buffer[string_concat_index])
    {
        string_dyn_copy (string_concat_buffer[string_concat_index], NULL);
    }
    else
    {
        string_concat_buffer[string_concat_index] = string_dyn_alloc (128);
        if (!string_concat_buffer[string_concat_index])
            return NULL;
    }

    index = 0;
    va_start (args, separator);
    while (1)
    {
        str = va_arg (args, const char *);
        if (!str)
            break;
        if ((index > 0) && separator && separator[0])
        {
            string_dyn_concat (string_concat_buffer[string_concat_index],
                               separator, -1);
        }
        string_dyn_concat (string_concat_buffer[string_concat_index], str, -1);
        index++;
    }
    va_end (args);

    return (const char *)(*string_concat_buffer[string_concat_index]);
}

/*
 * Initialize string.
 */

void
string_init (void)
{
    int i;

    for (i = 0; i < STRING_NUM_CONCAT_BUFFERS; i++)
    {
        string_concat_buffer[i] = NULL;
    }
}

/*
 * Free all allocated data.
 */

void
string_end (void)
{
    int i;

    if (string_hashtable_shared)
    {
        hashtable_free (string_hashtable_shared);
        string_hashtable_shared = NULL;
    }
    for (i = 0; i < STRING_NUM_CONCAT_BUFFERS; i++)
    {
        if (string_concat_buffer[i])
        {
            string_dyn_free (string_concat_buffer[i], 1);
            string_concat_buffer[i] = NULL;
        }
    }
}
