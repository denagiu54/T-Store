#include "tstore.h"
#include "tstore_github.h"
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/modules/text_input.h>
#include <gui/modules/text_box.h>
#include <gui/modules/loading.h>
#include <loader/loader.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

enum {TsViewMenu, TsViewWidget, TsViewKeyboard, TsViewText, TsViewLoading};
typedef enum {TsHome, TsList, TsRepos, TsRepoActions, TsSettings, TsItemActions,
              TsGithubResults, TsGithubTree} TsScreen;
enum {TsNextPage = 1000, TsPrevPage, TsRefresh, TsAddRepo, TsEditRepo, TsRemoveRepo,
      TsInstall, TsRemove, TsOpen, TsDetails, TsOffline, TsInfo, TsSaveText = 2000,
      TsConfirm, TsButtonBack, TsButtonMore};
enum {TsGhSearch = 3000, TsGhOpen, TsGhDestination, TsGhFolder, TsGhNext, TsGhPrev, TsGhCopy, TsGhOwner};
typedef enum {TsEditCatalog, TsEditGhSearch, TsEditGhRepo, TsEditGhDestination, TsEditGhOwner} TsEdit;

static const char* const ts_categories[] = {
    "Featured", "Search catalogs", "Applications", "Games", "Themes", "Animations",
    "Music and Sounds", "File Collections", "Installed", "Updates",
    "Repository Manager", "Settings",
};
static const char* const ts_category_ids[] = {
    "", "", "applications", "games", "themes", "animations", "music", "collections",
};

typedef struct {
    TsStore* store;
    TsGithub* github;
    Gui* gui;
    ViewDispatcher* dispatcher;
    Submenu* menu;
    Widget* widget;
    TextInput* keyboard;
    TextBox* text_box;
    Loading* loading;
    TsScreen screen;
    size_t category, page, selected_repo;
    TsItem* selected;
    char input[TS_URL_LEN], search[81];
    char* preview;
    char launch_path[192];
    bool editing_repo, waiting, detail, confirming, deleting_repo, transient;
    TsJob confirm_job;
    TsEdit edit;
    bool github_wait, github_confirm;
} TsApp;

static void ts_menu_build(TsApp* a);
static void ts_detail(TsApp* a);
static void ts_gh_start(TsApp* a, GhJob job);

static void ts_select(void* ctx, uint32_t index) {
    TsApp* a = ctx;
    view_dispatcher_send_custom_event(a->dispatcher, index);
}

static void ts_button(GuiButtonType button, InputType type, void* ctx) {
    if(type != InputTypeShort) return;
    TsApp* a = ctx;
    uint32_t event = button == GuiButtonTypeCenter ? TsConfirm :
                     button == GuiButtonTypeRight ? TsButtonMore : TsButtonBack;
    view_dispatcher_send_custom_event(a->dispatcher, event);
}

static void ts_message(TsApp* a, const char* title, const char* text) {
    a->transient = true;
    widget_reset(a->widget);
    widget_add_string_element(a->widget, 0, 0, AlignLeft, AlignTop, FontPrimary, title);
    widget_add_text_scroll_element(a->widget, 0, 14, 128, 35, text);
    widget_add_button_element(a->widget, GuiButtonTypeLeft, "Back", ts_button, a);
    a->detail = a->confirming = false;
    a->github_confirm = false;
    view_dispatcher_switch_to_view(a->dispatcher, TsViewWidget);
}

static bool ts_contains(const char* haystack, const char* needle) {
    if(!needle[0]) return true;
    for(; *haystack; ++haystack) {
        const char* h = haystack; const char* n = needle;
        while(*h && *n && tolower((unsigned char)*h) == tolower((unsigned char)*n)) { ++h; ++n; }
        if(!*n) return true;
    }
    return false;
}

static bool ts_match(TsApp* a, const TsItem* item) {
    if(a->category == 0) return item->featured;
    if(a->category == 1) return ts_contains(item->name, a->search) ||
        ts_contains(item->description, a->search) || ts_contains(item->author, a->search);
    if(a->category == 9) return ts_is_update(a->store, item);
    if(a->category < 8) return !strcmp(item->category, ts_category_ids[a->category]);
    return true;
}

static void ts_menu_add(TsApp* a, const char* label, uint32_t index) {
    submenu_add_item(a->menu, label, index, ts_select, a);
}

static void ts_menu_build(TsApp* a) {
    a->transient = false;
    a->deleting_repo = false;
    a->detail = a->confirming = false;
    a->github_confirm = false;
    submenu_reset(a->menu);
    switch(a->screen) {
    case TsHome:
        submenu_set_header(a->menu, "T-Store");
        ts_menu_add(a, "Search GitHub", TsGhSearch);
        ts_menu_add(a, "Search by owner", TsGhOwner);
        ts_menu_add(a, "Open GitHub owner/repo", TsGhOpen);
        ts_menu_add(a, "Choose SD destination", TsGhDestination);
        for(size_t i = 0; i < COUNT_OF(ts_categories); ++i) ts_menu_add(a, ts_categories[i], i);
        break;
    case TsList: {
        char title[80];
        snprintf(title, sizeof(title), "%s / %u", ts_categories[a->category], (unsigned)a->page + 1);
        submenu_set_header(a->menu, title);
        TsItem* items = a->category == 8 ? a->store->installed : a->store->items;
        size_t count = a->category == 8 ? a->store->installed_count : a->store->count;
        size_t matched = 0, shown = 0;
        for(size_t i = 0; i < count; ++i) {
            if(!ts_match(a, &items[i])) continue;
            size_t pos = matched++;
            if(pos < a->page * 8 || shown >= 8) continue;
            char label[100];
            snprintf(label, sizeof(label), "%s%s", ts_item_compatible(&items[i]) ? "" : "[Unsupported] ", items[i].name);
            ts_menu_add(a, label, i);
            shown++;
        }
        if(a->page) ts_menu_add(a, "Previous page", TsPrevPage);
        if(matched > (a->page + 1) * 8) ts_menu_add(a, "Next page", TsNextPage);
        if(!matched) ts_menu_add(a, "No verified entries - details", TsInfo);
        if(a->category == 9) ts_menu_add(a, "Check repositories", TsRefresh);
        break;
    }
    case TsRepos:
        submenu_set_header(a->menu, "Repositories");
        ts_menu_add(a, "Refresh catalogs", TsRefresh);
        ts_menu_add(a, "Add HTTPS catalog", TsAddRepo);
        for(size_t i = 0; i < a->store->repo_count; ++i) {
            char name[80]; snprintf(name, sizeof(name), "%u: %.54s", (unsigned)i + 1, a->store->repos[i] + 8);
            ts_menu_add(a, name, i);
        }
        ts_menu_add(a, "Catalog help", TsInfo);
        break;
    case TsRepoActions:
        submenu_set_header(a->menu, "Repository");
        ts_menu_add(a, "Show URL", TsDetails);
        ts_menu_add(a, "Edit URL", TsEditRepo);
        ts_menu_add(a, "Remove repository", TsRemoveRepo);
        break;
    case TsSettings:
        submenu_set_header(a->menu, "T-Store Settings");
        ts_menu_add(a, a->store->offline ? "Offline mode: ON" : "Offline mode: OFF", TsOffline);
        ts_menu_add(a, "Storage and compatibility", TsInfo);
        break;
    case TsItemActions: {
        submenu_set_header(a->menu, "Content actions");
        int index = ts_installed_index(a->store, a->selected);
        if(ts_item_compatible(a->selected)) ts_menu_add(a, index < 0 ? "Install (confirm)" : "Reinstall / update (confirm)", TsInstall);
        if(index >= 0) {
            ts_menu_add(a, "Open installed content", TsOpen);
            ts_menu_add(a, "Uninstall (confirm)", TsRemove);
        }
        ts_menu_add(a, "Description and license", TsDetails);
        break;
    }
    case TsGithubResults: {
        char title[80]; snprintf(title, sizeof(title), "GitHub / page %u", a->github->search_page);
        submenu_set_header(a->menu, title);
        for(size_t i = 0; i < a->github->result_count; ++i) ts_menu_add(a, a->github->results[i].name, i);
        if(a->github->search_page > 1) ts_menu_add(a, "Previous results", TsGhPrev);
        if(a->github->search_page * GH_RESULTS < a->github->search_total && a->github->search_page < 83)
            ts_menu_add(a, "Next results", TsGhNext);
        if(!a->github->result_count) ts_menu_add(a, "No matching repositories", TsInfo);
        break;
    }
    case TsGithubTree: {
        submenu_set_header(a->menu, a->github->prefix[0] ? a->github->prefix : a->github->repo);
        ts_menu_add(a, "Copy this folder to SD", TsGhFolder);
        ts_menu_add(a, "Choose SD destination", TsGhDestination);
        size_t matches = 0;
        for(size_t i = 0; i < a->github->node_count; ++i) {
            GhNode* node = &a->github->nodes[i];
            if(!gh_child(a->github->prefix, node->path)) continue;
            if(matches++ / 10 != a->page) continue;
            const char* name = strrchr(node->path, '/'); name = name ? name + 1 : node->path;
            char label[120]; snprintf(label, sizeof(label), "%s%.80s", node->folder ? "[+] " : "", name);
            ts_menu_add(a, label, (uint32_t)i + 10000);
        }
        if(a->page) ts_menu_add(a, "Previous files", TsPrevPage);
        if(matches > (a->page + 1) * 10) ts_menu_add(a, "Next files", TsNextPage);
        break;
    }
    }
    view_dispatcher_switch_to_view(a->dispatcher, TsViewMenu);
}

static void ts_detail(TsApp* a) {
    TsItem* i = a->selected;
    FuriString* text = furi_string_alloc_printf(
        "%s\nBy %s\nVersion: %s\nSize: %lu bytes\nCompatibility: %s\nLicense: %s\n\n%s\n\nSource: %s\nSHA-256: %s\nRepository: %s",
        i->name, i->author, i->version, (unsigned long)i->size,
        ts_item_compatible(i) ? "supported data format; hardware test pending" : "UNSUPPORTED - installation blocked",
        i->license, i->description, i->source, i->sha256, i->origin);
    ts_message(a, "Content details", furi_string_get_cstr(text));
    furi_string_free(text);
    a->detail = true;
    widget_add_button_element(a->widget, GuiButtonTypeCenter, "Actions", ts_button, a);
}

static void ts_keyboard_done(void* ctx) {
    TsApp* a = ctx;
    view_dispatcher_send_custom_event(a->dispatcher, TsSaveText);
}

static void ts_keyboard_show(TsApp* a, const char* header, size_t limit) {
    a->transient = true;
    text_input_reset(a->keyboard);
    text_input_set_header_text(a->keyboard, header);
    text_input_set_result_callback(a->keyboard, ts_keyboard_done, a, a->input, limit, false);
    text_input_set_minimum_length(a->keyboard, 0);
    view_dispatcher_switch_to_view(a->dispatcher, TsViewKeyboard);
}

static void ts_job_start(TsApp* a, TsJob job, const TsItem* item) {
    a->confirming = a->detail = false;
    if(ts_start(a->store, job, item)) {
        a->waiting = true;
        view_dispatcher_switch_to_view(a->dispatcher, TsViewLoading);
    } else ts_message(a, "T-Store", a->store->result);
}

static void ts_gh_start(TsApp* a, GhJob job) {
    a->github_confirm = false;
    if(gh_start(a->store, a->github, job)) {
        a->waiting = a->github_wait = true;
        view_dispatcher_switch_to_view(a->dispatcher, TsViewLoading);
    } else ts_message(a, "GitHub", a->store->result);
}

static void ts_gh_confirm(TsApp* a) {
    if(a->github->truncated && a->github->selected_folder) {
        ts_message(a, "Folder too large", "The listing exceeds the GitHub/device limit. Select a smaller folder or individual files."); return;
    }
    uint64_t bytes; unsigned count = gh_selection_count(a->github, &bytes);
    if(!count) { ts_message(a, "Nothing to copy", "No files selected within the path and size limits."); return; }
    FuriString* text = furi_string_alloc_printf(
        "Repository: %s\nRevision: %s\nSelected: %s\n%u data file(s), %llu bytes\nDestination: %s\n\nCopies the selected file/folder from GitHub without a catalog. Existing files are skipped. Code is never run. Compatibility and licensing are not verified. HTTPS pins the revision; SHA-256 is recorded after transfer, not checked against a publisher-provided hash. Cancellation retains completed files.",
        a->github->repo, a->github->commit, a->github->selected[0] ? a->github->selected : "/",
        count, (unsigned long long)bytes, a->github->destination);
    ts_message(a, "Copy to microSD?", furi_string_get_cstr(text)); furi_string_free(text);
    a->github_confirm = true;
    widget_add_button_element(a->widget, GuiButtonTypeCenter, "Copy", ts_button, a);
}

static void ts_confirm_show(TsApp* a, TsJob job) {
    a->confirm_job = job;
    ts_message(a, job == TsJobInstall ? "Confirm install" : "Confirm uninstall",
        job == TsJobInstall ?
        "Download this data file from the listed repository? SHA-256 checks integrity, not publisher identity. Only T-Store-managed files are installed. Existing files are preserved. Press OK to confirm." :
        "Remove this T-Store-managed file and its receipt? Modified files will be preserved. Press OK to confirm.");
    a->confirming = true;
    widget_add_button_element(a->widget, GuiButtonTypeCenter, "Confirm", ts_button, a);
}

static void ts_open(TsApp* a) {
    int index = ts_installed_index(a->store, a->selected);
    if(index < 0) return;
    TsItem* item = &a->store->installed[index];
    char path[192]; ts_item_path(item, path, sizeof(path));
    const char* ext = strrchr(item->filename, '.');
    if(ext && !strcmp(ext, ".mp3")) {
        /* Chain only to an existing firmware app, never to downloaded code. */
        /* This port's deferred loader is a stub. Run the existing built-in
         * Streaming entry after releasing our UI and catalog allocations. */
        strcpy(a->launch_path, path);
        view_dispatcher_stop(a->dispatcher);
    } else {
        free(a->preview);
        a->preview = ts_read(a->store, path, TS_JSON_LIMIT);
        if(!a->preview) { ts_message(a, "Open failed", "File missing, oversized or SD unavailable"); return; }
        /* TextBox is plain text; no repository text is interpreted as code or widget markup. */
        text_box_set_font(a->text_box, TextBoxFontText);
        text_box_set_text(a->text_box, a->preview);
        a->transient = true;
        view_dispatcher_switch_to_view(a->dispatcher, TsViewText);
    }
}

static bool ts_event(void* ctx, uint32_t event) {
    TsApp* a = ctx;
    if(a->waiting) return true;
    if(event == TsButtonBack) { ts_menu_build(a); return true; }
    if(event == TsGhSearch || event == TsGhOpen || event == TsGhDestination || event == TsGhOwner) {
        a->edit = event == TsGhSearch ? TsEditGhSearch : event == TsGhOwner ? TsEditGhOwner : event == TsGhOpen ? TsEditGhRepo : TsEditGhDestination;
        snprintf(a->input, sizeof(a->input), "%s", event == TsGhDestination ? a->github->destination : "");
        ts_keyboard_show(a, event == TsGhSearch ? "Search public GitHub repos" : event == TsGhOwner ? "GitHub username or organization" : event == TsGhOpen ? "GitHub owner/repo" : "SD destination /ext/...",
            event == TsGhOwner ? 41 : event == TsGhSearch ? sizeof(a->github->query) : event == TsGhOpen ? sizeof(a->github->repo) : sizeof(a->github->destination));
        return true;
    }
    if(event == TsConfirm) {
        if(a->github_confirm) ts_gh_start(a, GhCopy);
        else if(a->deleting_repo) {
            char old[TS_URL_LEN]; strcpy(old, a->store->repos[a->selected_repo]);
            for(size_t i = a->selected_repo; i + 1 < a->store->repo_count; ++i)
                strcpy(a->store->repos[i], a->store->repos[i + 1]);
            a->store->repo_count--;
            if(!ts_save_repos(a->store)) {
                for(size_t i = a->store->repo_count; i > a->selected_repo; --i)
                    strcpy(a->store->repos[i], a->store->repos[i - 1]);
                strcpy(a->store->repos[a->selected_repo], old); a->store->repo_count++;
                ts_message(a, "Save failed", "Repository retained. Check SD storage.");
            } else {
                a->screen = TsRepos;
                ts_reload_catalogs(a->store);
                ts_menu_build(a);
            }
            a->deleting_repo = false;
        } else if(a->confirming) ts_job_start(a, a->confirm_job, a->selected);
        else if(a->detail) { a->screen = TsItemActions; ts_menu_build(a); }
        return true;
    }
    if(event == TsSaveText) {
        if(a->edit != TsEditCatalog) {
            TsEdit edit = a->edit; a->edit = TsEditCatalog;
            if(edit == TsEditGhSearch) {
                snprintf(a->github->query, sizeof(a->github->query), "%.80s", a->input);
                a->github->search_page = 1; ts_gh_start(a, GhSearch);
            } else if(edit == TsEditGhOwner) {
                if(!gh_owner_query(a->input, a->github->query, sizeof(a->github->query)))
                    ts_message(a, "Invalid owner", "Enter a GitHub username or organization, optionally starting with @. Do not enter a URL or owner/repository.");
                else { a->github->search_page = 1; ts_gh_start(a, GhSearch); }
            } else if(edit == TsEditGhRepo) {
                if(!gh_repo_valid(a->input)) ts_message(a, "Invalid repository", "Enter owner/repository, for example flipperdevices/flipperzero-firmware.");
                else { strcpy(a->github->repo, a->input); ts_gh_start(a, GhTree); }
            } else if(!gh_destination_valid(a->input)) {
                ts_message(a, "Invalid destination", "Choose a short directory under /ext/. Traversal, hidden paths and the T-Store metadata directory are rejected.");
            } else { strcpy(a->github->destination, a->input); ts_menu_build(a); }
            return true;
        }
        if(a->screen == TsRepos || a->screen == TsRepoActions) {
            if(!ts_url_valid(a->input)) { ts_message(a, "Invalid URL", "Use a public HTTPS JSON catalog URL. Credentials and redirects are not supported."); return true; }
            for(size_t i = 0; i < a->store->repo_count; ++i) {
                if((!a->editing_repo || i != a->selected_repo) && !strcmp(a->input, a->store->repos[i])) {
                    ts_message(a, "Duplicate", "This repository is already configured."); return true;
                }
            }
            char old[TS_URL_LEN] = {0};
            size_t slot = a->editing_repo ? a->selected_repo : a->store->repo_count++;
            if(a->editing_repo) strcpy(old, a->store->repos[slot]);
            strcpy(a->store->repos[slot], a->input);
            if(!ts_save_repos(a->store)) {
                if(a->editing_repo) strcpy(a->store->repos[slot], old); else a->store->repo_count--;
                ts_message(a, "Save failed", "Check SD storage. Repository changes rolled back.");
            } else {
                a->screen = TsRepos;
                ts_reload_catalogs(a->store);
                ts_menu_build(a);
            }
        } else {
            snprintf(a->search, sizeof(a->search), "%.80s", a->input);
            a->screen = TsList; a->category = 1; a->page = 0;
            ts_menu_build(a);
        }
        return true;
    }
    if(event == TsRefresh) { ts_job_start(a, TsJobRefresh, NULL); return true; }
    if(event == TsInfo) {
        if(a->screen == TsGithubResults) ts_message(a, "GitHub search", "No matching public repositories. Try a different query, or enter owner/repository directly.");
        else if(a->screen == TsRepos) ts_message(a, "Catalog format",
            "Add a raw HTTPS JSON URL (GitHub raw URLs work). Schema 1: items[] requires id, name, category, author, version, description, license, filename, sha256, size, url, source and target. Target: " TS_TARGET ". No token required. Browse cached catalogs offline. Maximum 8 repositories, 96 visible items, 64 KiB per catalog. Repository authors control descriptions and hashes.");
        else if(a->screen == TsSettings) {
            uint64_t total = 0, available = 0;
            storage_common_fs_info(a->store->storage, "/ext", &total, &available);
            FuriString* info = furi_string_alloc_printf(
                "SD free: %llu MiB / %llu MiB\nMetadata: " TS_ROOT "\nCatalog opening: MP3 via Streaming; TXT/MD via T-Store reader. Hardware playback untested. GitHub browser: all file types copy as data, never executed, flashed or activated. Copying does not establish compatibility. Downloads require an existing Wi-Fi connection; T-Store does not change Bluetooth, Wi-Fi or RPC settings. Offline mode applies to catalogs in this session. Old catalog content versions are retained for recovery.",
                (unsigned long long)(available / 1048576), (unsigned long long)(total / 1048576));
            ts_message(a, "Storage / support", furi_string_get_cstr(info)); furi_string_free(info);
        } else ts_message(a, "No verified entries",
            "No entries match this category. Stock Flipper ARM applications cannot run on ESP32-S3. Themes and animation packs need separate format validation. Add compatible data catalogs in Repository Manager. No compatibility claim is made for untested applications.");
        return true;
    }
    switch(a->screen) {
    case TsHome:
        if(event >= COUNT_OF(ts_categories)) break;
        a->page = 0; a->category = event;
        if(event == 10) a->screen = TsRepos;
        else if(event == 11) a->screen = TsSettings;
        else if(event == 1) {
            a->input[0] = 0; ts_keyboard_show(a, "Search catalogs", sizeof(a->search)); return true;
        } else a->screen = TsList;
        ts_menu_build(a);
        break;
    case TsList:
        if(event == TsNextPage) { a->page++; ts_menu_build(a); }
        else if(event == TsPrevPage && a->page) { a->page--; ts_menu_build(a); }
        else {
            size_t count = a->category == 8 ? a->store->installed_count : a->store->count;
            TsItem* items = a->category == 8 ? a->store->installed : a->store->items;
            if(event < count) { *a->selected = items[event]; ts_detail(a); }
        }
        break;
    case TsRepos:
        if(event == TsAddRepo) {
            if(a->store->repo_count == TS_MAX_REPOS) { ts_message(a, "Limit reached", "Remove a repository first (maximum 8)."); break; }
            a->editing_repo = false;
            strcpy(a->input, "https://raw.githubusercontent.com/");
            ts_keyboard_show(a, "Add catalog URL", sizeof(a->input));
        } else if(event < a->store->repo_count) {
            a->selected_repo = event; a->screen = TsRepoActions; ts_menu_build(a);
        }
        break;
    case TsRepoActions:
        if(event == TsEditRepo) {
            a->editing_repo = true; strcpy(a->input, a->store->repos[a->selected_repo]);
            ts_keyboard_show(a, "Edit catalog URL", sizeof(a->input));
        } else if(event == TsRemoveRepo) {
            ts_message(a, "Remove repository?", "Remove this catalog URL? Installed files are preserved. Cached data stays on SD. Changes apply to the visible catalogs after Refresh or reopening T-Store.");
            a->deleting_repo = true;
            widget_add_button_element(a->widget, GuiButtonTypeCenter, "Remove", ts_button, a);
        } else if(event == TsDetails) ts_message(a, "Repository URL", a->store->repos[a->selected_repo]);
        break;
    case TsSettings:
        if(event == TsOffline) { a->store->offline = !a->store->offline; ts_menu_build(a); }
        break;
    case TsItemActions:
        if(event == TsInstall) ts_confirm_show(a, TsJobInstall);
        else if(event == TsRemove) {
            int i = ts_installed_index(a->store, a->selected);
            if(i >= 0) { *a->selected = a->store->installed[i]; ts_confirm_show(a, TsJobUninstall); }
        } else if(event == TsOpen) ts_open(a);
        else if(event == TsDetails) ts_detail(a);
        break;
    case TsGithubResults:
        if(event == TsGhNext || event == TsGhPrev) {
            if(event == TsGhNext) a->github->search_page++; else if(a->github->search_page > 1) a->github->search_page--;
            ts_gh_start(a, GhSearch);
        } else if(event < a->github->result_count) {
            strcpy(a->github->repo, a->github->results[event].name); ts_gh_start(a, GhTree);
        }
        break;
    case TsGithubTree:
        if(event == TsNextPage || event == TsPrevPage) {
            if(event == TsNextPage) a->page++; else if(a->page) a->page--;
            ts_menu_build(a);
        } else if(event == TsGhFolder) {
            strcpy(a->github->selected, a->github->prefix); a->github->selected_folder = true; ts_gh_start(a, GhPlan);
        } else if(event >= 10000 && event < 10000 + a->github->node_count) {
            GhNode* node = &a->github->nodes[event - 10000];
            if(node->folder) {
                if(a->github->depth + 1 >= COUNT_OF(a->github->directories)) ts_message(a, "Folder too deep", "Maximum folder depth reached.");
                else {
                    strcpy(a->github->prefix, node->path);
                    strcpy(a->github->directories[++a->github->depth], node->sha);
                    a->page = 0; ts_gh_start(a, GhBrowse);
                }
            }
            else { strcpy(a->github->selected, node->path); a->github->selected_folder = false; ts_gh_confirm(a); }
        }
        break;
    }
    return true;
}

static bool ts_back(void* ctx) {
    TsApp* a = ctx;
    if(a->waiting) { atomic_store(&a->store->cancel, true); return true; }
    a->deleting_repo = false;
    if(a->transient) { a->edit = TsEditCatalog; ts_menu_build(a); return true; }
    if(a->screen == TsGithubTree) {
        if(a->github->prefix[0]) {
            char* slash = strrchr(a->github->prefix, '/'); if(slash) *slash = 0; else a->github->prefix[0] = 0;
            if(a->github->depth) a->github->depth--;
            a->page = 0; ts_gh_start(a, GhBrowse); return true;
        } else a->screen = a->github->result_count ? TsGithubResults : TsHome;
        a->page = 0; ts_menu_build(a); return true;
    }
    if(a->screen == TsHome) return false;
    if(a->screen == TsRepoActions) a->screen = TsRepos;
    else if(a->screen == TsItemActions) a->screen = TsList;
    else a->screen = TsHome;
    ts_menu_build(a);
    return true;
}

static void ts_tick(void* ctx) {
    TsApp* a = ctx;
    if(!a->waiting) return;
    if(!atomic_load(&a->store->busy)) {
        a->waiting = false;
        if(a->github_wait) {
            a->github_wait = false;
            if(a->github->ok && a->github->job != GhCopy) {
                if(a->github->job == GhPlan) { ts_gh_confirm(a); return; }
                a->screen = a->github->job == GhSearch ? TsGithubResults : TsGithubTree;
                a->page = 0; ts_menu_build(a); return;
            }
        }
        ts_message(a, "T-Store result", a->store->result);
        return;
    }
    if(a->store->job != TsJobInstall && !(a->github_wait && a->github->job == GhCopy)) return;
    char progress[96];
    unsigned n = atomic_load(&a->store->progress), total = atomic_load(&a->store->total);
    snprintf(progress, sizeof(progress), "%u / %u bytes\n%u%%\nBack: cancel", n, total, total ? (unsigned)((uint64_t)n * 100 / total) : 0);
    widget_reset(a->widget);
    widget_add_string_element(a->widget, 0, 0, AlignLeft, AlignTop, FontPrimary, "Downloading");
    widget_add_string_multiline_element(a->widget, 0, 16, AlignLeft, AlignTop, FontSecondary, progress);
    view_dispatcher_switch_to_view(a->dispatcher, TsViewWidget);
}

static bool ts_loading_input(InputEvent* event, void* context) {
    UNUSED(context);
    /* Stock Loading consumes Back. Let the dispatcher route it to ts_back. */
    return event->key != InputKeyBack;
}

int32_t tstore_app(void* p) {
    UNUSED(p);
    TsApp* a = calloc(1, sizeof(TsApp));
    if(!a) return -1;
    a->store = ts_alloc(); a->selected = calloc(1, sizeof(TsItem));
    a->github = gh_alloc();
    if(!a->store || !a->selected || !a->github) { ts_free(a->store); gh_free(a->github); free(a->selected); free(a); return -1; }
    strcpy(a->github->destination, "/ext/downloads/tstore");
    a->gui = furi_record_open(RECORD_GUI);
    a->dispatcher = view_dispatcher_alloc();
    a->menu = submenu_alloc(); a->widget = widget_alloc(); a->keyboard = text_input_alloc();
    a->text_box = text_box_alloc(); a->loading = loading_alloc();
    view_set_input_callback(loading_get_view(a->loading), ts_loading_input);
    view_dispatcher_set_event_callback_context(a->dispatcher, a);
    view_dispatcher_set_custom_event_callback(a->dispatcher, ts_event);
    view_dispatcher_set_navigation_event_callback(a->dispatcher, ts_back);
    view_dispatcher_set_tick_event_callback(a->dispatcher, ts_tick, 200);
    view_dispatcher_add_view(a->dispatcher, TsViewMenu, submenu_get_view(a->menu));
    view_dispatcher_add_view(a->dispatcher, TsViewWidget, widget_get_view(a->widget));
    view_dispatcher_add_view(a->dispatcher, TsViewKeyboard, text_input_get_view(a->keyboard));
    view_dispatcher_add_view(a->dispatcher, TsViewText, text_box_get_view(a->text_box));
    view_dispatcher_add_view(a->dispatcher, TsViewLoading, loading_get_view(a->loading));
    view_dispatcher_attach_to_gui(a->dispatcher, a->gui, ViewDispatcherTypeFullscreen);
    ts_menu_build(a);
    view_dispatcher_run(a->dispatcher);
    char launch_path[192]; strcpy(launch_path, a->launch_path);
    for(uint32_t i = 0; i <= TsViewLoading; ++i) view_dispatcher_remove_view(a->dispatcher, i);
    view_dispatcher_free(a->dispatcher);
    submenu_free(a->menu); widget_free(a->widget); text_input_free(a->keyboard);
    text_box_free(a->text_box); loading_free(a->loading);
    ts_free(a->store);
    gh_free(a->github);
    furi_record_close(RECORD_GUI);
    free(a->preview); free(a->selected); free(a);
    if(launch_path[0]) {
        extern int32_t streaming_app(void* p);
        return streaming_app(launch_path);
    }
    return 0;
}
