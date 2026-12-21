/* No physical serial port is opened; verify the exact production flash policy. */
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {parsePartitions,checkSecurity,slotProblem,verifyImage,flashApplication,sha256} from '../docs/flash-policy.mjs';
const raw=new Uint8Array(4096).fill(255),view=new DataView(raw.buffer);
function entry(at,type,subtype,offset,size,label,flags=0){view.setUint16(at,0x50aa,true);raw[at+2]=type;raw[at+3]=subtype;view.setUint32(at+4,offset,true);view.setUint32(at+8,size,true);raw.fill(0,at+12,at+28);raw.set(new TextEncoder().encode(label),at+12);view.setUint32(at+28,flags,true);}
entry(0,1,2,0x9000,0x6000,'nvs');entry(32,0,0,0x10000,0x100000,'factory');entry(64,0,0x10,0x110000,0x600000,'ota_0');entry(96,0,0x11,0x710000,0x600000,'ota_1');
view.setUint16(128,0xebeb,true);raw.set(createHash('md5').update(raw.slice(0,128)).digest(),144);
const parsed=parsePartitions(raw),chosen=parsed.partitions[2],safe={flags:0,flashCryptCnt:0,chipId:9};
assert.equal(slotProblem(chosen,4710160),'');assert.ok(slotProblem(parsed.partitions[1],300));assert.ok(slotProblem(chosen,chosen.size+1));
assert.throws(()=>parsePartitions(raw.slice(0,512)),/incomplete/);
const overlap=raw.slice();new DataView(overlap.buffer).setUint32(64+4,0x10000,true);assert.throws(()=>parsePartitions(overlap),/Overlapping/);
for(const info of [null,{...safe,flags:1},{...safe,flags:4},{...safe,flashCryptCnt:1},{...safe,chipId:0}])assert.throws(()=>checkSecurity(info));
checkSecurity(safe);assert.throws(()=>checkSecurity(safe,true));
const bytes=new Uint8Array(512);bytes[0]=0xe9;bytes[1]=1;bytes[12]=9;
const release={bytes:bytes.length,sha256:await sha256(bytes)};await verifyImage(bytes,release);
await assert.rejects(verifyImage(bytes,{...release,sha256:'0'.repeat(64)}),/SHA-256/);
let writes=[];const loader={secureDownloadMode:false,async getSecurityInfo(){return safe;},async detectFlashSize(){return '16MB';},async flashMd5sum(){return parsed.checksum.md5;},async readFlash(offset,length){return offset===0x8000?raw:bytes;},async writeFlash(options){writes.push(options);}};
const args={loader,slot:chosen,release,bytes,tableHash:await sha256(raw),boardConfirmed:true,backedUp:true,confirmed:true};
await flashApplication(args);assert.equal(writes.length,1);assert.equal(writes[0].eraseAll,false);assert.equal(writes[0].fileArray.length,1);assert.equal(writes[0].fileArray[0].address,chosen.offset);
writes=[];
for(const changed of [{confirmed:false},{backedUp:false},{boardConfirmed:false},{slot:parsed.partitions[1]},{tableHash:'bad'},
    {loader:{...loader,async getSecurityInfo(){return {...safe,flags:1};}}},{loader:{...loader,async detectFlashSize(){return '8MB';}}},
    {loader:{...loader,async flashMd5sum(){return '0'.repeat(32);}}}]){
    await assert.rejects(flashApplication({...args,...changed}));assert.equal(writes.length,0);
}
await assert.rejects(flashApplication({...args,loader:{...loader,async readFlash(offset){return offset===0x8000?raw:new Uint8Array(512);}}}),/read-back/);
console.log('Web flasher policy passed: slot bounds, overlap, factory protection, security refusal, consent/backup gates, checksum checks, one-slot write and SHA-256 read-back. No hardware accessed.');
