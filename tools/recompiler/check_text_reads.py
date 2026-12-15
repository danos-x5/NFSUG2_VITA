"""Stops the build when the generated image is older than the NFSU_TEXT_READ declarations, or misses one.

Usage: check_text_reads.py <src folder> <generated folder>
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import textreads  # noqa: E402


def table(text, name):
    body = re.search(r'%s\[\] = \{(.*?)\n\};' % name, text, re.S)
    if not body:
        return None
    return [(int(a, 16), int(n, 0)) for a, n in re.findall(r'\{ (0x[0-9a-f]+), (0x[0-9a-f]+|\d+) \}', body.group(1))]


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__.strip())
    with open(os.path.join(sys.argv[2], 'ug2_layout.h')) as f:
        text = f.read()
    ranges, generated = table(text, 'imageRanges'), table(text, 'declaredTextReads')
    if ranges is None:
        return
    try:
        current = textreads.declared(sys.argv[1])
    except ValueError as e:
        sys.exit(str(e))
    stale = sorted(set((a, n) for a, n, _ in current) - set(generated or []))
    if stale:
        sys.exit('%s was generated before the NFSU_TEXT_READ declarations %s. Regenerate it (tools/build.py '
                 '--regenerate).' % (sys.argv[2], ', '.join('0x%x+%d' % r for r in stale)))
    for a, n, where in current:
        if not any(lo <= a and a + n <= lo + size for lo, size in ranges):
            sys.exit('%s: NFSU_TEXT_READ 0x%x+%d is not in the built-in image' % (where, a, n))


if __name__ == '__main__':
    main()
