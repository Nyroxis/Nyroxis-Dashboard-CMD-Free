// Nyroxis_Dashboard_Free.c
// Minimal console dashboard (C99, Windows) for Nyroxis Community Agent
// Added: colored severity output, --csv export, --since and --last time filters, --watch
// Build (MSVC):   cl /Fe:Nyroxis_Dashboard_Free.exe Nyroxis_Dashboard_Free.c sqlite3.c
// Build (MinGW):  gcc -O2 -s -Wall -std=c99 Nyroxis_Dashboard_Free.c sqlite3.c -o Nyroxis_Dashboard_Free.exe
// Requires: sqlite3.c/.h in the project (amalgamation). No external DLL needed if you link sqlite3.c.
// gcc -O2 -s -Wall -std=c99 Nyroxis_Dashboard_Free.c sqlite3.c -o Nyroxis_Dashboard_Free.exe
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>
#include "sqlite3.h"

#define DEFAULT_LIMIT 50
#define REFRESH_MS 2000

#ifdef _MSC_VER
  #define STRCASECMP _stricmp
#else
  #include <strings.h>   //  strcasecmp
  #define STRCASECMP strcasecmp
#endif

static void localtime_safe(struct tm *out, const time_t *t) {
#ifdef _MSC_VER
    localtime_s(out, t);
#else
    struct tm *tmp = localtime(t);
    if (tmp) *out = *tmp; else memset(out, 0, sizeof(*out));
#endif
}

// ---------------- Console helpers -----------------
static HANDLE gConsole;
static WORD gDefaultAttr;

static void init_console(void){
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    gConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    if (gConsole != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(gConsole, &csbi)){
        gDefaultAttr = csbi.wAttributes;
    } else {
        gDefaultAttr = 7; // fallback
    }
}

static void clear_screen(void){
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    DWORD cellCount; DWORD count; COORD homeCoords = {0, 0};
    if(hOut == INVALID_HANDLE_VALUE) return;
    if(!GetConsoleScreenBufferInfo(hOut, &csbi)) return;
    cellCount = csbi.dwSize.X * csbi.dwSize.Y;
    FillConsoleOutputCharacter(hOut, ' ', cellCount, homeCoords, &count);
    FillConsoleOutputAttribute(hOut, csbi.wAttributes, cellCount, homeCoords, &count);
    SetConsoleCursorPosition(hOut, homeCoords);
}

static void set_color_for_severity(const char *sev){
    if(!sev){ SetConsoleTextAttribute(gConsole, gDefaultAttr); return; }
    if (STRCASECMP(sev, "warning") == 0){
        SetConsoleTextAttribute(gConsole, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    } else if (STRCASECMP(sev, "error") == 0 || STRCASECMP(sev, "critical") == 0){
        SetConsoleTextAttribute(gConsole, FOREGROUND_RED | FOREGROUND_INTENSITY);
    } else {
        SetConsoleTextAttribute(gConsole, gDefaultAttr);
    }
}

static void reset_color(void){ SetConsoleTextAttribute(gConsole, gDefaultAttr); }

// ---------------- Path helpers -----------------
static void get_db_path(char *out, size_t outsz){
    const char *appdata = getenv("APPDATA");
    if(!appdata){ snprintf(out, outsz, ".\\siem_logs.db"); return; }
    snprintf(out, outsz, "%s\\.nyroxis\\siem_logs.db", appdata);
}

// ---------------- Time helpers -----------------
static bool parse_iso_ts(const char *s, struct tm *out){
    // Expect "YYYY-MM-DD HH:MM:SS"
    if(!s || strlen(s) != 19) return false;
    memset(out, 0, sizeof(*out));
    return (sscanf(s, "%4d-%2d-%2d %2d:%2d:%2d",
                   &out->tm_year, &out->tm_mon, &out->tm_mday,
                   &out->tm_hour, &out->tm_min, &out->tm_sec) == 6) &&
           (out->tm_year -= 1900, out->tm_mon -= 1, 1);
}

static bool parse_last(const char *s, time_t *delta){
    // formats: 10m, 2h, 1d
    if(!s || !*s) return false;
    char unit = s[strlen(s)-1];
    long val = atol(s);
    if(val <= 0) return false;
    switch(unit){
        case 'm': *delta = val * 60; return true;
        case 'h': *delta = val * 3600; return true;
        case 'd': *delta = val * 86400; return true;
        default: return false;
    }
}

static void iso_now(char *buf, size_t n){
    time_t t = time(NULL); struct tm lt; localtime_safe(&lt, &t);
    strftime(buf, n, "%Y-%m-%d %H:%M:%S", &lt);
}

// ---------------- UI header -----------------
static void print_header(const char *db_path, const char *src, const char *sev, int limit, bool watching,
                         const char *since_s, const char *last_s){
    char nowbuf[32]; iso_now(nowbuf, sizeof(nowbuf));
    printf("Nyroxis Dashboard (Community)\n");
    printf("Now: %s\n", nowbuf);
    printf("DB: %s\n", db_path);
    printf("Filter: source=%s | severity=%s | since=%s | last=%s | limit=%d | %s\n",
           src?src:"*", sev?sev:"*", since_s?since_s:"-", last_s?last_s:"-", limit, watching?"watching":"one-shot");
    printf("----------------------------------------------------------------------------------------------\n");
    printf("%-19s  %-12s  %-8s  %s\n", "time", "source", "severity", "event");
    printf("----------------------------------------------------------------------------------------------\n");
}

// ---------------- Query + print -----------------
static int build_query(char *sql, size_t sqlsz, const char *src, const char *sev, const char *since_s){
    
    const char *base = "SELECT id, time, source, severity, event FROM logs";
    char where[512] = ""; int has = 0;
    if(src){ snprintf(where+strlen(where), sizeof(where)-strlen(where), "%s source=?", has?" AND":" WHERE"); has=1; }
    if(sev){ snprintf(where+strlen(where), sizeof(where)-strlen(where), "%s severity=?", has?" AND":" WHERE"); has=1; }
    if(since_s){ snprintf(where+strlen(where), sizeof(where)-strlen(where), "%s time>=?", has?" AND":" WHERE"); has=1; }
    snprintf(sql, sqlsz, "%s%s ORDER BY id DESC LIMIT ?;", base, where);
    return has; // not used further, but ok
}

static int bind_query(sqlite3_stmt *st, const char *src, const char *sev, const char *since_s, int limit){
    int idx = 1;
    if(src) sqlite3_bind_text(st, idx++, src, -1, SQLITE_TRANSIENT);
    if(sev) sqlite3_bind_text(st, idx++, sev, -1, SQLITE_TRANSIENT);
    if(since_s) sqlite3_bind_text(st, idx++, since_s, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(st, idx++, limit);
    return idx-1;
}

static int print_rows(sqlite3 *db, const char *src, const char *sev, int limit, long long *last_rowid,
                      const char *since_s){
    char sql[768]; build_query(sql, sizeof(sql), src, sev, since_s);
    sqlite3_stmt *st = NULL; int rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
    if(rc!=SQLITE_OK){ fprintf(stderr, "SQLite prepare error: %s\n", sqlite3_errmsg(db)); return rc; }
    bind_query(st, src, sev, since_s, limit);

    int rowcount = 0; long long max_rowid = *last_rowid;
    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        long long id = sqlite3_column_int64(st, 0);
        const char *timev = (const char*)sqlite3_column_text(st, 1);
        const char *source = (const char*)sqlite3_column_text(st, 2);
        const char *severity = (const char*)sqlite3_column_text(st, 3);
        const char *event = (const char*)sqlite3_column_text(st, 4);
        if(id > max_rowid) max_rowid = id;
        set_color_for_severity(severity);
        printf("%-19.19s  %-12.12s  %-8.8s  %s\n",
               timev? timev: "-",
               source? source: "-",
               severity? severity: "-",
               event? event: "-");
        reset_color();
        rowcount++;
    }
    if(rc!=SQLITE_DONE){ fprintf(stderr, "SQLite step error: %s\n", sqlite3_errmsg(db)); }
    sqlite3_finalize(st);
    *last_rowid = max_rowid;
    return 0;
}

// ---------------- CSV export -----------------
static void csv_escape_and_write(FILE *f, const char *s){
    if(!s){ fputs("", f); return; }
    bool need_quotes = strchr(s, ',') || strchr(s, '"') || strchr(s, '\n') || strchr(s, '\r');
    if(!need_quotes){ fputs(s, f); return; }
    fputc('"', f);
    for(const char *p=s; *p; ++p){
        if(*p=='"') fputc('"', f);
        fputc(*p, f);
    }
    fputc('"', f);
}

static int export_csv(sqlite3 *db, const char *src, const char *sev, const char *since_s, int limit, const char *out){
    FILE *f = fopen(out, "wb");
    if(!f){ fprintf(stderr, "Cannot open CSV for write: %s\n", out); return 1; }
    fputs("id,time,source,severity,event\n", f);

    char sql[768]; build_query(sql, sizeof(sql), src, sev, since_s);
    sqlite3_stmt *st = NULL; int rc = sqlite3_prepare_v2(db, sql, -1, &st, NULL);
    if(rc!=SQLITE_OK){ fprintf(stderr, "SQLite prepare error: %s\n", sqlite3_errmsg(db)); fclose(f); return rc; }
    bind_query(st, src, sev, since_s, limit);

    while((rc = sqlite3_step(st)) == SQLITE_ROW){
        long long id = sqlite3_column_int64(st, 0);
        const char *timev = (const char*)sqlite3_column_text(st, 1);
        const char *source = (const char*)sqlite3_column_text(st, 2);
        const char *severity = (const char*)sqlite3_column_text(st, 3);
        const char *event = (const char*)sqlite3_column_text(st, 4);
        fprintf(f, "%lld,", id);
        csv_escape_and_write(f, timev?timev:""); fputc(',', f);
        csv_escape_and_write(f, source?source:""); fputc(',', f);
        csv_escape_and_write(f, severity?severity:""); fputc(',', f);
        csv_escape_and_write(f, event?event:""); fputc('\n', f);
    }
    sqlite3_finalize(st);
    fclose(f);
    return 0;
}

// ---------------- Tail loop -----------------
static int tail_loop(sqlite3 *db, const char *src, const char *sev, int limit, const char *since_s, const char *last_s){
    long long last_rowid = 0;
    for(;;){
        clear_screen();
        char dbp[512]; get_db_path(dbp, sizeof(dbp));
        print_header(dbp, src, sev, limit, true, since_s, last_s);

        char since_buf[32]; const char *effective_since = since_s;
        if(last_s){
            time_t d=0; if(parse_last(last_s, &d)){
                time_t t = time(NULL) - d; struct tm lt; localtime_safe(&lt, &t);
                strftime(since_buf, sizeof(since_buf), "%Y-%m-%d %H:%M:%S", &lt);
                effective_since = since_buf;
            }
        }
        print_rows(db, src, sev, limit, &last_rowid, effective_since);
        printf("\n(Press Ctrl+C to exit)\n");
        Sleep(REFRESH_MS);
    }
    return 0;
}

// ---------------- Main -----------------
int main(int argc, char **argv){
    init_console();

    const char *filter_src = NULL;
    const char *filter_sev = NULL;
    const char *since_s = NULL; 
    const char *last_s = NULL;  
    const char *csv_out = NULL;
    int limit = DEFAULT_LIMIT;
    bool watch = false;

    for(int i=1;i<argc;i++){
        if(strcmp(argv[i], "--source")==0 && i+1<argc) { filter_src = argv[++i]; }
        else if(strcmp(argv[i], "--severity")==0 && i+1<argc){ filter_sev = argv[++i]; }
        else if(strcmp(argv[i], "--limit")==0 && i+1<argc){ limit = atoi(argv[++i]); if(limit<=0) limit = DEFAULT_LIMIT; }
        else if(strcmp(argv[i], "--watch")==0){ watch = true; }
        else if(strcmp(argv[i], "--csv")==0 && i+1<argc){ csv_out = argv[++i]; }
        else if(strcmp(argv[i], "--since")==0 && i+1<argc){ since_s = argv[++i]; }
        else if(strcmp(argv[i], "--last")==0 && i+1<argc){ last_s = argv[++i]; }
        else if(strcmp(argv[i], "--help")==0){
            printf("Nyroxis Dashboard (C)\n\n");
            printf("Usage: nyroxis_dashboard.exe [--source SRC] [--severity SEV] [--limit N] [--since \"YYYY-MM-DD HH:MM:SS\"] [--last 10m|2h|1d] [--csv out.csv] [--watch]\n");
            return 0;
        }
    }

    
    char since_buf[32];
    if(since_s){
        struct tm tmp; if(!parse_iso_ts(since_s, &tmp)){
            fprintf(stderr, "Invalid --since format. Use: \"YYYY-MM-DD HH:MM:SS\"\n");
            return 1;
        }
        
        strftime(since_buf, sizeof(since_buf), "%Y-%m-%d %H:%M:%S", &tmp);
        since_s = since_buf;
    }

    char db_path[512]; get_db_path(db_path, sizeof(db_path));
    sqlite3 *db = NULL;
    if(sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK){
        fprintf(stderr, "Cannot open DB: %s\n", db_path);
        fprintf(stderr, "Error: %s\n", sqlite3_errmsg(db));
        fprintf(stderr, "\nTip: Run the Agent once to create and populate the database.\n");
        return 1;
    }

    if(csv_out){
        const char *effective_since = since_s;
        char last_tmp[32];
        if(last_s){ time_t d=0; if(parse_last(last_s, &d)){
            time_t t = time(NULL) - d; struct tm lt; localtime_safe(&lt, &t);
            strftime(last_tmp, sizeof(last_tmp), "%Y-%m-%d %H:%M:%S", &lt);
            effective_since = last_tmp; }
        }
        int rc = export_csv(db, filter_src, filter_sev, effective_since, limit, csv_out);
        if(rc==0) printf("CSV exported: %s\n", csv_out);
        sqlite3_close(db);
        return rc;
    }

    if(watch){
        int rc = tail_loop(db, filter_src, filter_sev, limit, since_s, last_s);
        sqlite3_close(db);
        return rc;
    }

    clear_screen();
    print_header(db_path, filter_src, filter_sev, limit, false, since_s, last_s);
    long long dummy = 0;

    const char *effective_since = since_s;
    char last_tmp[32];
    if(last_s){ time_t d=0; if(parse_last(last_s, &d)){
        time_t t = time(NULL) - d; struct tm lt; localtime_safe(&lt, &t);
        strftime(last_tmp, sizeof(last_tmp), "%Y-%m-%d %H:%M:%S", &lt);
        effective_since = last_tmp; }
    }

    print_rows(db, filter_src, filter_sev, limit, &dummy, effective_since);
    printf("\nDone.\n");

    sqlite3_close(db);
    return 0;
}
