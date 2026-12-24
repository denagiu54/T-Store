/* T-Store Large for the custom native Bruce build. No downloaded script is ever loaded or executed. */
function createLargeTStore(api) {
    var wifi = api.wifi;
    var storage = api.storage;
    var dialog = api.dialog;
    var keyboard = api.keyboard;
    var display = api.display;
    var ROOT = "/apps_data/tstore-bruce";
    var FILE_LIMIT = 2147483647;
    var JSON_LIMIT = 131072;
    var PAGE_SIZE = 5;
    var state = { destination: "/Downloads/T-Store", offline: false, recent: [] };

    function fail(message) { throw new Error(message); }
    function sd(path) { return { fs: "sd", path: path }; }
    function integer(n) { return typeof n === "number" && n >= 0 && n === Math.floor(n); }
    function asciiWord(c) {
        var n = c.charCodeAt(0);
        return (n >= 48 && n <= 57) || (n >= 65 && n <= 90) || (n >= 97 && n <= 122);
    }
    function safePath(path, absolute) {
        if (typeof path !== "string" || !path || path.length > 512) return false;
        if (absolute) { if (path.charAt(0) !== "/") return false; path = path.substring(1); }
        else if (path.charAt(0) === "/") return false;
        var parts = path.split("/");
        for (var i = 0; i < parts.length; i++) {
            var part = parts[i];
            if (!part || part.length > 100 || part.charAt(0) === "." || part.charAt(0) === " " ||
                part.charAt(part.length - 1) === "." || part.charAt(part.length - 1) === " ") return false;
            for (var j = 0; j < part.length; j++)
                if (!asciiWord(part.charAt(j)) && " ._-()".indexOf(part.charAt(j)) < 0) return false;
        }
        return true;
    }
    function safeDestination(path) {
        var normalized = typeof path === "string" ? path.toLowerCase() : "";
        return safePath(path, true) && path.length <= 100 && normalized !== ROOT &&
            normalized.substring(0, ROOT.length + 1) !== ROOT + "/";
    }
    function safeRepo(repo) {
        if (!safePath(repo, false) || repo.length > 140 || repo.split("/").length !== 2) return false;
        for (var i = 0; i < repo.length; i++)
            if (!asciiWord(repo.charAt(i)) && "/._-".indexOf(repo.charAt(i)) < 0) return false;
        return true;
    }
    function shaId(value) {
        if (typeof value !== "string" || value.length !== 40) return false;
        for (var i = 0; i < value.length; i++) if ("0123456789abcdefABCDEF".indexOf(value.charAt(i)) < 0) return false;
        return true;
    }
    function encode(value, slash) {
        var out = "";
        var hex = "0123456789ABCDEF";
        for (var i = 0; i < value.length; i++) {
            var c = value.charAt(i);
            var n = value.charCodeAt(i);
            if (n > 127) fail("Use ASCII repository names and search terms.");
            if (asciiWord(c) || "-._~".indexOf(c) >= 0 || (slash && c === "/")) out += c;
            else out += "%" + hex.charAt(n >> 4) + hex.charAt(n & 15);
        }
        return out;
    }
    function parent(path) { var at = path.lastIndexOf("/"); return at <= 0 ? "/" : path.substring(0, at); }
    function basename(path) { return path.substring(path.lastIndexOf("/") + 1); }
    function stat(path) {
        if (path === "/") return { name: "/", isDirectory: true, size: 0 };
        var entries = storage.readdir(sd(parent(path)), { withFileTypes: true });
        var name = basename(path).toLowerCase();
        for (var i = 0; i < entries.length; i++) if (entries[i].name.toLowerCase() === name) return entries[i];
        return null;
    }
    function mkdirs(path) {
        if (!safePath(path, true)) fail("Invalid SD directory.");
        var parts = path.substring(1).split("/");
        var built = "";
        for (var i = 0; i < parts.length; i++) {
            built += "/" + parts[i];
            var info = stat(built);
            if (info && !info.isDirectory) fail("A file blocks directory " + built);
            if (!info && !storage.mkdir(sd(built))) fail("Cannot create SD directory " + built);
        }
    }
    function space() {
        var value = storage.spaceSDCard();
        if (!value || !integer(value.total) || !value.total || !integer(value.free)) fail("Insert a mounted microSD card.");
        storage.readdir(sd("/"), { withFileTypes: true });
        return value.free * 1024; // Bruce 1.17 reports KiB, not bytes.
    }
    function parseJSON(text) {
        if (typeof text !== "string" || text.length > JSON_LIMIT) fail("JSON exceeds the 64 KiB app limit.");
        var depth = 0, quoted = false, escaped = false;
        for (var i = 0; i < text.length; i++) {
            var c = text.charAt(i);
            if (quoted) {
                if (escaped) escaped = false;
                else if (c === "\\") escaped = true;
                else if (c === '"') quoted = false;
            } else if (c === '"') quoted = true;
            else if (c === "{" || c === "[") { depth++; if (depth > 12) fail("JSON nesting is too deep."); }
            else if (c === "}" || c === "]") { depth--; if (depth < 0) fail("Invalid JSON."); }
        }
        if (quoted || depth) fail("Incomplete JSON.");
        return JSON.parse(text);
    }
    function readJSON(path) {
        var info = stat(path);
        if (!info) return null;
        if (info.isDirectory || info.size > JSON_LIMIT) fail("Invalid T-Store metadata file.");
        return parseJSON(storage.read(sd(path)));
    }
    function saveJSON(path, value) {
        var text = JSON.stringify(value);
        if (text.length > JSON_LIMIT) fail("Metadata too large.");
        var temp = ROOT + "/metadata.tmp";
        if (stat(temp)) storage.remove(sd(temp));
        if (!storage.write(sd(temp), text, "write") || storage.read(sd(temp)) !== text) fail("SD metadata write failed.");
        var backup = path + ".bak";
        if (stat(backup)) { if (!storage.remove(sd(backup))) fail("Cannot rotate metadata backup."); }
        var existed = stat(path);
        if (existed && !storage.rename(sd(path), backup)) fail("Cannot back up metadata.");
        if (!storage.rename(sd(temp), path)) {
            if (existed) storage.rename(sd(backup), path);
            fail("Cannot save metadata; previous data retained.");
        }
    }
    function initialize() {
        space();
        mkdirs(ROOT + "/cache");
        mkdirs(ROOT + "/downloads");
        var saved = null;
        try { saved = readJSON(ROOT + "/settings.json"); } catch (ignore) {}
        if (!saved) { try { saved = readJSON(ROOT + "/settings.json.bak"); } catch (ignore2) {} }
        if (saved && safeDestination(saved.destination)) state.destination = saved.destination;
        if (saved && saved.recent && typeof saved.recent.length === "number") {
            for (var i = 0; i < saved.recent.length && i < 10; i++) {
                var r = saved.recent[i];
                if (r && safeRepo(r.repo) && shaId(r.commit) && shaId(r.tree)) state.recent.push(r);
            }
        }
    }
    function saveSettings() { saveJSON(ROOT + "/settings.json", { destination: state.destination, recent: state.recent }); }
    function collect() { if (api.gc) api.gc(); }
    function progress(title, text) {
        if (!display) return;
        display.fill(api.background || 0);
        display.setTextSize(1);
        display.setTextColor(api.foreground || 65535);
        display.drawText(title, 8, 8);
        display.drawText(text.substring(0, 100), 8, 28);
    }
    function ensureWifi() {
        if (state.offline) fail("Offline mode is enabled. Cached folders can still be browsed.");
        if (!wifi.connected() && !wifi.connectDialog()) fail("Wi-Fi connection cancelled.");
        if (!wifi.connected()) fail("Wi-Fi is not connected.");
    }
    function nativeCall(method, request) {
        var result = JSON.parse(method(JSON.stringify(request)));
        if (!result || !result.ok) fail(result && result.error || "Native operation failed.");
        return result;
    }
    function getJSON(url) {
        ensureWifi();
        var projection = url.indexOf("/search/repositories?") >= 0 ? "search" :
            url.indexOf("/git/ref/") >= 0 ? "ref" : url.indexOf("/git/commits/") >= 0 ? "commit" : "repository";
        var result = nativeCall(wifi.tstoreFetch, {url: url, projection: projection});
        return parseJSON(result.body);
    }
    function search(query, page) {
        if (!query || query.length > 64 || !integer(page) || page < 1 || page > 200) fail("Invalid search.");
        var cached;
        if (state.offline) {
            cached = readJSON(ROOT + "/cache/search.json");
            if (!cached || cached.query !== query || cached.page !== page) fail("This search page is not cached.");
            return cached;
        }
        progress("Search GitHub", query);
        var response = getJSON("https://api.github.com/search/repositories?q=" + encode(query, false) + "&per_page=5&page=" + page);
        if (!response.items || !integer(response.total_count)) fail("Invalid GitHub search response.");
        var results = [];
        for (var i = 0; i < response.items.length && i < PAGE_SIZE; i++) {
            var item = response.items[i];
            if (safeRepo(item.full_name)) results.push({ repo: item.full_name,
                description: typeof item.description === "string" ? item.description.substring(0, 160) : "" });
        }
        cached = { query: query, page: page, total: response.total_count, items: results };
        response = null; collect();
        saveJSON(ROOT + "/cache/search.json", cached);
        return cached;
    }
    function openRepo(repo) {
        if (!safeRepo(repo)) fail("Enter owner/repository, without a URL.");
        if (state.offline) {
            for (var i = 0; i < state.recent.length; i++) if (state.recent[i].repo === repo) return state.recent[i];
            fail("Repository is not in recent cached repositories.");
        }
        progress("Open GitHub repository", repo);
        var meta = getJSON("https://api.github.com/repos/" + repo);
        if (!meta.default_branch || meta.default_branch.length > 100) fail("Repository has no usable default branch.");
        var ref = getJSON("https://api.github.com/repos/" + repo + "/git/ref/heads/" + encode(meta.default_branch, false));
        if (!ref.object || ref.object.type !== "commit" || !shaId(ref.object.sha)) fail("GitHub returned an invalid commit.");
        var commit = getJSON("https://api.github.com/repos/" + repo + "/git/commits/" + ref.object.sha);
        if (!commit.tree || !shaId(commit.tree.sha)) fail("Invalid commit tree.");
        var entry = { repo: repo, commit: ref.object.sha, tree: commit.tree.sha };
        var recent = [entry];
        for (var j = 0; j < state.recent.length && recent.length < 10; j++)
            if (state.recent[j].repo !== repo) recent.push(state.recent[j]);
        state.recent = recent; saveSettings();
        return entry;
    }
    function page(repo, sha, cursor, limit) {
        if (!state.offline) ensureWifi();
        return nativeCall(wifi.tstorePage, {repo:repo, tree:sha, cursor:cursor, limit:limit, offline:state.offline});
    }
    var JOB = ROOT + "/large-job.json";
    function checkpoint(job) { saveJSON(JOB, job); }
    function newJob(repo, node, prefix) {
        if (!safeRepo(repo.repo) || !shaId(repo.commit) || !shaId(node.sha) ||
            !safeDestination(state.destination) || (prefix && !safePath(prefix, false))) fail("Invalid selection.");
        return {version:1, repo:repo.repo, commit:repo.commit, destination:state.destination,
            base:prefix && prefix.lastIndexOf("/")>=0 ? prefix.substring(0,prefix.lastIndexOf("/")) : "", copied:0, skipped:0, bytes:0,
            stack:node.folder ? [{sha:node.sha,prefix:prefix,cursor:0}] : [],
            file:node.folder ? null : node, done:false};
    }
    function validateJob(job) {
        if (!job || job.version!==1 || !safeRepo(job.repo) || !shaId(job.commit) ||
            !safeDestination(job.destination) || typeof job.base!=="string" ||
            (job.base && !safePath(job.base,false)) || !job.stack || job.stack.length>32) fail("Invalid saved copy job.");
        for(var i=0;i<job.stack.length;i++) {
            var f=job.stack[i];
            if(!shaId(f.sha) || (f.prefix && !safePath(f.prefix,false)) || (!integer(f.cursor) && f.cursor!==-1)) fail("Invalid saved folder cursor.");
        }
    }
    function target(job,path) {
        var relative=job.base ? path.substring(job.base.length+1) : path;
        var full=job.destination+"/"+relative;
        if(job.base && path.substring(0,job.base.length+1)!==job.base+"/") fail("Invalid copy root.");
        if(!safePath(relative,false) || !safeDestination(job.destination) || !safePath(full,true)) fail("Unsafe destination path.");
        return full;
    }
    function transfer(job,node) {
        if(!node || !safePath(node.path,false) || !shaId(node.sha) || !integer(node.size) ||
            node.size>FILE_LIMIT) {job.skipped++;return;}
        ensureWifi();progress("Downloading to SD",node.path);
        var result=nativeCall(wifi.tstoreDownload,{repo:job.repo,commit:job.commit,path:node.path,
            destination:target(job,node.path),size:node.size,sha:node.sha});
        if(result.skipped) job.skipped++;
        else {job.copied++;job.bytes+=node.size;}
    }
    // Each frame stores one SD-index cursor. No complete folder plan or payload enters JS RAM.
    function resume(job) {
        validateJob(job);
        if(job.done) return job;
        checkpoint(job);
        if(job.file) {
            if(keyboard.getEscPress()) return job;
            transfer(job,job.file);job.file=null;checkpoint(job);
        }
        while(job.stack.length) {
            if(job.stack[job.stack.length-1].cursor===-1) {job.stack.pop();checkpoint(job);continue;}
            if(keyboard.getEscPress()) {checkpoint(job);return job;}
            var frame=job.stack[job.stack.length-1];
            var listing=page(job.repo,frame.sha,frame.cursor,1);
            if(!listing.items || listing.items.length>1) fail("Invalid native folder page.");
            if(!listing.items.length) {job.stack.pop();checkpoint(job);continue;}
            var item=listing.items[0];
            var full=frame.prefix ? frame.prefix+"/"+item.path : item.path;
            if(!safePath(full,false)) {job.skipped++;}
            else if(item.type==="tree") {
                if(job.stack.length>=32) fail("Folder depth exceeds 32. Select a smaller subtree.");
                // Parent state is advanced in the same checkpoint as the new child frame.
                frame.cursor=listing.next;
                job.stack.push({sha:item.sha,prefix:full,cursor:0});checkpoint(job);continue;
            } else transfer(job,{path:full,sha:item.sha,size:item.size});
            frame.cursor=listing.next;
            if(frame.cursor===-1) job.stack.pop();
            checkpoint(job);collect();
            // A parent whose final child is now complete needs no further native seek.
            while(job.stack.length && job.stack[job.stack.length-1].cursor===-1) {job.stack.pop();checkpoint(job);}
        }
        job.done=true;checkpoint(job);return job;
    }
    function message(title,text) { dialog.viewText(text,title); }
    function choose(title,options) {progress("Dbruce / "+title,"Select with encoder; Back returns.");return dialog.choice(options,title);}
    function report(job) {message(job.done?"Copy finished":"Copy paused",job.copied+" copied, "+job.skipped+" skipped; "+job.bytes+" bytes.\nUse Resume copy after interruption. Existing files are preserved.");}
    function start(repo,node,prefix) {
        var previous=readJSON(JOB);
        if(previous && !previous.done && choose("Replace saved copy?",[["Keep previous job","keep"],["Start new job","new"]])!=="new")return;
        message("Copy selection",repo.repo+"\nCommit: "+repo.commit+"\nSelection: "+(prefix || "/")+"\nDestination: "+state.destination+
            "\nAll file types can be copied to SD. Folder totals are discovered during copying. Existing files are skipped. Downloaded files are never run or flashed by T-Store. Check repository licensing before copying. Back pauses; connect and TLS waits can take several seconds.");
        if(choose("Confirm SD copy",[["Copy selection","copy"],["Cancel","cancel"]])!=="copy")return;
        report(resume(newJob(repo,node,prefix)));
    }
    function editDestination() {
        var value=keyboard.keyboard(state.destination,100,"SD destination, e.g. /scripts");
        if(value) {if(!safeDestination(value))fail("Invalid destination.");state.destination=value;saveSettings();}
    }
    var PINS = ROOT + "/pins.json";
    function pins() {
        var saved=null,out=[];
        try {saved=readJSON(PINS);}catch(pinReadError){}
        if(!saved){try {saved=readJSON(PINS+".bak");}catch(pinBackupError){}}
        if(!saved || saved.version!==1 || !saved.items || typeof saved.items.length!=="number")return out;
        for(var i=0;i<saved.items.length && i<16;i++){
            var item=saved.items[i];
            if(item && safeRepo(item.repo) && shaId(item.commit) && shaId(item.tree))
                out.push({repo:item.repo,commit:item.commit,tree:item.tree});
        }
        return out;
    }
    function pinIndex(items,name) {
        for(var i=0;i<items.length;i++)if(items[i].repo===name)return i;
        return -1;
    }
    function togglePin(repo) {
        var items=pins(),index=pinIndex(items,repo.repo);
        if(index>=0)items.splice(index,1);
        else {
            if(!safeRepo(repo.repo) || !shaId(repo.commit) || !shaId(repo.tree))fail("Invalid repository pin.");
            if(items.length>=16)fail("All 16 pins are used. Unpin a repository first.");
            items.push({repo:repo.repo,commit:repo.commit,tree:repo.tree});
        }
        saveJSON(PINS,{version:1,items:items});
    }
    function pinnedUI() {
        var items=pins(),choices=[];
        for(var i=0;i<items.length;i++)choices.push([items[i].repo,String(i)]);
        if(!items.length){message("Pinned repositories","Open a repository and choose Pin repository. Pins keep that commit; cached folders can be browsed offline.");return;}
        choices.push(["Back","back"]);
        var selected=choose("Pinned repositories",choices);
        if(selected && selected!=="back" && integer(Number(selected)) && Number(selected)<items.length)browse(items[Number(selected)]);
    }
    function browse(repo) {
        var stack=[{sha:repo.tree,prefix:"",cursor:0}];
        while(stack.length) {
            var f=stack[stack.length-1],listing=page(repo.repo,f.sha,f.cursor,8);
            var choices=[["Copy this folder","folder"],["SD destination","destination"],
                [pinIndex(pins(),repo.repo)>=0?"Unpin repository":"Pin repository","pin"]];
            for(var i=0;i<listing.items.length;i++)choices.push([(listing.items[i].type==="tree"?"[+] ":"")+listing.items[i].path,"item:"+i]);
            if(listing.next!==-1)choices.push(["Next page","next"]);
            if(f.cursor)choices.push(["First page","first"]);
            choices.push(["Back","back"]);
            var selection=choose(f.prefix || repo.repo,choices);
            if(!selection || selection==="back")stack.pop();
            else if(selection==="next")f.cursor=listing.next;
            else if(selection==="first")f.cursor=0;
            else if(selection==="destination")editDestination();
            else if(selection==="pin")togglePin(repo);
            else if(selection==="folder")start(repo,{folder:true,sha:f.sha},f.prefix);
            else if(selection.substring(0,5)==="item:") {
                var n=Number(selection.substring(5));if(!integer(n) || n>=listing.items.length)continue;
                var node=listing.items[n],full=f.prefix?f.prefix+"/"+node.path:node.path;
                if(node.type==="tree") {if(stack.length>=32)fail("Folder depth limit.");stack.push({sha:node.sha,prefix:full,cursor:0});}
                else start(repo,{folder:false,path:full,sha:node.sha,size:node.size},full);
            }
        }
    }
    function ownerSearchUI() {
        var owner=keyboard.keyboard("",40,"GitHub username or organization");if(!owner)return;
        if(owner.charAt(0)==="@")owner=owner.substring(1);
        if(!owner.length || owner.length>39 || owner.charAt(0)==="-" || owner.charAt(owner.length-1)==="-")fail("Invalid GitHub owner name.");
        for(var i=0;i<owner.length;i++) {
            var c=owner.charAt(i),code=owner.charCodeAt(i);
            if(!((code>=48 && code<=57) || (code>=65 && code<=90) || (code>=97 && code<=122) || c==="-"))fail("Enter an owner name, not a URL or repository path.");
        }
        searchUI("user:"+owner+" fork:true");
    }
    function searchUI(query) {
        if(!query)query=keyboard.keyboard("",64,"Search public GitHub repositories");if(!query)return;
        var current=1;
        while(true) {
            var results=search(query,current),choices=[];
            for(var i=0;i<results.items.length;i++)choices.push([results.items[i].repo,"repo:"+results.items[i].repo]);
            if(current>1)choices.push(["Previous results","previous"]);
            if(current*PAGE_SIZE<results.total && current<200)choices.push(["Next results","next"]);
            choices.push(["Back","back"]);var selection=choose(query.substring(0,5)==="user:"?"Owner: "+query.substring(5).split(" ")[0]:"GitHub search",choices);
            if(!selection || selection==="back")return;
            if(selection==="next")current++;
            else if(selection==="previous")current--;
            else if(selection.substring(0,5)==="repo:")browse(openRepo(selection.substring(5)));
        }
    }
    function run() {
        try {
            if(typeof wifi.tstoreDownload!=="function" || typeof wifi.tstorePage!=="function" || typeof wifi.tstoreFetch!=="function")fail("Install the custom native T-Store firmware. Stock Bruce 1.17 lacks streaming download APIs.");
            initialize();
        } catch(startError) {message("Cannot start",startError.message);return;}
        while(true) {
            try {
                var selected=choose("T-Shop",[["Search GitHub","search"],["Connect Wi-Fi","wifi"],["Search by owner","owner"],["Open owner/repo","open"],
                    ["Pinned repositories","pins"],["Recent repositories","recent"],["Resume copy","resume"],["Copy status","status"],["SD storage","storage"],["SD destination","destination"],
                    [state.offline?"Offline ON":"Offline OFF","offline"],["About","about"],["Exit","exit"]]);
                if(!selected || selected==="exit")return;
                if(selected==="wifi"){state.offline=false;wifi.connectDialog();}
                else if(selected==="search")searchUI();
                else if(selected==="owner")ownerSearchUI();
                else if(selected==="pins")pinnedUI();
                else if(selected==="open"){var name=keyboard.keyboard("",140,"GitHub owner/repository");if(name)browse(openRepo(name));}
                else if(selected==="resume"){var job=readJSON(JOB);if(!job)message("Resume","No saved copy.");else report(resume(job));}
                else if(selected==="status"){
                    var pending=readJSON(JOB);
                    if(!pending)message("Copy status","No saved copy job.");
                    else {validateJob(pending);message(pending.done?"Last copy finished":"Copy paused",pending.repo+"\n"+pending.copied+" copied / "+pending.skipped+" skipped\n"+pending.bytes+" bytes\nDestination: "+pending.destination);}
                }
                else if(selected==="storage"){
                    var capacity=storage.spaceSDCard();
                    message("microSD",capacity && integer(capacity.free) && integer(capacity.total) && capacity.free<=capacity.total && capacity.total<=9007199254740991 ?
                        "Free: "+Math.floor(capacity.free/1024)+" MiB\nTotal: "+Math.floor(capacity.total/1024)+" MiB\nDestination: "+state.destination : "Storage capacity unavailable.");
                }
                else if(selected==="destination")editDestination();
                else if(selected==="offline")state.offline=!state.offline;
                else if(selected==="recent"){
                    var options=[];for(var i=0;i<state.recent.length;i++)options.push([state.recent[i].repo,String(i)]);
                    options.push(["Back","back"]);var choice=choose("Recent",options);
                    if(choice && choice!=="back" && integer(Number(choice)) && Number(choice)<state.recent.length)browse(state.recent[Number(choice)]);
                } else if(selected==="about")message("Dbruce / T-Shop","All repository file types can be copied to SD, including archives, source and binaries. Files are never executed, extracted or flashed by T-Store. Pinned Git blob integrity and SHA-256 receipts. No 64-file folder cap. Per-file limit 2 GiB minus 1 byte; GitHub hosting limits still apply. External Git LFS objects and release-page downloads are unsupported. API rate limits may require waiting and resuming. Metadata: "+ROOT);
            } catch(loopError) {
                var hint="";
                try {var savedCopy=readJSON(JOB);if(savedCopy && savedCopy.version===1 && !savedCopy.done)hint="\nA saved copy job exists. Use Resume copy to retry it.";} catch(jobReadError) {}
                message("T-Store",(loopError.message || String(loopError))+hint);
            }
            collect();
        }
    }
    return {run:run,initialize:initialize,newJob:newJob,resume:resume,state:state,target:target};
}
if(typeof module!=="undefined" && module.exports)module.exports=createLargeTStore;
else createLargeTStore({wifi:require("wifi"),storage:require("storage"),dialog:require("dialog"),keyboard:require("keyboard"),
    display:require("display"),foreground:typeof BRUCE_PRICOLOR!=="undefined"?BRUCE_PRICOLOR:65535,
    background:typeof BRUCE_BGCOLOR!=="undefined"?BRUCE_BGCOLOR:0,gc:typeof gc==="function"?gc:null}).run();
