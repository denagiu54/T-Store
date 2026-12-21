/* SPDX-License-Identifier: AGPL-3.0-or-later */
export const FLASH_BYTES=16*1024*1024;
export const TABLE_OFFSET=0x8000;
export const TABLE_BYTES=0x1000;
export const hex=value=>'0x'+value.toString(16);
export const digestHex=bytes=>Array.from(bytes,b=>b.toString(16).padStart(2,'0')).join('');
export async function sha256(bytes){return digestHex(new Uint8Array(await crypto.subtle.digest('SHA-256',bytes)));}
export function parsePartitions(bytes){
    if(!(bytes instanceof Uint8Array)||bytes.length!==TABLE_BYTES)throw Error('Partition table read is incomplete.');
    const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength),partitions=[];
    let checksum=null,ended=false;
    for(let at=0;at<0xc00;at+=32){
        const magic=view.getUint16(at,true);
        if(magic===0xffff){ended=true;break;}
        if(magic===0xebeb){
            if(checksum||!partitions.length||!bytes.slice(at+2,at+16).every(b=>b===255))throw Error('Invalid partition checksum record.');
            checksum={offset:at,md5:digestHex(bytes.slice(at+16,at+32))};
            if(!bytes.slice(at+32,0xc00).every(b=>b===255))throw Error('Unexpected records after partition checksum.');
            ended=true;break;
        }
        if(magic!==0x50aa)throw Error('No supported ESP-IDF partition table at 0x8000.');
        const type=bytes[at+2],subtype=bytes[at+3],offset=view.getUint32(at+4,true),size=view.getUint32(at+8,true),flags=view.getUint32(at+28,true);
        const label=new TextDecoder().decode(bytes.slice(at+12,at+28)).split('\0')[0];
        if(!label||/[\x00-\x1f\x7f]/.test(label)||offset<0x9000||offset%4096||!size||size%4096||offset+size>FLASH_BYTES)throw Error('Invalid partition bounds.');
        if(type===0&&offset%65536)throw Error('Application partition is not aligned.');
        if(partitions.some(p=>p.label===label||(offset<p.offset+p.size&&p.offset<offset+size)))throw Error('Overlapping or duplicate partitions.');
        partitions.push({type,subtype,offset,size,flags,label});
    }
    if(!ended||!checksum)throw Error('A checksummed partition table is required.');
    return {partitions,checksum};
}
export function checkSecurity(info,secureDownloadMode=false){
    if(!info||!Number.isInteger(info.flags)||!Number.isInteger(info.flashCryptCnt)||info.chipId!==9)throw Error('Unable to verify ESP32-S3 security state.');
    if(secureDownloadMode||(info.flags&5)||info.flashCryptCnt!==0)throw Error('Protected devices are not supported. Secure Boot, flash encryption and Secure Download Mode will not be changed.');
}
export function slotProblem(slot,imageSize){
    if(!slot||slot.type!==0||slot.subtype<0x10||slot.subtype>0x1f||/launcher|bootloader/i.test(slot.label))return 'Only existing OTA application slots are writable. Factory/launcher partitions are protected.';
    if(slot.flags)return 'Partition flags prevent this application-only update.';
    if(!Number.isSafeInteger(imageSize)||imageSize<256||Math.ceil(imageSize/4096)*4096>slot.size)return 'This image does not fit the slot. The partition table will not be changed.';
    return '';
}
export async function verifyImage(bytes,release){
    if(!(bytes instanceof Uint8Array)||bytes.length!==release.bytes)throw Error('Firmware download has the wrong length.');
    if(bytes[0]!==0xe9||bytes[1]<1||bytes[1]>16||new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength).getUint16(12,true)!==9)throw Error('Expected an ESP32-S3 application image.');
    if(await sha256(bytes)!==release.sha256)throw Error('Firmware SHA-256 does not match the published build.');
    return bytes;
}
export async function flashApplication({loader,slot,release,bytes,tableHash,boardConfirmed,backedUp,confirmed,onProgress}){
    if(!boardConfirmed||!backedUp||!confirmed)throw Error('Confirm the board, slot backup and application replacement first.');
    await verifyImage(bytes,release);
    // The security state was read from ROM before uploading the RAM stub.
    // Reuse that session's result: some stubs do not implement ROM command 0x14.
    checkSecurity(await loader.getSecurityInfo(),loader.secureDownloadMode);
    if(await loader.detectFlashSize()!=='16MB')throw Error('A 16 MB flash device is required.');
    const raw=await loader.readFlash(TABLE_OFFSET,TABLE_BYTES);
    if(await sha256(raw)!==tableHash)throw Error('Partition table changed. Disconnect and inspect the device again.');
    const table=parsePartitions(raw),current=table.partitions.find(p=>p.offset===slot.offset&&p.size===slot.size&&p.label===slot.label);
    const problem=slotProblem(current,bytes.length);if(problem)throw Error(problem);
    if((await loader.flashMd5sum(TABLE_OFFSET,table.checksum.offset)).toLowerCase()!==table.checksum.md5)throw Error('Partition checksum verification failed.');
    await loader.writeFlash({fileArray:[{data:bytes,address:current.offset}],flashSize:'keep',flashMode:'keep',flashFreq:'keep',eraseAll:false,compress:true,
        reportProgress:(_file,written,total)=>onProgress?.('Writing',written,total)});
    const readback=await loader.readFlash(current.offset,bytes.length,(_packet,read,total)=>onProgress?.('Verifying',read,total));
    if(await sha256(readback)!==release.sha256)throw Error('Flash read-back SHA-256 failed. Keep the device connected for recovery.');
    if(await sha256(await loader.readFlash(TABLE_OFFSET,TABLE_BYTES))!==tableHash)throw Error('Partition table changed unexpectedly.');
    return true;
}
