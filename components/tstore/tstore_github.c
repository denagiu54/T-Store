#include "tstore_github.h"
#include <cJSON.h>
#include <mbedtls/sha256.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define GH_JSON_LIMIT (512 * 1024)
#define GH_FILE_LIMIT (16 * 1024 * 1024)

bool gh_path_valid(const char* path) {
    size_t length = strlen(path), segment = 0;
    if(!length || length >= GH_PATH || path[0] == '/' || path[length - 1] == '/') return false;
    for(size_t i = 0; i <= length; ++i) {
        unsigned char c = path[i];
        if(c == '/' || !c) {
            if(!segment || path[i - 1] == ' ' || path[i - 1] == '.') return false;
            segment = 0;
        } else {
            if(!segment && (c == '.' || c == ' ')) return false;
            if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 (c >= '0' && c <= '9') || strchr(" ._-()", c))) return false;
            if(++segment > 80) return false;
        }
    }
    return true;
}

bool gh_repo_valid(const char* repo) {
    if(!gh_path_valid(repo) || strlen(repo) >= 150) return false;
    const char* slash = strchr(repo, '/');
    if(!slash || strchr(slash + 1, '/')) return false;
    for(const char* p = repo; *p; ++p) if(!isalnum((unsigned char)*p) && !strchr("/._-", *p)) return false;
    return true;
}

bool gh_destination_valid(const char* path) {
    if(strncmp(path, "/ext/", 5) || strlen(path) >= GH_PATH - 82 || !gh_path_valid(path + 5)) return false;
    /* Never permit the browser to modify its own metadata/cache/temp directory. */
    return strncasecmp(path, TS_ROOT, strlen(TS_ROOT)) != 0;
}

bool gh_owner_query(const char* owner, char* output, size_t capacity) {
    if(!owner || !output || !capacity) return false;
    output[0] = 0;
    if(*owner == '@') owner++;
    size_t length = strlen(owner);
    if(!length || length > 39 || owner[0] == '-' || owner[length - 1] == '-') return false;
    for(size_t i = 0; i < length; ++i) {
        unsigned char c = owner[i];
        if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (c >= '0' && c <= '9') || c == '-')) return false;
    }
    if(length + sizeof("user: fork:true") > capacity) return false;
    snprintf(output, capacity, "user:%s fork:true", owner);
    return true;
}

bool gh_child(const char* prefix, const char* path) {
    size_t n = strlen(prefix);
    if(n && (strncmp(prefix, path, n) || path[n] != '/')) return false;
    const char* rest = path + n + (n ? 1 : 0);
    return *rest && !strchr(rest, '/');
}

bool gh_selected(const TsGithub* g, const GhNode* node) {
    if(node->folder || !gh_path_valid(node->path)) return false;
    if(!g->selected_folder) return !strcmp(node->path, g->selected);
    size_t n = strlen(g->selected);
    return !n || (!strncmp(node->path, g->selected, n) && node->path[n] == '/');
}

unsigned gh_selection_count(TsGithub* g, uint64_t* bytes) {
    unsigned count = 0; *bytes = 0;
    for(size_t i = 0; i < g->node_count; ++i) if(gh_selected(g, &g->nodes[i])) {
        ++count; *bytes += g->nodes[i].size;
    }
    return count;
}

TsGithub* gh_alloc(void) {
    TsGithub* g = calloc(1, sizeof(TsGithub));
    if(g) { g->nodes = calloc(GH_MAX_NODES, sizeof(GhNode)); if(!g->nodes) { free(g); return NULL; } g->search_page = 1; }
    return g;
}
void gh_free(TsGithub* g) { if(g) { free(g->nodes); free(g); } }

static bool gh_encode(const char* in, char* out, size_t cap, bool slash) {
    size_t n = 0;
    for(const unsigned char* p = (const unsigned char*)in; *p; ++p) {
        if(isalnum(*p) || strchr("-._~", *p) || (slash && *p == '/')) {
            if(n + 1 >= cap) return false;
            out[n++] = *p;
        } else {
            if(n + 3 >= cap) return false;
            snprintf(out + n, cap - n, "%%%02X", *p); n += 3;
        }
    }
    out[n] = 0; return true;
}

static cJSON* gh_json(TsStore* s, const char* url) {
    char* text = calloc(1, GH_JSON_LIMIT + 1);
    if(!text) return NULL;
    bool ok = ts_transfer(s, url, NULL, text, GH_JSON_LIMIT, 0);
    /* GitHub objects are shallow; reject excessive recursion before cJSON. */
    unsigned depth = 0; bool quoted = false, escape = false;
    for(size_t i = 0; ok && text[i]; ++i) {
        char c = text[i];
        if(quoted) { if(escape) escape = false; else if(c == '\\') escape = true; else if(c == '"') quoted = false; }
        else if(c == '"') quoted = true;
        else if(c == '{' || c == '[') { if(++depth > 12) ok = false; }
        else if(c == '}' || c == ']') { if(!depth) ok = false; else --depth; }
    }
    cJSON* root = ok && !depth && !quoted ? cJSON_ParseWithOpts(text, NULL, true) : NULL;
    free(text); return root;
}

static const char* gh_string(const cJSON* o, const char* key) {
    const cJSON* value = cJSON_GetObjectItemCaseSensitive(o, key);
    return cJSON_IsString(value) ? value->valuestring : "";
}

static void gh_search(TsStore* s, TsGithub* g) {
    char encoded[250], url[TS_URL_LEN];
    if(!gh_encode(g->query, encoded, sizeof(encoded), false)) return;
    snprintf(url, sizeof(url), "https://api.github.com/search/repositories?q=%s&per_page=12&page=%u", encoded, g->search_page);
    cJSON* root = gh_json(s, url);
    if(!root) return;
    const cJSON* items = cJSON_GetObjectItemCaseSensitive(root, "items");
    const cJSON* total = cJSON_GetObjectItemCaseSensitive(root, "total_count");
    if(!cJSON_IsArray(items)) { cJSON_Delete(root); return; }
    g->result_count = 0;
    g->search_total = cJSON_IsNumber(total) && total->valuedouble > 0 ? (uint32_t)total->valuedouble : 0;
    const cJSON* item;
    cJSON_ArrayForEach(item, items) {
        const char* name = gh_string(item, "full_name");
        if(g->result_count == GH_RESULTS) break;
        if(!gh_repo_valid(name)) continue;
        GhRepo* r = &g->results[g->result_count++];
        snprintf(r->name, sizeof(r->name), "%s", name);
        snprintf(r->description, sizeof(r->description), "%.239s", gh_string(item, "description"));
        for(char* p = r->description; *p; ++p) if((unsigned char)*p < 32) *p = ' ';
    }
    g->ok = true;
    cJSON_Delete(root);
}

static bool gh_sha_valid(const char* sha) {
    if(strlen(sha) != 40) return false;
    for(size_t i = 0; i < 40; ++i) if(!isxdigit((unsigned char)sha[i])) return false;
    return true;
}

static void gh_directory(TsStore* s, TsGithub* g, bool recursive) {
    if(!gh_repo_valid(g->repo) || g->depth >= COUNT_OF(g->directories) || !gh_sha_valid(g->directories[g->depth])) return;
    char url[TS_URL_LEN];
    snprintf(url, sizeof(url), "https://api.github.com/repos/%s/git/trees/%s%s",
        g->repo, g->directories[g->depth], recursive ? "?recursive=1" : "");
    cJSON* root = gh_json(s, url); if(!root) return;
    const cJSON* tree = cJSON_GetObjectItemCaseSensitive(root, "tree");
    if(!cJSON_IsArray(tree)) { cJSON_Delete(root); return; }
    g->node_count = 0;
    g->truncated = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "truncated"));
    const cJSON* item;
    cJSON_ArrayForEach(item, tree) {
        const char* path = gh_string(item, "path");
        const char* type = gh_string(item, "type");
        const char* mode = gh_string(item, "mode");
        const char* sha = gh_string(item, "sha");
        bool folder = !strcmp(type, "tree");
        if(!folder && (strcmp(type, "blob") || (strcmp(mode, "100644") && strcmp(mode, "100755")))) continue;
        if(!gh_path_valid(path) || !gh_sha_valid(sha)) continue;
        char full[GH_PATH];
        int n = snprintf(full, sizeof(full), "%s%s%s", g->prefix, g->prefix[0] ? "/" : "", path);
        if(n < 0 || (size_t)n >= sizeof(full) || !gh_path_valid(full)) continue;
        if(g->node_count == GH_MAX_NODES) { g->truncated = true; break; }
        const cJSON* size = cJSON_GetObjectItemCaseSensitive(item, "size");
        if(!folder && (!cJSON_IsNumber(size) || size->valuedouble < 1 || size->valuedouble > GH_FILE_LIMIT)) continue;
        GhNode* node = &g->nodes[g->node_count++];
        strcpy(node->path, full); strcpy(node->sha, sha);
        node->folder = folder; node->size = folder ? 0 : (uint32_t)size->valuedouble;
    }
    g->ok = true;
    cJSON_Delete(root);
}

static void gh_tree(TsStore* s, TsGithub* g) {
    if(!gh_repo_valid(g->repo)) return;
    char url[TS_URL_LEN], branch[150];
    snprintf(url, sizeof(url), "https://api.github.com/repos/%s", g->repo);
    cJSON* root = gh_json(s, url);
    if(!root) return;
    bool ok = gh_encode(gh_string(root, "default_branch"), branch, sizeof(branch), false);
    cJSON_Delete(root);
    if(!ok || !branch[0]) return;
    snprintf(url, sizeof(url), "https://api.github.com/repos/%s/git/ref/heads/%s", g->repo, branch);
    root = gh_json(s, url); if(!root) return;
    const char* sha = gh_string(cJSON_GetObjectItemCaseSensitive(root, "object"), "sha");
    ok = strlen(sha) == 40;
    for(size_t i = 0; ok && i < 40; ++i) if(!isxdigit((unsigned char)sha[i])) ok = false;
    if(ok) strcpy(g->commit, sha);
    cJSON_Delete(root); if(!ok) return;
    g->prefix[0] = 0; g->depth = 0; strcpy(g->directories[0], g->commit);
    gh_directory(s, g, false);
}

static bool gh_mkdirs(TsStore* s, const char* path) {
    char copy[384]; snprintf(copy, sizeof(copy), "%s", path);
    for(char* p = copy + 5; *p; ++p) if(*p == '/') {
        *p = 0; FS_Error error = storage_common_mkdir(s->storage, copy); *p = '/';
        if(error != FSE_OK && error != FSE_EXIST) return false;
    }
    return true;
}

static bool gh_receipt(TsStore* s, File* file, const char* path, const char* repo, const char* commit) {
    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) { storage_file_close(file); return false; }
    mbedtls_sha256_context sha; mbedtls_sha256_init(&sha); mbedtls_sha256_starts(&sha, 0);
    unsigned char buffer[1024], digest[32]; size_t n; uint64_t read = 0, expected = storage_file_size(file);
    while((n = storage_file_read(file, buffer, sizeof(buffer)))) { mbedtls_sha256_update(&sha, buffer, n); read += n; }
    mbedtls_sha256_finish(&sha, digest); mbedtls_sha256_free(&sha);
    storage_file_close(file);
    if(read != expected) return false;
    char hex[65]; for(size_t i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    cJSON* record = cJSON_CreateObject();
    if(!record) return false;
    cJSON_AddStringToObject(record, "path", path); cJSON_AddStringToObject(record, "repo", repo);
    cJSON_AddStringToObject(record, "commit", commit); cJSON_AddStringToObject(record, "sha256", hex);
    char* text = cJSON_PrintUnformatted(record); cJSON_Delete(record);
    bool ok = text && storage_file_open(file, TS_ROOT "/github-downloads.jsonl", FSAM_WRITE, FSOM_OPEN_APPEND);
    if(ok) ok = storage_file_write(file, text, strlen(text)) == strlen(text) && storage_file_write(file, "\n", 1) == 1 && storage_file_sync(file);
    storage_file_close(file); free(text); return ok;
}

static bool gh_publish(TsStore* s, const char* temp, const char* destination, uint32_t size) {
    /* This port's common_rename removes an existing destination before copying.
     * CREATE_NEW is essential here to preserve user files even in a race. */
    File* input = storage_file_alloc(s->storage);
    File* output = storage_file_alloc(s->storage);
    bool ok = storage_file_open(input, temp, FSAM_READ, FSOM_OPEN_EXISTING);
    bool created = false;
    if(ok) { created = storage_file_open(output, destination, FSAM_WRITE, FSOM_CREATE_NEW); ok = created; }
    uint32_t copied = 0; unsigned char buffer[1024];
    while(ok && copied < size) {
        if(atomic_load(&s->cancel)) { ok = false; break; }
        size_t n = storage_file_read(input, buffer, sizeof(buffer));
        if(!n || storage_file_write(output, buffer, n) != n) { ok = false; break; }
        copied += n;
    }
    if(ok) ok = copied == size && storage_file_sync(output);
    storage_file_close(input); storage_file_close(output);
    storage_file_free(input); storage_file_free(output);
    if(!ok && created) storage_common_remove(s->storage, destination);
    return ok;
}

static void gh_copy(TsStore* s, TsGithub* g) {
    if(!gh_destination_valid(g->destination) || !gh_repo_valid(g->repo) ||
       (g->selected[0] && !gh_path_valid(g->selected)) || strlen(g->commit) != 40) return;
    if(g->truncated && g->selected_folder) {
        snprintf(s->result, sizeof(s->result), "Repository listing truncated. Choose an individual file."); return;
    }
    uint64_t needed, capacity, available;
    unsigned count = gh_selection_count(g, &needed);
    if(!count) { snprintf(s->result, sizeof(s->result), "No files selected within the path and size limits."); return; }
    uint32_t largest = 0;
    for(size_t i = 0; i < g->node_count; ++i)
        if(gh_selected(g, &g->nodes[i]) && g->nodes[i].size > largest) largest = g->nodes[i].size;
    if(storage_common_fs_info(s->storage, "/ext", &capacity, &available) != FSE_OK || available < needed + largest + 262144) {
        snprintf(s->result, sizeof(s->result), "SD unavailable or insufficient space"); return;
    }
    const char* relative_base = strrchr(g->selected, '/');
    size_t strip = relative_base ? (size_t)(relative_base - g->selected + 1) : 0;
    File* file = storage_file_alloc(s->storage);
    g->copied = g->skipped = 0;
    bool failed = false;
    for(size_t i = 0; i < g->node_count && !atomic_load(&s->cancel); ++i) {
        GhNode* node = &g->nodes[i];
        if(!gh_selected(g, node)) continue;
        char destination[384], encoded[GH_PATH * 3], url[TS_URL_LEN];
        snprintf(destination, sizeof(destination), "%s/%s", g->destination, node->path + strip);
        if(storage_common_exists(s->storage, destination)) { g->skipped++; continue; }
        if(!gh_encode(node->path, encoded, sizeof(encoded), true)) { failed = true; break; }
        int length = snprintf(url, sizeof(url), "https://raw.githubusercontent.com/%s/%s/%s", g->repo, g->commit, encoded);
        if(length < 0 || (size_t)length >= sizeof(url)) { failed = true; break; }
        const char* temp = TS_ROOT "/downloads/github.part";
        storage_common_remove(s->storage, temp);
        bool ok = storage_file_open(file, temp, FSAM_WRITE, FSOM_CREATE_NEW);
        atomic_store(&s->progress, 0);
        if(ok) ok = ts_transfer(s, url, file, NULL, node->size, node->size);
        if(ok) ok = storage_file_sync(file);
        storage_file_close(file);
        if(atomic_load(&s->cancel)) ok = false;
        if(ok) ok = gh_mkdirs(s, destination);
        /* Existing destinations are always skipped; no existing user file is overwritten. */
        if(ok && storage_common_exists(s->storage, destination)) { g->skipped++; storage_common_remove(s->storage, temp); continue; }
        if(ok) ok = gh_publish(s, temp, destination, node->size);
        storage_common_remove(s->storage, temp);
        if(!ok) { failed = true; break; }
        g->copied++;
        if(!gh_receipt(s, file, destination, g->repo, g->commit)) {
            snprintf(s->result, sizeof(s->result), "Copied %u file(s), but download log failed. Files retained.", g->copied); failed = true; break;
        }
    }
    storage_file_free(file);
    g->ok = !failed && !atomic_load(&s->cancel);
    if(!s->result[0] || g->ok) snprintf(s->result, sizeof(s->result), "%s: %u copied, %u existing files skipped. Earlier copies remain on cancellation.",
        atomic_load(&s->cancel) ? "Cancelled" : failed ? "Stopped" : "Complete", g->copied, g->skipped);
}

static void gh_worker(TsStore* s, void* context) {
    TsGithub* g = context; g->ok = false;
    if(g->job == GhSearch) gh_search(s, g);
    else if(g->job == GhTree) gh_tree(s, g);
    else if(g->job == GhBrowse || g->job == GhPlan) gh_directory(s, g, g->job == GhPlan);
    else gh_copy(s, g);
    if(!g->ok && !s->result[0]) snprintf(s->result, sizeof(s->result), "GitHub response invalid or too large. Public API limits may apply.");
}

bool gh_start(TsStore* s, TsGithub* g, GhJob job) {
    if(atomic_load(&s->busy)) return false;
    g->job = job; g->ok = false;
    s->external_job = gh_worker; s->external_context = g;
    return ts_start(s, TsJobGithub, NULL);
}
