"""Check the actual ELF allocator function pointer, not just wrapper presence."""
from pathlib import Path
import struct, subprocess
root=Path(__file__).resolve().parents[2]
elf=root/'b/lilygo-t-embed-cc1101/firmware.elf'
nm=root/'p/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-nm.exe'
lines=subprocess.check_output([str(nm),'--defined-only',str(elf)],text=True).splitlines()
symbols={parts[2]:int(parts[0],16) for line in lines if len(parts:=line.split())==3}
address=symbols['mbedtls_calloc_func']
expected=symbols['__wrap_esp_mbedtls_mem_calloc']
data=elf.read_bytes();assert data[:6]==b'\x7fELF\x01\x01'
offset=struct.unpack_from('<I',data,28)[0]
entry_size,count=struct.unpack_from('<HH',data,42)
for index in range(count):
    kind,file_offset,virtual,physical,file_size,memory_size,flags,align=struct.unpack_from('<8I',data,offset+index*entry_size)
    if kind==1 and virtual<=address and address+4<=virtual+file_size:
        actual=struct.unpack_from('<I',data,file_offset+address-virtual)[0]
        assert actual==expected, f'Allocator pointer {actual:#x} does not match wrapper {expected:#x}'
        print(f'ELF verified: mbedtls_calloc_func points to T-Store wrapper at {actual:#x}.')
        break
else:
    raise SystemExit('Allocator pointer not located in file-backed ELF load segments')
