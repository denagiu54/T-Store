#include "../../src/modules/bjs_interpreter/tstore_core.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <sstream>
struct Text : tstore::Reader {
    std::string data;size_t at=0;explicit Text(std::string value):data(value){}
    int peek()override{return at<data.size()?static_cast<unsigned char>(data[at]):-1;}
    int take()override{return at<data.size()?static_cast<unsigned char>(data[at++]):-1;}
};
struct Wire : tstore::Transport {
    std::string data;size_t at=0,quantum=3;bool fail=false;
    explicit Wire(std::string value):data(value){}
    int read(uint8_t* output,size_t capacity)override {
        if(fail)return -1;
        size_t count=std::min({capacity,quantum,data.size()-at});
        memcpy(output,data.data()+at,count);at+=count;return int(count);
    }
};
int main() {
    using namespace tstore;
    for(auto p:{"../x.js","a//b.js",".git/config","a/../x.js","a\\b.js","a/x.js.","/absolute.js","a/%2e.js","a\nx.js"})assert(!path(p));
    assert(path("apps/My Game/assets/icon.png"));assert(destination("/scripts/Game.js"));
    assert(!destination("/apps_data/tstore-bruce/native/x.js"));assert(!destination("/apps_data/tstore-bruce"));
    assert(!destination("/APPS_DATA/TSTORE-BRUCE/native/x.js"));
    assert(repo("owner/repo"));assert(!repo("owner/repo/x"));assert(!repo("https://github.com/x/y"));
    for(auto p:{"Game.JS","LICENSE","x.bin","x.fap","x.elf","x.cpp","x.zip","x.sh","Makefile","unknown.custom"})assert(path(p));
    Range r;assert(parseRange("bytes 100-199/200",r));assert(r.start==100 && r.end==199 && r.total==200);
    for(auto h:{"bytes 0-200/200","bytes 20-10/200","bytes -1-20/200","bytes 0-20/*","bytes 0-20/200 junk","bytes 18446744073709551616-20/200"})assert(!parseRange(h,r));
    bool restart;assert(responseRange(200,0,200,200,"",restart));assert(!restart);
    assert(responseRange(200,100,200,200,"",restart) && restart);
    assert(responseRange(206,100,200,100,"bytes 100-199/200",restart) && !restart);
    assert(!responseRange(206,100,200,100,"bytes 0-99/200",restart));
    assert(!responseRange(206,100,200,100,"bytes 100-199/300",restart));
    assert(!responseRange(206,100,200,99,"bytes 100-199/200",restart));
    assert(!responseRange(403,100,200,-1,"",restart));
    Counter stream{1024ULL*1024*1024,0};
    for(unsigned i=0;i<65536;i++)assert(stream.accept(BufferBytes));
    assert(stream.complete());assert(!stream.accept(1)); // 1 GiB accounting with constant memory.
    Counter overflow{1,2};assert(!overflow.accept(0));
    std::string node="{\"path\":\"a.js\",\"type\":\"blob\",\"size\":8388608}";
    Text valid("{\"sha\":\"id\",\"tree\":["+node+","+node+"],\"truncated\":false}");
    size_t count=0;TreeReader reader(valid);assert(reader.parse([&](const std::string& n){assert(n==node);count++;return true;}));assert(count==2);
    Text empty("{\"tree\":[],\"truncated\":false}");assert(TreeReader(empty).parse([](auto&){return false;}));
    for(auto text:{"{\"tree\":[],\"truncated\":true}","{\"tree\":[{}],}","{\"tree\":[{},]}","{\"tree\":[],\"tree\":[]}","{\"tree\":[] } garbage","{\"noTree\":[]}","{\"tree\":[{\"x\":\"unfinished}"}) {
        Text invalid(text);assert(!TreeReader(invalid).parse([](auto&){return true;}));
    }
    Text large("{\"tree\":[{\"x\":\""+std::string(8192,'x')+"\"}]}");assert(!TreeReader(large).parse([](auto&){return true;}));
    Text cancel("{\"tree\":[{},{}]}");assert(!TreeReader(cancel).parse([](auto&){return false;}));
    uint8_t bytes[7];std::string decoded;
    auto write=[&](const uint8_t* data,size_t n){decoded.append((const char*)data,n);return true;};
    Wire chunks("4\r\nWiki\r\n5;fixture=1\r\npedia\r\n0\r\nETag: fixture\r\n\r\n");
    assert(copyBody(chunks,write,bytes,sizeof(bytes),-1,true,9));assert(decoded=="Wikipedia");
    decoded.clear();Wire fixed("abcNEXT");assert(copyBody(fixed,write,bytes,sizeof(bytes),3,false,3));
    assert(decoded=="abc" && fixed.at==3);
    decoded.clear();Wire untilClose("abc");assert(copyBody(untilClose,write,bytes,sizeof(bytes),-1,false,3));assert(decoded=="abc");
    Wire shortBody("ab");assert(!copyBody(shortBody,write,bytes,sizeof(bytes),3,false,3));
    Wire stalled("abc");stalled.fail=true;assert(!copyBody(stalled,write,bytes,sizeof(bytes),3,false,3));
    Wire cancelledBody("abc");assert(!copyBody(cancelledBody,[](auto*,size_t){return false;},bytes,sizeof(bytes),3,false,3));
    for(auto raw:{"G\r\n", "FFFFFFFFFFFFFFFFF\r\n", "4\r\nWikiX\r\n0\r\n\r\n", "0\r\nbad trailer\r\n\r\n", "3\r\nab"}) {
        Wire invalid(raw);assert(!copyBody(invalid,write,bytes,sizeof(bytes),-1,true,9));
    }
    Wire excess("4\r\nWiki\r\n0\r\n\r\n");assert(!copyBody(excess,write,bytes,sizeof(bytes),-1,true,3));
    std::cout<<"Core policies, JSON parser and simulated 1 GiB byte accounting passed\n";
    std::cout<<"HTTP framing: fixed/chunked/close-delimited, split reads, trailers, size limits and I/O failure passed\n";
}
