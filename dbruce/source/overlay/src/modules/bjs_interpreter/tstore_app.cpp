/* SPDX-License-Identifier: AGPL-3.0-or-later */
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
#include "interpreter.h"
extern const uint8_t tstore_app_start[] asm("_binary_app_T_Store_Large_js_start");
extern const uint8_t tstore_app_end[] asm("_binary_app_T_Store_Large_js_end");
void run_tstore() {
    size_t size=tstore_app_end-tstore_app_start;
    char* code=static_cast<char*>(psramFound()?ps_malloc(size+1):malloc(size+1));
    if(!code){displayError("T-Store: no script memory");return;}
    memcpy(code,tstore_app_start,size);code[size]=0;
    if(!run_bjs_script_headless(code))free(code);
}
#endif
