// The speech sets' load callbacks (0x45AE50, 0x45AF90) look only at which file ended, not at its status or data.

#include "speechload.h"
#include "speechload_core.h"

#include <lib/file.h>
#include <lib/memmap.h>
#include <platform/log.h>
#include <platform/time.h>
#include <recomp.h>

#include <sys/stat.h>

#include <algorithm>
#include <string>
#include <vector>

namespace ug2 { namespace speechload
{

namespace
{

using x86::reg32;

const reg32 LoadFile        = 0x57b4a0;     // cdecl (buffer, name, offset, size, callback, argument)
const char* const Archive   = "C:\\sdata\\sdat.viv";
const reg32 MaxDirectory    = 0x10000;
const size_t FillBytes      = 32;
const reg32 BlockMark       = 0x14 - 9;     // before a block: 0x22 while it is allocated

// Fields of a queued load.
const reg32 LoadBuffer      = 0x8;
const reg32 LoadName        = 0xc;
const reg32 LoadOffset      = 0x48;
const reg32 LoadSize        = 0x4c;
const reg32 LoadIssued      = 0x50;
const reg32 LoadCallback    = 0x5c;
const reg32 LoadArgument    = 0x60;
const reg32 LoadState       = 0x70;

struct SetInfo
{
    const char* name;
    reg32       callback;
    reg32       buffers[PartCount];         // slots of the buffers' pointers
};

const SetInfo s_info[] = {
    {"UG2_Speech", 0x45ae50, {0x82ba54, 0x82ba44, 0x82ba4c}},
    {"nisaudio",   0x45af90, {0x82ba70, 0x82ba60, 0x82ba68}},
};

Set s_sets[2];
win32::MethodPtr s_loaded[2];

#ifdef DEV_TOOLS
enum Event { Opened, Read, Served };
const char* const s_events[] = {"opened", "read", "served"};

struct Entry
{
    uint32_t us;
    reg32    thread, id, status, request, buffer, size, done, first;
    Event    event;
    char     name[28];
};

const unsigned TraceSize = 64;
Entry s_trace[TraceSize];
unsigned s_traced = 0;
win32::MethodPtr s_opened, s_read, s_served;

const reg32 FileSystem      = 0x8ad610;     // +0x98 devices of 0x84 bytes: +0x1C ended operations
const reg32 OpenCache       = 0x866584;
const reg32 SoundEngine     = 0x82b884;     // +0x44 the .viv device: +0x30 its archives, +0x44 free entries
const reg32 FilePool        = 0x865104;
const reg32 LoadsUnderWay   = 0x8650f4;

// Bytes done by an ended operation.
reg32 bytesDone(reg32 id)
{
    reg32 node = rc::ld32(rc::ld32(rc::ld32(FileSystem) + 0x98) + 0x84 * (id & 0xff) + 0x1c);
    for (int i = 0; node && i < 128; ++i)
    {
        if (rc::ld32(node + 0xc) == id)
            return rc::ld32(node + 0x38);
        const reg32 link = rc::ld32(node + 8);
        node = link ? link - 8 : 0;
    }
    return ~0u;
}

void copyName(char* out, size_t size, reg32 name)
{
    strncpy(out, reinterpret_cast<const char*>(rc::host(name)), size - 1);
    out[size - 1] = 0;
}

void trace(const x86::CPU& cpu, Event event, reg32 id, reg32 status, reg32 request, reg32 done)
{
    Entry& e = s_trace[s_traced++ % TraceSize];
    e = Entry();
    e.us = pf::ticksUsLow();
    e.thread = cpu.efs;
    e.event = event;
    e.id = id;
    e.status = status;
    e.request = request;
    e.done = done;
    if (event == Served)
    {
        e.buffer = rc::ld32(request + LoadBuffer);
        e.size = rc::ld32(request + LoadSize);
        copyName(e.name, sizeof(e.name), request + LoadName);
    }
    else
    {
        e.buffer = rc::ld32(request + 0xc);
        e.size = rc::ld32(request + 0x14);
        copyName(e.name, sizeof(e.name), rc::ld32(request + 8) + 0x1c);
    }
    e.first = event == Opened || !e.buffer ? 0 : rc::ld32(e.buffer);
}

void openedHook(win32::WinApplication* app, x86::CPU& cpu)
{
    trace(cpu, Opened, rc::ld32(cpu.esp + 4), rc::ld32(cpu.esp + 8), rc::ld32(cpu.esp + 12), 0);
    s_opened(app, cpu);
}

void readHook(win32::WinApplication* app, x86::CPU& cpu)
{
    const reg32 id = rc::ld32(cpu.esp + 4);
    trace(cpu, Read, id, rc::ld32(cpu.esp + 8), rc::ld32(cpu.esp + 12), bytesDone(id));
    s_read(app, cpu);
}

void servedHook(win32::WinApplication* app, x86::CPU& cpu)
{
    trace(cpu, Served, rc::ld32(cpu.esp + 4), rc::ld32(rc::ld32(cpu.esp + 8) + LoadState), rc::ld32(cpu.esp + 8), 0);
    s_served(app, cpu);
}

void dump(const x86::CPU& cpu)
{
    pf::logError("speech load: thread %08x esp %08x, loads under way %u, file pool %u in use (most %u)",
                 unsigned(cpu.efs), unsigned(cpu.esp), unsigned(rc::ld32(LoadsUnderWay)),
                 unsigned(rc::ld32(rc::ld32(FilePool) + 0x18)), unsigned(rc::ld32(rc::ld32(FilePool) + 0x1c)));
    if (const reg32 device = rc::ld32(rc::ld32(SoundEngine) + 0x44))
    {
        const reg32 archive = rc::ld32(device + 0x30);
        pf::logError("speech load: archive device %08x, %u entries free, position %08x", unsigned(device),
                     unsigned(rc::ld32(device + 0x44)), unsigned(archive ? rc::ld32(archive + 0x118) : ~0u));
    }
    reg32 cached = rc::ld32(OpenCache);
    for (int i = 0; cached && cached != OpenCache && i < 8; ++i, cached = rc::ld32(cached))
    {
        char name[40];
        copyName(name, sizeof(name), cached + 0x14);
        pf::logError("speech load: kept open: %s handle %08x, %u users, %u bytes", name,
                     unsigned(rc::ld32(cached + 0xc)), unsigned(rc::ld32(cached + 8)),
                     unsigned(rc::ld32(cached + 0x10)));
    }
    const unsigned count = s_traced < TraceSize ? s_traced : TraceSize;
    for (unsigned k = count; k > 0; --k)
    {
        const Entry& e = s_trace[(s_traced - k) % TraceSize];
        pf::logError("speech load: %u us: %s %s on %08x, op %08x status %08x, request %08x buffer %08x size %u, "
                     "done %d, first %08x", unsigned(e.us), s_events[e.event], e.name, unsigned(e.thread),
                     unsigned(e.id), unsigned(e.status), unsigned(e.request), unsigned(e.buffer), unsigned(e.size),
                     int(e.done), unsigned(e.first));
    }
}
#endif

// The load called back (esi in 0x57E800, ebx in 0x57C3F0).
reg32 queuedLoad(const x86::CPU& cpu, const SetInfo& info, reg32 part, reg32 buffer)
{
    for (reg32 load : {cpu.esi, cpu.ebx})
    {
        if (load >= 0x10000 && (load & 3) == 0 && win32::MemMap::isGuestRange(load, 0x7c)
            && rc::ld32(load + LoadCallback) == info.callback && rc::ld32(load + LoadArgument) == part
            && rc::ld32(load + LoadBuffer) == buffer)
            return load;
    }
    return 0;
}

// Queues the load again.
void reload(win32::WinApplication* app, x86::CPU& cpu, reg32 load)
{
    const x86::CPU saved = cpu;
    const reg32 args[] = {rc::ld32(load + LoadBuffer), load + LoadName, rc::ld32(load + LoadOffset),
                          rc::ld32(load + LoadSize), rc::ld32(load + LoadCallback), rc::ld32(load + LoadArgument)};
    for (int i = 5; i >= 0; --i)
    {
        cpu.esp -= 4;
        rc::st32(cpu.esp, args[i]);
    }
    cpu.esp -= 4;
    rc::st32(cpu.esp, 0);
    app->dynamic_call(LoadFile, cpu);
    if (cpu.terminate)
        return;
    const x86::FPU fpu = cpu.fpu;
    cpu = saved;
    cpu.fpu = fpu;
}

struct Reference
{
    std::vector<uint8_t> bytes;             // empty: not certain what the game should have read
    uint32_t offset = 0;
};

bool readAt(win32::File& file, uint32_t offset, void* out, uint32_t size)
{
    x86::reg32 done = 0;
    return file.seek(0, x86::sreg32(offset)) == offset && file.read(out, size, &done) && done == size;
}

// The load's file read anew, through a handle of its own.
Reference reference(const char* name, reg32 size)
{
    Reference r;
    struct stat status;
    if (stat(win32::File::hostPath((std::string("C:\\") + name).c_str()).c_str(), &status) == 0)
        return r;
    win32::File file(Archive, win32::GENERIC_READ, 0, win32::OPEN_EXISTING);
    uint8_t head[16];
    if (!file || !readAt(file, 0, head, sizeof(head)))
        return r;
    const uint32_t directorySize = be32(head + 12);
    if (directorySize < sizeof(head) || directorySize > MaxDirectory)
        return r;
    std::vector<uint8_t> directory(directorySize);
    uint32_t bytes = 0;
    if (!readAt(file, 0, directory.data(), directorySize)
        || !findEntry(directory.data(), directorySize, name, &r.offset, &bytes) || bytes != size || !bytes
        || bytes > MaxDirectory)
        return r;
    r.bytes.resize(bytes);
    if (!readAt(file, r.offset, r.bytes.data(), bytes))
        r.bytes.clear();
    return r;
}

void logBad(const x86::CPU& cpu, const char* name, const char* why, reg32 buffer, reg32 size, reg32 load, bool live,
            const Reference& file)
{
    pf::logError("speech load: %s ended with %s: buffer %08x (%s), %u bytes, status %u, load %08x state %u, %u bytes "
                 "asked for; its file: %s +%x", name, why, unsigned(buffer), live ? "allocated" : "freed",
                 unsigned(size), unsigned(rc::ld32(cpu.esp + 8)), unsigned(load),
                 unsigned(load ? rc::ld32(load + LoadState) : 0), unsigned(load ? rc::ld32(load + LoadIssued) : 0), file.bytes.empty() ? "not certain" : Archive,
                 unsigned(file.offset));
    const uint8_t* data = rc::host(buffer);
    for (int row = 0; row < 4; ++row, data += 16)
        pf::logError("speech load: +%02x: %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x "
                     "%02x", row * 16, data[0], data[1], data[2], data[3], data[4], data[5], data[6], data[7], data[8],
                     data[9], data[10], data[11], data[12], data[13], data[14], data[15]);
#ifdef DEV_TOOLS
    dump(cpu);
#endif
}

template <int S>
void loadedHook(win32::WinApplication* app, x86::CPU& cpu)
{
    const SetInfo& info = s_info[S];
    const reg32 part = rc::ld32(cpu.esp + 4);
    const reg32 buffer = part < PartCount ? rc::ld32(info.buffers[part]) : 0;
    if (!buffer)
    {
        s_loaded[S](app, cpu);
        return;
    }
    const reg32 load = queuedLoad(cpu, info, part, buffer);
    const reg32 size = load ? rc::ld32(load + LoadSize) : 0;
    const std::string name = load ? reinterpret_cast<const char*>(rc::host(load + LoadName)) : info.name;
    Reference file;
    if (load && size <= MaxDirectory)
        file = reference(name.c_str(), size);
    if (part == Csi && !validCsi(file.bytes.data(), file.bytes.size()))
        file.bytes.clear();
    uint8_t* const data = rc::host(buffer);
    const bool empty = unread(data, FillBytes);
    const bool invalid = part == Csi && load && !validCsi(data, size);
    bool bad = file.bytes.empty() ? empty || invalid : memcmp(data, file.bytes.data(), size) != 0;
    const bool live = rc::ld8(buffer - BlockMark) == 0x22;
    if (bad)
    {
        const char* const why = empty ? "nothing read" : invalid ? "no valid .csi" : "other data than the file's";
        logBad(cpu, name.c_str(), why, buffer, size, load, live, file);
        if (live && !file.bytes.empty())
        {
            memcpy(data, file.bytes.data(), size);
            bad = memcmp(data, file.bytes.data(), size) != 0;
            pf::logError("speech load: %s %s", name.c_str(), bad ? "still wrong" : "put right from the file");
        }
    }
    Action action = s_sets[S].loaded(Part(part), bad);
    if (action == Reload && (!load || !live || !file.bytes.empty()))
    {
        action = Drop;
        s_sets[S].drop();
    }
    if (action == Pass)
    {
        s_loaded[S](app, cpu);
        return;
    }
    if (action == Reload)
    {
        pf::logError("speech load: %s asked for again", name.c_str());
        reload(app, cpu, load);
        if (cpu.terminate)
            return;
    }
    else
    {
        pf::logError("speech load: %s left out, no speech this time", name.c_str());
        if (!live)
            rc::st32(info.buffers[part], 0);
        else if (part == Csi)
            memset(data, 0, CsiHeader);
    }
    cpu.esp += 4;
}

}

void configure(win32::WinApplication& app)
{
    s_loaded[0] = app.replaceMethod(s_info[0].callback, &loadedHook<0>);
    s_loaded[1] = app.replaceMethod(s_info[1].callback, &loadedHook<1>);
#ifdef DEV_TOOLS
    s_opened = app.replaceMethod(0x57b800, &openedHook);
    s_read = app.replaceMethod(0x579b20, &readHook);
    s_served = app.replaceMethod(0x5735e0, &servedHook);
#endif
}

}}
