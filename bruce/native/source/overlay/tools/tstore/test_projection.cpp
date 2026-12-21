#include "../../src/modules/bjs_interpreter/tstore_json.h"
#include <cassert>
#include <sstream>
#include <iostream>
int main() {
    JsonDocument filter,result;
    assert(tstore::metadataFilter("search",filter));
    // A response larger than the old RAM limit; irrelevant strings must be skipped.
    std::string source="{\"total_count\":1,\"items\":[{\"full_name\":\"owner/repo\",\"description\":\"fixture\",\"ignored\":\""+
        std::string(100000,'x')+"\",\"owner\":{\"unused\":true}}]}";
    std::istringstream input(source);
    assert(!deserializeJson(result,input,DeserializationOption::Filter(filter)));
    assert(result["total_count"].as<int>()==1);
    assert(result["items"].size()==1);
    assert(result["items"][0]["full_name"].as<std::string>()=="owner/repo");
    assert(result["items"][0]["description"].as<std::string>()=="fixture");
    assert(result["items"][0]["ignored"].isNull());
    assert(result["items"][0]["owner"].isNull());
    assert(measureJson(result)<200);
    for(auto kind:{"repository","ref","commit"}) {
        JsonDocument f,d;assert(tstore::metadataFilter(kind,f));
        std::istringstream wire("{\"default_branch\":\"main\",\"object\":{\"type\":\"commit\",\"sha\":\"id\"},\"tree\":{\"sha\":\"tree-id\"},\"unused\":true}");
        assert(!deserializeJson(d,wire,DeserializationOption::Filter(f)));
        assert(d["unused"].isNull());
        if(!strcmp(kind,"repository"))assert(d["default_branch"].as<std::string>()=="main");
        if(!strcmp(kind,"ref"))assert(d["object"]["sha"].as<std::string>()=="id");
        if(!strcmp(kind,"commit"))assert(d["tree"]["sha"].as<std::string>()=="tree-id");
    }
    JsonDocument unknown;assert(!tstore::metadataFilter("other",unknown));
    std::cout<<"Metadata projection passed: 100 KiB response, all four endpoint schemas, unused fields omitted\n";
}
