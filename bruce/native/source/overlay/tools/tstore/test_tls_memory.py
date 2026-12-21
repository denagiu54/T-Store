"""Compile the actual TLS allocator with mocked ESP heaps and task identities."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[2]
zig=os.environ.get('TSTORE_ZIG',str(root.parent/'.rgb-build/Flipper/build_tstore_host/tools/zig-windows-x86_64-0.13.0/zig.exe'))
with tempfile.TemporaryDirectory() as directory:
    temp=Path(directory);(temp/'freertos').mkdir()
    (temp/'esp_heap_caps.h').write_text('#pragma once\n#include <stddef.h>\n#define MALLOC_CAP_SPIRAM 1\n#define MALLOC_CAP_8BIT 2\nvoid* heap_caps_calloc(size_t,size_t,int);\n')
    (temp/'esp32-hal-psram.h').write_text('#pragma once\nbool psramFound();\n')
    (temp/'freertos/FreeRTOS.h').write_text('#pragma once\nusing TaskHandle_t=void*;\n')
    (temp/'freertos/task.h').write_text('#pragma once\n#include "FreeRTOS.h"\nTaskHandle_t xTaskGetCurrentTaskHandle();\n')
    (temp/'test.cpp').write_text(r'''
#include <cassert>
#include <cstdint>
#include "tstore_tls_memory.cpp"
void* task=(void*)1; bool psram=true, available=true; int external=0, internal=0;
TaskHandle_t xTaskGetCurrentTaskHandle(){return task;}
bool psramFound(){return psram;}
void* heap_caps_calloc(size_t,size_t,int caps){assert(caps==3);external++;return available?(void*)2:nullptr;}
extern "C" void* __real_esp_mbedtls_mem_calloc(size_t,size_t){internal++;return (void*)3;}
int main(){
 assert(__wrap_esp_mbedtls_mem_calloc(1,16384)==(void*)3);
 {tstore::TlsMemoryScope scope;
  assert(__wrap_esp_mbedtls_mem_calloc(1,16384)==(void*)2);
  task=(void*)4;assert(__wrap_esp_mbedtls_mem_calloc(1,16384)==(void*)3);task=(void*)1;
  available=false;assert(__wrap_esp_mbedtls_mem_calloc(1,16384)==(void*)3);
  available=true;psram=false;assert(__wrap_esp_mbedtls_mem_calloc(1,16384)==(void*)3);psram=true;
  assert(__wrap_esp_mbedtls_mem_calloc(SIZE_MAX,2)==nullptr);
  {tstore::TlsMemoryScope nested;assert(__wrap_esp_mbedtls_mem_calloc(1,8)==(void*)2);}
  assert(__wrap_esp_mbedtls_mem_calloc(1,8)==(void*)2);
 }
 assert(__wrap_esp_mbedtls_mem_calloc(1,8)==(void*)3);
 assert(external==4 && internal==5);
}
''')
    exe=temp/'test.exe'
    subprocess.run([zig,'c++','-std=c++17','-I'+str(temp),'-I'+str(root/'src/modules/bjs_interpreter'),str(temp/'test.cpp'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print('TLS allocator passed: scoped PSRAM, task isolation, fallback, overflow and scope restoration.')
