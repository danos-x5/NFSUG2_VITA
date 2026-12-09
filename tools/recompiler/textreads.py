"""NFSU_TEXT_READ(address, bytes) declarations: guest .text bytes the port's C++ code reads (src/ug2/image.h)."""

import os
import re

DECLARATION = re.compile(r'NFSU_TEXT_READ\(\s*(0x[0-9a-fA-F]+)\s*,\s*(\d+)\s*\)')


def declared(root):
    """(address, bytes, 'file:line') of declarations under root; ValueError if malformed."""
    reads = []
    for folder, dirs, names in os.walk(root):
        dirs[:] = sorted(d for d in dirs if d not in ('generated', 'nfsu'))
        for name in sorted(names):
            if not name.endswith(('.cpp', '.h')):
                continue
            path = os.path.join(folder, name)
            with open(path, errors='replace') as f:
                for number, line in enumerate(f, 1):
                    if 'NFSU_TEXT_READ(' not in line or line.lstrip().startswith('#define'):
                        continue
                    m = DECLARATION.search(line)
                    if not m:
                        raise ValueError('%s:%d: NFSU_TEXT_READ needs a literal address and size' % (path, number))
                    where = '%s:%d' % (os.path.relpath(path, os.path.dirname(root)), number)
                    reads.append((int(m.group(1), 16), int(m.group(2)), where))
    return reads
