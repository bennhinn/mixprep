#pragma once
#include "PageView.h"

/** The shortcuts, how it all works, and about the app, with a report for when something goes wrong. */
class HelpView final : public PageView
{
public:
    HelpView();

    void open (const juce::String& back);
    /** The look changed. */
    void refresh()                                  { updatePage(); }

    /** What MixPrep knows about a problem. */
    std::function<juce::String()> getFacts;

private:
    struct ShortcutsPage;
    struct StepsPage;
    struct AboutPage;
    struct ReportPage;
    struct NewsPage;
    struct LicencesPage;

    void goBack() override;

    int about = 0, report = 0, news = 0, licences = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HelpView)
};
