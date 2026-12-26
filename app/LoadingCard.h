#pragma once
#include "Daws.h"
#include "Loading.h"
#include "Look.h"

/** A small window over the DAW that shows how far it is with the song. A DAW takes everything in at once, and most
    of them show nothing and don't answer until they are done. */
class LoadingCard final : public juce::Component, private juce::Thread, private juce::AsyncUpdater
{
public:
    enum class When
    {
        later,      // somebody may open the file, sometime
        soon,       // it is being dragged
        now         // the DAW was asked to open it
    };

    LoadingCard();
    ~LoadingCard() override;

    /** Shows itself once a program is busy with this file. */
    void watch (const juce::File& song, const juce::String& songName, const mixprep::Daw&, When);
    /** The program is done with it. */
    std::function<void (const juce::String& program)> onReady;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    static constexpr int cardWidth = 480, cardHeight = 164;

private:
    using Phase = mixprep::LoadProgress::Phase;

    struct CloseButton final : juce::Button
    {
        CloseButton() : Button ("Hide") {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };

    void run() override;
    void handleAsyncUpdate() override;
    void appear();
    void vanish();
    void step();        // of what moves
    juce::String title() const;
    juce::String detail() const;
    void updateName();

    juce::File file;
    juce::String song, name;
    When when = When::later;
    double asked = 0;                           // when it was, in seconds
    std::optional<mixprep::LoadProgress> progress;
    bool closed = false, told = false;          // by the user, about being ready
    double shownShare = 0, phaseSince = 0;
    Phase lastPhase = Phase::waiting;
    int lastLoad = 0;

    juce::CriticalSection lock;                 // for what comes from the thread
    std::optional<mixprep::LoadProgress> news;
    juce::String newsProgram;
    int newsLoad = 0;                           // counts the times that the song was opened

    CloseButton closeButton;
    juce::ComponentDragger dragger;
    juce::TimedCallback clock { [this] { step(); } };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoadingCard)
};
