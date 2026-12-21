/* Exercise the actual firmware backend with an in-memory SD and deterministic HTTP.
 * No physical drive, device, network or firmware flashing is used by these tests.
 */
#include "host/fake.h"
#include "../../components/tstore/tstore.c"
#include "../../components/tstore/tstore_github.c"
#include <assert.h>

static unsigned checks;
#define CHECK(x) do { ++checks; if(!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while(0)

typedef struct { char path[192]; unsigned char* bytes; size_t len; bool used; } MockFile;
static MockFile files[32];
static const char* write_failure;
static uint64_t free_space = 64 * 1024 * 1024;
static const unsigned char* payload;
static size_t payload_size;
static int http_status = 200;
static bool http_cancel;
static TsStore* current_store;
static bool github_fixture;

struct File { MockFile* entry; size_t offset; };
struct MockHttp { size_t offset; };

static MockFile* find(const char* path) {
    for(size_t i = 0; i < COUNT_OF(files); ++i) if(files[i].used && !strcmp(files[i].path, path)) return &files[i];
    return NULL;
}
void* furi_record_open(const char* name) { (void)name; return (void*)1; }
void furi_record_close(const char* name) { (void)name; }
void furi_delay_ms(unsigned ms) { (void)ms; }
File* storage_file_alloc(Storage* s) { (void)s; return calloc(1, sizeof(File)); }
void storage_file_free(File* f) { free(f); }
bool storage_file_open(File* f, const char* path, int access, int mode) {
    (void)access; f->offset = 0;
    MockFile* entry = find(path);
    if(mode == FSOM_CREATE_NEW && entry) return false;
    if(mode == FSOM_OPEN_EXISTING && !entry) return false;
    if(!entry) for(size_t i = 0; i < COUNT_OF(files); ++i) if(!files[i].used) {
        entry = &files[i]; memset(entry, 0, sizeof(*entry)); entry->used = true; strcpy(entry->path, path); break;
    }
    f->entry = entry;
    if(mode == FSOM_OPEN_APPEND && entry) f->offset = entry->len;
    return entry != NULL;
}
bool storage_file_close(File* f) { f->entry = NULL; return true; }
uint64_t storage_file_size(File* f) { return f->entry->len; }
size_t storage_file_read(File* f, void* out, size_t count) {
    size_t n = f->entry->len - f->offset; if(n > count) n = count;
    if(n) memcpy(out, f->entry->bytes + f->offset, n); f->offset += n; return n;
}
size_t storage_file_write(File* f, const void* data, size_t count) {
    if(write_failure && strstr(f->entry->path, write_failure)) return 0;
    size_t end = f->offset + count;
    if(end > f->entry->len) {
        unsigned char* p = realloc(f->entry->bytes, end); if(!p) return 0;
        f->entry->bytes = p; f->entry->len = end;
    }
    memcpy(f->entry->bytes + f->offset, data, count); f->offset = end; return count;
}
bool storage_file_sync(File* f) { (void)f; return true; }
bool storage_file_exists(Storage* s, const char* path) { (void)s; return find(path) != NULL; }
bool storage_common_exists(Storage* s, const char* path) { return storage_file_exists(s, path); }
int storage_common_remove(Storage* s, const char* path) {
    (void)s; MockFile* e = find(path); if(!e) return 2;
    free(e->bytes); memset(e, 0, sizeof(*e)); return FSE_OK;
}
int storage_common_rename(Storage* s, const char* from, const char* to) {
    (void)s; MockFile* e = find(from); if(!e || find(to)) return 2; strcpy(e->path, to); return FSE_OK;
}
int storage_common_mkdir(Storage* s, const char* path) { (void)s; (void)path; return FSE_OK; }
int storage_sd_status(Storage* s) { (void)s; return FSE_OK; }
int storage_common_fs_info(Storage* s, const char* path, uint64_t* total, uint64_t* available) {
    (void)s; (void)path; *total = 64 * 1024 * 1024; *available = free_space; return FSE_OK;
}
bool wlan_hal_is_connected(void) { return true; }
int xTaskCreate(void (*fn)(void*), const char* n, unsigned stack, void* arg, int priority, void* handle) {
    (void)fn; (void)n; (void)stack; (void)arg; (void)priority; (void)handle; return 0;
}
void vTaskDelete(void* task) { (void)task; }
int esp_crt_bundle_attach(void* config) { (void)config; return 0; }
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t* c) {
    CHECK(c->disable_auto_redirect && c->crt_bundle_attach != NULL && !strncmp(c->url, "https://", 8));
    if(github_fixture) {
        const char* body = "hello\n";
        if(strstr(c->url, "search/repositories")) body = "{\"total_count\":1,\"items\":[{\"full_name\":\"tester/resources\",\"description\":\"Data collection\"}]}";
        else if(strstr(c->url, "/git/ref/heads/")) body = "{\"object\":{\"sha\":\"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\"}}";
        else if(strstr(c->url, "/git/trees/aaaaaaaa")) body = "{\"truncated\":false,\"tree\":[{\"path\":\"assets\",\"type\":\"tree\",\"mode\":\"040000\",\"sha\":\"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\"},{\"path\":\"README.md\",\"type\":\"blob\",\"mode\":\"100644\",\"sha\":\"cccccccccccccccccccccccccccccccccccccccc\",\"size\":6}]}";
        else if(strstr(c->url, "/git/trees/bbbbbbbb")) body = "{\"truncated\":false,\"tree\":[{\"path\":\"guide.md\",\"type\":\"blob\",\"mode\":\"100644\",\"sha\":\"cccccccccccccccccccccccccccccccccccccccc\",\"size\":6},{\"path\":\"run.py\",\"type\":\"blob\",\"mode\":\"100644\",\"sha\":\"cccccccccccccccccccccccccccccccccccccccc\",\"size\":6},{\"path\":\"alias.md\",\"type\":\"blob\",\"mode\":\"120000\",\"sha\":\"cccccccccccccccccccccccccccccccccccccccc\",\"size\":6},{\"path\":\"../escape.md\",\"type\":\"blob\",\"mode\":\"100644\",\"sha\":\"cccccccccccccccccccccccccccccccccccccccc\",\"size\":6}]}";
        else if(strstr(c->url, "api.github.com/repos/")) body = "{\"default_branch\":\"main\"}";
        payload = (const unsigned char*)body; payload_size = strlen(body);
    }
    return calloc(1, sizeof(struct MockHttp));
}
int esp_http_client_open(esp_http_client_handle_t h, int n) { (void)h; (void)n; return ESP_OK; }
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t h) { (void)h; return payload_size; }
int esp_http_client_get_status_code(esp_http_client_handle_t h) { (void)h; return http_status; }
int esp_http_client_read(esp_http_client_handle_t h, char* out, int cap) {
    if(http_cancel) atomic_store(&current_store->cancel, true);
    size_t n = payload_size - h->offset; if(n > (size_t)cap) n = cap;
    if(n) memcpy(out, payload + h->offset, n); h->offset += n; return (int)n;
}
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t h) { return h->offset == payload_size; }
int esp_http_client_close(esp_http_client_handle_t h) { (void)h; return 0; }
int esp_http_client_cleanup(esp_http_client_handle_t h) { free(h); return 0; }

void mbedtls_sha256_init(mbedtls_sha256_context* c) { memset(c, 0, sizeof(*c)); }
int mbedtls_sha256_starts(mbedtls_sha256_context* c, int is224) {
    (void)is224;
    CHECK(BCryptOpenAlgorithmProvider(&c->alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0);
    CHECK(BCryptCreateHash(c->alg, &c->hash, NULL, 0, NULL, 0, 0) == 0); return 0;
}
int mbedtls_sha256_update(mbedtls_sha256_context* c, const unsigned char* in, size_t n) {
    return BCryptHashData(c->hash, (PUCHAR)in, (ULONG)n, 0);
}
int mbedtls_sha256_finish(mbedtls_sha256_context* c, unsigned char* out) {
    return BCryptFinishHash(c->hash, out, 32, 0);
}
void mbedtls_sha256_free(mbedtls_sha256_context* c) {
    if(c->hash) BCryptDestroyHash(c->hash); if(c->alg) BCryptCloseAlgorithmProvider(c->alg, 0);
}
int mbedtls_sha256(const unsigned char* data, size_t n, unsigned char* out, int is224) {
    mbedtls_sha256_context c; mbedtls_sha256_init(&c); mbedtls_sha256_starts(&c, is224);
    mbedtls_sha256_update(&c, data, n); mbedtls_sha256_finish(&c, out); mbedtls_sha256_free(&c); return 0;
}

static void reset_job(TsStore* s, TsItem* item, const char* text) {
    s->pending = *item; s->result[0] = 0; atomic_store(&s->cancel, false);
    payload = (const unsigned char*)text; payload_size = strlen(text);
    http_status = 200; http_cancel = false; write_failure = NULL; free_space = 64 * 1024 * 1024;
}

int main(void) {
    char known_hash[65]; ts_hash("abc", 3, known_hash);
    CHECK(!strcmp(known_hash, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    TsStore* s = ts_alloc(); CHECK(s != NULL && s->count == 3); current_store = s;
    CHECK(ts_url_valid("https://raw.githubusercontent.com/user/repo/main/catalog.json"));
    const char* bad_urls[] = {"http://example.com/a", "https://user:pass@example.com/a", "https://example.com:443/a",
        "https://127.0.0.1/a", "https://localhost/a", "https://example.com/a#b", "https://example.com/\n"};
    for(size_t i = 0; i < COUNT_OF(bad_urls); ++i) CHECK(!ts_url_valid(bad_urls[i]));
    CHECK(ts_catalog_valid(ts_starter_catalog));
    CHECK(!ts_catalog_valid("{\"schema\":2,\"items\":[]}"));
    CHECK(!ts_catalog_valid("{\"schema\":1,\"items\":[]} trailing"));
    CHECK(!ts_json_parse("[[[[[[[[[0]]]]]]]]]"));
    cJSON* root = ts_json_parse(ts_starter_catalog);
    cJSON* list = cJSON_GetObjectItemCaseSensitive(root, "items");
    cJSON* first = cJSON_GetArrayItem(list, 0);
    TsItem item;
    CHECK(ts_item_parse(first, &item, "test:catalog"));
    const char* bad_names[] = {"../file.mp3", "x/evil.mp3", "x\\evil.mp3", "foo%2fbar.mp3", ".hidden.mp3", "x..mp3", "file.mp3."};
    for(size_t i = 0; i < COUNT_OF(bad_names); ++i) {
        cJSON_ReplaceItemInObjectCaseSensitive(first, "filename", cJSON_CreateString(bad_names[i]));
        CHECK(!ts_item_parse(first, &item, "test:catalog"));
    }
    cJSON_ReplaceItemInObjectCaseSensitive(first, "filename", cJSON_CreateString("arm.fap"));
    CHECK(ts_item_parse(first, &item, "test:catalog") && !ts_item_compatible(&item));
    cJSON_ReplaceItemInObjectCaseSensitive(first, "filename", cJSON_CreateString("good.mp3"));
    CHECK(ts_item_parse(first, &item, "test:catalog") && ts_item_compatible(&item));
    strcpy(item.target, "stm32"); CHECK(!ts_item_compatible(&item));
    cJSON_AddItemToArray(list, cJSON_Duplicate(first, true));
    char* duplicate = cJSON_PrintUnformatted(root); CHECK(!ts_catalog_valid(duplicate)); free(duplicate); cJSON_Delete(root);

    item = s->items[1]; strcpy(item.origin, "https://example.com/catalog.json");
    const char* text = "Educational content\n";
    item.size = (uint32_t)strlen(text); ts_hash(text, strlen(text), item.sha256);
    char path[192]; ts_item_path(&item, path, sizeof(path));
    CHECK(!strncmp(path, TS_ROOT "/files/", strlen(TS_ROOT "/files/")) && !strstr(path, ".."));
    reset_job(s, &item, text); ts_install(s);
    CHECK(s->installed_count == 1 && find(path) && strstr(s->result, "Installed"));
    CHECK(!find(TS_ROOT "/downloads/content.part"));
    size_t old_len = find(path)->len; find(path)->bytes[0] ^= 1;
    reset_job(s, &item, text); ts_install(s);
    CHECK(s->installed_count == 1 && find(path)->len == old_len && strstr(s->result, "preserved"));
    reset_job(s, &item, text); ts_uninstall(s);
    CHECK(s->installed_count == 1 && find(path) && strstr(s->result, "modified"));
    find(path)->bytes[0] ^= 1;
    reset_job(s, &item, text); ts_uninstall(s);
    CHECK(s->installed_count == 0 && !find(path));

    reset_job(s, &item, text); free_space = 10; ts_install(s);
    CHECK(s->installed_count == 0 && strstr(s->result, "insufficient"));
    reset_job(s, &item, "Tampered download\n"); ts_install(s);
    CHECK(s->installed_count == 0 && !find(path));
    reset_job(s, &item, "Xducational content\n"); ts_install(s);
    CHECK(s->installed_count == 0 && strstr(s->result, "SHA-256"));
    reset_job(s, &item, text); http_status = 302; ts_install(s);
    CHECK(s->installed_count == 0 && strstr(s->result, "HTTP 302"));
    reset_job(s, &item, text); http_cancel = true; ts_install(s);
    CHECK(s->installed_count == 0 && !find(path) && strstr(s->result, "Cancelled"));
    reset_job(s, &item, text); write_failure = "installed.json.new"; ts_install(s);
    CHECK(s->installed_count == 0 && !find(path) && strstr(s->result, "rolled back"));
    reset_job(s, &item, text); write_failure = "content.part"; ts_install(s);
    CHECK(s->installed_count == 0 && !find(path) && !find(TS_ROOT "/downloads/content.part"));
    TsItem disguised = item;
    strcpy(disguised.category, "music"); strcpy(disguised.filename, "disguised.mp3");
    const char* elf = "\177ELF executable bytes";
    disguised.size = (uint32_t)strlen(elf); ts_hash(elf, strlen(elf), disguised.sha256);
    char disguised_path[192]; ts_item_path(&disguised, disguised_path, sizeof(disguised_path));
    reset_job(s, &disguised, elf); ts_install(s);
    CHECK(s->installed_count == 0 && !find(disguised_path));
    reset_job(s, &item, text); ts_install(s); CHECK(s->installed_count == 1);
    TsItem update = item; strcpy(update.version, "test-version-2");
    ts_hash("Second version\n", 15, update.sha256); update.size = 15;
    CHECK(ts_is_update(s, &update));
    reset_job(s, &update, "Second version\n"); ts_install(s);
    char updated_path[192]; ts_item_path(&update, updated_path, sizeof(updated_path));
    CHECK(s->installed_count == 1 && find(updated_path) && find(path));
    reset_job(s, &update, "Second version\n"); write_failure = "installed.json.new"; ts_uninstall(s);
    CHECK(s->installed_count == 1 && find(updated_path) && strstr(s->result, "preserved"));
    write_failure = NULL;
    strcpy(s->repos[0], "https://example.com/catalog.json"); s->repo_count = 1; CHECK(ts_save_repos(s));
    char cache[160]; ts_cache_path(s->repos[0], cache, sizeof(cache)); CHECK(ts_write(s, cache, ts_starter_catalog));
    ts_free(s); s = ts_alloc(); current_store = s;
    CHECK(s->repo_count == 1 && s->installed_count == 1 && s->count == 6);
    CHECK(!strcmp(s->installed[0].version, "test-version-2"));
    TsGithub* g = gh_alloc(); CHECK(g != NULL);
    CHECK(gh_repo_valid("tester/resources") && !gh_repo_valid("tester/repo/extra"));
    CHECK(gh_path_valid("folder/Guide notes.md") && !gh_path_valid("folder/../escape.md"));
    CHECK(!gh_path_valid("folder/%2e%2e/escape.md") && !gh_path_valid("/absolute.md"));
    CHECK(gh_destination_valid("/ext/dolphin") && !gh_destination_valid(TS_ROOT "/cache"));
    CHECK(!gh_destination_valid("/ext/folder/../escape") && !gh_destination_valid("C:/sd"));
    CHECK(!gh_destination_valid("/ext/APPS_DATA/TSTORE/cache"));
    char owner_query[81];
    CHECK(gh_owner_query("@denagiu54", owner_query, sizeof(owner_query)) && !strcmp(owner_query, "user:denagiu54 fork:true"));
    CHECK(gh_owner_query("BruceDevices", owner_query, sizeof(owner_query)) && !strcmp(owner_query, "user:BruceDevices fork:true"));
    CHECK(!gh_owner_query("owner/repo", owner_query, sizeof(owner_query)));
    CHECK(!gh_owner_query("name org:other", owner_query, sizeof(owner_query)));
    CHECK(!gh_owner_query("@", owner_query, sizeof(owner_query)));
    CHECK(!gh_owner_query("-bad", owner_query, sizeof(owner_query)));
    CHECK(!gh_owner_query("bad-", owner_query, sizeof(owner_query)));
    CHECK(!gh_owner_query("denagiu54", owner_query, 8));
    g->selected_folder = true;
    const char* all_types[] = {"arm.fap", "firmware.bin", "source.c", "archive.zip", "script.sh", "Makefile", "unknown.custom"};
    for(size_t i = 0; i < COUNT_OF(all_types); ++i) {
        GhNode node = {0}; strcpy(node.path, all_types[i]); node.size = 6;
        CHECK(gh_selected(g, &node));
    }
    CHECK(gh_child("assets", "assets/guide.md") && !gh_child("assets", "assets/nested/guide.md"));
    github_fixture = true; http_status = 200; write_failure = NULL; atomic_store(&s->cancel, false);
    strcpy(g->query, "data files"); g->job = GhSearch; gh_worker(s, g);
    CHECK(g->ok && g->result_count == 1 && !strcmp(g->results[0].name, "tester/resources"));
    strcpy(g->repo, g->results[0].name); g->job = GhTree; gh_worker(s, g);
    CHECK(g->ok && g->node_count == 2 && g->depth == 0 && !strcmp(g->commit, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    strcpy(g->prefix, "assets"); g->depth = 1; strcpy(g->directories[1], "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
    g->job = GhPlan; gh_worker(s, g);
    CHECK(g->ok && g->node_count == 2); /* symlink/traversal entries rejected */
    strcpy(g->selected, "assets"); g->selected_folder = true;
    uint64_t bytes; CHECK(gh_selection_count(g, &bytes) == 2 && bytes == 12);
    strcpy(g->destination, "/ext/downloads/test");
    s->result[0] = 0; g->job = GhCopy; gh_worker(s, g);
    CHECK(g->ok && g->copied == 2 && find("/ext/downloads/test/assets/guide.md"));
    CHECK(find("/ext/downloads/test/assets/run.py") && find(TS_ROOT "/github-downloads.jsonl"));
    File* staged = storage_file_alloc(s->storage);
    CHECK(storage_file_open(staged, TS_ROOT "/downloads/github.part", FSAM_WRITE, FSOM_CREATE_NEW));
    CHECK(storage_file_write(staged, "hello\n", 6) == 6); storage_file_close(staged); storage_file_free(staged);
    CHECK(!gh_publish(s, TS_ROOT "/downloads/github.part", "/ext/downloads/test/assets/guide.md", 6));
    CHECK(!memcmp(find("/ext/downloads/test/assets/guide.md")->bytes, "hello\n", 6));
    write_failure = "failed.md";
    CHECK(!gh_publish(s, TS_ROOT "/downloads/github.part", "/ext/downloads/test/assets/failed.md", 6));
    CHECK(!find("/ext/downloads/test/assets/failed.md")); write_failure = NULL;
    storage_common_remove(s->storage, TS_ROOT "/downloads/github.part");
    s->result[0] = 0; gh_worker(s, g); CHECK(g->ok && g->copied == 0 && g->skipped == 2);
    g->truncated = true; s->result[0] = 0; gh_worker(s, g); CHECK(!g->ok && strstr(s->result, "truncated"));
    gh_free(g);
    ts_free(s);
    for(size_t i = 0; i < COUNT_OF(files); ++i) free(files[i].bytes);
    printf("PASS: %u assertions; real backend, mocked SD/HTTP; Windows BCrypt SHA-256\n", checks);
    return 0;
}
