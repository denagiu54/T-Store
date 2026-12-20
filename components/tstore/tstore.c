#include "tstore.h"
#include "starter_catalog.h"
#include <cJSON.h>
#include <esp_http_client.h>
#include <esp_crt_bundle.h>
#include <mbedtls/sha256.h>
#include <wlan_hal.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define TS_INSTALLED TS_ROOT "/installed.json"
#define TS_REPOS TS_ROOT "/repositories.json"
#define TS_MAX_DOWNLOAD (16 * 1024 * 1024)

/* Bound nesting before calling recursive cJSON parsing on a small embedded stack. */
static cJSON* ts_json_parse(const char* text) {
    if(!text || strlen(text) > TS_JSON_LIMIT) return NULL;
    unsigned depth = 0;
    bool string = false, escape = false;
    for(const unsigned char* p = (const unsigned char*)text; *p; ++p) {
        if(string) {
            if(escape) escape = false;
            else if(*p == '\\') escape = true;
            else if(*p == '"') string = false;
            else if(*p < 32) return NULL;
        } else if(*p == '"') string = true;
        else if(*p == '[' || *p == '{') { if(++depth > 8) return NULL; }
        else if(*p == ']' || *p == '}') { if(!depth) return NULL; --depth; }
    }
    if(depth || string) return NULL;
    return cJSON_ParseWithOpts(text, NULL, true);
}

static void ts_hash(const void* data, size_t size, char out[65]) {
    unsigned char digest[32];
    mbedtls_sha256(data, size, digest, 0);
    for(size_t i = 0; i < 32; ++i) snprintf(out + i * 2, 3, "%02x", digest[i]);
}

static bool ts_token(const char* text, size_t max, bool dot) {
    size_t n = strlen(text);
    if(!n || n > max || text[0] == '.' || strstr(text, "..")) return false;
    for(size_t i = 0; i < n; ++i) {
        unsigned char c = text[i];
        if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (c >= '0' && c <= '9') || c == '_' || c == '-' || (dot && c == '.'))) return false;
    }
    return text[n - 1] != '.';
}

bool ts_url_valid(const char* url) {
    if(!url || strncmp(url, "https://", 8) || strlen(url) >= TS_URL_LEN) return false;
    const char* end = strchr(url + 8, '/');
    if(!end || end == url + 8) return false;
    /* Public DNS names only; no credentials, custom ports, fragments or literal IPs. */
    bool alpha = false, dot = false;
    for(const char* p = url + 8; p < end; ++p) {
        if(isalpha((unsigned char)*p)) alpha = true;
        else if(*p == '.') dot = true;
        else if(!isdigit((unsigned char)*p) && *p != '-') return false;
    }
    if(!alpha || !dot) return false;
    for(const unsigned char* p = (const unsigned char*)url; *p; ++p)
        if(*p <= 32 || *p >= 127 || *p == '\\' || *p == '#' || *p == '@') return false;
    return true;
}

static bool ts_field(const cJSON* o, const char* key, char* out, size_t cap) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, key);
    if(!cJSON_IsString(v) || !v->valuestring[0] || strlen(v->valuestring) >= cap) return false;
    for(const unsigned char* p = (const unsigned char*)v->valuestring; *p; ++p)
        if(*p < 32 || *p == 127) return false; /* No widget markup or embedded lines. */
    strcpy(out, v->valuestring);
    return true;
}

bool ts_item_parse(const void* object, TsItem* item, const char* origin) {
    const cJSON* o = object;
    memset(item, 0, sizeof(*item));
#define FIELD(k) if(!ts_field(o, #k, item->k, sizeof(item->k))) return false
    FIELD(id); FIELD(name); FIELD(category); FIELD(author); FIELD(version);
    FIELD(description); FIELD(license); FIELD(filename); FIELD(sha256);
    FIELD(url); FIELD(source); FIELD(target);
#undef FIELD
    const cJSON* size = cJSON_GetObjectItemCaseSensitive(o, "size");
    if(!cJSON_IsNumber(size) || size->valuedouble < 1 || size->valuedouble > TS_MAX_DOWNLOAD ||
       size->valuedouble != (double)(uint32_t)size->valuedouble) return false;
    item->size = (uint32_t)size->valuedouble;
    item->featured = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "featured"));
    if(!ts_token(item->id, 48, false) || !ts_token(item->filename, 80, true) ||
       !ts_url_valid(item->url) || !ts_url_valid(item->source) || strlen(item->sha256) != 64) return false;
    for(size_t i = 0; i < 64; ++i) {
        if(!isxdigit((unsigned char)item->sha256[i])) return false;
        item->sha256[i] = tolower((unsigned char)item->sha256[i]);
    }
    if(strlen(origin) >= sizeof(item->origin)) return false;
    strcpy(item->origin, origin);
    return true;
}

static const char* ts_extension(const TsItem* item) {
    const char* ext = strrchr(item->filename, '.');
    return ext ? ext : "";
}

bool ts_item_compatible(const TsItem* item) {
    if(strcmp(item->target, TS_TARGET)) return false;
    const char* ext = ts_extension(item);
    if(!strcmp(ext, ".mp3")) return !strcmp(item->category, "music");
    if(!strcmp(ext, ".txt") || !strcmp(ext, ".md"))
        return item->size <= TS_JSON_LIMIT && !strcmp(item->category, "collections");
    return false; /* Includes ARM/ESP .fap, JS, archives, source and unverified themes. */
}

void ts_item_path(const TsItem* item, char* out, size_t cap) {
    char key[65], identity[TS_URL_LEN + 64];
    snprintf(identity, sizeof(identity), "%s:%s", item->origin, item->id);
    ts_hash(identity, strlen(identity), key);
    snprintf(out, cap, TS_ROOT "/files/%.24s-%.64s%s", key, item->sha256, ts_extension(item));
}

int ts_installed_index(TsStore* s, const TsItem* item) {
    for(size_t i = 0; i < s->installed_count; ++i)
        if(!strcmp(s->installed[i].id, item->id) && !strcmp(s->installed[i].origin, item->origin)) return (int)i;
    return -1;
}

bool ts_is_update(TsStore* s, const TsItem* item) {
    int i = ts_installed_index(s, item);
    return i >= 0 && strcmp(item->sha256, s->installed[i].sha256) &&
           strcmp(item->version, s->installed[i].version);
}

char* ts_read(TsStore* s, const char* path, size_t limit) {
    File* file = storage_file_alloc(s->storage);
    char* result = NULL;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(file);
        if(size && size <= limit) {
            result = calloc(1, (size_t)size + 1);
            if(result && storage_file_read(file, result, size) != size) {
                free(result);
                result = NULL;
            }
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    return result;
}

/* Only T-Store metadata is replaced. A retained backup makes failed writes recoverable. */
static bool ts_write(TsStore* s, const char* path, const char* data) {
    char temp[192], backup[192];
    snprintf(temp, sizeof(temp), "%s.new", path);
    snprintf(backup, sizeof(backup), "%s.bak", path);
    storage_common_remove(s->storage, temp);
    File* f = storage_file_alloc(s->storage);
    size_t len = strlen(data);
    bool ok = storage_file_open(f, temp, FSAM_WRITE, FSOM_CREATE_NEW);
    if(ok) ok = storage_file_write(f, data, len) == len && storage_file_sync(f);
    storage_file_close(f);
    storage_file_free(f);
    if(!ok) { storage_common_remove(s->storage, temp); return false; }
    bool exists = storage_file_exists(s->storage, path);
    if(exists) {
        storage_common_remove(s->storage, backup);
        if(storage_common_rename(s->storage, path, backup) != FSE_OK) return false;
    }
    ok = storage_common_rename(s->storage, temp, path) == FSE_OK;
    if(!ok && exists) storage_common_rename(s->storage, backup, path);
    return ok;
}

static char* ts_read_recover(TsStore* s, const char* path) {
    char* data = ts_read(s, path, TS_JSON_LIMIT);
    cJSON* json = ts_json_parse(data);
    if(json) { cJSON_Delete(json); return data; }
    free(data);
    char backup[192];
    snprintf(backup, sizeof(backup), "%s.bak", path);
    return ts_read(s, backup, TS_JSON_LIMIT);
}

static cJSON* ts_item_json(const TsItem* i) {
    cJSON* o = cJSON_CreateObject();
    if(!o) return NULL;
#define ADD(k) if(!cJSON_AddStringToObject(o, #k, i->k)) { cJSON_Delete(o); return NULL; }
    ADD(id); ADD(name); ADD(category); ADD(author); ADD(version); ADD(description);
    ADD(license); ADD(filename); ADD(sha256); ADD(url); ADD(source); ADD(target); ADD(origin);
#undef ADD
    if(!cJSON_AddNumberToObject(o, "size", i->size) || !cJSON_AddBoolToObject(o, "featured", i->featured)) {
        cJSON_Delete(o); return NULL;
    }
    return o;
}

static bool ts_save_installed(TsStore* s) {
    cJSON* array = cJSON_CreateArray();
    if(!array) return false;
    for(size_t i = 0; i < s->installed_count; ++i) {
        cJSON* item = ts_item_json(&s->installed[i]);
        if(!item || !cJSON_AddItemToArray(array, item)) { cJSON_Delete(item); cJSON_Delete(array); return false; }
    }
    char* data = cJSON_PrintUnformatted(array);
    bool ok = data && strlen(data) <= TS_JSON_LIMIT && ts_write(s, TS_INSTALLED, data);
    free(data); cJSON_Delete(array);
    return ok;
}

bool ts_save_repos(TsStore* s) {
    cJSON* array = cJSON_CreateArray();
    if(!array) return false;
    for(size_t i = 0; i < s->repo_count; ++i) {
        cJSON* item = cJSON_CreateString(s->repos[i]);
        if(!item || !cJSON_AddItemToArray(array, item)) { cJSON_Delete(item); cJSON_Delete(array); return false; }
    }
    char* data = cJSON_PrintUnformatted(array);
    bool ok = data && ts_write(s, TS_REPOS, data);
    free(data); cJSON_Delete(array);
    return ok;
}

static bool ts_catalog_valid(const char* text) {
    cJSON* root = ts_json_parse(text);
    if(!root) return false;
    const cJSON* schema = cJSON_GetObjectItemCaseSensitive(root, "schema");
    const cJSON* items = cJSON_GetObjectItemCaseSensitive(root, "items");
    bool ok = cJSON_IsNumber(schema) && schema->valuedouble == 1 && cJSON_IsArray(items) &&
              cJSON_GetArraySize(items) <= TS_MAX_ITEMS;
    TsItem* item = malloc(sizeof(TsItem));
    if(!item) ok = false;
    const cJSON* v;
    if(ok) cJSON_ArrayForEach(v, items) {
        if(!ts_item_parse(v, item, "validation")) { ok = false; break; }
        const cJSON* other;
        cJSON_ArrayForEach(other, items) {
            if(other == v) break;
            if(!strcmp(cJSON_GetObjectItemCaseSensitive(other, "id")->valuestring, item->id)) { ok = false; break; }
        }
        if(!ok) break;
    }
    free(item); cJSON_Delete(root);
    return ok;
}

static void ts_catalog_add(TsStore* s, const char* text, const char* origin) {
    if(!ts_catalog_valid(text)) return;
    cJSON* root = ts_json_parse(text);
    if(!root) return;
    const cJSON* v;
    cJSON_ArrayForEach(v, cJSON_GetObjectItemCaseSensitive(root, "items")) {
        if(s->count == TS_MAX_ITEMS) break;
        if(ts_item_parse(v, &s->items[s->count], origin)) s->count++;
    }
    cJSON_Delete(root);
}

static void ts_cache_path(const char* url, char* path, size_t cap) {
    char hash[65]; ts_hash(url, strlen(url), hash);
    snprintf(path, cap, TS_ROOT "/cache/%.32s.json", hash);
}

static void ts_load_catalogs(TsStore* s) {
    s->count = 0;
    ts_catalog_add(s, ts_starter_catalog, "builtin:starter-v1");
    for(size_t i = 0; i < s->repo_count; ++i) {
        char path[160]; ts_cache_path(s->repos[i], path, sizeof(path));
        char* text = ts_read_recover(s, path);
        if(text) { ts_catalog_add(s, text, s->repos[i]); free(text); }
    }
}

void ts_reload_catalogs(TsStore* s) {
    if(!atomic_load(&s->busy)) ts_load_catalogs(s);
}

TsStore* ts_alloc(void) {
    TsStore* s = calloc(1, sizeof(TsStore));
    if(!s) return NULL;
    s->items = calloc(TS_MAX_ITEMS, sizeof(TsItem));
    s->installed = calloc(TS_MAX_ITEMS, sizeof(TsItem));
    if(!s->items || !s->installed) { free(s->items); free(s->installed); free(s); return NULL; }
    atomic_init(&s->busy, false); atomic_init(&s->cancel, false);
    atomic_init(&s->progress, 0); atomic_init(&s->total, 0);
    s->storage = furi_record_open(RECORD_STORAGE);
    s->offline = false;
    /* No SD insertion/mount/format calls. These paths resolve through existing storage. */
    if(storage_sd_status(s->storage) == FSE_OK) {
        const char* dirs[] = {"/ext/apps_data", TS_ROOT, TS_ROOT "/cache", TS_ROOT "/files", TS_ROOT "/downloads"};
        for(size_t i = 0; i < COUNT_OF(dirs); ++i) storage_common_mkdir(s->storage, dirs[i]);
    }
    char* text = ts_read_recover(s, TS_REPOS);
    cJSON* array = ts_json_parse(text);
    const cJSON* v;
    if(cJSON_IsArray(array)) cJSON_ArrayForEach(v, array) {
        if(s->repo_count < TS_MAX_REPOS && cJSON_IsString(v) && ts_url_valid(v->valuestring))
            strcpy(s->repos[s->repo_count++], v->valuestring);
    }
    cJSON_Delete(array); free(text);
    text = ts_read_recover(s, TS_INSTALLED);
    array = ts_json_parse(text);
    if(cJSON_IsArray(array)) cJSON_ArrayForEach(v, array) {
        const cJSON* origin = cJSON_GetObjectItemCaseSensitive(v, "origin");
        if(s->installed_count < TS_MAX_ITEMS && cJSON_IsString(origin) &&
           ts_item_parse(v, &s->installed[s->installed_count], origin->valuestring) &&
           ts_item_compatible(&s->installed[s->installed_count])) s->installed_count++;
    }
    cJSON_Delete(array); free(text);
    ts_load_catalogs(s);
    return s;
}

void ts_free(TsStore* s) {
    if(!s) return;
    atomic_store(&s->cancel, true);
    while(atomic_load(&s->busy)) furi_delay_ms(20);
    furi_record_close(RECORD_STORAGE);
    free(s->items); free(s->installed); free(s);
}

/* Runs exclusively on a real FreeRTOS task: ESP TLS needs task-local storage. */
static bool ts_download(TsStore* s, const char* url, File* file, char* memory, uint32_t limit,
                        uint32_t exact, const char* expected) {
    if(!ts_url_valid(url)) return false;
    esp_http_client_config_t config = {
        .url = url, .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 5000, .buffer_size = 4096,
        .disable_auto_redirect = true, .keep_alive_enable = false,
        .user_agent = "T-Store/1 ESP32-S3",
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if(!client) { snprintf(s->result, sizeof(s->result), "HTTP allocation failed"); return false; }
    bool ok = false;
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    mbedtls_sha256_starts(&sha, 0);
    unsigned char* buffer = malloc(4096);
    uint32_t length = 0;
    do {
        if(!buffer) break;
        if(esp_http_client_open(client, 0) != ESP_OK) {
            snprintf(s->result, sizeof(s->result), "HTTPS failed. Check Wi-Fi, clock and certificate."); break;
        }
        int64_t content_length = esp_http_client_fetch_headers(client);
        int status = esp_http_client_get_status_code(client);
        if(status != 200) { snprintf(s->result, sizeof(s->result), "HTTP %d (redirects rejected)", status); break; }
        if(content_length > limit || (exact && content_length > 0 && content_length != exact)) {
            snprintf(s->result, sizeof(s->result), "Unexpected download size"); break;
        }
        atomic_store(&s->total, exact ? exact : (content_length > 0 ? content_length : limit));
        bool read_ok = true;
        while(!atomic_load(&s->cancel)) {
            int n = esp_http_client_read(client, (char*)buffer, 4096);
            if(n < 0) { read_ok = false; break; }
            if(n == 0) {
                read_ok = esp_http_client_is_complete_data_received(client);
                break;
            }
            if((uint32_t)n > limit - length) { read_ok = false; break; }
            if(file && storage_file_write(file, buffer, n) != (size_t)n) { read_ok = false; break; }
            if(memory) memcpy(memory + length, buffer, n);
            mbedtls_sha256_update(&sha, buffer, n);
            length += n;
            atomic_store(&s->progress, length);
        }
        if(atomic_load(&s->cancel)) { snprintf(s->result, sizeof(s->result), "Cancelled"); break; }
        if(!read_ok || !length || (exact && length != exact)) {
            snprintf(s->result, sizeof(s->result), "Incomplete or oversized download"); break;
        }
        unsigned char digest[32]; char hex[65];
        mbedtls_sha256_finish(&sha, digest);
        for(size_t i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
        if(expected && strcmp(hex, expected)) {
            snprintf(s->result, sizeof(s->result), "SHA-256 mismatch; file rejected"); break;
        }
        if(memory) memory[length] = 0;
        ok = true;
    } while(false);
    free(buffer); mbedtls_sha256_free(&sha);
    esp_http_client_close(client); esp_http_client_cleanup(client);
    return ok;
}

static bool ts_file_valid(TsStore* s, const char* path, const TsItem* item) {
    File* f = storage_file_alloc(s->storage);
    bool ok = storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING);
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha); mbedtls_sha256_starts(&sha, 0);
    unsigned char buf[1024], digest[32];
    char hex[65]; uint32_t total = 0;
    if(ok) ok = storage_file_size(f) == item->size;
    bool mp3 = !strcmp(ts_extension(item), ".mp3");
    while(ok && total < item->size) {
        size_t n = storage_file_read(f, buf, sizeof(buf));
        if(!n) { ok = false; break; }
        if(total == 0 && mp3 && !(n >= 3 && (!memcmp(buf, "ID3", 3) ||
           (buf[0] == 0xff && (buf[1] & 0xe0) == 0xe0)))) ok = false;
        if(!mp3) for(size_t i = 0; i < n; ++i)
            if((buf[i] < 32 && buf[i] != '\n' && buf[i] != '\r' && buf[i] != '\t') || buf[i] == 127) ok = false;
        mbedtls_sha256_update(&sha, buf, n);
        total += n;
    }
    mbedtls_sha256_finish(&sha, digest); mbedtls_sha256_free(&sha);
    for(size_t i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    storage_file_close(f); storage_file_free(f);
    return ok && total == item->size && !strcmp(hex, item->sha256);
}

bool ts_transfer(TsStore* s, const char* url, File* file, char* memory, uint32_t limit, uint32_t exact) {
    return ts_download(s, url, file, memory, limit, exact, NULL);
}

static void ts_install(TsStore* s) {
    TsItem* item = &s->pending;
    if(!ts_item_compatible(item)) { snprintf(s->result, sizeof(s->result), "Unsupported format or target"); return; }
    int existing = ts_installed_index(s, item);
    if(existing < 0 && s->installed_count >= TS_MAX_ITEMS) {
        snprintf(s->result, sizeof(s->result), "Installed database full"); return;
    }
    uint64_t total, available;
    if(storage_common_fs_info(s->storage, "/ext", &total, &available) != FSE_OK ||
       available < (uint64_t)item->size + 256 * 1024) {
        snprintf(s->result, sizeof(s->result), "SD unavailable or insufficient space"); return;
    }
    char path[192], old_path[192] = {0};
    ts_item_path(item, path, sizeof(path));
    TsItem* old = malloc(sizeof(TsItem));
    if(!old) return;
    if(existing >= 0) { *old = s->installed[existing]; ts_item_path(old, old_path, sizeof(old_path)); }
    const char* temp = TS_ROOT "/downloads/content.part";
    storage_common_remove(s->storage, temp);
    File* f = storage_file_alloc(s->storage);
    bool ok = storage_file_open(f, temp, FSAM_WRITE, FSOM_CREATE_NEW);
    if(ok) ok = ts_download(s, item->url, f, NULL, item->size, item->size, item->sha256);
    if(ok) ok = storage_file_sync(f);
    storage_file_close(f); storage_file_free(f);
    bool created = false;
    if(ok) ok = ts_file_valid(s, temp, item);
    if(ok && atomic_load(&s->cancel)) { ok = false; snprintf(s->result, sizeof(s->result), "Cancelled"); }
    if(ok) {
        if(storage_file_exists(s->storage, path)) {
            ok = ts_file_valid(s, path, item); /* Never replace an existing file, even inside T-Store. */
            if(!ok) snprintf(s->result, sizeof(s->result), "Existing file differs; preserved");
        } else {
            ok = storage_common_rename(s->storage, temp, path) == FSE_OK;
            created = ok;
        }
    }
    if(ok) {
        size_t slot = existing < 0 ? s->installed_count++ : (size_t)existing;
        s->installed[slot] = *item;
        ok = ts_save_installed(s);
        if(!ok) {
            if(existing < 0) s->installed_count--; else s->installed[slot] = *old;
            if(created) storage_common_remove(s->storage, path);
            snprintf(s->result, sizeof(s->result), "Receipt save failed; install rolled back");
        } else {
            /* Keep prior versions: never delete modified files as part of an update. */
            snprintf(s->result, sizeof(s->result), "Installed. SHA-256 verified.%s", old_path[0] ? " Prior version retained." : "");
        }
    } else if(!s->result[0]) snprintf(s->result, sizeof(s->result), "Install failed; existing files preserved");
    storage_common_remove(s->storage, temp);
    free(old);
}

static void ts_uninstall(TsStore* s) {
    int slot = ts_installed_index(s, &s->pending);
    if(slot < 0) return;
    char path[192]; ts_item_path(&s->pending, path, sizeof(path));
    bool exists = storage_file_exists(s->storage, path);
    if(exists && !ts_file_valid(s, path, &s->pending)) {
        snprintf(s->result, sizeof(s->result), "File modified; uninstall refused to preserve it"); return;
    }
    TsItem* old = malloc(sizeof(TsItem));
    if(!old) return;
    *old = s->installed[slot];
    s->installed[slot] = s->installed[--s->installed_count];
    if(!ts_save_installed(s)) {
        s->installed[s->installed_count++] = s->installed[slot];
        s->installed[slot] = *old;
        snprintf(s->result, sizeof(s->result), "Receipt save failed; file preserved");
    } else if(exists && storage_common_remove(s->storage, path) != FSE_OK) {
        snprintf(s->result, sizeof(s->result), "Receipt removed; file could not be deleted");
    } else snprintf(s->result, sizeof(s->result), "Uninstalled (previous versions retained)");
    free(old);
}

static void ts_worker(void* ctx) {
    TsStore* s = ctx;
    s->result[0] = 0;
    if(s->job != TsJobUninstall && (s->offline || !wlan_hal_is_connected())) {
        snprintf(s->result, sizeof(s->result), "Offline. Connect with WiFi first. Cached catalogs remain available.");
    } else if(s->job == TsJobInstall) ts_install(s);
    else if(s->job == TsJobUninstall) ts_uninstall(s);
    else if(s->job == TsJobGithub && s->external_job) s->external_job(s, s->external_context);
    else {
        size_t successes = 0;
        for(size_t i = 0; i < s->repo_count && !atomic_load(&s->cancel); ++i) {
            char* data = calloc(1, TS_JSON_LIMIT + 1);
            atomic_store(&s->progress, 0);
            if(!data) break;
            if(ts_download(s, s->repos[i], NULL, data, TS_JSON_LIMIT, 0, NULL)) {
                char path[160]; ts_cache_path(s->repos[i], path, sizeof(path));
                if(ts_catalog_valid(data) && ts_write(s, path, data)) successes++;
                else snprintf(s->result, sizeof(s->result), "Invalid catalog or SD write failed");
            }
            free(data);
        }
        ts_load_catalogs(s);
        if(!s->result[0]) snprintf(s->result, sizeof(s->result), "Refreshed %u/%u repositories. %u catalog items.",
            (unsigned)successes, (unsigned)s->repo_count, (unsigned)s->count);
    }
    /* Release is the final access to s; the UI may free it after observing false. */
    if(!s->result[0]) snprintf(s->result, sizeof(s->result), "Operation failed (memory or storage unavailable)");
    atomic_store(&s->busy, false);
    vTaskDelete(NULL);
}

bool ts_start(TsStore* s, TsJob job, const TsItem* item) {
    if(atomic_load(&s->busy)) return false;
    s->job = job;
    if(item) s->pending = *item;
    atomic_store(&s->cancel, false); atomic_store(&s->progress, 0); atomic_store(&s->total, 0);
    atomic_store(&s->busy, true);
    if(xTaskCreate(ts_worker, "TStoreHTTP", 12288, s, 4, NULL) != pdPASS) {
        snprintf(s->result, sizeof(s->result), "Not enough internal RAM for network worker");
        atomic_store(&s->busy, false); return false;
    }
    return true;
}
