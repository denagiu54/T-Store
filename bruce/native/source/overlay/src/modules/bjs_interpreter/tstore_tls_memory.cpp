// SPDX-License-Identifier: AGPL-3.0-or-later
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
#include "tstore_tls_memory.h"
#include <stdint.h>
extern "C" void* __real_esp_mbedtls_mem_calloc(size_t count,size_t size);
extern "C" void* __wrap_esp_mbedtls_mem_calloc(size_t count,size_t size) {
    if(size && count>SIZE_MAX/size)return nullptr;
    if(tstore::tlsMemoryTask.load()==xTaskGetCurrentTaskHandle() && psramFound()) {
        void* result=heap_caps_calloc(count,size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(result)return result;
    }
    return __real_esp_mbedtls_mem_calloc(count,size);
}
// SDK esp_mbedtls_mem_free uses heap_caps_free, valid for either heap.
#endif
