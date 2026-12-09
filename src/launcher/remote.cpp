// Remote test console in the launcher: the game console's protocol for the start-up and Settings screens. A
// development tool; docs/remote-console.md.

#ifdef DEV_TOOLS

#include "remote.h"
#include "net.h"
#include "../dev/console_core.h"
#include <platform/cfgfile.h>
#include <platform/log.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/power.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

namespace ug2 { namespace launcher { namespace remote {

namespace
{

using namespace ug2::console;

enum class Job { None, State, Text, Shot, ShotHalf };

struct Drawn
{
    int x, y, w, h;
    std::string text;
};

std::atomic<bool> s_running{false}, s_stop{false}, s_connected{false};
uint32_t s_listenIp;
uint16_t s_port;
SceUID s_thread = -1;

std::mutex s_inputLock;
Injector s_injector;
std::atomic<bool> s_inputActive{false};

std::mutex s_logLock;
LogRing* s_ring;

// Main thread's screen, and the jobs it serves at presented().
std::mutex s_jobLock;
Job s_job = Job::None;
bool s_jobDone = false;
std::string s_jobReply;
std::vector<uint32_t> s_jobPixels;            // the canvas, converted on the console thread
std::string s_screen = "starting";
std::function<std::string()> s_describe;
std::vector<Drawn> s_drawing, s_drawn;      // this frame's texts, the last frame's

void textSink(int x, int y, int w, int h, const std::string& text)
{
    s_drawing.push_back({ x, y, w, h, text });
}

void logTap(const char* text, unsigned length)
{
    std::lock_guard<std::mutex> hold(s_logLock);
    if (s_ring)
        s_ring->append(text, length, 1);
}

uint32_t parseIp(const char* text)
{
    SceNetInAddr a;
    return sceNetInetPton(SCE_NET_AF_INET, text, &a) == 1 ? sceNetNtohl(a.s_addr) : 0;
}

bool wouldBlock(int r)
{
    return r < 0 && (r & 0xff) == SCE_NET_EAGAIN;
}

class Client
{
public:
    int socket = -1;

    void attach(int s)
    {
        socket = s;
        m_reader = LineReader();
        m_follow = false;
        m_watchUs = 0;
        std::lock_guard<std::mutex> hold(s_logLock);
        m_logSeq = s_ring->next();
    }

    void drop()
    {
        if (socket < 0)
            return;
        sceNetSocketClose(socket);
        socket = -1;
        s_connected = false;
        cfgui::g_textSink = nullptr;
        std::lock_guard<std::mutex> hold(s_inputLock);
        s_injector.releaseAll();
        s_inputActive = false;
    }

    bool send(const void* data, size_t size)
    {
        const char* p = static_cast<const char*>(data);
        const uint64_t until = sceKernelGetProcessTimeWide() + 20000000;
        while (size && socket >= 0)
        {
            const int n = sceNetSend(socket, p, unsigned(std::min<size_t>(size, 32768)), 0);
            if (n > 0)
            {
                p += n;
                size -= size_t(n);
            }
            else if (!wouldBlock(n) || sceKernelGetProcessTimeWide() > until)
                drop();
            else
                sceKernelDelayThread(5000);
        }
        return socket >= 0;
    }

    bool line(const std::string& text)
    {
        const std::string l = text + "\n";
        return send(l.data(), l.size());
    }

    void receive()
    {
        char buffer[1024];
        for (;;)
        {
            const int n = sceNetRecv(socket, buffer, sizeof(buffer), 0);
            if (wouldBlock(n))
                return;
            if (n <= 0)
            {
                drop();
                return;
            }
            std::vector<std::string> lines;
            m_reader.push(buffer, n, &lines);
            for (const std::string& l : lines)
                if (!handle(l))
                    return;
        }
    }

    void tick()
    {
        if (socket < 0)
            return;
        const uint64_t now = sceKernelGetProcessTimeWide();
        if (m_follow)
        {
            std::vector<std::string> lines;
            {
                std::lock_guard<std::mutex> hold(s_logLock);
                m_logSeq = s_ring->since(m_logSeq, 200, &lines);
            }
            for (const std::string& l : lines)
                if (!line("~log " + l))
                    return;
        }
        if (m_watchUs && now >= m_nextWatch)
        {
            m_nextWatch = now + m_watchUs;
            std::string reply;
            if (ask(Job::State, &reply, nullptr))
                line("~state " + reply);
        }
    }

    bool busy() const { return m_follow || m_watchUs; }

private:
    LineReader m_reader;
    bool m_follow = false;
    uint64_t m_watchUs = 0, m_nextWatch = 0, m_logSeq = 0;

    // Waits for the main thread's next frame.
    bool ask(Job job, std::string* reply, std::vector<uint8_t>* image)
    {
        {
            std::lock_guard<std::mutex> hold(s_jobLock);
            s_job = job;
            s_jobDone = false;
        }
        for (int i = 0; i < 300; ++i)
        {
            sceKernelDelayThread(10000);
            std::vector<uint32_t> pixels;
            {
                std::lock_guard<std::mutex> hold(s_jobLock);
                if (!s_jobDone)
                    continue;
                *reply = s_jobReply;
                pixels.swap(s_jobPixels);
            }
            if (image && !pixels.empty())
                *image = bmpImage(pixels.data(), uint32_t(cfgui::Width), uint32_t(cfgui::Height), uint32_t(cfgui::Width),
                                  job == Job::ShotHalf);
            return true;
        }
        std::lock_guard<std::mutex> hold(s_jobLock);
        s_job = Job::None;
        return false;
    }

    static bool coords(const Words& w, int first, int count, float* out)
    {
        for (int i = 0; i < count; ++i)
        {
            double v;
            if (!number(w.word[first + i], 0, i % 2 ? ScreenHeight - 1 : ScreenWidth - 1, &v))
                return false;
            out[i] = float(v);
        }
        return true;
    }

    static bool ms(const Words& w, int index, uint32_t fallback, uint32_t* out, uint32_t high = 600000)
    {
        double v;
        if (w.count <= index)
            *out = fallback;
        else if (!number(w.word[index], 0, high, &v))
            return false;
        else
            *out = uint32_t(v);
        return true;
    }

    bool handle(const std::string& text)
    {
        if (text == Overlong)
            return line("err line too long");
        Words w;
        if (!split(text, &w))
            return line("err bad characters or too many words");
        if (!w.count)
            return true;
        const std::string& c = w.word[0];
        const uint64_t now = sceKernelGetProcessTimeWide();
        float p[4];
        uint32_t t = 0;
        if (c == "ping")
            return line("ok pong");
        if (c == "help")
            return line("= launcher: tap X Y [MS] | hold X Y [MS] | drag X0 Y0 X1 Y1 [MS] | btn NAME [MS] | down NAME | up NAME") &&
                   line("= stick L X Y [MS] | release | state | watch MS | text | shot [half] | log [N] | follow [on|off] | mark TEXT | ping") &&
                   line("ok");
        if (c == "tap" || c == "hold")
        {
            const bool tap = c == "tap";
            if ((w.count != 3 && w.count != 4) || !coords(w, 1, 2, p) || !ms(w, 3, tap ? 100 : 1000, &t))
                return line("err usage: " + c + " X Y [MS]");
            bool ok;
            {
                std::lock_guard<std::mutex> hold(s_inputLock);
                ok = s_injector.finger(p[0], p[1], p[0], p[1], now, tap && !t ? 100 : t);
                s_inputActive = true;
            }
            return line(ok ? "ok" : "err all fingers down");
        }
        if (c == "drag")
        {
            if ((w.count != 5 && w.count != 6) || !coords(w, 1, 4, p) || !ms(w, 5, 400, &t, 60000) || !t)
                return line("err usage: drag X0 Y0 X1 Y1 [MS]");
            bool ok;
            {
                std::lock_guard<std::mutex> hold(s_inputLock);
                ok = s_injector.finger(p[0], p[1], p[2], p[3], now, t);
                s_inputActive = true;
            }
            return line(ok ? "ok" : "err all fingers down");
        }
        if (c == "btn" || c == "down" || c == "up")
        {
            const int bit = w.count >= 2 ? inputBit(w.word[1]) : -1;
            if (bit < 0 || (c != "btn" && w.count != 2) || (c == "btn" && !ms(w, 2, 100, &t)) || w.count > 3)
                return line("err usage: btn NAME [MS] | down NAME | up NAME");
            std::lock_guard<std::mutex> hold(s_inputLock);
            if (c == "up")
                s_injector.lift(bit);
            else
                s_injector.press(bit, now, c == "down" ? 0 : std::max<uint32_t>(t, 1));
            s_inputActive = true;
            return line("ok");
        }
        if (c == "stick")
        {
            double x, y;
            if (w.count < 4 || w.count > 5 || (w.word[1] != "L" && w.word[1] != "R" && w.word[1] != "l" && w.word[1] != "r") ||
                !number(w.word[2], -1, 1, &x) || !number(w.word[3], -1, 1, &y) || !ms(w, 4, 0, &t))
                return line("err usage: stick L|R X Y [MS]");
            std::lock_guard<std::mutex> hold(s_inputLock);
            s_injector.stick(w.word[1] == "R" || w.word[1] == "r", float(x), float(y), now, t);
            s_inputActive = true;
            return line("ok");
        }
        if (c == "release")
        {
            std::lock_guard<std::mutex> hold(s_inputLock);
            s_injector.releaseAll();
            return line("ok");
        }
        if ((c == "state" || c == "text") && w.count == 1)
        {
            std::string reply;
            if (!ask(c == "state" ? Job::State : Job::Text, &reply, nullptr))
                return line("err the launcher did not draw a frame in time");
            return line("= " + reply) && line("ok");
        }
        if (c == "shot" && (w.count == 1 || (w.count == 2 && w.word[1] == "half")))
        {
            std::string reply;
            std::vector<uint8_t> image;
            if (!ask(w.count == 2 ? Job::ShotHalf : Job::Shot, &reply, &image) || image.empty())
                return line("err no frame");
            return line("= bin " + std::to_string(image.size()) + " bmp") && send(image.data(), image.size()) && line("ok");
        }
        if (c == "watch")
        {
            if (w.count != 2 || !ms(w, 1, 0, &t, 3600000) || (t && t < 100))
                return line("err usage: watch MS (100 or more; 0 stops)");
            m_watchUs = uint64_t(t) * 1000;
            m_nextWatch = now;
            return line("ok");
        }
        if (c == "log")
        {
            if (w.count > 2 || !ms(w, 1, 50, &t, 2000))
                return line("err usage: log [N]");
            std::vector<std::string> lines;
            {
                std::lock_guard<std::mutex> hold(s_logLock);
                s_ring->since(s_ring->next() > t ? s_ring->next() - t : 0, t, &lines);
            }
            for (const std::string& l : lines)
                if (!line("= " + l))
                    return false;
            return line("ok " + std::to_string(lines.size()));
        }
        if (c == "follow")
        {
            if (w.count > 2 || (w.count == 2 && w.word[1] != "on" && w.word[1] != "off"))
                return line("err usage: follow [on|off]");
            m_follow = w.count == 1 || w.word[1] == "on";
            std::lock_guard<std::mutex> hold(s_logLock);
            m_logSeq = s_ring->next();
            return line("ok");
        }
        if (c == "mark")
        {
            pf::logInfo("remote: mark: %s", w.rest.c_str());
            return line("ok");
        }
        return line("err not in the launcher, or bad arguments (help lists them)");
    }
};

int listenOn(uint32_t* localIp, uint32_t* netmask)
{
    SceNetCtlInfo info;
    *localIp = sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) >= 0 ? parseIp(info.ip_address) : 0;
    *netmask = sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &info) >= 0 ? parseIp(info.netmask) : 0;
    const uint32_t ip = s_listenIp ? s_listenIp : *localIp;
    if (!ip)
        return -1;
    const int s = sceNetSocket("remote", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    if (s < 0)
        return -1;
    const int one = 1;
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &one, sizeof(one));
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
    SceNetSockaddrIn a;
    memset(&a, 0, sizeof(a));
    a.sin_len = sizeof(a);
    a.sin_family = SCE_NET_AF_INET;
    a.sin_port = sceNetHtons(s_port);
    a.sin_addr.s_addr = sceNetHtonl(ip);
    if (sceNetBind(s, reinterpret_cast<SceNetSockaddr*>(&a), sizeof(a)) < 0 || sceNetListen(s, 1) < 0)
    {
        sceNetSocketClose(s);
        return -1;
    }
    pf::logInfo("remote: console listening on %u.%u.%u.%u:%u (development tool, one client, local network only)", ip >> 24,
                (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, unsigned(s_port));
    return s;
}

int remoteThread(SceSize, void*)
{
    Client client;
    int listener = -1;
    uint32_t localIp = 0, netmask = 0;
    while (!s_stop)
    {
        if (listener < 0)
        {
            std::string error;
            if (net::start("app0:launcher/cacert.pem", false, &error))
                listener = listenOn(&localIp, &netmask);
            if (listener < 0)
            {
                sceKernelDelayThread(2000000);
                continue;
            }
        }
        SceNetSockaddrIn peer;
        unsigned int length = sizeof(peer);
        const int s = sceNetAccept(listener, reinterpret_cast<SceNetSockaddr*>(&peer), &length);
        if (s < 0 && !wouldBlock(s))
        {
            // The downloads and the updater stop the network when done: listen again once it is back.
            client.drop();
            sceNetSocketClose(listener);
            listener = -1;
            continue;
        }
        if (s >= 0)
        {
            const uint32_t ip = sceNetNtohl(peer.sin_addr.s_addr);
            if (!peerAllowed(ip, localIp, netmask) || client.socket >= 0)
            {
                static const char Busy[] = "err busy or not on the local network\n";
                sceNetSend(s, Busy, sizeof(Busy) - 1, 0);
                sceNetSocketClose(s);
            }
            else
            {
                const int one = 1;
                sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
                client.attach(s);
                cfgui::g_textSink = textSink;
                s_connected = true;
                pf::logInfo("remote: client connected");
                client.line("ok NFSU2 remote console 1 launcher");
            }
        }
        if (client.socket >= 0)
        {
            client.receive();
            client.tick();
        }
        sceKernelDelayThread(client.socket >= 0 ? (client.busy() ? 20000 : 30000) : 200000);
    }
    client.drop();
    if (listener >= 0)
        sceNetSocketClose(listener);
    return sceKernelExitDeleteThread(0);
}

std::string stateFields()
{
    std::string j = "{";
    jsonText(&j, "side", "launcher");
    jsonText(&j, "screen", s_screen);
    jsonNumber(&j, "uptime", double(sceKernelGetProcessTimeWide()) / 1e6);
    jsonInt(&j, "battery", scePowerGetBatteryLifePercent());
    const std::string more = s_describe ? s_describe() : std::string();
    if (!more.empty())
        j += "," + more;
    return j + "}";
}

std::string textFields()
{
    std::string j = "{", list = "[";
    jsonText(&j, "screen", s_screen);
    for (const Drawn& d : s_drawn)
    {
        std::string e = "{";
        jsonText(&e, "text", d.text);
        jsonInt(&e, "x0", d.x);
        jsonInt(&e, "y0", d.y);
        jsonInt(&e, "x1", d.x + d.w);
        jsonInt(&e, "y1", d.y + d.h);
        list += (list.size() > 1 ? "," : "") + e + "}";
    }
    jsonField(&j, "texts", list + "]");
    return j + "}";
}

const char* const TabNames[] = { "mods", "config", "online", "update" };
const char* const ScreenNames[] = { "manager", "confirm_cancel", "confirm_save", "closed", "confirm_download", "downloading",
                                    "confirm_stop", "download_error", "updating", "update_error", "confirm_activate",
                                    "activating", "activate_error", "keyboard", "name_checking", "name_result" };
const char* const NameStates[] = { "unknown", "checking", "yours", "taken", "not_allowed", "limited", "no_connection", "free" };
const char* const PassStates[] = { "none", "invalid", "making", "set", "failed", "unavailable" };
const char* const UpdateStates[] = { "unavailable", "checking", "latest", "available", "check_failed" };

}

std::string settingsFields(const cfgui::Configurator& ui)
{
    std::string j = "{";
    jsonText(&j, "tab", TabNames[int(ui.tab()) % 4]);
    jsonText(&j, "dialog", ScreenNames[int(ui.screen()) % 16]);
    jsonInt(&j, "selection", ui.selection());
    jsonText(&j, "selectedKey", ui.selectedKey());
    jsonBool(&j, "onButtons", ui.onButtons());
    jsonInt(&j, "buttonFocus", ui.buttonFocus());
    jsonInt(&j, "changes", ui.changeCount());
    jsonText(&j, "popup", ui.popupText());
    jsonText(&j, "progress", ui.progressText());
    jsonNumber(&j, "progressFraction", ui.progressFraction());
    const cfgui::Usernames::View& name = ui.username();
    jsonText(&j, "username", name.name);
    jsonText(&j, "usernameState", NameStates[int(name.state) % 8]);
    jsonText(&j, "passphrase", PassStates[int(name.pass) % 6]);
    jsonText(&j, "usernameProblem", name.problem);
    jsonText(&j, "keyboardText", ui.keyboardText());
    jsonText(&j, "updateState", UpdateStates[int(ui.updateState()) % 5]);
    const cfgui::OnlineNet::Status& net = ui.onlineStatus();
    jsonBool(&j, "serverReachable", net.reachable);
    jsonInt(&j, "pingMs", net.pingMs);
    jsonInt(&j, "activateStep", int(ui.activateStep()));
    std::string rows = "[";
    for (const auto& r : ui.shownRows())
        rows += (rows.size() > 1 ? "," : "") + std::string("[") + jsonString(r.first) + "," + jsonString(r.second) + "]";
    jsonField(&j, "rows", rows + "]");
    return j.substr(1);
}

void start(const std::string& cfgText)
{
    std::string spec;
    if (s_running || !pf::cfgfile::find(cfgText, "remote_console", &spec) || spec.empty())
        return;
    if (!parseListen(spec, &s_listenIp, &s_port))
    {
        pf::logError("remote: remote_console=%s: expected PORT or IP:PORT", spec.c_str());
        return;
    }
    s_ring = new LogRing();
    pf::logSetTap(logTap);
    s_thread = sceKernelCreateThread("remote", remoteThread, 0x10000100 + 64, 64 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_2,
                                     nullptr);
    if (s_thread < 0 || sceKernelStartThread(s_thread, 0, nullptr) < 0)
        return;
    s_running = true;
    pf::logInfo("remote: remote console on (remote_console=%s); a development tool", spec.c_str());
}

void stop()
{
    if (!s_running)
        return;
    s_stop = true;
    SceUInt timeout = 1000000;
    sceKernelWaitThreadEnd(s_thread, nullptr, &timeout);
    s_running = false;
}

void merge(cfgui::Input* input, uint64_t nowUs)
{
    if (!s_inputActive.load(std::memory_order_relaxed))
        return;
    Sample s;
    {
        std::lock_guard<std::mutex> hold(s_inputLock);
        s_injector.apply(&s, nowUs);
        s_inputActive = s_injector.active();
    }
    static const uint32_t Buttons[InputCount] = {
        cfgui::BtnCross, cfgui::BtnCircle, cfgui::BtnSquare, cfgui::BtnTriangle, cfgui::BtnL, cfgui::BtnR,
        cfgui::BtnSelect, cfgui::BtnStart, cfgui::BtnUp, cfgui::BtnDown, cfgui::BtnLeft, cfgui::BtnRight,
    };
    for (int b = 0; b < InputCount; ++b)
        if (s.inputs & (1u << b))
            input->buttons |= Buttons[b];
    if (s.stickSet[0])
        input->stickX = std::max(0, std::min(255, int(128 + 127 * s.sticks[0])));
    if (s.stickSet[1])
        input->stickY = std::max(0, std::min(255, int(128 + 127 * s.sticks[1])));
    if (s.stickSet[3])
        input->rightY = std::max(0, std::min(255, int(128 + 127 * s.sticks[3])));
    if (s.touchCount)
    {
        input->touch = true;
        input->touchX = int(s.touches[0].x * ScreenWidth);
        input->touchY = int(s.touches[0].y * ScreenHeight);
    }
}

void setScreen(const char* name, std::function<std::string()> describe)
{
    if (!s_running)
        return;
    std::lock_guard<std::mutex> hold(s_jobLock);
    if (s_screen != name)
        pf::logInfo("remote: screen %s", name);
    s_screen = name;
    s_describe = describe;
}

void presented(const cfgui::Canvas& canvas)
{
    if (!s_connected.load(std::memory_order_relaxed))
        return;
    std::lock_guard<std::mutex> hold(s_jobLock);
    s_drawn.swap(s_drawing);
    s_drawing.clear();
    if (s_job == Job::None)
        return;
    if (s_job == Job::State)
        s_jobReply = stateFields();
    else if (s_job == Job::Text)
        s_jobReply = textFields();
    else
    {
        s_jobPixels.resize(size_t(cfgui::Width) * cfgui::Height);
        for (int y = 0; y < cfgui::Height; ++y)
            memcpy(&s_jobPixels[size_t(y) * cfgui::Width], canvas.pixels + size_t(y) * canvas.stride, cfgui::Width * 4);
    }
    s_job = Job::None;
    s_jobDone = true;
}

}}}

#endif
