/* SPDX-License-Identifier: AGPL-3.0-or-later
 * Bounded, data-only GitHub downloads. Never evaluates downloaded content.
 */
#if !defined(LITE_VERSION) && !defined(DISABLE_INTERPRETER)
#include "wifi_js.h"
#include "tstore_core.h"
#include "tstore_json.h"
#include "tstore_tls_memory.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <SD.h>
#include <WiFi.h>
#include <mbedtls/sha1.h>
#include <mbedtls/sha256.h>
#include <time.h>
#include <memory>

// Reuse the SDK's full CA bundle; embedding a second trust store wastes flash.
extern const uint8_t tstore_ca_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t tstore_ca_end[] asm("_binary_x509_crt_bundle_end");
namespace {
bool cancelled() { return check(EscPress); }
String hex(const unsigned char* data, size_t count) {
    const char* digits = "0123456789abcdef"; String result; result.reserve(count * 2);
    for(size_t i=0;i<count;i++) { result += digits[data[i] >> 4]; result += digits[data[i] & 15]; }
    return result;
}
String digest(const String& text) {
    unsigned char out[32]; mbedtls_sha256((const unsigned char*)text.c_str(), text.length(), out, 0);
    return hex(out,32);
}
bool mkdirs(const String& file, bool includeLast=false) {
    for(size_t i=1;i<file.length();i++) if(file[i]=='/') {
        String dir=file.substring(0,i); if(!SD.exists(dir) && !SD.mkdir(dir)) return false;
        File check=SD.open(dir); if(!check || !check.isDirectory()) return false;
    }
    return !includeLast || SD.exists(file) || SD.mkdir(file);
}
JSValue output(JSContext* ctx, JsonDocument& doc) { String value; serializeJson(doc,value); return JS_NewString(ctx,value.c_str()); }
JSValue error(JSContext* ctx, const char* message, bool cancel=false) {
    JsonDocument doc; doc["ok"]=false; doc["error"]=message; doc["cancelled"]=cancel; return output(ctx,doc);
}
bool input(JSContext* ctx,int argc,JSValue* argv,JsonDocument& doc) {
    if(argc!=1 || !JS_IsString(ctx,argv[0])) return false;
    JSCStringBuf buf; const char* raw=JS_ToCString(ctx,argv[0],&buf);
    return raw && strlen(raw)<=4096 && !deserializeJson(doc,raw) && doc.is<JsonObject>();
}
bool trust(NetworkClientSecure& client) {
    if(!WiFi.isConnected()) return false;
    if(time(nullptr)<1700000000) {
        configTime(0,0,"pool.ntp.org","time.cloudflare.com");
        uint32_t start=millis(); while(time(nullptr)<1700000000 && millis()-start<12000) {
            if(cancelled()) return false;
            delay(20);
        }
    }
    if(time(nullptr)<1700000000) return false;
    client.setCACertBundle(tstore_ca_start, size_t(tstore_ca_end-tstore_ca_start));
    client.setHandshakeTimeout(10); client.setTimeout(10000); return true;
}
bool begin(HTTPClient& http,NetworkClientSecure& client,const String& url) {
    if(!trust(client) || !http.begin(client,url)) return false;
    http.setConnectTimeout(7000); http.setTimeout(10000); http.setReuse(false);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    const char* headers[]={"Transfer-Encoding","Content-Range","Content-Encoding"};
    http.collectHeaders(headers,3);
    http.setUserAgent("T-Store-Bruce/1");
    http.addHeader("Accept","application/vnd.github+json");
    return true;
}
// This sink never allocates a response body.
class Sink : public Stream {
public:
    File* file=nullptr; String* text=nullptr; tstore::Counter count;
    mbedtls_sha256_context* sha=nullptr; mbedtls_sha1_context* git=nullptr;
    bool stopped=false, failed=false; uint32_t last=0; bool progress=false;
    const char* failure="";
    Sink(uint64_t limit,uint64_t offset=0):count{limit,offset} {}
    int available() override{return 0;} int read() override{return -1;} int peek() override{return -1;}
    void flush() override {if(file) file->flush();}
    size_t write(uint8_t c) override{return write(&c,1);}
    size_t write(const uint8_t* data,size_t size) override {
        if(stopped || failed) return 0;
        // HTTPClient can deliver a zero-byte read on a stalled known-length body.
        // Mark it as an error so its retry loop cannot wait forever without progress.
        if(!size) {failure="No progress reading response";failed=true;setWriteError(1);return 0;}
        if(cancelled()) {stopped=true;return 0;}
        if(!count.accept(size)) {failure="Response exceeded its byte limit";failed=true;return 0;}
        if(file && file->write(data,size)!=size) {failure="SD response write failed";failed=true;return 0;}
        if(text && !text->concat((const char*)data,size)) {failure="Not enough RAM for response text";failed=true;return 0;}
        if(sha && mbedtls_sha256_update(sha,data,size)) {failed=true;return 0;}
        if(git && mbedtls_sha1_update(git,data,size)) {failed=true;return 0;}
        if(progress && millis()-last>200) {
            last=millis(); tft.fillRect(0,tftHeight/2,tftWidth,42,bruceConfig.bgColor);
            tft.setTextColor(bruceConfig.priColor,bruceConfig.bgColor);
            tft.drawString(String((unsigned long)(count.written/1024))+" / "+String((unsigned long)(count.size/1024))+" KiB",4,tftHeight/2);
            tft.drawString("Back: pause download",4,tftHeight/2+20);
        }
        delay(1);return size;
    }
};
struct SocketReader : tstore::Transport {
    NetworkClient& socket;Sink& sink;uint32_t last=millis();
    const char* failure="";
    SocketReader(NetworkClient& value,Sink& target):socket(value),sink(target){}
    int read(uint8_t* output,size_t capacity) override {
        while(true) {
            if(cancelled()){sink.stopped=true;return -1;}
            int available=socket.available();
            if(available>0) {
                int count=socket.read(output,std::min<size_t>(capacity,size_t(available)));
                if(count>0){last=millis();return count;}
            } else if(!socket.connected()){failure="Server closed the response";return 0;}
            if(millis()-last>=10000){failure="Network idle timeout";return -1;}
            delay(1);
        }
    }
};
int receive(HTTPClient& http,Sink& sink,uint8_t* existing=nullptr,String* detail=nullptr) {
    String encoding=http.header("Transfer-Encoding");encoding.trim();encoding.toLowerCase();
    String content=http.header("Content-Encoding");content.trim();content.toLowerCase();
    if((encoding.length() && encoding!="chunked" && encoding!="identity") ||
       (content.length() && content!="identity")){if(detail)*detail="Unsupported HTTP encoding: "+encoding+" / "+content;return -1;}
    std::unique_ptr<uint8_t[]> owned;
    if(!existing){owned.reset(new(std::nothrow) uint8_t[tstore::BufferBytes]);existing=owned.get();}
    auto* stream=http.getStreamPtr();if(!stream || !existing){if(detail)*detail=existing?"Response stream unavailable":"Not enough RAM for network buffer";return -1;}
    SocketReader reader(*stream,sink);uint64_t before=sink.count.written;
    bool ok=tstore::copyBody(reader,[&](const uint8_t* bytes,size_t count){return sink.write(bytes,count)==count;},
        existing,tstore::BufferBytes,http.getSize(),encoding=="chunked",sink.count.size-before);
    if(!ok && detail) {
        *detail=sink.stopped?"Request cancelled":sink.failure[0]?sink.failure:reader.failure[0]?reader.failure:"Invalid HTTP framing or response byte limit";
        *detail+="; received "+String((unsigned long)(sink.count.written-before))+" bytes; transfer="+encoding;
    }
    return ok?int(sink.count.written-before):-1;
}
struct FileReader : tstore::Reader {
    File& file;unsigned steps=0;bool stopped=false;explicit FileReader(File& value):file(value){}
    int peek()override{return !stopped && file.available()?file.peek():-1;}
    int take()override{
        if((++steps & 1023)==0){delay(1);if(cancelled())stopped=true;}
        return !stopped && file.available()?file.read():-1;
    }
};
bool safeNode(JsonDocument& doc) {
    std::string name=doc["path"]|""; String type=doc["type"]|""; String mode=doc["mode"]|"";
    std::string id=doc["sha"]|"";
    if(!tstore::path(name) || name.find('/')!=std::string::npos || !tstore::hexId(id)) return false;
    return (type=="tree" && mode=="040000") || (type=="blob" && (mode=="100644" || mode=="100755"));
}
}

JSValue native_tstoreFetch(JSContext* ctx,JSValue*,int argc,JSValue* argv) {
    tstore::TlsMemoryScope tlsMemory;
    JsonDocument request;if(!input(ctx,argc,argv,request)) return error(ctx,"Invalid request");
    String url=request["url"]|"";
    if(!url.startsWith("https://api.github.com/") || url.length()>1500 || url.indexOf('\r')>=0 || url.indexOf('\n')>=0)
        return error(ctx,"Only public GitHub API URLs are accepted");
    JsonDocument filter;String projection=request["projection"]|"";
    bool projected=tstore::metadataFilter(projection.c_str(),filter);
    if(projection.length() && !projected)return error(ctx,"Unknown metadata projection");
    NetworkClientSecure client; HTTPClient http;
    if(!begin(http,client,url)) return error(ctx,"Wi-Fi, clock or certificate setup failed");
    String endpoint=url.substring(23);int query=endpoint.indexOf('?');if(query>=0)endpoint=endpoint.substring(0,query);
    int status=http.GET();
    if(status!=200) {
        String message="GitHub "+endpoint+": HTTP "+String(status);
        if(status<0) {
            message+=" ("+http.errorToString(status)+")";
            char tls[160]={0};int tlsCode=client.lastError(tls,sizeof(tls));
            if(tlsCode)message+="\nTLS "+String(tlsCode)+": "+String(tls);
            message+="\nRAM free/largest: "+String(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT))+"/"+String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
            message+="\nPSRAM free/largest: "+String(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT))+"/"+String(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
            time_t now=time(nullptr);struct tm utc={};gmtime_r(&now,&utc);char stamp[32];strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M UTC",&utc);
            message+="\nDevice time: "+String(stamp);
        } else if(status==403 || status==429)message+=" (rate limit or access denied)";
        else if(status==404)message+=" (repository or API path not found)";
        http.end();return error(ctx,message.c_str());
    }
    String body,detail,temp;File file;
    uint32_t limit=projected?tstore::MaxTreeBytes:65536;
    if(http.getSize()>int(limit)){int size=http.getSize();http.end();String message="GitHub "+endpoint+": response is "+String(size)+" bytes; metadata limit is "+String(limit);return error(ctx,message.c_str());}
    Sink sink(limit);
    if(projected) {
        temp=String(tstore::Root)+"/cache/metadata-"+digest(url)+".part";
        if(!sdcardMounted || !mkdirs(temp) || SD.totalBytes()-SD.usedBytes()<uint64_t(limit)+65536){http.end();return error(ctx,"SD unavailable or insufficient metadata cache space");}
        SD.remove(temp);file=SD.open(temp,FILE_WRITE);
        if(!file){http.end();return error(ctx,"Cannot create SD metadata response file");}
        sink.file=&file;
    } else sink.text=&body;
    int transferred=receive(http,sink,nullptr,&detail);http.end();
    if(file){file.flush();file.close();}
    if(transferred<0 || sink.failed || sink.stopped) {
        if(temp.length())SD.remove(temp);
        String message="GitHub "+endpoint+": "+(detail.length()?detail:"Response transfer failed");
        return error(ctx,message.c_str(),sink.stopped);
    }
    if(projected) {
        file=SD.open(temp);JsonDocument metadata;
        if(!file){SD.remove(temp);return error(ctx,"Cannot reopen SD metadata response file");}
        DeserializationError parsed=deserializeJson(metadata,file,DeserializationOption::Filter(filter));
        file.close();SD.remove(temp);
        if(parsed){String message="GitHub metadata JSON: "+String(parsed.c_str());return error(ctx,message.c_str());}
        if(measureJson(metadata)>65536)return error(ctx,"Projected metadata exceeds 64 KiB");
        serializeJson(metadata,body);
    }
    JsonDocument result;result["ok"]=true;result["status"]=status;result["body"]=body;result["tlsVerified"]=true;
    return output(ctx,result);
}

JSValue native_tstorePage(JSContext* ctx,JSValue*,int argc,JSValue* argv) {
    tstore::TlsMemoryScope tlsMemory;
    JsonDocument req;if(!input(ctx,argc,argv,req)) return error(ctx,"Invalid page request");
    String repo=req["repo"]|"",id=req["tree"]|""; uint32_t cursor=req["cursor"]|0U;
    if(!sdcardMounted || !tstore::repo(repo.c_str()) || !tstore::hexId(id.c_str())) return error(ctx,"SD or tree identity invalid");
    String base=String(tstore::Root)+"/cache/"+digest(repo+":"+id),index=base+".idx",marker=base+".ok";
    bool cached=SD.exists(marker) && SD.exists(index);
    if(!cached) {
        if(req["offline"]|false) return error(ctx,"Folder not cached");
        String raw=base+".raw",tmp=base+".tmp";
        if(!mkdirs(raw) || SD.totalBytes()-SD.usedBytes()<2ULL*tstore::MaxTreeBytes+65536) return error(ctx,"Insufficient SD cache space");
        SD.remove(raw);SD.remove(tmp);SD.remove(index);SD.remove(marker);
        File file=SD.open(raw,FILE_WRITE);if(!file) return error(ctx,"Cannot create tree cache");
        NetworkClientSecure client;HTTPClient http;
        if(!begin(http,client,"https://api.github.com/repos/"+repo+"/git/trees/"+id)) {file.close();return error(ctx,"Verified HTTPS unavailable");}
        int status=http.GET();Sink sink(tstore::MaxTreeBytes);sink.file=&file;
        int copied=-1;if(status==200 && http.getSize()<=int(tstore::MaxTreeBytes)) copied=receive(http,sink);
        http.end();file.close();
        if(copied<0 || sink.failed || sink.stopped) {SD.remove(raw);return error(ctx,status==403?"GitHub rate limit or access denied":"Folder transfer failed",sink.stopped);}
        file=SD.open(raw);File idx=SD.open(tmp,FILE_WRITE);if(!file || !idx) return error(ctx,"Cannot open folder index");
        FileReader reader(file);tstore::TreeReader parser(reader);
        bool parsed=parser.parse([&](const std::string& object){
            if(cancelled())return false;
            JsonDocument node;if(deserializeJson(node,object))return false;
            if(!safeNode(node))return true; // Symlinks, submodules and unsafe paths are not installable.
            JsonDocument compact;compact["path"]=node["path"];compact["type"]=node["type"];compact["sha"]=node["sha"];compact["size"]=node["size"]|0ULL;
            String line;serializeJson(compact,line);line+='\n';delay(1);return idx.print(line)==line.length();
        });
        idx.flush();idx.close();file.close();SD.remove(raw);
        if(!parsed || !SD.rename(tmp,index)) {SD.remove(tmp);return error(ctx,"Incomplete, truncated or invalid folder index");}
        File done=SD.open(marker,FILE_WRITE);if(!done)return error(ctx,"Cannot commit folder cache");done.print("1");done.close();
    }
    File file=SD.open(index);if(!file || cursor>file.size() || !file.seek(cursor))return error(ctx,"Invalid folder cursor");
    JsonDocument result;JsonArray nodes=result["items"].to<JsonArray>();
    unsigned limit=req["limit"]|12U;if(limit<1 || limit>12)limit=12;
    for(unsigned n=0;n<limit && file.available();n++) {
        String line;while(file.available()) {int c=file.read();if(c=='\n')break;if(line.length()>=8192)return error(ctx,"Damaged folder cache");line+=char(c);}JsonDocument item;
        if(line.length()>8192 || deserializeJson(item,line))return error(ctx,"Damaged folder cache");
        nodes.add(item.as<JsonVariantConst>());
    }
    result["next"]=file.available()?int64_t(file.position()):-1;file.close();
    result["ok"]=true;result["cached"]=cached;return output(ctx,result);
}

JSValue native_tstoreDownload(JSContext* ctx,JSValue*,int argc,JSValue* argv) {
    tstore::TlsMemoryScope tlsMemory;
    JsonDocument req;if(!input(ctx,argc,argv,req))return error(ctx,"Invalid download request");
    String repo=req["repo"]|"",commit=req["commit"]|"",remote=req["path"]|"",dest=req["destination"]|"",blob=req["sha"]|"",expected=req["sha256"]|"";
    uint64_t size=req["size"]|UINT64_MAX;
    if(!sdcardMounted || !tstore::repo(repo.c_str()) || !tstore::hexId(commit.c_str()) || !tstore::hexId(blob.c_str()) ||
       !tstore::path(remote.c_str()) || !tstore::destination(dest.c_str()) ||
       size>tstore::MaxFileBytes || (expected.length() && !tstore::hexId(expected.c_str(),64)))
        return error(ctx,"Invalid path, size or unpinned identity, or SD unavailable");
    if(SD.exists(dest)) {JsonDocument done;done["ok"]=true;done["skipped"]=true;return output(ctx,done);}
    String part=String(tstore::Root)+"/downloads/"+digest(repo+":"+commit+":"+remote+":"+blob+":"+String((unsigned long)size))+".part";
    if(!mkdirs(part) || !mkdirs(dest))return error(ctx,"Cannot create SD directory");
    File file;uint64_t offset=0;
    if(SD.exists(part)){file=SD.open(part);offset=file.size();file.close();if(offset>size){SD.remove(part);offset=0;}}
    if(SD.totalBytes()-SD.usedBytes()<size-offset+65536)return error(ctx,"Insufficient SD space");
    mbedtls_sha256_context sha;mbedtls_sha1_context git;
    mbedtls_sha256_init(&sha);mbedtls_sha1_init(&git);
    struct Cleanup {mbedtls_sha256_context* a;mbedtls_sha1_context* b;~Cleanup(){mbedtls_sha256_free(a);mbedtls_sha1_free(b);}} cleanup{&sha,&git};
    auto reset=[&](){mbedtls_sha256_starts(&sha,0);mbedtls_sha1_starts(&git);String head="blob "+String((unsigned long)size);mbedtls_sha1_update(&git,(const unsigned char*)head.c_str(),head.length()+1);};reset();
    std::unique_ptr<uint8_t[]> buffer(new(std::nothrow) uint8_t[tstore::BufferBytes]);if(!buffer)return error(ctx,"Download buffer allocation failed");
    if(offset) {
        file=SD.open(part);uint64_t remaining=offset;
        while(remaining) {
            if(cancelled()){file.close();return error(ctx,"Paused",true);}
            size_t n=file.read(buffer.get(),std::min<uint64_t>(remaining,tstore::BufferBytes));
            if(!n){file.close();return error(ctx,"Cannot read partial download");}
            mbedtls_sha256_update(&sha,buffer.get(),n);mbedtls_sha1_update(&git,buffer.get(),n);remaining-=n;delay(1);
        }file.close();
    }
    bool resumed=offset>0;
    if(offset<size) {
        String url="https://raw.githubusercontent.com/"+repo+"/"+commit+"/"+String(tstore::encode(remote.c_str(),true).c_str());
        NetworkClientSecure client;HTTPClient http;if(!begin(http,client,url))return error(ctx,"Verified HTTPS unavailable");
        if(offset)http.addHeader("Range","bytes="+String((unsigned long)offset)+"-");
        int status=http.GET();bool restart=false;
        if(!tstore::responseRange(status,offset,size,http.getSize(),http.header("Content-Range").c_str(),restart)) {http.end();return error(ctx,"HTTP status, length or resume range mismatch");}
        if(restart){offset=0;resumed=false;reset();SD.remove(part);if(SD.totalBytes()-SD.usedBytes()<size+65536){http.end();return error(ctx,"Insufficient space to restart download");}}
        file=SD.open(part,offset?FILE_APPEND:FILE_WRITE);if(!file){http.end();return error(ctx,"Cannot open SD temporary file");}
        Sink sink(size,offset);sink.file=&file;sink.sha=&sha;sink.git=&git;sink.progress=true;
        int copied=receive(http,sink,buffer.get());http.end();file.flush();file.close();
        if(copied<0 || sink.failed || sink.stopped || !sink.count.complete())return error(ctx,"Download paused or incomplete; retry to resume",sink.stopped);
    } else if(!SD.exists(part)) {file=SD.open(part,FILE_WRITE);file.close();}
    unsigned char a[32],b[20];mbedtls_sha256_finish(&sha,a);mbedtls_sha1_finish(&git,b);
    String checksum=hex(a,32);
    if(!blob.equalsIgnoreCase(hex(b,20)) || (expected.length() && !expected.equalsIgnoreCase(checksum))) {SD.remove(part);return error(ctx,"File integrity mismatch");}
    // Verify the actual SD bytes with bounded read-back, including resumed data.
    reset();file=SD.open(part);if(!file || file.size()!=size)return error(ctx,"SD verification size mismatch");
    uint64_t remaining=size;
    while(remaining) {
        if(cancelled()){file.close();return error(ctx,"Paused during SD verification",true);}
        size_t n=file.read(buffer.get(),std::min<uint64_t>(remaining,tstore::BufferBytes));
        if(!n){file.close();return error(ctx,"SD verification read failed");}
        mbedtls_sha256_update(&sha,buffer.get(),n);mbedtls_sha1_update(&git,buffer.get(),n);remaining-=n;delay(1);
    }
    file.seek(0);char signature[44]={0};size_t signatureSize=file.read((uint8_t*)signature,43);file.close();
    if(signatureSize>=42 && !strncmp(signature,"version https://git-lfs.github.com/spec/v1",42)){SD.remove(part);return error(ctx,"Git LFS pointer: external object downloads are unsupported");}
    mbedtls_sha256_finish(&sha,a);mbedtls_sha1_finish(&git,b);
    if(checksum!=hex(a,32) || !blob.equalsIgnoreCase(hex(b,20))){SD.remove(part);return error(ctx,"SD read-back integrity mismatch");}
    // FAT rename refuses an existing destination; never remove a user destination.
    if(SD.exists(dest) || !SD.rename(part,dest))return error(ctx,"Destination exists or final rename failed");
    JsonDocument result;result["ok"]=true;result["bytes"]=size;result["resumed"]=resumed;result["sha256"]=checksum;result["tlsVerified"]=true;
    JsonDocument receipt;receipt["repo"]=repo;receipt["commit"]=commit;receipt["source"]=remote;receipt["destination"]=dest;receipt["bytes"]=size;receipt["sha256"]=checksum;receipt["gitBlobSha"]=blob;
    String record;serializeJson(receipt,record);File log=SD.open(part+".json",FILE_WRITE);
    result["receiptSaved"]=log && log.print(record)==record.length();if(log){log.flush();log.close();}
    return output(ctx,result);
}
#endif
