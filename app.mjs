/* SPDX-License-Identifier: AGPL-3.0-or-later */
import {ESPLoader,Transport} from './vendor/esptool-js-0.7.1.js';
import {TABLE_OFFSET,TABLE_BYTES,parsePartitions,checkSecurity,slotProblem,sha256,verifyImage,flashApplication,hex} from './flash-policy.mjs';
const $=id=>document.getElementById(id);
let releases=[],loader=null,transport=null,table=null,tableHash='',busy=false,backupKey='',validImage=null;
const log=text=>{ $('log').textContent+='\n'+String(text);$('log').scrollTop=$('log').scrollHeight; };
const status=text=>$('status').textContent=text;
const release=()=>releases[Number($('release').value)];
const slot=()=>table?.partitions.find(p=>String(p.offset)===$('slot').value);
const key=()=>slot()?`${slot().offset}:${slot().size}`:'';
function sync(){
    document.querySelectorAll('[data-verified-download]').forEach(button=>button.disabled=busy);
    $('connect').disabled=busy||!!loader||!release()||!$('board').checked||!('serial' in navigator);
    $('release').disabled=busy||!!loader||!releases.length;
    $('board').disabled=busy||!!loader;
    $('slot').disabled=busy||!table;
    $('disconnect').disabled=busy||!loader;
    const problem=slotProblem(slot(),release()?.bytes);
    $('slot-note').textContent=table?(problem||`${slot().label}: ${hex(slot().offset)}, ${slot().size.toLocaleString()} bytes. Only this slot will be replaced.`):'';
    $('backup').disabled=busy||!table||!!problem;
    $('confirm').disabled=busy||!table||!!problem||backupKey!==key();
    $('write').disabled=busy||!table||!!problem||backupKey!==key()||!$('confirm').checked;
}
function download(bytes,name){
    const url=URL.createObjectURL(new Blob([bytes],{type:'application/octet-stream'})),a=document.createElement('a');
    a.href=url;a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(url),60000);
}
async function operation(task){busy=true;sync();try{await task();}catch(error){log('ERROR: '+error.message);status('STOPPED');}finally{busy=false;sync();}}
function progress(label,done,total){$('progress').value=total?done*100/total:0;status(`${label.toUpperCase()} ${Math.floor(total?done*100/total:0)}%`);}
async function inspectTable(){
    const bytes=await loader.readFlash(TABLE_OFFSET,TABLE_BYTES);
    const parsed=parsePartitions(bytes);
    if((await loader.flashMd5sum(TABLE_OFFSET,parsed.checksum.offset)).toLowerCase()!==parsed.checksum.md5)throw Error('Partition checksum failed. No writes allowed.');
    if(await sha256(bytes)!==await sha256(await loader.readFlash(TABLE_OFFSET,TABLE_BYTES)))throw Error('Partition reads do not match.');
    tableHash=await sha256(bytes);table=parsed;
    $('slot').replaceChildren(new Option('Choose a slot…',''));
    for(const partition of table.partitions){
        log(`${partition.label}: ${hex(partition.offset)}, ${partition.size.toLocaleString()} bytes${slotProblem(partition,release().bytes)?' [not writable]':''}`);
        const option=new Option(`${partition.label} — ${(partition.size/1048576).toFixed(2)} MiB`,String(partition.offset));
        option.disabled=!!slotProblem(partition,release().bytes);$('slot').append(option);
    }
    download(bytes,'T-Store-partition-table-backup.bin');
    log('Partition table verified. A table backup was downloaded to your computer. Bootloader, NVS, SD and boot selection are not written.');
    if(!table.partitions.some(p=>!slotProblem(p,release().bytes)))log('No existing OTA app slot fits this image. Use a compatible layout; this tool will not resize or repartition the device.');
    status('INSPECTED');
}
$('connect').onclick=()=>operation(async()=>{
    const port=await navigator.serial.requestPort();
    transport=new Transport(port,true);
    loader=new ESPLoader({transport,baudrate:115200,terminal:{clean(){},write:log,writeLine:log}});
    try{
        await loader.detectChip();
        if(loader.chip?.CHIP_NAME!=='ESP32-S3')throw Error('Only ESP32-S3 is supported by these builds.');
        checkSecurity(await loader.getSecurityInfo(false),loader.secureDownloadMode);
        await loader.runStub();
        if(await loader.detectFlashSize()!=='16MB')throw Error('These images require 16 MB flash.');
        await inspectTable();
    }catch(error){await transport.disconnect().catch(()=>{});loader=null;transport=null;table=null;throw error;}
});
$('backup').onclick=()=>operation(async()=>{
    const chosen=slot(),problem=slotProblem(chosen,release().bytes);if(problem)throw Error(problem);
    const copy=await loader.readFlash(chosen.offset,chosen.size,(_packet,done,total)=>progress('Backing up',done,total));
    if(copy.length!==chosen.size)throw Error('Slot backup is incomplete.');
    download(copy,`T-Store-backup-${chosen.label.replace(/[^a-zA-Z0-9_-]/g,'_')}-${hex(chosen.offset)}.bin`);
    backupKey=key();log('Slot backup downloaded. Save it before confirming replacement.');status('BACKED UP');
});
$('write').onclick=()=>operation(async()=>{
    const chosen=slot(),selected=release();
    log(`Downloading ${selected.name}…`);
    const response=await fetch(selected.url,{cache:'no-store'});if(!response.ok)throw Error('Firmware download returned HTTP '+response.status);
    validImage=await verifyImage(new Uint8Array(await response.arrayBuffer()),selected);
    log(`SHA-256 verified. Replacing only ${chosen.label} at ${hex(chosen.offset)}.`);
    await flashApplication({loader,slot:chosen,release:selected,bytes:validImage,tableHash,boardConfirmed:$('board').checked,
        backedUp:backupKey===key(),confirmed:$('confirm').checked,onProgress:progress});
    validImage=null;backupKey='';$('confirm').checked=false;
    log('Application written and SHA-256 verified by reading it back. Partition table unchanged. Disconnect and reboot manually; select this slot in your existing launcher if needed.');status('VERIFIED');
});
$('disconnect').onclick=()=>operation(async()=>{
    await transport.disconnect();loader=null;transport=null;table=null;tableHash='';backupKey='';validImage=null;$('confirm').checked=false;
    $('slot').replaceChildren(new Option('Connect to read the device’s slots',''));status('DISCONNECTED');log('Disconnected. Reboot the board manually when ready.');
});
$('slot').onchange=()=>{backupKey='';$('confirm').checked=false;sync();};
$('confirm').onchange=sync;$('board').onchange=sync;
function showSelectedBuild(){
    const item=release();
    $('release-note').textContent=item?.note||'';
    if($('selected-build'))$('selected-build').textContent=item?`${item.name} · ${item.bytes.toLocaleString()} bytes · build ${item.sha256.slice(0,12)}`:'';
}
$('release').onchange=()=>{showSelectedBuild();sync();};
function card(item){
    const article=document.createElement('article');article.className='build-card';
    const tag=document.createElement('span');tag.className='tag';tag.textContent=item.badge;article.append(tag);
    const title=document.createElement('h3');title.textContent=item.name;article.append(title);
    const summary=document.createElement('p');summary.textContent=item.summary;article.append(summary);
    const dl=document.createElement('dl');
    for(const [label,value] of [['Application image',`${item.bytes.toLocaleString()} bytes`],['Configured app slot',`${item.partitionBytes.toLocaleString()} bytes`],['Build status',item.remainingBytes<0?`${(-item.remainingBytes).toLocaleString()} bytes over stock slot`:`${item.remainingBytes.toLocaleString()} bytes free`]]){
        const dt=document.createElement('dt'),dd=document.createElement('dd');dt.textContent=label;dd.textContent=value;if(label==='Build status'&&item.remainingBytes<0)dd.className='warning';dl.append(dt,dd);
    }article.append(dl);
    const note=document.createElement('p');note.textContent=item.note;if(item.remainingBytes<0)note.className='warning';article.append(note);
    const a=document.createElement('button');a.className='button';a.dataset.verifiedDownload='';a.textContent='Verify & download app BIN ↓';
    a.onclick=()=>{if(busy)return;operation(async()=>{
        log(`Downloading ${item.name} for your computer…`);
        const response=await fetch(item.url,{cache:'no-store'});
        if(!response.ok)throw Error('Firmware download returned HTTP '+response.status);
        const bytes=await verifyImage(new Uint8Array(await response.arrayBuffer()),item);
        download(bytes,item.url.substring(item.url.lastIndexOf('/')+1));
        log(`Complete BIN verified: ${bytes.length.toLocaleString()} bytes; SHA-256 ${item.sha256}. If you copy it to microSD, check the copied file has the same size before installing.`);
        status('DOWNLOAD VERIFIED');
    });};article.append(a);
    const hash=document.createElement('p');hash.className='hash';hash.textContent='SHA-256 '+item.sha256;article.append(hash);return article;
}
try{
    const response=await fetch('releases.json',{cache:'no-store'});if(!response.ok)throw Error('Build manifest unavailable.');
    const manifest=await response.json();releases=manifest.releases;
    if(!Array.isArray(releases)||!releases.length)throw Error('No builds in manifest.');
    for(const item of releases)if(!/^https:\/\/raw\.githubusercontent\.com\/denagiu54\/T-Store\/main\//.test(item.url)||!/^[a-f0-9]{64}$/.test(item.sha256)||!Number.isSafeInteger(item.bytes))throw Error('Invalid build manifest.');
    $('builds').replaceChildren(...releases.map(card));$('release').replaceChildren(...releases.map((item,index)=>new Option(item.name,String(index))));
    showSelectedBuild();
    if(!('serial' in navigator))log('Web Serial is unavailable in this browser. Use desktop Chrome or Edge; direct downloads still work.');
    sync();
}catch(error){$('builds').textContent='Build information could not be loaded. See the GitHub repository for downloads.';log(error.message);status('UNAVAILABLE');}
