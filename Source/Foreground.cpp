// Windows non lascia sempre portare avanti la finestra: ci si aggancia un istante
// alla coda di input di chi e' in primo piano. File separato: windows.h e JUCE non vanno d'accordo.
#ifdef _WIN32
#include <windows.h>

void rollDeckForceForeground (void* nativeHandle)
{
    const auto window = static_cast<HWND> (nativeHandle);
    const DWORD other = GetWindowThreadProcessId (GetForegroundWindow(), nullptr);
    const DWORD own = GetCurrentThreadId();
    const bool attached = other != 0 && other != own && AttachThreadInput (other, own, TRUE);
    BringWindowToTop (window);
    SetForegroundWindow (window);
    SetFocus (window);
    if (attached) AttachThreadInput (other, own, FALSE);
}
#else
void rollDeckForceForeground (void*) {}
#endif
