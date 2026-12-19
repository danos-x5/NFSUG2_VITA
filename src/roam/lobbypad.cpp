// The race lobby card's keys on the Vita's d-pad, after th0mk's nfsu2-web runtime/dinput_pad.c lobby_pad (9e02302,
// MIT, LICENSE.nfsu2-web): while the card offers them, left or right held 0.6 s does its action; let go before, the
// game gets its own press. Port change: no check of the player's joypad configuration (our control types own it).
#include <lib/controls.h>

#include <atomic>
#include <cstdint>

namespace
{

const uint64_t HoldUs = 600000, TapUs = 120000, FreshUs = 250000;

std::atomic<int> s_offer[2];                // left, right: roam_plat.h ROAM_LB_*, 0 none
std::atomic<uint64_t> s_offerAt{0};
std::atomic<int> s_fired{0};

struct Hold
{
    bool held = false, fired = false;
    uint64_t t0 = 0, tapUntil = 0;
};
Hold s_hold[2];
uint64_t s_now;

}

extern "C"
{

void pad_lobby_offer(int left, int right)
{
    s_offer[0].store(left);
    s_offer[1].store(right);
    s_offerAt.store(s_now ? s_now : 1);
}

int pad_lobby_take(void)
{
    return s_fired.exchange(0);
}

}

namespace roam { namespace lobbypad
{

// The pad thread's filter of the raw inputs (win32::Gamepad::setPadFilter).
uint32_t filter(uint32_t inputs, uint64_t now)
{
    s_now = now;
    static const win32::controls::Input dir[2] = { win32::controls::DpadLeft, win32::controls::DpadRight };
    const bool fresh = now - s_offerAt.load() <= FreshUs;
    for (int k = 0; k < 2; ++k)
    {
        const uint32_t bit = win32::controls::bit(dir[k]);
        const int offer = fresh ? s_offer[k].load() : 0;
        const bool down = (inputs & bit) != 0;
        Hold& h = s_hold[k];
        if (down && !h.held && offer)
        {
            h.held = true;
            h.fired = false;
            h.t0 = now;
        }
        if (h.held)
        {
            if (!down)
            {
                h.held = false;
                if (!h.fired)
                    h.tapUntil = now + TapUs;
            }
            else if (!h.fired && now - h.t0 >= HoldUs)
            {
                h.fired = true;
                if (offer)
                    s_fired.store(offer);
            }
            inputs &= ~bit;
        }
        if (now < h.tapUntil)
            inputs |= bit;
    }
    return inputs;
}

}}
