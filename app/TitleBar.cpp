#include "ThemeSwitch.h"

#if JUCE_WINDOWS
 #include <windows.h>
 #include <dwmapi.h>
#endif

void setTitleBarDark (juce::Component& window, bool dark)
{
   #if JUCE_WINDOWS
    if (auto* handle = static_cast<HWND> (window.getWindowHandle()))
    {
        const BOOL on = dark ? TRUE : FALSE;
        // 20 is DWMWA_USE_IMMERSIVE_DARK_MODE. Windows versions without it leave the bar as it is.
        if (SUCCEEDED (DwmSetWindowAttribute (handle, 20, &on, sizeof (on))))
            SetWindowPos (handle, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
   #else
    juce::ignoreUnused (window, dark);
   #endif
}
