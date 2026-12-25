// Drives the real MixPrep window and takes large pictures of it, for the promo film.
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>
#include <cmath>
#define private public
#include "MainComponent.h"
#undef private
#include "Mix.h"
#include "Levels.h"
#include "Panning.h"
using juce::File; using juce::String; using juce::var;

struct App final : juce::JUCEApplication, juce::Timer
{
    const String getApplicationName() override { return "capture"; }
    const String getApplicationVersion() override { return "1"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    std::unique_ptr<MixPrepLook> lf;
    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<juce::DocumentWindow> window;
    MainComponent* main = nullptr;
    File out;
    std::vector<std::pair<String, std::function<bool()>>> steps;
    size_t at = 0; int waited = 0;

    void shot (const String& name, float scale = 3.0f)
    {
        auto img = main->createComponentSnapshot (main->getLocalBounds(), true, scale);
        auto f = out.getChildFile (name + ".png"); f.deleteFile();
        juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (img, s);
        std::cout << "shot " << name << " " << img.getWidth() << "x" << img.getHeight() << std::endl;
    }
    void shotOf (juce::Component& c, const String& name, float scale = 4.0f)
    {
        auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
        auto f = out.getChildFile (name + ".png"); f.deleteFile();
        juce::FileOutputStream s (f); juce::PNGImageFormat().writeImageToStream (img, s);
        std::cout << "shot " << name << " " << img.getWidth() << "x" << img.getHeight() << std::endl;
    }
    void dark (bool d)
    {
        main->themeSwitch.setToggleState (d, juce::dontSendNotification);
        settings->setValue ("dark", d);
        main->applyTheme();
    }
    void data (const String& name)
    {
        juce::Array<var> files;
        for (auto& f : main->session->files)
        {
            auto* o = new juce::DynamicObject;
            o->setProperty ("raw", f.relativePath); o->setProperty ("name", f.name.cleanName); o->setProperty ("group", f.name.group);
            o->setProperty ("number", f.number); o->setProperty ("proposed", f.proposedFileName);
            const auto c = StemList::colourOf (f);
            o->setProperty ("clay", c.clay.toDisplayString (false)); o->setProperty ("ink", c.ink.toDisplayString (false));
            o->setProperty ("trim", f.mix.trim); o->setProperty ("fader", f.mix.fader); o->setProperty ("pan", f.mix.pan); o->setProperty ("width", f.mix.width);
            o->setProperty ("average", f.audio.average); o->setProperty ("hit", f.audio.hitLevel); o->setProperty ("peak", f.audio.peak);
            o->setProperty ("channels", f.audio.channels); o->setProperty ("readable", f.audio.readable);
            o->setProperty ("instrument", mixprep::instrumentOf (f, main->targets.genre).id);
            o->setProperty ("target", f.audio.readable ? main->mixer.targetOf (f) : 0.0f);
            juce::StringArray issues; for (auto& i : f.issues) issues.add (i.message);
            o->setProperty ("issues", issues.joinIntoString (" | "));
            juce::Array<var> ov; for (auto& r : f.audio.overview) { ov.add (r.getStart()); ov.add (r.getEnd()); }
            o->setProperty ("overview", ov);
            files.add (var (o));
        }
        out.getChildFile (name + ".json").replaceWithText (juce::JSON::toString (var (files), true));
    }
    /** Real levels of the stems at one moment, as the player would send them. */
    void meters (double seconds)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        for (int step = 0; step < 24; ++step)
        {
            mixprep::SongMixer::Levels l;
            const auto t = seconds - 0.8 + step / 30.0;
            const auto& s = *main->session;
            l.buses.resize ((size_t) s.groups.size() + 1);
            std::vector<double> bus (l.buses.size());
            double all = 0;
            for (auto& f : s.files)
            {
                if (! f.audio.readable) continue;
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f.file));
                const int n = (int) (r->sampleRate / 30);
                juce::AudioBuffer<float> b ((int) r->numChannels, n);
                r->read (&b, 0, n, (juce::int64) (t * r->sampleRate), true, true);
                const auto gain = juce::Decibels::decibelsToGain (f.mix.trim + f.mix.fader);
                mixprep::SongMixer::Level v; v.samples = n;
                for (int c = 0; c < b.getNumChannels(); ++c)
                {
                    v.peak = juce::jmax (v.peak, b.getMagnitude (c, 0, n) * gain);
                    const double e = std::pow (b.getRMSLevel (c, 0, n) * gain, 2.0) * n;
                    v.energy = juce::jmax (v.energy, e);
                }
                l.stems.push_back (v);
                auto& u = l.buses[(size_t) mixprep::busOf (s, f)];
                u.samples = n; u.energy += v.energy; u.peak = std::sqrt (u.peak * u.peak + v.peak * v.peak * 0.6f);
                all += v.energy; l.main.samples = n; l.main.peak = std::sqrt (l.main.peak * l.main.peak + v.peak * v.peak * 0.5f);
            }
            l.main.energy = all;
            main->mixer.setLevels (l);
            main->places.addLevels (l);
        }
    }

    void initialise (const String&) override
    {
        const auto args = getCommandLineParameterArray();
        const File stems (args[0].unquoted()); out = File (args[1].unquoted()); out.createDirectory();
        lf = std::make_unique<MixPrepLook>();
        juce::LookAndFeel::setDefaultLookAndFeel (lf.get());
        juce::PropertiesFile::Options o; o.applicationName = "cap"; o.filenameSuffix = ".settings";
        const auto sf = out.getChildFile ("capture.settings"); sf.deleteFile();
        settings = std::make_unique<juce::PropertiesFile> (sf, o);
        window = std::make_unique<juce::DocumentWindow> ("MixPrep", juce::Colours::black, 0);
        main = new MainComponent (*settings);
        window->setContentOwned (main, true);
        window->setVisible (true);
        const auto hasW = args.size() > 2 ? args[2].getIntValue() : 1440, hasH = args.size() > 3 ? args[3].getIntValue() : 900;
        main->setSize (hasW, hasH);

        const auto idle = [this] { return ! main->busy; };
        const auto add = [this] (const String& n, std::function<bool()> f) { steps.push_back ({ n, std::move (f) }); };
        add ("start", [this] { shot ("start_light"); dark (true); shot ("start_dark"); dark (false); return true; });
        add ("open", [this, stems] { main->openFolder (stems); return true; });
        add ("loaded", [this, idle] { return main->hasSession() && idle(); });
        add ("list", [this] {
            data ("suggested");
            main->songButton.setToggleState (true, juce::sendNotificationSync);
            shot ("list_light"); main->stems.setVisible (false); shot ("list_empty_light"); main->stems.setVisible (true); shotOf (main->stems, "stems_light"); dark (true); shot ("list_dark"); dark (false); return true; });
        add ("mixer", [this] { main->mixerButton.setToggleState (true, juce::sendNotificationSync); return main->mixing(); });
        add ("flat", [this] { meters (17.6); shot ("mixer_flat_light"); dark (true); shot ("mixer_flat_dark"); return true; });
        add ("levels", [this] { settings->setValue ("keepBalance", false); main->mixer.setSession (main->session.get(), {}); main->chooseLevels(); return true; });
        add ("levelsShot", [this] { shot ("levels_dark"); shotOf (main->levels, "levelsview_dark"); dark (false); shot ("levels_light"); dark (true); main->stopTrying (true); return true; });
        add ("places", [this] { main->mixer.setSession (main->session.get(), {}); main->choosePlaces(); return true; });
        add ("placesShot", [this] { meters (17.6); shot ("pan_dark"); shotOf (main->places, "panview_dark"); dark (false); shot ("pan_light"); dark (true); main->stopTrying (true); return true; });
        add ("balance", [this] {
            // What a user does next: everything down to leave room, and the voice up.
            for (auto& f : main->session->files) { auto& n = f.name.cleanName; f.mix.fader = n.startsWith ("Kick") ? -16.0f : n == "Lead Vocal" ? -6.0f : n == "808" ? -13.5f : n == "Vocal Reverb" ? -14.0f : n == "Pad" ? -16.5f : n == "Synth Stack" ? -14.0f : -14.5f; }
            main->mixer.refresh(); main->updateMix(); return true; });
        add ("mixed", [this] { data ("mixed"); meters (17.6); shot ("mixer_dark"); shotOf (main->mixer, "mixerview_dark"); dark (false); shot ("mixer_light"); return true; });
        add ("final", [this] { main->finalButton.setToggleState (true, juce::dontSendNotification); main->finalButton.onClick(); return true; });
        add ("finalWait", [this] { return main->follower.get() != nullptr && ++waited > 60; });
        add ("finalShot", [this] {
            main->updateFinalCheck(); shot ("final_light"); shotOf (main->finalCheck, "finalview_light"); dark (true); shot ("final_dark"); dark (false);
            juce::Array<var> a;
            for (auto& c : main->finalCheck.checks) { auto* v = new juce::DynamicObject; v->setProperty ("name", c.name); v->setProperty ("value", c.value); v->setProperty ("state", (int) c.state); v->setProperty ("text", c.text);
                juce::StringArray p; for (auto& q : c.points) p.add ((q.later ? "(later) " : "") + q.text); v->setProperty ("points", p.joinIntoString (" | ")); a.add (var (v)); }
            out.getChildFile ("checks.json").replaceWithText (juce::JSON::toString (var (a)));
            return true; });
        startTimer (100);
    }
    void timerCallback() override
    {
        if (at >= steps.size()) { stopTimer(); quit(); return; }
        if (steps[at].second()) { std::cout << "done " << steps[at].first << std::endl; ++at; }
    }
    void shutdown() override { window.reset(); settings.reset(); juce::LookAndFeel::setDefaultLookAndFeel (nullptr); lf.reset(); }
};
START_JUCE_APPLICATION (App)
