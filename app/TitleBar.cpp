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

void setWindowIcon (juce::Component& window)
{
   #if JUCE_WINDOWS
    if (auto* handle = static_cast<HWND> (window.getWindowHandle()))
    {
        const auto dpi = GetDpiForWindow (handle);
        for (const bool big : { false, true })
        {
            const auto size = GetSystemMetricsForDpi (big ? SM_CXICON : SM_CXSMICON, dpi);
            if (auto* icon = LoadImageW (GetModuleHandleW (nullptr), MAKEINTRESOURCEW (1), IMAGE_ICON, size, size, LR_SHARED))
                SendMessageW (handle, WM_SETICON, big ? ICON_BIG : ICON_SMALL, reinterpret_cast<LPARAM> (icon));
        }
    }
   #else
    juce::ignoreUnused (window);
   #endif
}

bool systemWantsAnimations()
{
   #if JUCE_WINDOWS
    BOOL wanted = TRUE;
    return SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &wanted, 0) == 0 || wanted != FALSE;
   #else
    return true;
   #endif
}
