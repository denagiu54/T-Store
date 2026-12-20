#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include <windows.h>
#include <bcrypt.h>
#define COUNT_OF(x) (sizeof(x) / sizeof((x)[0]))
#define RECORD_STORAGE "storage"
#define FSE_OK 0
#define FSE_EXIST 2
#define FSAM_READ 1
#define FSAM_WRITE 2
#define FSOM_OPEN_EXISTING 1
#define FSOM_OPEN_APPEND 4
#define FSOM_CREATE_NEW 8
#define ESP_OK 0
#define pdPASS 1
typedef struct Storage Storage;
typedef int FS_Error;
typedef struct File File;
void* furi_record_open(const char*);
void furi_record_close(const char*);
void furi_delay_ms(unsigned);
File* storage_file_alloc(Storage*);
void storage_file_free(File*);
bool storage_file_open(File*, const char*, int, int);
bool storage_file_close(File*);
uint64_t storage_file_size(File*);
size_t storage_file_read(File*, void*, size_t);
size_t storage_file_write(File*, const void*, size_t);
bool storage_file_sync(File*);
bool storage_file_exists(Storage*, const char*);
bool storage_common_exists(Storage*, const char*);
int storage_common_remove(Storage*, const char*);
int storage_common_rename(Storage*, const char*, const char*);
int storage_common_mkdir(Storage*, const char*);
int storage_sd_status(Storage*);
int storage_common_fs_info(Storage*, const char*, uint64_t*, uint64_t*);
bool wlan_hal_is_connected(void);
int xTaskCreate(void (*)(void*), const char*, unsigned, void*, int, void*);
void vTaskDelete(void*);
int esp_crt_bundle_attach(void*);
typedef struct {
    const char* url;
    int (*crt_bundle_attach)(void*);
    int timeout_ms, buffer_size;
    bool disable_auto_redirect, keep_alive_enable;
    const char* user_agent;
} esp_http_client_config_t;
typedef struct MockHttp* esp_http_client_handle_t;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t*);
int esp_http_client_open(esp_http_client_handle_t, int);
int64_t esp_http_client_fetch_headers(esp_http_client_handle_t);
int esp_http_client_get_status_code(esp_http_client_handle_t);
int esp_http_client_read(esp_http_client_handle_t, char*, int);
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t);
int esp_http_client_close(esp_http_client_handle_t);
int esp_http_client_cleanup(esp_http_client_handle_t);
typedef struct { BCRYPT_ALG_HANDLE alg; BCRYPT_HASH_HANDLE hash; } mbedtls_sha256_context;
void mbedtls_sha256_init(mbedtls_sha256_context*);
int mbedtls_sha256_starts(mbedtls_sha256_context*, int);
int mbedtls_sha256_update(mbedtls_sha256_context*, const unsigned char*, size_t);
int mbedtls_sha256_finish(mbedtls_sha256_context*, unsigned char*);
void mbedtls_sha256_free(mbedtls_sha256_context*);
int mbedtls_sha256(const unsigned char*, size_t, unsigned char*, int);
