#include "MainComponent.h"
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

class MixPrepApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override       { return "MixPrep"; }
    const juce::String getApplicationVersion() override    { return MIXPREP_VERSION; }
    bool moreThanOneInstanceAllowed() override             { return true; }

    void initialise (const juce::String&) override
    {
       #if JUCE_WINDOWS
        CreateMutexW (nullptr, FALSE, L"MixPrepIsOpen");     // tells the uninstaller; Windows frees it when the app ends
       #endif
        juce::LookAndFeel::setDefaultLookAndFeel (&look);

        juce::PropertiesFile::Options options;
        options.applicationName = "MixPrep";
        options.filenameSuffix = ".settings";
        options.folderName = "MixPrep";
        options.osxLibrarySubFolder = "Application Support";
        settings.setStorageParameters (options);

        window = std::make_unique<Window> (*settings.getUserSettings());

        // A folder dropped onto the program's icon arrives here.
        bool opening = false;
        for (auto& argument : getCommandLineParameterArray())
            if (const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (argument.unquoted()); folder.isDirectory())
            {
                window->main->openFolder (folder);
                opening = true;
                break;
            }
        if (! opening)
            window->main->playOpening();
    }

    void shutdown() override
    {
        window.reset();
        settings.closeFiles();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

private:
    struct Window final : juce::DocumentWindow
    {
        explicit Window (juce::PropertiesFile& s)
            : DocumentWindow ("MixPrep", look::theme().base, allButtons), settings (s)
        {
            setUsingNativeTitleBar (true);
            main = new MainComponent (settings);
            setContentOwned (main, true);
            setResizable (true, true);
            setResizeLimits (1000, 640, 10000, 10000);
            if (! restoreWindowStateFromString (settings.getValue ("window")))
                centreWithSize (getWidth(), getHeight());
            setVisible (true);
            setWindowIcon (*this);
        }
        void activeWindowStatusChanged() override
        {
            DocumentWindow::activeWindowStatusChanged();
            if (main != nullptr && isActiveWindow())
                main->activated();
        }
        void closeButtonPressed() override
        {
            settings.setValue ("window", getWindowStateAsString());
            getInstance()->systemRequestedQuit();
        }
        juce::PropertiesFile& settings;
        MainComponent* main = nullptr;
    };

    MixPrepLook look;
    juce::ApplicationProperties settings;
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (MixPrepApplication)
