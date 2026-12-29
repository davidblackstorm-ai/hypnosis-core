//==============================================================================
//  HYPNOSIS CORE - VOLT MACHYNE
//  Tastiera.cpp
//==============================================================================
#include "Tastiera.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#elif JUCE_MAC
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

namespace hypnosis
{
namespace
{
#if JUCE_WINDOWS
void* chiHaIlFuoco (void*) { return GetFocus(); }
void* conserva (void* f)   { return f; }
void lascia (void*) {}
void rendiA (void* nostra, void* precedente)
{
    const auto n = static_cast<HWND> (nostra), p = static_cast<HWND> (precedente);
    if (GetFocus() != n || p == n)                    // l'utente e' gia' altrove, oppure la tastiera era nostra anche prima
        return;
    // Puo' essere anche in un'altra finestra della DAW: quella del plugin di solito e' separata da quella principale.
    if (IsWindow (p) && GetWindowThreadProcessId (p, nullptr) == GetCurrentThreadId())
        SetFocus (p);
    else if (GetAncestor (n, GA_ROOT) != n)
        SetFocus (GetAncestor (n, GA_PARENT));        // chi l'aveva non c'e' piu' o e' in un altro programma: alla cornice della DAW
}
#elif JUCE_MAC
template <typename Risposta, typename... Dati>
Risposta manda (id a, const char* messaggio, Dati... dati)
{
    return reinterpret_cast<Risposta (*) (id, SEL, Dati...)> (objc_msgSend) (a, sel_registerName (messaggio), dati...);
}
void* chiHaIlFuoco (void* vista)
{
    const id finestra = manda<id> (static_cast<id> (vista), "window");
    return finestra != nullptr ? manda<id> (finestra, "firstResponder") : nullptr;
}
void* conserva (void* f) { return f != nullptr ? manda<id> (static_cast<id> (f), "retain") : nullptr; }
void lascia (void* f)    { if (f != nullptr) manda<void> (static_cast<id> (f), "release"); }
void rendiA (void* nostra, void* precedente)
{
    const id n = static_cast<id> (nostra), p = static_cast<id> (precedente);
    const id finestra = manda<id> (n, "window");
    if (finestra == nullptr || p == nullptr || p == n || manda<id> (finestra, "firstResponder") != n)
        return;
    if (p == finestra)
        manda<BOOL> (finestra, "makeFirstResponder:", static_cast<id> (nullptr));
    else if (manda<BOOL> (p, "respondsToSelector:", sel_registerName ("window")) && manda<id> (p, "window") == finestra)
        manda<BOOL> (finestra, "makeFirstResponder:", p);
}
#else
void* chiHaIlFuoco (void*) { return nullptr; }
void* conserva (void* f)   { return f; }
void lascia (void*) {}
void rendiA (void*, void*) {}
#endif
}

Tastiera::Tastiera (juce::Component& finestra) : ed (finestra)
{
    setAccessible (false);
    setInterceptsMouseClicks (false, false);
}
Tastiera::~Tastiera() { dimentica(); }

void Tastiera::prendi()
{
    if (prestata || ed.hasKeyboardFocus (true))
        return;
    if (auto* nativa = ed.getWindowHandle())
        precedente = conserva (chiHaIlFuoco (nativa));
    prestata = true;
    setWantsKeyboardFocus (true);                     // solo adesso: a menu chiuso il tasto Tab non deve trovarlo
    grabKeyboardFocus();
}
void Tastiera::rendi()
{
    if (! prestata)
        return;
    if (ed.hasKeyboardFocus (true))
        juce::Component::unfocusAllComponents();
    if (auto* nativa = ed.getWindowHandle())
        rendiA (nativa, precedente);
    dimentica();
}
void Tastiera::tieni()
{
    if (prestata)
        dimentica();
}
void Tastiera::dimentica()
{
    lascia (std::exchange (precedente, nullptr));
    prestata = false;
    setWantsKeyboardFocus (false);
}
} // namespace hypnosis
