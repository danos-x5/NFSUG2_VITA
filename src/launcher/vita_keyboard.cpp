// SceLibIme: opened over the launcher's screen, updated once a frame on the main thread.

#include "vita_keyboard.h"
#include <platform/log.h>
#include <psp2/libime.h>
#include <psp2/sysmodule.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace ug2 { namespace launcher {

namespace
{

const unsigned TextMax = 128;

alignas(16) uint8_t s_work[SCE_IME_WORK_BUFFER_SIZE];
SceWChar16 s_initial[TextMax + 1];
SceWChar16 s_text[SCE_IME_MAX_PREEDIT_LENGTH + TextMax + 1];
SceUInt32 s_caret;
bool s_changed, s_enter, s_closed;

void handler(void*, const SceImeEventData* e)
{
    switch (e->id)
    {
    case SCE_IME_EVENT_UPDATE_TEXT:
        s_caret = e->param.text.caretIndex;
        s_changed = true;
        break;
    case SCE_IME_EVENT_UPDATE_CARET:
        s_caret = e->param.caretIndex;
        s_changed = true;
        break;
    case SCE_IME_EVENT_PRESS_ENTER:
        s_enter = true;
        break;
    case SCE_IME_EVENT_PRESS_CLOSE:
        s_closed = true;
        break;
    default:
        break;
    }
}

bool fail(const char* what, int code, std::string* error)
{
    char line[96];
    snprintf(line, sizeof(line), "%s: 0x%08x", what, unsigned(code));
    pf::logError("launcher: keyboard: %s", line);
    *error = line;
    return false;
}

}

bool VitaKeyboard::open(const std::string& text, unsigned maxLength, std::string* error)
{
    if (m_open)
        return true;
    int r = sceSysmoduleIsLoaded(SCE_SYSMODULE_IME) == SCE_SYSMODULE_LOADED ? 0 : sceSysmoduleLoadModule(SCE_SYSMODULE_IME);
    if (r < 0)
        return fail("the keyboard's module", r, error);
    maxLength = std::min(maxLength, TextMax);
    memset(s_initial, 0, sizeof(s_initial));
    memset(s_text, 0, sizeof(s_text));
    const size_t n = std::min<size_t>(text.size(), maxLength);
    for (size_t i = 0; i < n; ++i)
        s_text[i] = s_initial[i] = SceWChar16(uint8_t(text[i]));
    s_caret = SceUInt32(n);
    s_changed = s_enter = s_closed = false;
    SceImeParam param;
    sceImeParamInit(&param);
    param.type = SCE_IME_TYPE_BASIC_LATIN;
    param.option = SCE_IME_OPTION_NO_AUTO_CAPITALIZATION | SCE_IME_OPTION_NO_ASSISTANCE;
    param.work = s_work;
    param.handler = &handler;
    param.initialText = s_initial;
    param.maxTextLength = maxLength;
    param.inputTextBuffer = s_text;
    r = sceImeOpen(&param);
    if (r < 0)
        return fail("sceImeOpen", r, error);
    m_open = true;
    pf::logInfo("launcher: keyboard opened");
    return true;
}

cfgui::Keyboard::Event VitaKeyboard::poll(std::string* text, int* caret)
{
    if (!m_open)
        return Event::Closed;
    const int r = sceImeUpdate();
    const bool changed = s_changed, enter = s_enter, closed = s_closed;
    s_changed = s_enter = s_closed = false;
    text->clear();
    for (size_t i = 0; i < TextMax && s_text[i]; ++i)
        *text += s_text[i] < 0x80 ? char(s_text[i]) : '?';
    *caret = int(std::min<size_t>(s_caret, text->size()));
    if (enter)
        return Event::Enter;
    if (closed || r < 0)
    {
        if (r < 0)
            pf::logInfo("launcher: the keyboard is gone (0x%08x)", unsigned(r));
        close();
        return Event::Closed;
    }
    return changed ? Event::Text : Event::None;
}

void VitaKeyboard::close()
{
    if (!m_open)
        return;
    m_open = false;
    const int r = sceImeClose();
    memset(s_initial, 0, sizeof(s_initial));
    memset(s_text, 0, sizeof(s_text));
    pf::logInfo("launcher: keyboard closed (0x%08x)", unsigned(r));
}

}}
