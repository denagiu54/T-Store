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
