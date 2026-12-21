// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <atomic>
#include <esp_heap_caps.h>
#include <esp32-hal-psram.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace tstore {
inline std::atomic<TaskHandle_t> tlsMemoryTask{nullptr};
// Only synchronous T-Store calls opt in. Other tasks keep the SDK allocator.
class TlsMemoryScope {
    TaskHandle_t previous;
public:
    TlsMemoryScope():previous(tlsMemoryTask.exchange(xTaskGetCurrentTaskHandle())) {}
    ~TlsMemoryScope(){tlsMemoryTask.store(previous);}
    TlsMemoryScope(const TlsMemoryScope&)=delete;
    TlsMemoryScope& operator=(const TlsMemoryScope&)=delete;
};
}
