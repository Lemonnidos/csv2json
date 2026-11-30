#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cjson/cJSON.h>

#include "core.h"

static int failures = 0;

/* Простой макрос проверки: при неудаче печатает место и условие */
#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            fprintf(stderr, "%s:%d: не выполнено: %s\n",                   \
                    __FILE__, __LINE__, #cond);                            \
            failures++;                                                    \
        }                                                                  \
    } while (0)

static core_status convert(const char *csv, char delimiter, char **out)
{
    return core_convert(csv, strlen(csv), delimiter, out);
}

/* Проверяет значение поля key в записи номер row */
static int field_is(const char *json, int row, const char *key, const char *value)
{
    cJSON *rows = cJSON_Parse(json);
    cJSON *item = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(rows, row), key);
    int ok = cJSON_IsString(item) && strcmp(item->valuestring, value) == 0;
    cJSON_Delete(rows);
    return ok;
}

static int row_count(const char *json)
{
    cJSON *rows = cJSON_Parse(json);
    int n = cJSON_IsArray(rows) ? cJSON_GetArraySize(rows) : -1;
    cJSON_Delete(rows);
    return n;
}

static void test_simple(void)
{
    char *out = NULL;
    CHECK(convert("name,age\nAnna,31\nIvan,25\n", ',', &out) == CORE_OK);
    CHECK(out != NULL);
    if (out != NULL) {
        CHECK(row_count(out) == 2);
        CHECK(field_is(out, 0, "name", "Anna"));
        CHECK(field_is(out, 1, "age", "25"));
    }
    free(out);
}

static void test_quotes_and_empty_field(void)
{
    char *out = NULL;
    CHECK(convert("a,b,c\n\"x,y\",\"say \"\"hi\"\"\",\n", ',', &out) == CORE_OK);
    if (out != NULL) {
        CHECK(field_is(out, 0, "a", "x,y"));
        CHECK(field_is(out, 0, "b", "say \"hi\""));
        CHECK(field_is(out, 0, "c", ""));
    }
    free(out);
}

static void test_other_delimiters(void)
{
    char *out = NULL;
    CHECK(convert("a;b\n1,5;2\n", ';', &out) == CORE_OK);
    if (out != NULL) {
        CHECK(field_is(out, 0, "a", "1,5"));
    }
    free(out);

    out = NULL;
    CHECK(convert("a\tb\n1\t2\n", '\t', &out) == CORE_OK);
    if (out != NULL) {
        CHECK(field_is(out, 0, "b", "2"));
    }
    free(out);
}

static void test_no_final_newline(void)
{
    char *out = NULL;
    CHECK(convert("a,b\n1,2", ',', &out) == CORE_OK);
    if (out != NULL) {
        CHECK(row_count(out) == 1);
        CHECK(field_is(out, 0, "b", "2"));
    }
    free(out);
}

static void test_header_only(void)
{
    char *out = NULL;
    CHECK(convert("a,b\n", ',', &out) == CORE_OK);
    if (out != NULL) {
        CHECK(row_count(out) == 0);
    }
    free(out);
}

static void test_empty_input(void)
{
    char *out = NULL;
    CHECK(convert("", ',', &out) == CORE_ERR_EMPTY);
    CHECK(out == NULL);
    CHECK(convert("\n\n", ',', &out) == CORE_ERR_EMPTY);
    CHECK(out == NULL);
}

static void test_wrong_field_count(void)
{
    char *out = NULL;
    CHECK(convert("a,b\n1\n", ',', &out) == CORE_ERR_PARSE);
    CHECK(out == NULL);
    CHECK(convert("a,b\n1,2,3\n4,5\n", ',', &out) == CORE_ERR_PARSE);
    CHECK(out == NULL);
}

static void test_bad_arguments(void)
{
    char *out = NULL;
    CHECK(core_convert(NULL, 0, ',', &out) == CORE_ERR_ARGS);
    CHECK(convert("a\n", ',', NULL) == CORE_ERR_ARGS);
    CHECK(convert("a\n", '"', &out) == CORE_ERR_ARGS);
    CHECK(convert("a\n", '\n', &out) == CORE_ERR_ARGS);
}

/* Большой ввод: много строк и очень длинное поле */
static void test_large_input(void)
{
    const int rows = 10000;
    const size_t long_len = 100000;
    char *csv = malloc(long_len + (size_t)rows * 4 + 16);
    char *long_field = malloc(long_len + 1);
    CHECK(csv != NULL && long_field != NULL);
    if (csv == NULL || long_field == NULL) {
        free(csv);
        free(long_field);
        return;
    }
    memset(long_field, 'x', long_len);
    long_field[long_len] = '\0';

    size_t pos = (size_t)sprintf(csv, "a,b\n%s,1\n", long_field);
    for (int i = 1; i < rows; i++) {
        memcpy(csv + pos, "2,3\n", 4);
        pos += 4;
    }

    char *out = NULL;
    CHECK(core_convert(csv, pos, ',', &out) == CORE_OK);
    if (out != NULL) {
        CHECK(row_count(out) == rows);
        CHECK(field_is(out, 0, "a", long_field));
        CHECK(field_is(out, rows - 1, "b", "3"));
    }
    free(out);
    free(csv);
    free(long_field);
}

static void test_parse_delimiter(void)
{
    char d = 0;
    CHECK(core_parse_delimiter(";", &d) == CORE_OK && d == ';');
    CHECK(core_parse_delimiter("\\t", &d) == CORE_OK && d == '\t');
    CHECK(core_parse_delimiter("tab", &d) == CORE_OK && d == '\t');
    CHECK(core_parse_delimiter("", &d) == CORE_ERR_ARGS);
    CHECK(core_parse_delimiter(";;", &d) == CORE_ERR_ARGS);
    CHECK(core_parse_delimiter(NULL, &d) == CORE_ERR_ARGS);
}

static core_status config(const char *text, char *delimiter)
{
    return core_parse_config(text, strlen(text), delimiter);
}

static void test_parse_config(void)
{
    char d = ',';
    CHECK(config("# комментарий\n\n  delimiter = ;  \n", &d) == CORE_OK && d == ';');
    d = ',';
    CHECK(config("other=1\nстрока без знака равно\n", &d) == CORE_OK && d == ',');
    CHECK(config("", &d) == CORE_OK && d == ',');
    CHECK(config("delimiter=\n", &d) == CORE_ERR_ARGS);
    CHECK(config("delimiter=abc\n", &d) == CORE_ERR_ARGS);
    CHECK(config("delimiter=abcdefghij\n", &d) == CORE_ERR_ARGS);
    CHECK(core_parse_config(NULL, 0, &d) == CORE_ERR_ARGS);
}

static void test_error_messages(void)
{
    CHECK(strlen(core_strerror(CORE_OK)) > 0);
    CHECK(strlen(core_strerror(CORE_ERR_ARGS)) > 0);
    CHECK(strlen(core_strerror(CORE_ERR_EMPTY)) > 0);
    CHECK(strlen(core_strerror(CORE_ERR_PARSE)) > 0);
    CHECK(strlen(core_strerror(CORE_ERR_MEMORY)) > 0);
}

int main(void)
{
    test_simple();
    test_quotes_and_empty_field();
    test_other_delimiters();
    test_no_final_newline();
    test_header_only();
    test_empty_input();
    test_wrong_field_count();
    test_bad_arguments();
    test_large_input();
    test_parse_delimiter();
    test_parse_config();
    test_error_messages();

    if (failures != 0) {
        fprintf(stderr, "Провалено проверок: %d\n", failures);
        return 1;
    }
    puts("Все проверки пройдены");
    return 0;
}
