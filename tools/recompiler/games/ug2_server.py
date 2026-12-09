"""server.dll of Need for Speed Underground 2 1.2 (EA's LAN server, which SPEED2.EXE loads to host a LAN game): the
tables generate.py needs for it as a second guest module.

The library is translated rebased to LIBRARY_BASE, below SPEED2.EXE's 0x400000 in guest memory nothing else uses (its
preferred 0x10000000 is the guest heap). The runtime maps the user's original file there (src/lib/module.cpp), after
the SHA-256 below, so another file is never translated.
"""

EXE_NAME = 'server.dll'
EXE_SHA256 = 'a5f50324adeabedca748449965e5e0f409b0cfce065cd0ffb7975d06d55ba9e4'
MODULE = 'ug2srv'
LIBRARY = True
LIBRARY_BASE = 0x00300000

SETJMP = None
LONGJMP_JUMPS = {}
NO_RETURN = []
NATIVE_OVERRIDES = []
EXTRA_ENTRIES = []
PATCHES = []
THREAD_SEGMENTS = []
MOD_SWITCHES = []
FPU_DELTAS = {}
FLAGS_PRESERVED = []
NOT_INDIRECT = []
JUMP_TARGETS = {}
SIMD_GATED = []
BANK_LIBRARY_TABLE = None
