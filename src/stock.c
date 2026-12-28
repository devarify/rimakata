#include "stock.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "cJSON.h"
#include "util.h"

#define CUT "\x1f"

const char *const stock_eq_names[21] = {"", "Jazz", "Rock", "R&B", "Hip-Hop", "Pop", "Dance", "Classical", "Retro", "Sibilance 1", "Sibilance 2",
                                        "User 1", "User 2", "User 3", "User 4", "User 5", "User 6", "User 7", "User 8", "User 9", "User 10"};

static char settings[2][6000]; /* names and values, in the same order, cut by CUT */

static FILE *ask(const char *db, const char *options, const char *query)
{
    char command[900];
    if (!file_exists(db))
        return NULL;
    snprintf(command, sizeof(command), "sqlite3 -readonly %s -separator '" CUT "' '%s' '%s' 2>/dev/null", options, db, query);
    return popen(command, "re");
}

bool stock_load(const char *db)
{
    settings[0][0] = settings[1][0] = '\0';
    FILE *in = ask(db, "-header", "SELECT * FROM SYSCONFIG LIMIT 1");
    if (!in)
        return false;
    bool ok = fgets(settings[0], sizeof(settings[0]), in) && fgets(settings[1], sizeof(settings[1]), in);
    pclose(in);
    for (int i = 0; i < 2; ++i)
        settings[i][ok ? strcspn(settings[i], "\r\n") : 0] = '\0';
    return ok;
}

/* Steps through both rows at once. */
static bool next_setting(const char **name, const char **value, size_t *n, size_t *v)
{
    if (!*name) {
        *name = settings[0];
        *value = settings[1];
    } else {
        *name += *n + ((*name)[*n] != '\0');
        *value += *v + ((*value)[*v] != '\0');
    }
    *n = strcspn(*name, CUT);
    *v = strcspn(*value, CUT);
    return **name != '\0';
}

int stock_number(const char *wanted, int fallback)
{
    const char *name = NULL, *value = NULL;
    size_t n = 0, v = 0;
    while (next_setting(&name, &value, &n, &v))
        if (n == strlen(wanted) && !strncasecmp(name, wanted, n)) {
            char *end;
            long number = strtol(value, &end, 10);
            return v && end == value + v && number > -1000000 && number < 1000000 ? (int)number : fallback;
        }
    return fallback;
}

void stock_describe(char *out, size_t size)
{
    static const char *const wanted[] = {"LANG", "MODE", "OUT", "KEY_", "EQ", "FILTER", "DRE", "VOL", "BALANCE", "BT_", "GAIN", "GAP", "SPDIF", "CHARGE", "LIG", "SAVE", "LOCK", "AUTO_TIME"};
    const char *name = NULL, *value = NULL;
    size_t n = 0, v = 0, used = 0;
    snprintf(out, size, "-");
    while (next_setting(&name, &value, &n, &v)) {
        char key[60];
        bool tell = false;
        snprintf(key, sizeof(key), "%.*s", (int)n, name);
        for (size_t i = 0; i < ARRAY_LEN(wanted); ++i)
            tell |= strcasestr(key, wanted[i]) != NULL;
        /* Only numbers: anything else could be a name somebody gave. */
        if (tell && v && strspn(value, "-.0123456789") >= v && used < size)
            used += (size_t)snprintf(out + used, size - used, "%s%s=%.*s", used ? " " : "", key, (int)v, value);
    }
}

static double number_of(const cJSON *o, const char *name, double fallback)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, name);
    char *end;
    if (cJSON_IsNumber(v))
        return v->valuedouble;
    if (!cJSON_IsString(v))
        return fallback;
    double d = strtod(v->valuestring, &end);
    return end == v->valuestring ? fallback : d;
}

static double within(double v, double low, double high)
{
    return v >= low && v <= high ? v : v > high ? high : low; /* also catches what is no number */
}

static void read_curve(const char *row, eq_curve *out)
{
    const char *list = strchr(row, CUT[0]);
    cJSON *bands = list ? cJSON_Parse(list + 1) : NULL;
    const cJSON *b;
    memset(out, 0, sizeof(*out));
    out->preamp = within(strtod(row, NULL), -24, 12);
    if (cJSON_IsArray(bands))
        cJSON_ArrayForEach(b, bands) {
            if (out->count == EQ_BANDS)
                break;
            double hz = number_of(b, "frequency", 0);
            if (hz < 10 || hz > 40000)
                continue;
            out->bands[out->count].hz = hz;
            out->bands[out->count].gain = within(number_of(b, "gain", 0), -24, 24);
            out->bands[out->count++].q = within(number_of(b, "qValue", 0.7), 0.1, 20);
        }
    cJSON_Delete(bands);
}

void stock_curves(const char *db, eq_curve out[21])
{
    static char row[6000];
    memset(out, 0, sizeof(*out) * 21);
    FILE *in = ask(db, "", "SELECT STYLE_PRESET, MASTER_GAIN, replace(PARAMS_JSON, char(10), \" \") FROM PEQ WHERE STYLE_PRESET BETWEEN 1 AND 20 ORDER BY ID");
    while (in && fgets(row, sizeof(row), in)) {
        char *rest = strchr(row, CUT[0]);
        int preset = atoi(row);
        if (rest && preset >= 1 && preset <= 20 && !out[preset].count)
            read_curve(rest + 1, &out[preset]);
    }
    if (in)
        pclose(in);
}

static void clear(const char *folder)
{
    DIR *d = opendir(folder);
    struct dirent *e;
    while (d && (e = readdir(d)))
        if (has_ext(e->d_name, "m3u8")) {
            char path[900];
            snprintf(path, sizeof(path), "%s/%s", folder, e->d_name);
            unlink(path);
        }
    if (d)
        closedir(d);
}

void stock_export(const char *db, const char *folder)
{
    char row[2600], path[900], last[300] = "";
    if (!file_exists(db) || !make_dirs(folder))
        return;
    clear(folder);
    FILE *in = ask(db, "", "SELECT PATH FROM MY_LOVE ORDER BY ID");
    snprintf(path, sizeof(path), "%s/Disukai.m3u8", folder);
    FILE *out = in ? fopen(path, "we") : NULL;
    while (out && fgets(row, sizeof(row), in))
        if (row[0] == '/')
            fputs(row, out);
    if (out)
        fclose(out);
    if (in)
        pclose(in);
    in = ask(db, "", "SELECT i.NAME, p.PATH FROM PLAYLIST_INFO i JOIN CUSTOM_PLAYLIST p ON p.PLAYLIST_ID = i.ID ORDER BY i.ID, p.ID");
    out = NULL;
    while (in && fgets(row, sizeof(row), in)) {
        char *song = strchr(row, CUT[0]);
        if (!song || song[1] != '/')
            continue;
        *song++ = '\0';
        if (strcmp(last, row) || !out) {
            snprintf(last, sizeof(last), "%.200s", row);
            for (char *c = row; *c; ++c)
                if (*c == '/')
                    *c = ' ';
            if (out)
                fclose(out);
            snprintf(path, sizeof(path), "%s/%.200s.m3u8", folder, *row == '.' ? row + 1 : row);
            if (!(out = strcmp(path_name(path), "Disukai.m3u8") ? fopen(path, "we") : NULL))
                continue;
        }
        fputs(song, out);
    }
    if (out)
        fclose(out);
    if (in)
        pclose(in);
}
