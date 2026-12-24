/* Actual app with mocked native bridge and SD metadata. No real network/SD. */
const assert=require('node:assert/strict');
const create=require('../../app/T-Store-Large.js');
const A='a'.repeat(40),B='b'.repeat(40),C='c'.repeat(40);
const files=new Map([['/',{dir:true}]]);let count=0,bytes=0,pauseAt=-1,escape=false,failAt=-1;
const calls=[],downloads=[];
const storage={
    spaceSDCard(){return {total:32*1024,free:30*1024};},
    readdir(s){assert.equal(s.fs,'sd');const p=s.path==='/'?'/':s.path+'/';return [...files].filter(([k])=>k.startsWith(p)&&k!==s.path&&!k.slice(p.length).includes('/')).map(([k,v])=>({name:k.slice(p.length),isDirectory:!!v.dir,size:(v.text||'').length}));},
    mkdir(s){files.set(s.path,{dir:true});return true;},
    write(s,text){files.set(s.path,{text});return true;},read(s){return files.get(s.path).text;},
    remove(s){return files.delete(s.path);},
    rename(s,to){if(files.has(to))return false;files.set(to,files.get(s.path));files.delete(s.path);return true;}
};
const root=Array.from({length:128},(_,i)=>({path:`sound${i}.mp3`,sha:C,type:'blob',size:8388608}));
root.push({path:'assets',sha:B,type:'tree'});
const extraTypes=['file.fap','firmware.bin','program.elf','source.cpp','archive.zip','script.sh','Makefile','file.custom'];
for(const path of extraTypes)root.push({path,sha:C,type:'blob',size:100});
const api={storage,wifi:{connected(){return true;},connectDialog(){return true;},
    tstoreFetch(){throw new Error('Unexpected network request');},
    tstorePage(raw){const r=JSON.parse(raw);calls.push(r);assert.equal(r.limit,1);const list=r.tree===A?root:[{path:'image.png',sha:C,type:'blob',size:1}];const item=list[r.cursor];return JSON.stringify({ok:true,items:item?[item]:[],next:r.cursor+1<list.length?r.cursor+1:-1});},
    tstoreDownload(raw){const r=JSON.parse(raw);if(count===failAt)return JSON.stringify({ok:false,error:'network interruption'});downloads.push(r.path);count++;bytes+=r.size;assert.ok(r.destination.startsWith('/Downloads/T-Store/'));if(count===pauseAt)escape=true;return JSON.stringify({ok:true,sha256:'0'.repeat(64)});}},
    keyboard:{getEscPress(){return escape;}},dialog:{viewText(){},choice(){return 'exit';}},gc(){}};
const app=create(api);app.initialize();
const repo={repo:'owner/repo',commit:C,tree:A};
let job=app.newJob(repo,{folder:true,sha:A},'');
pauseAt=70;app.resume(job);assert.equal(job.done,false);assert.equal(job.copied,70);assert.ok(job.stack.length<=32);
// Recreate the application and resume the persisted job, as after a restart.
job=JSON.parse(files.get('/apps_data/tstore-bruce/large-job.json').text);
escape=false;pauseAt=-1;failAt=90;
assert.throws(()=>create(api).resume(job),/network interruption/);
job=JSON.parse(files.get('/apps_data/tstore-bruce/large-job.json').text);
failAt=-1;create(api).resume(job);
assert.equal(job.done,true);assert.equal(job.copied,137);assert.equal(job.skipped,0);
assert.equal(job.bytes,1073742625);assert.equal(bytes,1073742625);assert.equal(count,137);
for(const path of extraTypes)assert.ok(downloads.includes(path),path+' should be copied');
assert.ok(calls.length>128);assert.ok(calls.every(r=>r.limit===1));
// The final child cursor (-1) must survive a restart and pop without an invalid seek.
const saved={...job,done:false,stack:[{sha:A,prefix:'',cursor:-1},{sha:B,prefix:'assets',cursor:0}]};
create(api).resume(saved);assert.equal(saved.done,true);
let single=app.newJob(repo,{folder:false,path:'sound.mp3',sha:C,size:200000},'sound.mp3');
assert.equal(app.target(single,'sound.mp3'),'/Downloads/T-Store/sound.mp3');
let nested=app.newJob(repo,{folder:true,sha:B},'sounds/assets');
assert.equal(app.target(nested,'sounds/assets/icon.png'),'/Downloads/T-Store/assets/icon.png');
assert.throws(()=>app.target(nested,'other/assets/icon.png'),/root/);
assert.throws(()=>app.resume({...job,destination:'/apps_data/tstore-bruce/native'}),/Invalid/);
console.log('Native-bridge app tests passed: 137 files including binaries, archives, source and extensionless files; simulated 1 GiB, pause, failure, restart, nested folders and path checks.');
// A search error must not claim there is a resumable copy when no pending job exists.
files.delete('/apps_data/tstore-bruce/large-job.json');
const messages=[],choices=['search','exit'];
const errorApi={...api,wifi:{...api.wifi,tstoreFetch(raw){
    const request=JSON.parse(raw);assert.equal(request.projection,'search');
    assert.ok(request.url.includes('q=t-store&'));
    return JSON.stringify({ok:false,error:'GitHub search/repositories: HTTP -1 (fixture)'});
}},keyboard:{...api.keyboard,keyboard(){return 't-store';}},dialog:{
    choice(){return choices.shift()||'exit';},viewText(text){messages.push(text);}
}};
create(errorApi).run();
assert.ok(messages.some(text=>text.includes('HTTP -1')));
assert.ok(messages.every(text=>!text.includes('saved copy')&&!text.includes('Saved copy')));
console.log('Search diagnostics UI passed: projected request and no false resumable-copy message.');
// Select formerly blocked files through the actual browser and confirmation UI.
files.set('/apps_data/tstore-bruce/settings.json',{text:JSON.stringify({destination:'/Downloads/T-Store',recent:[repo]})});
for(const path of extraTypes){
    files.delete('/apps_data/tstore-bruce/large-job.json');
    const flow=['recent','0','item:0','copy','back','back','exit'],labels=[],copied=[];
    const uiApi={...errorApi,wifi:{...errorApi.wifi,
        tstorePage(){return JSON.stringify({ok:true,items:[{path,sha:C,type:'blob',size:100}],next:-1});},
        tstoreDownload(raw){copied.push(JSON.parse(raw));return JSON.stringify({ok:true});}
    },dialog:{choice(options){labels.push(...options.map(option=>option[0]));return flow.shift()||'exit';},viewText(){}}};
    create(uiApi).run();
    assert.deepEqual(copied.map(file=>file.path),[path]);
    assert.ok(labels.every(label=>!label.includes('[blocked]')));
}
console.log('Browser selection passed: all formerly blocked types reach confirmed native data copy.');
for(const owner of ['@denagiu54','BruceDevices']){
    const flow=['owner','next','previous','back','exit'],pages=[],labels=[];
    const ownerApi={...errorApi,keyboard:{...errorApi.keyboard,keyboard(){return owner;}},wifi:{...errorApi.wifi,
        tstoreFetch(raw){const request=JSON.parse(raw),url=new URL(request.url);assert.equal(request.projection,'search');
            assert.equal(url.searchParams.get('q'),'user:'+owner.replace(/^@/,'')+' fork:true');pages.push(Number(url.searchParams.get('page')));
            return JSON.stringify({ok:true,body:JSON.stringify({total_count:6,items:[{full_name:owner.replace(/^@/,'')+'/repo',description:'fixture'}]})});}
    },dialog:{choice(options){labels.push(...options.map(option=>option[0]));return flow.shift()||'exit';},viewText(){}}};
    create(ownerApi).run();assert.deepEqual(pages,[1,2,1]);assert.ok(labels.includes('Search by owner'));
}
for(const owner of ['owner/repo','name org:other','https://github.com/name','@','-bad','bad-']){
    const flow=['owner','exit'],errors=[];
    create({...errorApi,keyboard:{...errorApi.keyboard,keyboard(){return owner;}},wifi:{...errorApi.wifi,
        tstoreFetch(){throw new Error('Invalid owner reached network');}
    },dialog:{choice(){return flow.shift()||'exit';},viewText(text){errors.push(text);}}}).run();
    assert.ok(errors.some(text=>text.includes('owner name')||text.includes('Enter an owner')));
    assert.ok(errors.every(text=>!text.includes('reached network')));
}
console.log('Owner search UI passed: user/organization queries, optional @, pagination and invalid input rejection.');

// Dashboard reads saved state without resuming or starting any network operation.
files.set('/apps_data/tstore-bruce/large-job.json',{text:JSON.stringify(job)});
const dashboardFlow=['status','storage','exit'],dashboardMessages=[];
create({...api,wifi:{...api.wifi,tstoreFetch(){throw new Error('Dashboard reached network');},
    tstoreDownload(){throw new Error('Dashboard started a download');}},
    dialog:{choice(){return dashboardFlow.shift()||'exit';},viewText(text,title){dashboardMessages.push({text,title});}}}).run();
assert.ok(dashboardMessages.some(m=>m.title==='Last copy finished'&&m.text.includes('137 copied')));
assert.ok(dashboardMessages.some(m=>m.title==='microSD'&&m.text.includes('Free: 30 MiB')));
console.log('Dbruce dashboard passed: saved job status and SD capacity, with no network or download side effects.');

const pinPath='/apps_data/tstore-bruce/pins.json';
files.delete(pinPath);
function pinFlow(flow){
    const titles=[];
    create({...api,wifi:{...api.wifi,tstorePage(){return JSON.stringify({ok:true,items:[],next:-1});},
        tstoreDownload(){throw new Error('Pin action started a download');}},
        dialog:{choice(options,title){titles.push(title);return flow.shift()||'exit';},viewText(text,title){if(title==='T-Store'||title==='Cannot start')throw new Error(text);}}}).run();
    assert.ok(titles.includes(repo.repo),'Repository breadcrumb was not passed to native choice');
}
pinFlow(['recent','0','pin','back','exit']);
assert.deepEqual(JSON.parse(files.get(pinPath).text).items,[repo]);
// Recreate the application: a persisted pin opens the pinned tree, then unpins.
pinFlow(['pins','0','pin','back','exit']);
assert.deepEqual(JSON.parse(files.get(pinPath).text).items,[]);
files.set(pinPath,{text:JSON.stringify({version:1,items:[{...repo,repo:'../bad'}]})});
const pinMessages=[];
create({...api,dialog:{choice(){return pinMessages.length?'exit':'pins';},viewText(text){pinMessages.push(text);}}}).run();
assert.ok(pinMessages[0].includes('Open a repository'));
console.log('Dbruce pins passed: persist, reopen after restart, unpin, and reject unsafe saved names; no downloads.');
files.set(pinPath,{text:'{broken'});
files.set(pinPath+'.bak',{text:JSON.stringify({version:1,items:[repo]})});
const recoveryChoices=['pins','back','exit'],recoveryLabels=[];
create({...api,dialog:{choice(options){recoveryLabels.push(...options.map(x=>x[0]));return recoveryChoices.shift()||'exit';},
    viewText(text,title){if(title==='T-Store')throw new Error(text);}}}).run();
assert.ok(recoveryLabels.includes(repo.repo));
const capacityFlow=['storage','exit'],capacityMessages=[];
create({...api,storage:{...storage,spaceSDCard(){return {total:32768,free:65536};}},
    dialog:{choice(){return capacityFlow.shift()||'exit';},viewText(text){capacityMessages.push(text);}}}).run();
assert.ok(capacityMessages.includes('Storage capacity unavailable.'));
console.log('Dbruce recovery passed: damaged pins fall back to backup; impossible SD capacity is rejected.');
