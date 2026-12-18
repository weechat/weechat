/*
 * SPDX-FileCopyrightText: 2014-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test evaluation functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include <regex.h>
#include <time.h>
#include "src/core/core-eval.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-secure.h"
#include "src/core/core-string.h"
#include "src/core/core-version.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-color.h"
#include "src/plugins/plugin.h"

extern const char *eval_strstr_level (const char *string, const char *search,
                                      struct t_eval_context *eval_context,
                                      const char *extra_prefix,
                                      const char *extra_suffix,
                                      int escape);
extern const char *eval_search_operator (const char *expr,
                                         struct t_eval_context *eval_context,
                                         int *logic, int *comp);
}

#define WEE_CHECK_EVAL(__result, __expr)                                \
    value = eval_expression (__expr, pointers, extra_vars, options);    \
    STRCMP_EQUAL(__result, value);                                      \
    free (value);

TEST_GROUP(CoreEval)
{
};

/*
 * Test functions:
 *   eval_is_true
 */

TEST(CoreEval, IsTrue)
{
    /* False */
    LONGS_EQUAL(0, eval_is_true (NULL));
    LONGS_EQUAL(0, eval_is_true (""));
    LONGS_EQUAL(0, eval_is_true ("0"));

    /* True */
    LONGS_EQUAL(1, eval_is_true ("00"));
    LONGS_EQUAL(1, eval_is_true ("1"));
    LONGS_EQUAL(1, eval_is_true ("A"));
    LONGS_EQUAL(1, eval_is_true ("abcdef"));
}

/*
 * Test functions:
 *   eval_strstr_level
 */

TEST(CoreEval, StrstrLevel)
{
    struct t_eval_context eval_context;
    const char *str;

    memset (&eval_context, 0, sizeof (eval_context));
    eval_context.prefix = "${";
    eval_context.length_prefix = 2;
    eval_context.suffix = "}";
    eval_context.length_suffix = 1;

    POINTERS_EQUAL(NULL, eval_strstr_level (NULL, "||", &eval_context,
                                            NULL, NULL, 0));
    POINTERS_EQUAL(NULL, eval_strstr_level ("abc", NULL, &eval_context,
                                            NULL, NULL, 0));
    POINTERS_EQUAL(NULL, eval_strstr_level ("", "||", &eval_context,
                                            NULL, NULL, 0));
    POINTERS_EQUAL(NULL, eval_strstr_level ("abc", "||", &eval_context,
                                            NULL, NULL, 0));

    /* String found at level 0. */
    str = "a || b";
    POINTERS_EQUAL(str + 2, eval_strstr_level (str, "||", &eval_context,
                                               NULL, NULL, 0));
    str = "} == x";
    POINTERS_EQUAL(str + 2, eval_strstr_level (str, "==", &eval_context,
                                               NULL, NULL, 0));

    /* String in a sub-expression (prefix/suffix) is skipped. */
    str = "${a || b} || c";
    POINTERS_EQUAL(str + 10, eval_strstr_level (str, "||", &eval_context,
                                                NULL, NULL, 0));
    str = "${x?y}?z";
    POINTERS_EQUAL(str + 6, eval_strstr_level (str, "?", &eval_context,
                                               NULL, NULL, 0));
    str = "${a || b}";
    POINTERS_EQUAL(NULL, eval_strstr_level (str, "||", &eval_context,
                                            NULL, NULL, 0));

    /* String in a sub-expression (extra prefix/suffix) is skipped. */
    str = "(x || y) || z";
    POINTERS_EQUAL(str + 9, eval_strstr_level (str, "||", &eval_context,
                                               "(", ")", 0));
    str = "(a)(b) == c";
    POINTERS_EQUAL(str + 7, eval_strstr_level (str, "==", &eval_context,
                                               "(", ")", 0));
    str = "(${a}) || (b || c)";
    POINTERS_EQUAL(str + 7, eval_strstr_level (str, "||", &eval_context,
                                               "(", ")", 0));

    /* Search string starting with the same char as the prefix. */
    str = "a $x";
    POINTERS_EQUAL(str + 2, eval_strstr_level (str, "$x", &eval_context,
                                               NULL, NULL, 0));
}

/*
 * Test functions:
 *   eval_search_operator
 */

TEST(CoreEval, SearchOperator)
{
    struct t_eval_context eval_context;
    const char *str;
    int logic, comp;

    memset (&eval_context, 0, sizeof (eval_context));
    eval_context.prefix = "${";
    eval_context.length_prefix = 2;
    eval_context.suffix = "}";
    eval_context.length_suffix = 1;

    /* No operator. */
    POINTERS_EQUAL(NULL, eval_search_operator ("", &eval_context,
                                               &logic, &comp));
    LONGS_EQUAL(-1, logic);
    LONGS_EQUAL(-1, comp);
    POINTERS_EQUAL(NULL, eval_search_operator ("abc", &eval_context,
                                               &logic, &comp));
    POINTERS_EQUAL(NULL, eval_search_operator ("(a || b)", &eval_context,
                                               &logic, &comp));
    POINTERS_EQUAL(NULL, eval_search_operator ("${a == b}", &eval_context,
                                               &logic, &comp));

    /* Logical operators: "||" has priority over "&&". */
    str = "a && b || c";
    POINTERS_EQUAL(str + 7, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_LOGICAL_OP_OR, logic);
    LONGS_EQUAL(-1, comp);
    str = "a || b || c";
    POINTERS_EQUAL(str + 2, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_LOGICAL_OP_OR, logic);
    str = "(a || b) && c == d";
    POINTERS_EQUAL(str + 9, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_LOGICAL_OP_AND, logic);
    LONGS_EQUAL(-1, comp);

    /* Logical operator at beginning of expression is ignored. */
    str = "|| a && b";
    POINTERS_EQUAL(str + 5, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_LOGICAL_OP_AND, logic);
    str = "|| a || b";
    POINTERS_EQUAL(NULL, eval_search_operator (str, &eval_context,
                                               &logic, &comp));

    /* Comparisons: logical operators have priority. */
    str = "a == b && c";
    POINTERS_EQUAL(str + 7, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_LOGICAL_OP_AND, logic);

    /* Comparisons: order of priority is the order of array. */
    str = "a == b =~ c";
    POINTERS_EQUAL(str + 7, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(-1, logic);
    LONGS_EQUAL(EVAL_COMPARE_REGEX_MATCHING, comp);
    str = "a ==* b";
    POINTERS_EQUAL(str + 2, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_COMPARE_STRING_MATCHING_CASE_SENSITIVE, comp);
    str = "a <= b";
    POINTERS_EQUAL(str + 2, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_COMPARE_LESS_EQUAL, comp);
    str = "a >= b < c";
    POINTERS_EQUAL(str + 7, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_COMPARE_LESS, comp);
    str = "(a == b) != c";
    POINTERS_EQUAL(str + 9, eval_search_operator (str, &eval_context,
                                                  &logic, &comp));
    LONGS_EQUAL(EVAL_COMPARE_NOT_EQUAL, comp);

    /* Comparison at beginning of expression is allowed. */
    str = "=~ abc";
    POINTERS_EQUAL(str, eval_search_operator (str, &eval_context,
                                              &logic, &comp));
    LONGS_EQUAL(EVAL_COMPARE_REGEX_MATCHING, comp);
}

/*
 * Test functions:
 *   eval_expression (condition)
 */

TEST(CoreEval, EvalCondition)
{
    struct t_hashtable *pointers, *extra_vars, *options;
    const char *ptr_debug_output;
    char *value;

    pointers = NULL;

    extra_vars = hashtable_new (32,
                                WEECHAT_HASHTABLE_STRING,
                                WEECHAT_HASHTABLE_STRING,
                                NULL, NULL);
    CHECK(extra_vars);
    hashtable_set (extra_vars, "test", "value");
    hashtable_set (extra_vars, "var_abc", "abc");
    hashtable_set (extra_vars, "var_cond_true", "a==a");
    hashtable_set (extra_vars, "var_cond_false", "a==b");
    hashtable_set (extra_vars, "var_expr", "${var_abc}");
    hashtable_set (extra_vars, "var_expr_paren", "(${var_abc}) y");

    options = hashtable_new (32,
                             WEECHAT_HASHTABLE_STRING,
                             WEECHAT_HASHTABLE_STRING,
                             NULL, NULL);
    CHECK(options);
    hashtable_set (options, "type", "condition");

    STRCMP_EQUAL(NULL, eval_expression (NULL, NULL, NULL, options));

    /* Conditions evaluated as false */
    WEE_CHECK_EVAL("0", "");
    WEE_CHECK_EVAL("0", "0");
    WEE_CHECK_EVAL("0", "1 == 2");
    WEE_CHECK_EVAL("0", "  1 == 2  ");
    WEE_CHECK_EVAL("0", "==1");
    WEE_CHECK_EVAL("0", "1 >= 2");
    WEE_CHECK_EVAL("0", "2 <= 1");
    WEE_CHECK_EVAL("0", "2 != 2");
    WEE_CHECK_EVAL("0", "18 < 5");
    WEE_CHECK_EVAL("0", "5 > 18");
    WEE_CHECK_EVAL("0", "18 < -5");
    WEE_CHECK_EVAL("0", "-5 > 18");
    WEE_CHECK_EVAL("0", "-18 > 5");
    WEE_CHECK_EVAL("0", "5 < -18");
    WEE_CHECK_EVAL("0", "18.2 < 5");
    WEE_CHECK_EVAL("0", "5 > 18.2");
    WEE_CHECK_EVAL("0", "18.2 < -5");
    WEE_CHECK_EVAL("0", "-5 > 18.2");
    WEE_CHECK_EVAL("0", "-18.2 > 5");
    WEE_CHECK_EVAL("0", "5 < -18.2");
    WEE_CHECK_EVAL("0", "2.3e-2 != 0.023");
    WEE_CHECK_EVAL("0", "0xA3 < 2");
    WEE_CHECK_EVAL("0", "-0xA3 > 2");
    WEE_CHECK_EVAL("0", "1 == 5 > 18");
    WEE_CHECK_EVAL("0", ">1");
    WEE_CHECK_EVAL("0", "abc == def");
    WEE_CHECK_EVAL("0", "()");
    WEE_CHECK_EVAL("0", "(5 > 26)");
    WEE_CHECK_EVAL("0", "((5 > 26))");
    WEE_CHECK_EVAL("0", "(26 < 5)");
    WEE_CHECK_EVAL("0", "abc > def");
    WEE_CHECK_EVAL("0", "1 && 0");
    WEE_CHECK_EVAL("0", "abc && 0");
    WEE_CHECK_EVAL("0", "0 || 0");
    WEE_CHECK_EVAL("0", "0 || 0 || 0");
    WEE_CHECK_EVAL("0", "0 || 1 && 0");
    WEE_CHECK_EVAL("0", "0 || (1 && 0)");
    WEE_CHECK_EVAL("0", "0 || (0 || (1 && 0))");
    WEE_CHECK_EVAL("0", "1 && (0 || 0)");
    WEE_CHECK_EVAL("0", "(0 || 1) && 0");
    WEE_CHECK_EVAL("0", "((0 || 1) && 1) && 0");
    WEE_CHECK_EVAL("0", "(0) ");
    WEE_CHECK_EVAL("0", "abcd =~ (?-i)^ABC");
    WEE_CHECK_EVAL("0", "abcd =~ \\(abcd\\)");
    WEE_CHECK_EVAL("0", "=~abcd");
    WEE_CHECK_EVAL("0", "(abcd) =~ \\(\\(abcd\\)\\)");
    WEE_CHECK_EVAL("0", "abcd !~ ^ABC");
    WEE_CHECK_EVAL("0", "abcd !~ (?-i)^abc");
    WEE_CHECK_EVAL("0", "abcd!~abc");
    WEE_CHECK_EVAL("0", "abcd ==* abce");
    WEE_CHECK_EVAL("0", "abcd ==* ABCD");
    WEE_CHECK_EVAL("0", "abcd ==* a*e");
    WEE_CHECK_EVAL("0", "abcd ==* A*E");
    WEE_CHECK_EVAL("0", "abcd !!* *bc*");
    WEE_CHECK_EVAL("0", "abcd !!* *");
    WEE_CHECK_EVAL("0", "abcd =* abce");
    WEE_CHECK_EVAL("0", "abcd =* a*e");
    WEE_CHECK_EVAL("0", "abcd =* A*E");
    WEE_CHECK_EVAL("0", "abcd !* *bc*");
    WEE_CHECK_EVAL("0", "abcd !* *BC*");
    WEE_CHECK_EVAL("0", "abcd !* *");
    WEE_CHECK_EVAL("0", "abcd ==- abce");
    WEE_CHECK_EVAL("0", "abcd ==- ABCD");
    WEE_CHECK_EVAL("0", "abcd ==- BC");
    WEE_CHECK_EVAL("0", "abcd !!- bc");
    WEE_CHECK_EVAL("0", "abcd =- abce");
    WEE_CHECK_EVAL("0", "abcd !- bc");
    WEE_CHECK_EVAL("0", "abcd !- BC");
    WEE_CHECK_EVAL("0", "${test} == test");
    WEE_CHECK_EVAL("0", "${test2} == value2");
    WEE_CHECK_EVAL("0", "${buffer.number} == 2");
    WEE_CHECK_EVAL("0", "${window.buffer.number} == 2");
    WEE_CHECK_EVAL("0", "${calc:2+3} < 5");
    WEE_CHECK_EVAL("0", "${calc:1.5*3} < 4.5");
    WEE_CHECK_EVAL("0", "${if:${buffer.number}==2?yes:}");
    WEE_CHECK_EVAL("0", "${if:${buffer.number}==2?yes:no} == yes");
    WEE_CHECK_EVAL("0", "yes == ${if:${buffer.number}==2?yes:no}");
    WEE_CHECK_EVAL("0", "${if:\\$==A?yes:}");
    WEE_CHECK_EVAL("0", "${var_does_not_exist}");
    WEE_CHECK_EVAL("0", "${var_abc} == def");

    /* Conditions evaluated as true */
    WEE_CHECK_EVAL("1", "1");
    WEE_CHECK_EVAL("1", "123");
    WEE_CHECK_EVAL("1", "abc");
    WEE_CHECK_EVAL("1", "2 == 2");
    WEE_CHECK_EVAL("1", "  2 == 2  ");
    WEE_CHECK_EVAL("1", "==0");
    WEE_CHECK_EVAL("1", "2 >= 1");
    WEE_CHECK_EVAL("1", "1 <= 2");
    WEE_CHECK_EVAL("1", "1 != 2");
    WEE_CHECK_EVAL("1", "18 > 5");
    WEE_CHECK_EVAL("1", "5 < 18");
    WEE_CHECK_EVAL("1", "18 > -5");
    WEE_CHECK_EVAL("1", "-5 < 18");
    WEE_CHECK_EVAL("1", "-18 < 5");
    WEE_CHECK_EVAL("1", "5 > -18");
    WEE_CHECK_EVAL("1", "18.2 > 5");
    WEE_CHECK_EVAL("1", "5 < 18.2");
    WEE_CHECK_EVAL("1", "18.2 > -5");
    WEE_CHECK_EVAL("1", "-5 < 18.2");
    WEE_CHECK_EVAL("1", "-18.2 < 5");
    WEE_CHECK_EVAL("1", "5 > -18.2");
    WEE_CHECK_EVAL("1", "2.3e-2 == 0.023");
    WEE_CHECK_EVAL("1", "0xA3 > 2");
    WEE_CHECK_EVAL("1", "-0xA3 < 2");
    WEE_CHECK_EVAL("1", "1 == 18 > 5");
    WEE_CHECK_EVAL("1", "abc == abc");
    WEE_CHECK_EVAL("1", "'abc' == 'abc'");
    WEE_CHECK_EVAL("1", "\"abc\" == \"abc\"");
    WEE_CHECK_EVAL("1", "(26 > 5)");
    WEE_CHECK_EVAL("1", "((26 > 5))");
    WEE_CHECK_EVAL("1", "(5 < 26)");
    WEE_CHECK_EVAL("1", "<1");
    WEE_CHECK_EVAL("1", "def > abc");
    WEE_CHECK_EVAL("1", "1 && 1");
    WEE_CHECK_EVAL("1", "abc && 1");
    WEE_CHECK_EVAL("1", "0 || 1");
    WEE_CHECK_EVAL("1", "0 || 0 || 1");
    WEE_CHECK_EVAL("1", "1 || 1 && 0");
    WEE_CHECK_EVAL("1", "0 || (1 && 1)");
    WEE_CHECK_EVAL("1", "0 || (0 || (1 && 1))");
    WEE_CHECK_EVAL("1", "1 && (0 || 1)");
    WEE_CHECK_EVAL("1", "(0 || 1) && 1");
    WEE_CHECK_EVAL("1", "((0 || 1) && 1) && 1");
    WEE_CHECK_EVAL("1", "(1)1");
    WEE_CHECK_EVAL("1", "abcd =~ ^ABC");
    WEE_CHECK_EVAL("1", "abcd =~ (?-i)^abc");
    WEE_CHECK_EVAL("1", "abcd=~abc");
    WEE_CHECK_EVAL("1", "=~");
    WEE_CHECK_EVAL("1", "abc=~");
    WEE_CHECK_EVAL("1", "(abcd) =~ (abcd)");
    WEE_CHECK_EVAL("1", "(abcd) =~ \\(abcd\\)");
    WEE_CHECK_EVAL("1", "((abcd)) =~ \\(\\(abcd\\)\\)");
    WEE_CHECK_EVAL("1", "abcd !~ (?-i)^ABC");
    WEE_CHECK_EVAL("1", "abcd !~ \\(abcd\\)");
    WEE_CHECK_EVAL("1", "!~abcd");
    WEE_CHECK_EVAL("1", "abcd !!* abce");
    WEE_CHECK_EVAL("1", "abcd !!* ABCD");
    WEE_CHECK_EVAL("1", "abcd !!* a*e");
    WEE_CHECK_EVAL("1", "abcd !!* A*E");
    WEE_CHECK_EVAL("1", "abcd !!* *BC*");
    WEE_CHECK_EVAL("1", "abcd ==* *bc*");
    WEE_CHECK_EVAL("1", "abcd ==* *");
    WEE_CHECK_EVAL("1", "abcd !* abce");
    WEE_CHECK_EVAL("1", "abcd !* a*e");
    WEE_CHECK_EVAL("1", "abcd !* A*E");
    WEE_CHECK_EVAL("1", "abcd =* *bc*");
    WEE_CHECK_EVAL("1", "abcd =* *BC*");
    WEE_CHECK_EVAL("1", "abcd =* *");
    WEE_CHECK_EVAL("1", "abcd !!- abce");
    WEE_CHECK_EVAL("1", "abcd !!- ABCD");
    WEE_CHECK_EVAL("1", "abcd !!- BC");
    WEE_CHECK_EVAL("1", "abcd ==- bc");
    WEE_CHECK_EVAL("1", "abcd !- abce");
    WEE_CHECK_EVAL("1", "abcd =- bc");
    WEE_CHECK_EVAL("1", "abcd =- BC");
    WEE_CHECK_EVAL("1", "${test} == value");
    WEE_CHECK_EVAL("1", "${test2} ==");
    WEE_CHECK_EVAL("1", "${buffer.number} == 1");
    WEE_CHECK_EVAL("1", "${window.buffer.number} == 1");
    WEE_CHECK_EVAL("1", "${calc:2+3} >= 5");
    WEE_CHECK_EVAL("1", "${calc:1.5*3} >= 4.5");
    WEE_CHECK_EVAL("1", "${if:${buffer.number}==1?yes:}");
    WEE_CHECK_EVAL("1", "${if:${buffer.number}==1?yes:no} == yes");
    WEE_CHECK_EVAL("1", "yes == ${if:${buffer.number}==1?yes:no}");
    WEE_CHECK_EVAL("1", "${if:\\$==\\$?yes:}");
    WEE_CHECK_EVAL("1", "${var_abc}");
    WEE_CHECK_EVAL("1", "${var_abc} == abc");
    WEE_CHECK_EVAL("1", "${var_cond_true}");
    WEE_CHECK_EVAL("0", "${var_cond_true} == zzz");
    WEE_CHECK_EVAL("1", "${var_cond_true} != zzz");
    WEE_CHECK_EVAL("1", "${var_cond_false}");
    WEE_CHECK_EVAL("0", "${var_cond_false} == zzz");
    WEE_CHECK_EVAL("1", "${var_cond_false} != zzz");
    WEE_CHECK_EVAL("1", "((a))b == a b");
    WEE_CHECK_EVAL("1", "(a)(b) == a (b)");
    WEE_CHECK_EVAL("1", "(${var_abc})${var_abc} == abc abc");
    WEE_CHECK_EVAL("1", "(${var_expr})x == \\${var_abc} x");
    WEE_CHECK_EVAL("0", "(${var_expr})x == abc x");
    WEE_CHECK_EVAL("1", "(${var_expr_paren})x == ${raw:(${var_abc}) y x}");
    WEE_CHECK_EVAL("1", "(${var_expr_paren})x =- var_abc");

    /* Evaluation of extra_vars */
    hashtable_set (options, "extra", "eval");
    hashtable_set (extra_vars, "test", "${buffer.number}");
    WEE_CHECK_EVAL("1", "${test} == 1");

    /* Test with another prefix/suffix. */
    hashtable_set (options, "prefix", "%(");
    WEE_CHECK_EVAL("0", "${buffer.number} == 1");
    WEE_CHECK_EVAL("1", "%(buffer.number} == 1");
    hashtable_set (options, "suffix", ")%");
    WEE_CHECK_EVAL("0", "${buffer.number} == 1");
    WEE_CHECK_EVAL("1", "%(buffer.number)% == 1");
    hashtable_remove (options, "prefix");
    hashtable_remove (options, "suffix");

    /* Test with debug level 1. */
    hashtable_set (options, "debug", "1");
    WEE_CHECK_EVAL("1", "abc < def");
    ptr_debug_output = (const char *)hashtable_get (options, "debug_output");
    STRCMP_EQUAL("1:eval_expression(\"abc < def\")\n"
                 "  2:eval_expression_condition(\"abc < def\")\n"
                 "    3:eval_expression_condition(\"abc\")\n"
                 "      4:eval_replace_vars(\"abc\")\n"
                 "      4:== \"abc\"\n"
                 "    3:== \"abc\"\n"
                 "    5:eval_expression_condition(\"def\")\n"
                 "      6:eval_replace_vars(\"def\")\n"
                 "      6:== \"def\"\n"
                 "    5:== \"def\"\n"
                 "    7:eval_compare(\"abc\", \"<\", \"def\")\n"
                 "    7:== \"1\"\n"
                 "  2:== \"1\"\n"
                 "1:== \"1\"",
                 ptr_debug_output);
    hashtable_remove (options, "debug");
    hashtable_remove (options, "debug_output");

    /* Test with debug level 2. */
    hashtable_set (options, "debug", "2");
    WEE_CHECK_EVAL("1", "abc < def");
    ptr_debug_output = (const char *)hashtable_get (options, "debug_output");
    STRCMP_EQUAL(
        "1:eval_expression(\"abc < def\")\n"
        "  2:eval_expression_condition(\"abc < def\")\n"
        "    3:eval_search_operator(\"abc < def\")\n"
        "    3:== \"< def\"\n"
        "    4:eval_expression_condition(\"abc\")\n"
        "      5:eval_search_operator(\"abc\")\n"
        "      5:== null\n"
        "      6:eval_replace_vars(\"abc\")\n"
        "      6:== \"abc\"\n"
        "    4:== \"abc\"\n"
        "    7:eval_expression_condition(\"def\")\n"
        "      8:eval_search_operator(\"def\")\n"
        "      8:== null\n"
        "      9:eval_replace_vars(\"def\")\n"
        "      9:== \"def\"\n"
        "    7:== \"def\"\n"
        "    10:eval_compare(\"abc\", \"<\", \"def\")\n"
        "    10:== \"1\"\n"
        "  2:== \"1\"\n"
        "1:== \"1\"",
        ptr_debug_output);
    hashtable_remove (options, "debug");
    hashtable_remove (options, "debug_output");

    hashtable_free (extra_vars);
    hashtable_free (options);
}

/*
 * Test functions:
 *   eval_expression (expression)
 */

TEST(CoreEval, EvalExpression)
{
    struct t_hashtable *pointers, *extra_vars, *options;
    struct t_config_option *ptr_option;
    struct t_gui_buffer *test_buffer;
    char *value, str_value[256], str_expr[256], *error, *big_expr, *pos;
    const char *ptr_debug_output;
    int big_size;
    long number;
    time_t time_now;

    pointers = hashtable_new (32,
                              WEECHAT_HASHTABLE_STRING,
                              WEECHAT_HASHTABLE_POINTER,
                              NULL, NULL);
    CHECK(pointers);

    extra_vars = hashtable_new (32,
                                WEECHAT_HASHTABLE_STRING,
                                WEECHAT_HASHTABLE_STRING,
                                NULL, NULL);
    CHECK(extra_vars);
    hashtable_set (extra_vars, "test", "value");
    hashtable_set (extra_vars, "var_abc", "abc");
    hashtable_set (extra_vars, "var_cond_true", "a==a");
    hashtable_set (extra_vars, "var_cond_false", "a==b");

    options = hashtable_new (32,
                             WEECHAT_HASHTABLE_STRING,
                             WEECHAT_HASHTABLE_STRING,
                             NULL, NULL);
    CHECK(options);

    STRCMP_EQUAL(NULL, eval_expression (NULL, NULL, NULL, NULL));

    /* Test with simple strings. */
    WEE_CHECK_EVAL("", "");
    WEE_CHECK_EVAL("a b c", "a b c");
    WEE_CHECK_EVAL("$", "$");
    WEE_CHECK_EVAL("", "${");
    WEE_CHECK_EVAL("}", "}");
    WEE_CHECK_EVAL("", "${}");
    WEE_CHECK_EVAL("", "${xyz}");

    /* Test raw string with syntax highlighting. */
    WEE_CHECK_EVAL("", "${raw_hl:}");
    WEE_CHECK_EVAL("test", "${raw_hl:test}");
    WEE_CHECK_EVAL("\\${", "${raw_hl:\\${");
    snprintf (str_value, sizeof (str_value),
              "%s${info:version}%s",
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom ("reset"));
    WEE_CHECK_EVAL(str_value, "${raw_hl:${info:version}}");
    snprintf (str_value, sizeof (str_value),
              "test_%s${info:version}%s_end",
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom ("reset"));
    WEE_CHECK_EVAL(str_value, "test_${raw_hl:${info:version}}_end");
    snprintf (str_value, sizeof (str_value),
              "test_%s${cut:3,,%s${rev:%s${info:version}%s}%s}%s_end",
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom (config_eval_syntax_colors[1]),
              gui_color_get_custom (config_eval_syntax_colors[2]),
              gui_color_get_custom (config_eval_syntax_colors[1]),
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom ("reset"));
    WEE_CHECK_EVAL(str_value, "test_${raw_hl:${cut:3,,${rev:${info:version}}}}_end");
    snprintf (str_value, sizeof (str_value),
              "test_%s${raw:${test}}%s_end",
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom ("reset"));
    WEE_CHECK_EVAL(str_value, "test_${raw_hl:${raw:${test}}}_end");
    snprintf (str_value, sizeof (str_value),
              "test_%s${if:a==1?%s${yes}%s:%s${no}%s}%s_end",
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom (config_eval_syntax_colors[1]),
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom (config_eval_syntax_colors[1]),
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom ("reset"));
    WEE_CHECK_EVAL(str_value, "test_${raw_hl:${if:a==1?${yes}:${no}}}_end");
    snprintf (str_value, sizeof (str_value),
              "test_%s${a:%s${b:%s${c:%s${d:%s${e:%s${f:%s${g:%s${h:%s${i:}%s}%s}%s}%s}%s}%s}%s}%s}%s_end",
              gui_color_get_custom (config_eval_syntax_colors[0 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[1 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[2 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[3 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[4 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[5 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[6 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[7 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[8 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[7 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[6 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[5 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[4 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[3 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[2 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[1 % config_num_eval_syntax_colors]),
              gui_color_get_custom (config_eval_syntax_colors[0 % config_num_eval_syntax_colors]),
              gui_color_get_custom ("reset"));
    WEE_CHECK_EVAL(str_value,
                   "test_${raw_hl:${a:${b:${c:${d:${e:${f:${g:${h:${i:}}}}}}}}}}_end");

    /* Test raw string. */
    WEE_CHECK_EVAL("", "${raw:}");
    WEE_CHECK_EVAL("test", "${raw:test}");
    WEE_CHECK_EVAL("\\${", "${raw:\\${");
    WEE_CHECK_EVAL("${info:version}", "${raw:${info:version}}");
    WEE_CHECK_EVAL("yes", "${if:${raw:test?}==${raw:test?}?yes:no}");
    WEE_CHECK_EVAL("no", "${if:${raw:test?}==${raw:test}?yes:no}");
    WEE_CHECK_EVAL("16", "${length:${raw:${buffer.number}}}");

    /* Test string with syntax highlighting. */
    WEE_CHECK_EVAL("", "${hl:}");
    WEE_CHECK_EVAL("test", "${hl:test}");
    snprintf (str_value, sizeof (str_value),
              "%s${info:version}%s",
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom ("reset"));
    WEE_CHECK_EVAL("test_weechat_end", "test_${hl:${buffer.name}}_end");
    snprintf (str_value, sizeof (str_value),
              "test_%s${buffer.name}%s_end",
              gui_color_get_custom (config_eval_syntax_colors[0]),
              gui_color_get_custom ("reset"));
    WEE_CHECK_EVAL(str_value, "test_${hl:${raw:${buffer.name}}}_end");

    /* Test eval of substring. */
    WEE_CHECK_EVAL("\t", "${eval:${\\t}}");

    /* Test eval of condition. */
    WEE_CHECK_EVAL("0", "${eval_cond:}");
    WEE_CHECK_EVAL("0", "${eval_cond:${buffer.number} == 2}");
    WEE_CHECK_EVAL("1", "${eval_cond:${buffer.number} == 1}");
    WEE_CHECK_EVAL("1", "${eval_cond:${var_abc}}");
    WEE_CHECK_EVAL("1", "${eval_cond:${var_abc} == abc}");
    WEE_CHECK_EVAL("0", "${eval_cond:${var_abc} == def}");
    WEE_CHECK_EVAL("1", "${eval_cond:${var_cond_true}}");
    WEE_CHECK_EVAL("1", "${eval_cond:${var_cond_true}}");
    WEE_CHECK_EVAL("0", "${eval_cond:${var_cond_false}}");

    /* Test value from extra_vars. */
    WEE_CHECK_EVAL("value", "${test}");

    /* Test escaped chars. */
    WEE_CHECK_EVAL("\t", "${\\t}");
    WEE_CHECK_EVAL("\t", "${esc:\t}");

    /* Test range of chars. */
    WEE_CHECK_EVAL("0123456789", "${chars:digit}");
    WEE_CHECK_EVAL("0123456789abcdefABCDEF", "${chars:xdigit}");
    WEE_CHECK_EVAL("abcdefghijklmnopqrstuvwxyz", "${chars:lower}");
    WEE_CHECK_EVAL("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "${chars:upper}");
    WEE_CHECK_EVAL("abcdefghijklmnopqrstuvwxyz"
                   "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "${chars:alpha}");
    WEE_CHECK_EVAL("abcdefghijklmnopqrstuvwxyz"
                   "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                   "0123456789", "${chars:alnum}");
    WEE_CHECK_EVAL("0123456789", "${chars:0-9}");
    WEE_CHECK_EVAL("abcdefgh", "${chars:a-h}");
    WEE_CHECK_EVAL("JKLMNOPQRSTUV", "${chars:J-V}");
    WEE_CHECK_EVAL("é", "${chars:é-é}");
    WEE_CHECK_EVAL("àáâãäåæçèé", "${chars:à-é}");
    WEE_CHECK_EVAL("←↑→↓", "${chars:←-↓}");  /* U+2190 - U+2193 */
    WEE_CHECK_EVAL("▁▂▃▄▅▆▇█▉▊▋▌▍▎▏", "${chars:▁-▏}");  /* U+2581 - U+258F */
    WEE_CHECK_EVAL("", "${chars:Z-A}");  /* Invalid (reverse) */

    /* Test case conversion: to lower case. */
    WEE_CHECK_EVAL("", "${lower:}");
    WEE_CHECK_EVAL("this is a test", "${lower:This is a TEST}");
    WEE_CHECK_EVAL("testé testé", "${lower:TESTÉ Testé}");

    /* Test case conversion: to upper case. */
    WEE_CHECK_EVAL("", "${upper:}");
    WEE_CHECK_EVAL("THIS IS A TEST", "${upper:This is a TEST}");
    WEE_CHECK_EVAL("TESTÉ TESTÉ", "${upper:TESTÉ Testé}");

    /* Test hidden chars. */
    WEE_CHECK_EVAL("", "${hide:invalid}");
    WEE_CHECK_EVAL("********", "${hide:*,password}");
    WEE_CHECK_EVAL("\u2603\u2603\u2603", "${hide:${esc:\u2603},abc}");

    /*
     * Hidden chars: the product (hide char length * number of chars) must not
     * overflow the size of the allocated output (would corrupt the heap).
     */
    big_size = 65536;
    big_expr = (char *)malloc ((big_size * 2) + 16);
    pos = big_expr;
    memcpy (pos, "${hide:", 7);
    pos += 7;
    memset (pos, 'x', big_size);
    pos += big_size;
    *pos++ = ',';
    memset (pos, 'y', big_size);
    pos += big_size;
    *pos++ = '}';
    *pos = '\0';
    WEE_CHECK_EVAL("", big_expr);
    free (big_expr);

    /* Test cut of chars (invalid values). */
    WEE_CHECK_EVAL("", "${cut:}");
    WEE_CHECK_EVAL("", "${cut:0,}");
    WEE_CHECK_EVAL("", "${cut:a,,}");
    WEE_CHECK_EVAL("", "${cutscr:}");
    WEE_CHECK_EVAL("", "${cutscr:0,}");
    WEE_CHECK_EVAL("", "${cutscr:a,,}");

    /* Test cut of chars. */
    WEE_CHECK_EVAL("", "${cut:0,,}");
    WEE_CHECK_EVAL("", "${cutscr:0,,}");

    WEE_CHECK_EVAL("", "${cut:0,+,}");
    WEE_CHECK_EVAL("", "${cutscr:0,+,}");

    WEE_CHECK_EVAL("", "${cut:0,,test}");
    WEE_CHECK_EVAL("", "${cutscr:0,,test}");

    WEE_CHECK_EVAL("+", "${cut:0,+,test}");
    WEE_CHECK_EVAL("+", "${cutscr:0,+,test}");

    WEE_CHECK_EVAL("te", "${cut:2,,test}");
    WEE_CHECK_EVAL("te", "${cutscr:2,,test}");

    WEE_CHECK_EVAL("te+", "${cut:2,+,test}");
    WEE_CHECK_EVAL("te+", "${cutscr:2,+,test}");

    WEE_CHECK_EVAL("tes", "${cut:3,,test}");
    WEE_CHECK_EVAL("tes", "${cutscr:3,,test}");
    WEE_CHECK_EVAL("tes", "${cut:+3,,test}");
    WEE_CHECK_EVAL("tes", "${cutscr:+3,,test}");

    WEE_CHECK_EVAL("tes+", "${cut:3,+,test}");
    WEE_CHECK_EVAL("tes+", "${cutscr:3,+,test}");
    WEE_CHECK_EVAL("tes++", "${cut:3,++,test}");
    WEE_CHECK_EVAL("tes++", "${cutscr:3,++,test}");
    WEE_CHECK_EVAL("tes+++", "${cut:3,+++,test}");
    WEE_CHECK_EVAL("tes+++", "${cutscr:3,+++,test}");
    WEE_CHECK_EVAL("tes++++", "${cut:3,++++,test}");
    WEE_CHECK_EVAL("tes++++", "${cutscr:3,++++,test}");
    WEE_CHECK_EVAL("tes…", "${cut:3,…,test}");
    WEE_CHECK_EVAL("tes…", "${cutscr:3,…,test}");
    WEE_CHECK_EVAL("te+", "${cut:+3,+,test}");
    WEE_CHECK_EVAL("te+", "${cutscr:+3,+,test}");
    WEE_CHECK_EVAL("te…", "${cut:+3,…,test}");
    WEE_CHECK_EVAL("te…", "${cutscr:+3,…,test}");
    WEE_CHECK_EVAL("t++", "${cut:+3,++,test}");
    WEE_CHECK_EVAL("t++", "${cutscr:+3,++,test}");
    WEE_CHECK_EVAL("+++", "${cut:+3,+++,test}");
    WEE_CHECK_EVAL("+++", "${cutscr:+3,+++,test}");
    WEE_CHECK_EVAL("", "${cut:+3,++++,test}");
    WEE_CHECK_EVAL("", "${cutscr:+3,++++,test}");

    WEE_CHECK_EVAL("test", "${cut:4,,test}");
    WEE_CHECK_EVAL("test", "${cutscr:4,,test}");
    WEE_CHECK_EVAL("test", "${cut:+4,,test}");
    WEE_CHECK_EVAL("test", "${cutscr:+4,,test}");

    WEE_CHECK_EVAL("test", "${cut:4,+,test}");
    WEE_CHECK_EVAL("test", "${cutscr:4,+,test}");
    WEE_CHECK_EVAL("test", "${cut:+4,+,test}");
    WEE_CHECK_EVAL("test", "${cutscr:+4,+,test}");

    WEE_CHECK_EVAL("éà", "${cut:2,,éàô}");
    WEE_CHECK_EVAL("éà", "${cutscr:2,,éàô}");

    WEE_CHECK_EVAL("éà+", "${cut:2,+,éàô}");
    WEE_CHECK_EVAL("éà+", "${cutscr:2,+,éàô}");

    WEE_CHECK_EVAL("こ+", "${cut:1,+,こんにちは世界}");
    WEE_CHECK_EVAL("+", "${cutscr:1,+,こんにちは世界}");

    WEE_CHECK_EVAL("こん+", "${cut:2,+,こんにちは世界}");
    WEE_CHECK_EVAL("こ+", "${cutscr:2,+,こんにちは世界}");

    WEE_CHECK_EVAL("こんに+", "${cut:3,+,こんにちは世界}");
    WEE_CHECK_EVAL("こ+", "${cutscr:3,+,こんにちは世界}");

    WEE_CHECK_EVAL("こんにち+", "${cut:4,+,こんにちは世界}");
    WEE_CHECK_EVAL("こん+", "${cutscr:4,+,こんにちは世界}");

    WEE_CHECK_EVAL("こんにちは+", "${cut:5,+,こんにちは世界}");
    WEE_CHECK_EVAL("こん+", "${cutscr:4,+,こんにちは世界}");

    WEE_CHECK_EVAL("a+", "${cut:1,+,a${\\u0308}}");
    WEE_CHECK_EVAL("a\u0308", "${cutscr:1,+,a${\\u0308}}");

    /* Test reverse of string. */
    WEE_CHECK_EVAL("!dlrow ,olleH", "${rev:Hello, world!}");
    WEE_CHECK_EVAL("界世はちにんこ", "${rev:こんにちは世界}");
    WEE_CHECK_EVAL("!dlrow30F\x19 ,olleH",
                   "${rev:Hello, ${color:red}world!}");
    WEE_CHECK_EVAL("Hello, \x19" "F03world!",
                   "${rev:${rev:Hello, ${color:red}world!}}");

    /* Test reverse of string (for screen). */
    WEE_CHECK_EVAL("!dlrow ,olleH", "${revscr:Hello, world!}");
    WEE_CHECK_EVAL("界世はちにんこ", "${revscr:こんにちは世界}");
    WEE_CHECK_EVAL("!dlrow\x19" "F03 ,olleH",
                   "${revscr:Hello, ${color:red}world!}");
    WEE_CHECK_EVAL("Hello, \x19" "F03world!",
                   "${revscr:${revscr:Hello, ${color:red}world!}}");

    /* Test repeat of string (invalid values). */
    WEE_CHECK_EVAL("", "${repeat:}");
    WEE_CHECK_EVAL("", "${repeat:0}");
    WEE_CHECK_EVAL("", "${repeat:a,x}");

    /* Test repeat of string. */
    WEE_CHECK_EVAL("", "${repeat:-1,x}");
    WEE_CHECK_EVAL("", "${repeat:0,x}");
    WEE_CHECK_EVAL("x", "${repeat:1,x}");
    WEE_CHECK_EVAL("xxxxx", "${repeat:5,x}");
    WEE_CHECK_EVAL("cbacbacba", "${repeat:3,${rev:abc}}");
    WEE_CHECK_EVAL("cbacba", "${repeat:${rev:20},${rev:abc}}");

    /* Test length of string. */
    WEE_CHECK_EVAL("0", "${length:}");
    WEE_CHECK_EVAL("4", "${length:test}");
    WEE_CHECK_EVAL("7", "${length:こんにちは世界}");
    WEE_CHECK_EVAL("7", "${length:${color:green}こんにちは世界}");

    WEE_CHECK_EVAL("0", "${lengthscr:}");
    WEE_CHECK_EVAL("4", "${lengthscr:test}");
    WEE_CHECK_EVAL("14", "${lengthscr:こんにちは世界}");
    WEE_CHECK_EVAL("14", "${lengthscr:${color:green}こんにちは世界}");

    /* Test split of string. */
    WEE_CHECK_EVAL("", "${split:}");
    WEE_CHECK_EVAL("", "${split:1}");
    WEE_CHECK_EVAL("", "${split:1,}");
    WEE_CHECK_EVAL("", "${split:1,,}");
    WEE_CHECK_EVAL("", "${split:count}");
    WEE_CHECK_EVAL("", "${split:count,}");
    WEE_CHECK_EVAL("", "${split:count,,}");
    WEE_CHECK_EVAL("0", "${split:count,,,}");

    WEE_CHECK_EVAL("abc", "${split:random,,,abc}");

    WEE_CHECK_EVAL("", "${split:0,,,abc,def,ghi}");
    WEE_CHECK_EVAL("abc", "${split:1,,,abc}");
    WEE_CHECK_EVAL("abc", "${split:1,,,abc,def}");
    WEE_CHECK_EVAL("abc", "${split:1,,,abc,def,ghi}");
    WEE_CHECK_EVAL("def", "${split:2,,,abc,def,ghi}");
    WEE_CHECK_EVAL("ghi", "${split:3,,,abc,def,ghi}");
    WEE_CHECK_EVAL("", "${split:4,,,abc,def,ghi}");

    WEE_CHECK_EVAL("ghi", "${split:-1,,,abc,def,ghi}");
    WEE_CHECK_EVAL("def", "${split:-2,,,abc,def,ghi}");
    WEE_CHECK_EVAL("abc", "${split:-3,,,abc,def,ghi}");
    WEE_CHECK_EVAL("", "${split:-4,,,abc,def,ghi}");
    WEE_CHECK_EVAL("3", "${split:count,,,abc,def,ghi}");

    WEE_CHECK_EVAL("abc", "${split:1, ,,abc def ghi}");
    WEE_CHECK_EVAL("def", "${split:2, ,,abc def ghi}");
    WEE_CHECK_EVAL("ghi", "${split:3, ,,abc def ghi}");
    WEE_CHECK_EVAL("", "${split:4, ,,abc def ghi}");
    WEE_CHECK_EVAL("3", "${split:count, ,,abc def ghi}");

    WEE_CHECK_EVAL("abc", "${split:1,_-,,abc-def_ghi}");
    WEE_CHECK_EVAL("def", "${split:2,_-,,abc-def_ghi}");
    WEE_CHECK_EVAL("ghi", "${split:3,_-,,abc-def_ghi}");
    WEE_CHECK_EVAL("", "${split:4,_-,,abc-def_ghi}");
    WEE_CHECK_EVAL("3", "${split:count,_-,,abc-def_ghi}");

    WEE_CHECK_EVAL("abc,def,ghi", "${split:1,,keep_eol,abc,def,ghi}");
    WEE_CHECK_EVAL("def,ghi", "${split:2,,keep_eol,abc,def,ghi}");
    WEE_CHECK_EVAL("ghi", "${split:3,,keep_eol,abc,def,ghi}");

    WEE_CHECK_EVAL("abc,def,ghi", "${split:1,,keep_eol+strip_left,,,abc,def,ghi}");
    WEE_CHECK_EVAL("def,ghi", "${split:2,,keep_eol+strip_left,,,abc,def,ghi}");
    WEE_CHECK_EVAL("ghi", "${split:3,,keep_eol+strip_left,,,abc,def,ghi}");

    WEE_CHECK_EVAL("abc,def,ghi", "${split:1,,keep_eol+strip_left+strip_right,,,abc,def,ghi,,}");
    WEE_CHECK_EVAL("def,ghi", "${split:2,,keep_eol+strip_left+strip_right,,,abc,def,ghi,,}");
    WEE_CHECK_EVAL("ghi", "${split:3,,keep_eol+strip_left+strip_right,,,abc,def,ghi,,}");

    WEE_CHECK_EVAL("abc", "${split:1,,collapse_seps,abc,,,def,,ghi}");
    WEE_CHECK_EVAL("def", "${split:2,,collapse_seps,abc,,,def,,ghi}");
    WEE_CHECK_EVAL("ghi", "${split:3,,collapse_seps,abc,,,def,,ghi}");

    WEE_CHECK_EVAL("abc", "${split:1,,strip_items=_,_abc_,_def_,_ghi_}");
    WEE_CHECK_EVAL("def", "${split:2,,strip_items=_,_abc_,_def_,_ghi_}");
    WEE_CHECK_EVAL("ghi", "${split:3,,strip_items=_,_abc_,_def_,_ghi_}");

    WEE_CHECK_EVAL("def", "${split:2,,max_items=0,abc,def,ghi}");
    WEE_CHECK_EVAL("def", "${split:2,,max_items=2,abc,def,ghi}");
    WEE_CHECK_EVAL("", "${split:2,,max_items=1,abc,def,ghi}");

    /* Test split of shell arguments. */
    WEE_CHECK_EVAL("", "${split_shell:}");
    WEE_CHECK_EVAL("", "${split_shell:1}");
    WEE_CHECK_EVAL("", "${split_shell:1,}");
    WEE_CHECK_EVAL("", "${split_shell:count}");
    WEE_CHECK_EVAL("0", "${split_shell:count,}");

    WEE_CHECK_EVAL("first arg", "${split_shell:random,\"first arg\"}");

    WEE_CHECK_EVAL("", "${split_shell:0,\"first arg\" arg2}");
    WEE_CHECK_EVAL("first arg", "${split_shell:1,\"first arg\" arg2}");
    WEE_CHECK_EVAL("arg2", "${split_shell:2,\"first arg\" arg2}");

    WEE_CHECK_EVAL("arg2", "${split_shell:-1,\"first arg\" arg2}");
    WEE_CHECK_EVAL("first arg", "${split_shell:-2,\"first arg\" arg2}");
    WEE_CHECK_EVAL("", "${split_shell:-3,\"first arg\" arg2}");

    /* Test color. */
    WEE_CHECK_EVAL(gui_color_get_custom ("green"), "${color:green}");
    WEE_CHECK_EVAL(gui_color_get_custom ("*214"), "${color:*214}");
    snprintf (str_value, sizeof (str_value),
              "%s" "%s" "test" "%s",
              gui_color_get_custom ("save"),
              gui_color_get_custom ("_red"),
              gui_color_get_custom ("restore"));
    WEE_CHECK_EVAL(str_value, "${color:save}${color:_red}test${color:restore}");
    snprintf (str_value, sizeof (str_value),
              "%s-test-",
              gui_color_from_option (config_color_chat_delimiters));
    WEE_CHECK_EVAL(str_value, "${color:chat_delimiters}-test-");
    config_file_search_with_string ("weechat.color.chat_host", NULL, NULL,
                                    &ptr_option, NULL);
    if (!ptr_option)
    {
        FAIL("ERROR: option weechat.color.chat_host not found.");
    }
    snprintf (str_value, sizeof (str_value),
              "%s-test-", gui_color_from_option (ptr_option));
    WEE_CHECK_EVAL(str_value, "${color:weechat.color.chat_host}-test-");
    WEE_CHECK_EVAL("test", "${option.not.found}test");

    /* Test modifier (invalid values). */
    WEE_CHECK_EVAL("test_", "test_${modifier:}");
    WEE_CHECK_EVAL("test_", "test_${modifier:xxx}");
    WEE_CHECK_EVAL("test_", "test_${modifier:xxx,data}");

    /* Test modifier. */
    WEE_CHECK_EVAL("test_string", "test_${modifier:xxx,data,string}");
    WEE_CHECK_EVAL("test_no_color",
                   "${modifier:color_decode_ansi,0,test_\x1B[92mno_color}");
    snprintf (str_value, sizeof (str_value),
              "test_%slightgreen",
              gui_color_get_custom ("|lightgreen"));
    WEE_CHECK_EVAL(str_value,
                   "${modifier:color_decode_ansi,1,test_\x1B[92mlightgreen}");
    snprintf (str_value, sizeof (str_value),
              "${modifier:color_encode_ansi,,test_%slightgreen}",
              gui_color_get_custom ("lightgreen"));
    WEE_CHECK_EVAL("test_\x1B[92mlightgreen", str_value);

    /* Test info. */
    WEE_CHECK_EVAL(version_get_version (), "${info:version}");

    /* Test base_encode. */
    WEE_CHECK_EVAL("", "${base_encode:}");
    WEE_CHECK_EVAL("", "${base_encode:0,xxx}");
    WEE_CHECK_EVAL("", "${base_encode:100,test string}");
    WEE_CHECK_EVAL("7465737420737472696E67", "${base_encode:16,test string}");
    WEE_CHECK_EVAL("ORSXG5BAON2HE2LOM4======", "${base_encode:32,test string}");
    WEE_CHECK_EVAL("dGVzdCBzdHJpbmc=", "${base_encode:64,test string}");

    /* Test base_decode. */
    WEE_CHECK_EVAL("", "${base_decode:}");
    WEE_CHECK_EVAL("", "${base_decode:0,xxx}");
    WEE_CHECK_EVAL("", "${base_decode:100,test string}");
    WEE_CHECK_EVAL("test string", "${base_decode:16,7465737420737472696E67}");
    WEE_CHECK_EVAL("test string", "${base_decode:32,ORSXG5BAON2HE2LOM4======}");
    WEE_CHECK_EVAL("test string", "${base_decode:64,dGVzdCBzdHJpbmc=}");

    /* Test base_convert. */
    WEE_CHECK_EVAL("", "${base_convert:}");
    WEE_CHECK_EVAL("", "${base_convert:16}");
    WEE_CHECK_EVAL("", "${base_convert:16,10}");
    WEE_CHECK_EVAL("", "${base_convert:16,10,}");
    WEE_CHECK_EVAL("", "${base_convert:,10,ff}");
    WEE_CHECK_EVAL("", "${base_convert:16,,ff}");
    WEE_CHECK_EVAL("", "${base_convert:1,10,0}");
    WEE_CHECK_EVAL("", "${base_convert:37,10,0}");
    WEE_CHECK_EVAL("", "${base_convert:16,1,ff}");
    WEE_CHECK_EVAL("", "${base_convert:16,37,ff}");
    WEE_CHECK_EVAL("", "${base_convert:abc,10,ff}");
    WEE_CHECK_EVAL("", "${base_convert:16,10,-}");
    WEE_CHECK_EVAL("", "${base_convert:16,10,0x}");
    WEE_CHECK_EVAL("", "${base_convert:16,10,-0x}");
    WEE_CHECK_EVAL("", "${base_convert:16,10,fg}");
    WEE_CHECK_EVAL("", "${base_convert:16,10, ff}");
    WEE_CHECK_EVAL("", "${base_convert:10,16,0x10}");
    WEE_CHECK_EVAL("", "${base_convert:2,10,102}");
    WEE_CHECK_EVAL("", "${base_convert:8,10,0x10}");
    WEE_CHECK_EVAL("", "${base_convert:10,10,9223372036854775808}");
    WEE_CHECK_EVAL("", "${base_convert:10,10,-9223372036854775809}");
    WEE_CHECK_EVAL("", "${base_convert:16,10,10000000000000000}");
    WEE_CHECK_EVAL("16711680", "${base_convert:16,10,ff0000}");
    WEE_CHECK_EVAL("16711680", "${base_convert:16,10,FF0000}");
    WEE_CHECK_EVAL("16711680", "${base_convert:16,10,0xff0000}");
    WEE_CHECK_EVAL("16711680", "${base_convert:16,10,0XFF0000}");
    WEE_CHECK_EVAL("-255", "${base_convert:16,10,-0xff}");
    WEE_CHECK_EVAL("255", "${base_convert:16,10,+ff}");
    WEE_CHECK_EVAL("ff0000", "${base_convert:10,16,16711680}");
    WEE_CHECK_EVAL("101010", "${base_convert:10,2,42}");
    WEE_CHECK_EVAL("-101010", "${base_convert:10,2,-42}");
    WEE_CHECK_EVAL("42", "${base_convert:2,10,0b101010}");
    WEE_CHECK_EVAL("77", "${base_convert:2,8,111111}");
    WEE_CHECK_EVAL("63", "${base_convert:8,10,0o77}");
    WEE_CHECK_EVAL("1295", "${base_convert:36,10,zz}");
    WEE_CHECK_EVAL("zz", "${base_convert:10,36,1295}");
    WEE_CHECK_EVAL("0", "${base_convert:10,2,0}");
    WEE_CHECK_EVAL("0", "${base_convert:10,2,-0}");
    WEE_CHECK_EVAL("0", "${base_convert:10,16,000}");
    WEE_CHECK_EVAL("123", "${base_convert:10,10,00123}");
    WEE_CHECK_EVAL("9223372036854775807",
                   "${base_convert:10,10,9223372036854775807}");
    WEE_CHECK_EVAL("-9223372036854775808",
                   "${base_convert:10,10,-9223372036854775808}");
    WEE_CHECK_EVAL("7fffffffffffffff",
                   "${base_convert:10,16,9223372036854775807}");
    WEE_CHECK_EVAL("-8000000000000000",
                   "${base_convert:10,16,-9223372036854775808}");
    WEE_CHECK_EVAL("-1000000000000000000000000000000000000000000000000000000000000000",
                   "${base_convert:10,2,-9223372036854775808}");
    WEE_CHECK_EVAL("ff00", "${base_convert:10,16,${calc:255*256}}");

    /* Test date. */
    WEE_CHECK_EVAL("", "${date:}");
    value = eval_expression ("${date}", pointers, extra_vars, options);
    LONGS_EQUAL(19, strlen (value));
    free (value);
    value = eval_expression ("${date:%H:%M:%S}",
                             pointers, extra_vars, options);
    LONGS_EQUAL(8, strlen (value));
    free (value);
    value = eval_expression ("${date:%!}", pointers, extra_vars, options);
    CHECK(value);
    error = NULL;
    number = strtol (value, &error, 10);
    CHECK(error && !error[0]);
    time_now = time (NULL);
    CHECK((number >= time_now - 10) && (number <= time_now + 10));

    /* Test ternary operator. */
    WEE_CHECK_EVAL("1", "${if:5>2}");
    WEE_CHECK_EVAL("0", "${if:1>7}");
    WEE_CHECK_EVAL("yes", "${if:5>2?yes:no}");
    WEE_CHECK_EVAL("no", "${if:1>7?yes:no}");
    WEE_CHECK_EVAL("yes", "${if:5>2 && 6>3?yes:no}");
    WEE_CHECK_EVAL("yes", "${if:1?yes:no:test}");
    WEE_CHECK_EVAL("no:test", "${if:0?yes:no:test}");
    WEE_CHECK_EVAL("yes-yes", "${if:5>2?${if:6>3?yes-yes:yes-no}:${if:9>4?no-yes:no-no}}");
    WEE_CHECK_EVAL("yes-no", "${if:5>2?${if:1>7?yes-yes:yes-no}:${if:9>4?no-yes:no-no}}");
    WEE_CHECK_EVAL("no-yes", "${if:1>7?${if:6>3?yes-yes:yes-no}:${if:9>4?no-yes:no-no}}");
    WEE_CHECK_EVAL("no-no", "${if:1>7?${if:1>7?yes-yes:yes-no}:${if:1>7?no-yes:no-no}}");
    WEE_CHECK_EVAL("0", "${if:}");
    WEE_CHECK_EVAL("0", "${if:0}");
    WEE_CHECK_EVAL("1", "${if:1}");
    WEE_CHECK_EVAL("1", "${if:abc}");
    WEE_CHECK_EVAL("0", "${if:abc!=abc}");
    WEE_CHECK_EVAL("1", "${if:abc==abc}");
    WEE_CHECK_EVAL("1", "${if:${if:abc==abc}}");
    WEE_CHECK_EVAL("0", "${if:${rev:${if:42==42?hello:bye}}==eyb}");
    WEE_CHECK_EVAL("1", "${if:${rev:${if:42==42?hello:bye}}==olleh}");
    WEE_CHECK_EVAL("1", "${if:${var_abc}}");
    WEE_CHECK_EVAL("1", "${if:${var_abc} == abc}");
    WEE_CHECK_EVAL("0", "${if:${var_abc} == def}");
    WEE_CHECK_EVAL("1", "${if:${var_cond_true}}");
    WEE_CHECK_EVAL("0", "${if:${var_cond_true} == zzz}");
    WEE_CHECK_EVAL("1", "${if:${var_cond_true} != zzz}");
    WEE_CHECK_EVAL("1", "${if:${var_cond_false}}");
    WEE_CHECK_EVAL("0", "${if:${var_cond_false} == zzz}");
    WEE_CHECK_EVAL("1", "${if:${var_cond_false} != zzz}");

    /* Test calc. */
    WEE_CHECK_EVAL("0", "${calc:}");
    WEE_CHECK_EVAL("123", "${calc:123}");
    WEE_CHECK_EVAL("4", "${calc:1+3}");
    WEE_CHECK_EVAL("8", "${calc:5+1*3}");
    WEE_CHECK_EVAL("18", "${calc:(5+1)*3}");
    WEE_CHECK_EVAL("123129", "${calc:${repeat:2,123}+2*3}");

    /* Test random. */
    WEE_CHECK_EVAL("0", "${random:}");
    WEE_CHECK_EVAL("0", "${random:1}");
    WEE_CHECK_EVAL("0", "${random:1,}");
    WEE_CHECK_EVAL("0", "${random:5,1}");
    WEE_CHECK_EVAL("2", "${random:2,2}");
    snprintf (str_expr, sizeof (str_expr),
              "${random:-1,%ld}",
              (long)RAND_MAX);
    WEE_CHECK_EVAL("0", str_expr);
    snprintf (str_expr, sizeof (str_expr),
              "${random:%ld,%ld}",
              (long)RAND_MAX,
              (long)RAND_MAX);
    snprintf (str_value, sizeof (str_value),
              "%ld",
              (long)RAND_MAX);
    WEE_CHECK_EVAL(str_value, str_expr);

    /* Test translation. */
    WEE_CHECK_EVAL("", "${translate:}");
    WEE_CHECK_EVAL("abcdef", "${translate:abcdef}");

    /* Test user variables. */
    WEE_CHECK_EVAL("", "${define:}");
    WEE_CHECK_EVAL("", "${define:test}");
    WEE_CHECK_EVAL("", "${define:test,value}");
    WEE_CHECK_EVAL("value", "${define:test,value}${test}");
    WEE_CHECK_EVAL("8", "${define:test,${calc:5+3}}${test}");
    WEE_CHECK_EVAL("value", "${define:buffer,value}${buffer}");

    /* Test option. */
    hashtable_set (secure_hashtable_data, "sec_option", "sec_value");
    WEE_CHECK_EVAL("sec_value", "${sec.data.sec_option}");
    hashtable_remove (secure_hashtable_data, "sec_option");
    snprintf (str_value, sizeof (str_value),
              "%d", CONFIG_INTEGER(config_look_scroll_amount));
    WEE_CHECK_EVAL(str_value, "${weechat.look.scroll_amount}");
    WEE_CHECK_EVAL(str_value, "${${window.buffer.name}.look.scroll_amount}");
    WEE_CHECK_EVAL("right", "${weechat.look.prefix_align}");
    WEE_CHECK_EVAL("1", "${weechat.startup.display_logo}");
    WEE_CHECK_EVAL("=!=", "${weechat.look.prefix_error}");
    WEE_CHECK_EVAL("lightcyan", "${weechat.color.chat_nick}");

    /* Test buffer local variable. */
    WEE_CHECK_EVAL("core", "${plugin}");
    WEE_CHECK_EVAL("weechat", "${name}");

    /* Test hdata count. */
    WEE_CHECK_EVAL("0", "${hdata_count:}");
    WEE_CHECK_EVAL("0", "${hdata_count:xxx}");
    WEE_CHECK_EVAL("0", "${hdata_count:buffer[xxx]}");
    WEE_CHECK_EVAL("0", "${hdata_count:buffer[0x0]}");
    WEE_CHECK_EVAL("1", "${hdata_count:buffer[gui_buffers]}");
    snprintf (str_expr, sizeof (str_expr),
              "${hdata_count:buffer[%p]}", gui_buffers);
    WEE_CHECK_EVAL("1", str_expr);
    test_buffer = gui_buffer_new (NULL, "test",
                                  NULL, NULL, NULL,
                                  NULL, NULL, NULL);
    CHECK(test_buffer);
    WEE_CHECK_EVAL("2", "${hdata_count:buffer[gui_buffers]}");
    snprintf (str_expr, sizeof (str_expr),
              "${hdata_count:buffer[%p]}", gui_buffers);
    WEE_CHECK_EVAL("2", "${hdata_count:buffer[gui_buffers]}");
    snprintf (str_expr, sizeof (str_expr),
              "${hdata_count:buffer[%p]}", test_buffer);
    WEE_CHECK_EVAL("1", str_expr);
    gui_buffer_close (test_buffer);
    WEE_CHECK_EVAL("0", "${hdata_count:layout[gui_layouts]}");

    /* Test hdata. */
    hashtable_set (pointers, "my_null_pointer", (const void *)0x0);
    hashtable_set (pointers, "my_buffer_pointer", gui_buffers);
    hashtable_set (pointers, "my_other_pointer", (const void *)0x1234abcd);
    WEE_CHECK_EVAL("x", "x${buffer.numbe");
    WEE_CHECK_EVAL("x1", "x${buffer.number");
    WEE_CHECK_EVAL("x${buffer.number}1",
                   "x\\${buffer.number}${buffer.number}");
    WEE_CHECK_EVAL("1", "${buffer.number}");
    WEE_CHECK_EVAL("1", "${window.buffer.number}");
    WEE_CHECK_EVAL("core.weechat", "${buffer.full_name}");
    WEE_CHECK_EVAL("core.weechat", "${window.buffer.full_name}");
    WEE_CHECK_EVAL("", "${buffer[].full_name}");
    WEE_CHECK_EVAL("", "${buffer[0x0].full_name}");
    WEE_CHECK_EVAL("", "${buffer[0x1].full_name}");
    WEE_CHECK_EVAL("", "${buffer[unknown_list].full_name}");
    WEE_CHECK_EVAL("", "${unknown_pointer}");
    WEE_CHECK_EVAL("", "${my_null_pointer}");
    snprintf (str_value, sizeof (str_value), "%p", gui_buffers);
    WEE_CHECK_EVAL(str_value, "${my_buffer_pointer}");
    WEE_CHECK_EVAL(str_value, "${buffer}");
    WEE_CHECK_EVAL("0x0", "${buffer.prev_buffer}");
    WEE_CHECK_EVAL("0x0", "${buffer.next_buffer}");
    WEE_CHECK_EVAL("0x1234abcd", "${my_other_pointer}");
    WEE_CHECK_EVAL("", "${buffer[unknown_pointer].full_name}");
    WEE_CHECK_EVAL("", "${buffer[my_null_pointer].full_name}");
    WEE_CHECK_EVAL("core.weechat", "${buffer[my_buffer_pointer].full_name}");
    WEE_CHECK_EVAL("", "${buffer[my_other_pointer].full_name}");
    WEE_CHECK_EVAL("core.weechat", "${buffer[gui_buffers].full_name}");
    snprintf (str_value, sizeof (str_value),
              "${buffer[%p].full_name}", gui_buffers);
    WEE_CHECK_EVAL("core.weechat", str_value);
    snprintf (str_value, sizeof (str_value), "%c", 1);
    WEE_CHECK_EVAL(str_value,
                   "${window.buffer.own_lines.first_line.data.displayed}");
    WEE_CHECK_EVAL("1", "${window.buffer.num_displayed}");
    snprintf (str_value, sizeof (str_value),
              "%lld",
              (long long)(gui_buffers->own_lines->first_line->data->date));
    WEE_CHECK_EVAL(str_value,
                   "${window.buffer.own_lines.first_line.data.date}");
    snprintf (str_value, sizeof (str_value),
              "%p", gui_buffers->local_variables);
    WEE_CHECK_EVAL(str_value, "${window.buffer.local_variables}");
    WEE_CHECK_EVAL("core", "${window.buffer.local_variables.plugin}");
    WEE_CHECK_EVAL("weechat", "${window.buffer.local_variables.name}");
    WEE_CHECK_EVAL("name,plugin", "${window.buffer.local_variables.keys_sorted()}");
    WEE_CHECK_EVAL("name:weechat,plugin:core", "${window.buffer.local_variables.keys_values_sorted()}");
    WEE_CHECK_EVAL("", "${window.buffer.local_variables.nonexisting_func()}");
    WEE_CHECK_EVAL("", "${window.buffer.local_variables.nonexisting_func(}");
    WEE_CHECK_EVAL("", "${window.buffer.local_variables.nonexisting_func)}");
    WEE_CHECK_EVAL("", "${window.buffer.local_variables.keys( )}");
    WEE_CHECK_EVAL("", "${window.buffer.local_variables.()}");
    hashtable_remove_all (pointers);

    /* Test with another prefix/suffix. */
    hashtable_set (options, "prefix", "<<<");
    WEE_CHECK_EVAL("${info:version}", "${info:version}");
    WEE_CHECK_EVAL("<info:version}", "<info:version}");
    WEE_CHECK_EVAL("<<info:version}", "<<info:version}");
    WEE_CHECK_EVAL(version_get_version (), "<<<info:version}");
    WEE_CHECK_EVAL("1", "<<<buffer.number}");
    hashtable_set (options, "suffix", ">>>");
    WEE_CHECK_EVAL("${info:version}", "${info:version}");
    WEE_CHECK_EVAL("<info:version>", "<info:version>");
    WEE_CHECK_EVAL("<<info:version>>", "<<info:version>>");
    WEE_CHECK_EVAL(version_get_version (), "<<<info:version>>>");
    WEE_CHECK_EVAL("1", "<<<buffer.number>>>");
    hashtable_remove_all (options);

    /* Test with debug level 1. */
    hashtable_set (options, "debug", "1");
    WEE_CHECK_EVAL("fedcba", "${rev:abcdef}");
    ptr_debug_output = (const char *)hashtable_get (options, "debug_output");
    STRCMP_EQUAL("1:eval_expression(\"${rev:abcdef}\")\n"
                 "  2:eval_replace_vars(\"${rev:abcdef}\")\n"
                 "    3:eval_replace_vars_cb(\"rev:abcdef\")\n"
                 "    3:== \"fedcba\"\n"
                 "  2:== \"fedcba\"\n"
                 "1:== \"fedcba\"",
                 ptr_debug_output);
    hashtable_remove_all (options);

    /* Test with debug level 2. */
    hashtable_set (options, "debug", "2");
    WEE_CHECK_EVAL("fedcba", "${rev:abcdef}");
    ptr_debug_output = (const char *)hashtable_get (options, "debug_output");
    STRCMP_EQUAL("1:eval_expression(\"${rev:abcdef}\")\n"
                 "  2:eval_replace_vars(\"${rev:abcdef}\")\n"
                 "    3:eval_replace_vars_cb(\"rev:abcdef\")\n"
                 "    3:== \"fedcba\"\n"
                 "  2:== \"fedcba\"\n"
                 "1:== \"fedcba\"",
                 ptr_debug_output);
    hashtable_remove_all (options);

    hashtable_free (pointers);
    hashtable_free (extra_vars);
    hashtable_free (options);
}

/*
 * Test functions:
 *   eval_expression (replace with regex)
 */

TEST(CoreEval, EvalReplaceRegex)
{
    struct t_hashtable *pointers, *extra_vars, *options;
    char *value;
    regex_t regex;

    pointers = hashtable_new (32,
                              WEECHAT_HASHTABLE_STRING,
                              WEECHAT_HASHTABLE_POINTER,
                              NULL, NULL);
    CHECK(pointers);

    extra_vars = hashtable_new (32,
                                WEECHAT_HASHTABLE_STRING,
                                WEECHAT_HASHTABLE_STRING,
                                NULL, NULL);
    CHECK(extra_vars);
    hashtable_set (extra_vars, "test", "value");

    options = hashtable_new (32,
                             WEECHAT_HASHTABLE_STRING,
                             WEECHAT_HASHTABLE_STRING,
                             NULL, NULL);
    CHECK(options);

    /* Replace regex by empty string (on empty string). */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", ".*");
    hashtable_set (options, "regex_replace", "");
    WEE_CHECK_EVAL("", "");

    /* Replace regex (on empty string). */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", ".*");
    hashtable_set (options, "regex_replace", "test");
    WEE_CHECK_EVAL("test", "");

    /* Replace regex by empty string. */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", ".*");
    hashtable_set (options, "regex_replace", "");
    WEE_CHECK_EVAL("", "test");

    /* Replace empty regex. */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "");
    hashtable_set (options, "regex_replace", "abc");
    WEE_CHECK_EVAL("test", "test");

    /* Replace empty regex by empty string. */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "");
    hashtable_set (options, "regex_replace", "");
    WEE_CHECK_EVAL("test", "test");

    /* Add brackets around URLs (regex as string). */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "[a-zA-Z0-9_]+://[^ ]+");
    hashtable_set (options, "regex_replace", "[ ${re:0} ]");
    WEE_CHECK_EVAL("test: [ https://weechat.org/ ]",
                   "test: https://weechat.org/");

    /* Add brackets around URLs (compiled regex). */
    LONGS_EQUAL(0, string_regcomp (&regex, "[a-zA-Z0-9_]+://[^ ]+",
                                   REG_EXTENDED | REG_ICASE));
    hashtable_set (pointers, "regex", &regex);
    hashtable_remove (options, "regex");
    hashtable_set (options, "regex_replace", "[ ${re:0} ]");
    WEE_CHECK_EVAL("test: [ https://weechat.org/ ]",
                   "test: https://weechat.org/");
    regfree (&regex);

    /* Hide passwords (regex as string). */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "(password=)([^ ]+)");
    hashtable_set (options, "regex_replace", "${re:1}${hide:*,${re:2}}");
    WEE_CHECK_EVAL("password=*** password=***",
                   "password=abc password=def");

    /* Hide passwords (compiled regex). */
    LONGS_EQUAL(0, string_regcomp (&regex, "(password=)([^ ]+)",
                                   REG_EXTENDED | REG_ICASE));
    hashtable_set (pointers, "regex", &regex);
    hashtable_remove (options, "regex");
    hashtable_set (options, "regex_replace", "${re:1}${hide:*,${re:2}}");
    WEE_CHECK_EVAL("password=*** password=***",
                   "password=abc password=def");
    regfree (&regex);

    /* Regex groups */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "([a-z]+) ([a-z]+) ([a-z]+) ([a-z]+)");
    hashtable_set (options, "regex_replace",
                   "${re:0} -- ${re:1} ${re:+} (${re:#})");
    WEE_CHECK_EVAL("abc def ghi jkl -- abc jkl (4)", "abc def ghi jkl");

    /* Invalid regex group */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "abc");
    hashtable_set (options, "regex_replace", "${re:z}");
    WEE_CHECK_EVAL("", "abc");

    /* Use replace index: add number before each item. */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "[^,]+");
    hashtable_set (options, "regex_replace", "${re:repl_index}.${re:0}");
    WEE_CHECK_EVAL("1.item1,2.item2,3.item3", "item1,item2,item3");

    /* Use replace index: replace each letter by its position. */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", ".");
    hashtable_set (options, "regex_replace", "${re:repl_index}");
    WEE_CHECK_EVAL("1234", "test");

    /* Anchor "^" matches only at the beginning of string. */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "^(a|b)");
    hashtable_set (options, "regex_replace", "c");
    WEE_CHECK_EVAL("cb", "ab");

    /* Anchor "^" matches only at the beginning of string (empty replace). */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "^[^ ]+ ");
    hashtable_set (options, "regex_replace", "");
    WEE_CHECK_EVAL("ca va", "allo ca va");

    /* Anchor "^" matches after a newline with flag "n". */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "(?n)^[a-z]+\n");
    hashtable_set (options, "regex_replace", "${re:repl_index}");
    WEE_CHECK_EVAL("12", "ab\ncd\n");

    /* Empty match at the search position is ignored. */
    hashtable_remove (pointers, "regex");
    hashtable_set (options, "regex", "(?n).*");
    hashtable_set (options, "regex_replace", "${re:0}!");
    WEE_CHECK_EVAL("MY!\nTEST!", "MY\nTEST");
    hashtable_set (options, "regex", "b*");
    hashtable_set (options, "regex_replace", "X");
    WEE_CHECK_EVAL("aXc", "abc");
    hashtable_set (options, "regex", "x*");
    WEE_CHECK_EVAL("abc", "abc");

    hashtable_free (pointers);
    hashtable_free (extra_vars);
    hashtable_free (options);
}
