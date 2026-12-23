#pragma once
#include <ArduinoJson.h>
#include <cstring>
namespace tstore {
// Explicit opt-in projection for the store UI; generic fetch callers retain full responses.
inline bool metadataFilter(const char* kind, JsonDocument& filter) {
    if(!strcmp(kind,"search")) {
        filter["total_count"]=true;
        filter["items"][0]["full_name"]=true;
        filter["items"][0]["description"]=true;
    } else if(!strcmp(kind,"repository")) filter["default_branch"]=true;
    else if(!strcmp(kind,"ref")) {filter["object"]["type"]=true;filter["object"]["sha"]=true;}
    else if(!strcmp(kind,"commit")) filter["tree"]["sha"]=true;
    else return false;
    return true;
}
}
