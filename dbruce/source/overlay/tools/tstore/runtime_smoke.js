var records={"/":{dir:true}},total=0,copies=0;
function assert(value){if(!value)throw new Error("Runtime assertion failed");}
function id(c){var s="";for(var i=0;i<40;i++)s+=c;return s;}
var a=id("a"),b=id("b");
var api={storage:{
    spaceSDCard:function(){return {total:33554432,free:30000000};},
    readdir:function(s){var out=[],prefix=s.path==="/"?"/":s.path+"/";for(var key in records){
        if(key!==s.path && key.substring(0,prefix.length)===prefix && key.substring(prefix.length).indexOf("/")<0)
            out.push({name:key.substring(prefix.length),isDirectory:!!records[key].dir,size:(records[key].text||"").length});
    }return out;},
    mkdir:function(s){records[s.path]={dir:true};return true;},
    write:function(s,text){records[s.path]={text:text};return true;},
    read:function(s){return records[s.path].text;},
    remove:function(s){delete records[s.path];return true;},
    rename:function(s,to){if(records[to])return false;records[to]=records[s.path];delete records[s.path];return true;}
},wifi:{connected:function(){return true;},connectDialog:function(){return true;},
    tstorePage:function(raw){var r=JSON.parse(raw);assert(r.limit===1);return JSON.stringify({ok:true,
        items:[{type:"blob",path:"sound"+r.cursor+".mp3",sha:b,size:8388608}],next:r.cursor<127?r.cursor+1:-1});},
    tstoreDownload:function(raw){var r=JSON.parse(raw);total+=r.size;copies++;return JSON.stringify({ok:true});}
},keyboard:{getEscPress:function(){return false;}},dialog:{viewText:function(){},choice:function(){return "exit";}}};
var app=module.exports(api);app.initialize();var job=app.newJob({repo:"owner/repo",commit:b},{folder:true,sha:a},"");
app.resume(job);assert(job.done && job.copied===128 && job.bytes===1073741824 && total===1073741824 && copies===128);
print("Pinned MicroQuickJS 0.0.6: actual app parsed and traversed 128 mocked files / 1 GiB with a 512000-byte heap.");
var fixtureRepo={repo:"owner/repo",commit:b,tree:a};
records["/apps_data/tstore-bruce/settings.json"]={text:JSON.stringify({destination:"/Downloads/T-Store",recent:[fixtureRepo]})};
api.wifi.tstoreFetch=function(){throw new Error("Unexpected runtime network request");};
api.wifi.tstorePage=function(){return JSON.stringify({ok:true,items:[],next:-1});};
api.dialog.viewText=function(text,title){if(title==="T-Store" || title==="Cannot start")throw new Error(text);};
var pinChoices=["recent","0","pin","back","exit"];
api.dialog.choice=function(){return pinChoices.shift() || "exit";};
module.exports(api).run();
assert(JSON.parse(records["/apps_data/tstore-bruce/pins.json"].text).items.length===1);
pinChoices=["pins","0","pin","back","exit"];
module.exports(api).run();
assert(JSON.parse(records["/apps_data/tstore-bruce/pins.json"].text).items.length===0);
print("Dbruce pins also passed in the actual MicroQuickJS engine: persist, reopen and unpin.");
