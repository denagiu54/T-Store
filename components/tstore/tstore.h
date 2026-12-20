#pragma once
#include <furi.h>
#include <storage/storage.h>
#include <stdatomic.h>

#define TS_ROOT "/ext/apps_data/tstore"
#define TS_TARGET "esp32s3-lilygo_t_embed_cc1101"
#define TS_MAX_ITEMS 96
#define TS_MAX_REPOS 8
#define TS_URL_LEN 384
#define TS_JSON_LIMIT (64 * 1024)

typedef struct {
    char id[49], name[81], category[25], author[81], version[65];
    char description[513], license[65], filename[81], sha256[65];
    char url[TS_URL_LEN], source[TS_URL_LEN], origin[TS_URL_LEN];
    char target[65];
    uint32_t size;
    bool featured;
} TsItem;

typedef enum {TsJobRefresh, TsJobInstall, TsJobUninstall, TsJobGithub} TsJob;
typedef struct TsStore TsStore;
struct TsStore {
    Storage* storage;
    TsItem* items;
    TsItem* installed;
    size_t count, installed_count, repo_count;
    char repos[TS_MAX_REPOS][TS_URL_LEN];
    atomic_bool busy, cancel;
    atomic_uint progress, total;
    TsJob job;
    TsItem pending;
    char result[160];
    bool offline;
    void (*external_job)(TsStore*, void*);
    void* external_context;
};

TsStore* ts_alloc(void);
void ts_free(TsStore* s);
bool ts_url_valid(const char* url);
bool ts_item_parse(const void* json, TsItem* item, const char* origin);
bool ts_item_compatible(const TsItem* item);
int ts_installed_index(TsStore* s, const TsItem* item);
bool ts_is_update(TsStore* s, const TsItem* item);
void ts_item_path(const TsItem* item, char* out, size_t cap);
bool ts_save_repos(TsStore* s);
void ts_reload_catalogs(TsStore* s);
bool ts_start(TsStore* s, TsJob job, const TsItem* item);
char* ts_read(TsStore* s, const char* path, size_t limit);
bool ts_transfer(TsStore* s, const char* url, File* file, char* memory, uint32_t limit, uint32_t exact);
int32_t tstore_app(void* p);
