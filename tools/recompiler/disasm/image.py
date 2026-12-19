"""A game module as the generator sees it: sections, base relocations, imports and exports.

The executable is never rebased; the runtime loads the same file at the same addresses. A library (server.dll) may be
rebased to a fixed guest base: its HIGHLOW relocations are applied here as the runtime's loader applies them. Every
import gets a fake address in the module's header page below its code; the runtime writes these into the import
address table and registers its shims there, so an indirect call through the table reaches the shim.
"""

import hashlib
import struct

from . import pefile

# Fake import addresses: one per import, in the PE header page (the code starts at FAKE_IMPORT_END), as offsets from
# the image base.
FAKE_IMPORT_BASE = 0xa00
FAKE_IMPORT_END = 0x1000

# Names of imports by ordinal (pefile's table does not know these DLLs).
ORDINALS = {
    ('dsound', 1): 'DirectSoundCreate',
    ('dsound', 2): 'DirectSoundEnumerateA',
}

IMAGE_REL_BASED_HIGHLOW = 3
IMAGE_SCN_CNT_CODE = 0x00000020
IMAGE_SCN_MEM_EXECUTE = 0x20000000
IMAGE_SCN_MEM_DISCARDABLE = 0x02000000
IMAGE_SCN_MEM_WRITE = 0x80000000


class Section:
    def __init__(self, name, address, virtual_size, file_offset, raw_size, data, code, writable, discardable):
        self.name = name                    # e.g. '.text'
        self.address = address              # guest address
        self.virtual_size = virtual_size
        self.file_offset = file_offset      # raw data position in the file (0: none)
        self.raw_size = raw_size            # bytes of raw data (the rest of the virtual size is zero)
        self.data = data                    # raw data (bytes)
        self.code = code
        self.writable = writable
        self.discardable = discardable

    @property
    def end(self):
        return self.address + max(self.virtual_size, self.raw_size)

    def contains(self, address):
        return self.address <= address < self.end


class Import:
    def __init__(self, dll, name, iat_address, fake_address):
        self.dll = dll                      # lower case without .dll, e.g. 'kernel32'
        self.name = name
        self.iat_address = iat_address      # guest address of the import address table slot
        self.fake_address = fake_address


class Image:
    def __init__(self, path, relocation_section=None, rebase=None):
        """relocation_section: the section holding relocation blocks the directory lost. rebase: the base to load a
        library at (its relocations applied)."""
        with open(path, 'rb') as f:
            self.file_bytes = f.read()
        self.sha256 = hashlib.sha256(self.file_bytes).hexdigest()
        pe = pefile.PE(data=self.file_bytes)
        self.preferred_base = pe.OPTIONAL_HEADER.ImageBase
        if rebase is not None and rebase != self.preferred_base:
            if not getattr(pe, 'DIRECTORY_ENTRY_BASERELOC', None):
                raise AssertionError('no base relocations: the image cannot move to 0x%x' % rebase)
            pe = pefile.PE(data=self.rebased(pe, rebase))
        self.base = pe.OPTIONAL_HEADER.ImageBase
        self.entry_point = self.base + pe.OPTIONAL_HEADER.AddressOfEntryPoint
        self.size_of_image = pe.OPTIONAL_HEADER.SizeOfImage
        self.header_size = pe.OPTIONAL_HEADER.SizeOfHeaders
        self.sections = []
        for s in pe.sections:
            flags = s.Characteristics
            self.sections.append(Section(
                s.Name.rstrip(b'\0').decode(), self.base + s.VirtualAddress, s.Misc_VirtualSize,
                s.PointerToRawData, s.SizeOfRawData, s.get_data()[:s.SizeOfRawData],
                bool(flags & (IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE)), bool(flags & IMAGE_SCN_MEM_WRITE),
                bool(flags & IMAGE_SCN_MEM_DISCARDABLE)))
        self.relocations = set()
        for block in getattr(pe, 'DIRECTORY_ENTRY_BASERELOC', []):
            for entry in block.entries:
                if entry.type == IMAGE_REL_BASED_HIGHLOW:
                    self.relocations.add(self.base + entry.rva)
                elif entry.type != 0:
                    raise AssertionError('relocation type %d at 0x%x' % (entry.type, self.base + entry.rva))
        if not self.relocations and relocation_section is not None:
            self.relocations = self.relocation_blocks(relocation_section)
        self.imports = []
        fake = self.base + FAKE_IMPORT_BASE
        for descriptor in pe.DIRECTORY_ENTRY_IMPORT:
            dll = descriptor.dll.decode().lower()
            if dll.endswith('.dll'):
                dll = dll[:-4]
            for imp in descriptor.imports:
                if imp.name:
                    name = imp.name.decode()
                else:
                    name = ORDINALS.get((dll, imp.ordinal))
                    if not name:
                        raise AssertionError('unknown import %s ordinal %d' % (dll, imp.ordinal))
                if fake >= self.base + FAKE_IMPORT_END:
                    raise AssertionError('fake import addresses reach 0x%x' % (self.base + FAKE_IMPORT_END))
                self.imports.append(Import(dll, name, imp.address, fake))
                fake += 1
        self.code_sections = [s for s in self.sections if s.code]
        # Exports: (name or '', ordinal, address).
        self.exports = [((e.name or b'').decode('latin1'), e.ordinal, self.base + e.address)
                        for e in getattr(getattr(pe, 'DIRECTORY_ENTRY_EXPORT', None), 'symbols', [])]

    def rebased(self, pe, base):
        """The file's bytes as the runtime's loader leaves them at base: each HIGHLOW site moved, ImageBase set."""
        data = bytearray(self.file_bytes)
        delta = (base - self.preferred_base) & 0xffffffff
        for block in pe.DIRECTORY_ENTRY_BASERELOC:
            for entry in block.entries:
                if entry.type == IMAGE_REL_BASED_HIGHLOW:
                    offset = pe.get_offset_from_rva(entry.rva)
                    (value,) = struct.unpack_from('<I', data, offset)
                    struct.pack_into('<I', data, offset, (value + delta) & 0xffffffff)
                elif entry.type != 0:
                    raise AssertionError('relocation type %d at RVA 0x%x' % (entry.type, entry.rva))
        struct.pack_into('<I', data, pe.OPTIONAL_HEADER.get_file_offset() + 28, base)
        return bytes(data)

    def relocation_blocks(self, address):
        """HIGHLOW sites of the IMAGE_BASE_RELOCATION chain starting a section."""
        s = self.section_of(address)
        if s is None or s.address != address:
            raise AssertionError('no section starts at 0x%x' % address)
        data = s.data
        sites = set()
        offset = 0
        while offset + 8 <= len(data):
            page, size = struct.unpack_from('<II', data, offset)
            if not size:
                break
            if size < 8 or size % 4 or page % 0x1000 or page >= self.size_of_image or offset + size > len(data):
                raise AssertionError('relocation block at 0x%x: page 0x%x, size %d' % (address + offset, page, size))
            for k in range(offset + 8, offset + size, 2):
                (entry,) = struct.unpack_from('<H', data, k)
                if entry >> 12 == IMAGE_REL_BASED_HIGHLOW:
                    sites.add(self.base + page + (entry & 0xfff))
                elif entry >> 12:
                    raise AssertionError('relocation type %d in the block at 0x%x' % (entry >> 12, address + offset))
            offset += size
        if any(data[offset:]):
            raise AssertionError('bytes after the relocation chain at 0x%x' % (address + offset))
        for site in sites:
            value = self.dword(site)
            if value is None or not self.base <= value < self.base + self.size_of_image:
                raise AssertionError('relocated dword at 0x%x holds no image address' % site)
        return sites

    def section_of(self, address):
        for s in self.sections:
            if s.contains(address):
                return s
        return None

    def is_code(self, address):
        return any(s.contains(address) for s in self.code_sections)

    def read(self, address, size):
        """Bytes at address; bytes past the raw data read as zero, outside every section as nothing."""
        s = self.section_of(address)
        if s is None:
            return b''
        offset = address - s.address
        end = min(offset + size, s.end - s.address)
        return s.data[offset:end].ljust(end - offset, b'\0')

    def dword(self, address):
        data = self.read(address, 4)
        return int.from_bytes(data, 'little') if len(data) == 4 else None

    def end_address(self):
        return max(s.end for s in self.sections)
