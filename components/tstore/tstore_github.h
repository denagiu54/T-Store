#pragma once
#include "tstore.h"
#define GH_MAX_NODES 1024
#define GH_PATH 192
#define GH_RESULTS 12
typedef struct { char name[160], description[240]; } GhRepo;
typedef struct { char path[GH_PATH], sha[41]; uint32_t size; bool folder; } GhNode;
typedef enum {GhSearch, GhTree, GhBrowse, GhPlan, GhCopy} GhJob;
typedef struct {
    GhRepo results[GH_RESULTS];
    size_t result_count, node_count;
    GhNode* nodes;
    char query[81], repo[160], commit[41], prefix[GH_PATH];
    char selected[GH_PATH], destination[GH_PATH];
    unsigned search_page;
    uint32_t search_total;
    GhJob job;
    bool ok, truncated, selected_folder;
    unsigned copied, skipped;
    char directories[32][41];
    unsigned depth;
} TsGithub;
TsGithub* gh_alloc(void);
void gh_free(TsGithub* g);
bool gh_start(TsStore* s, TsGithub* g, GhJob job);
bool gh_repo_valid(const char* repo);
bool gh_path_valid(const char* path);
bool gh_destination_valid(const char* path);
bool gh_owner_query(const char* owner, char* output, size_t capacity);
bool gh_child(const char* prefix, const char* path);
bool gh_selected(const TsGithub* g, const GhNode* node);
unsigned gh_selection_count(TsGithub* g, uint64_t* bytes);
