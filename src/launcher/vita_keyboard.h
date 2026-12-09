#ifndef LAUNCHER_VITA_KEYBOARD_H_
#define LAUNCHER_VITA_KEYBOARD_H_

// The Vita's own keyboard through SceLibIme: the system draws it over the launcher's CPU-drawn screen, no GXM.

#include "cfgui.h"

namespace ug2 { namespace launcher {

class VitaKeyboard : public cfgui::Keyboard
{
public:
    ~VitaKeyboard() override { close(); }

    bool open(const std::string& text, unsigned maxLength, std::string* error) override;
    Event poll(std::string* text, int* caret) override;
    void close() override;

private:
    bool m_open = false;
};

}}

#endif
