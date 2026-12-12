// Decu6000 - Copyright (C) 2026 LexLongcoding
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Editor paint cost, as the host's UI thread pays it (the software renderer here; Direct2D on Windows).
// The editor's timer runs at 30 Hz: a tick that takes a large part of its 33 ms, next to another plugin doing
// the same, starves the host's UI thread (how Rave Folder 1.0.0 froze Cubase). Prints, for the window at its
// design size and enlarged, at 1x and at HiDPI 1.5x: the whole window, and one tick's worth of repainting
// (the engine panel, the meters and four flashing pads).
//
//   cmake -B build -DDECU_BUILD_BENCH=ON && cmake --build build --target Decu6000PaintBench
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/UI/Widgets.h"
#include "../Source/UI/SeqView.h"
#include <cstdio>

namespace
{
    template <typename T>
    T* findChild (juce::Component* c)
    {
        if (auto* t = dynamic_cast<T*> (c))
            return t;
        for (auto* child : c->getChildren())
            if (auto* t = findChild<T> (child))
                return t;
        return nullptr;
    }

    template <typename T>
    void findAll (juce::Component* c, std::vector<T*>& out)
    {
        if (auto* t = dynamic_cast<T*> (c))
            out.push_back (t);
        for (auto* child : c->getChildren())
            findAll<T> (child, out);
    }

    // A window repaints in whole screen pixels from its own origin; a snapshot of an area that starts on a
    // fractional screen pixel (an odd x at 1.5x) would measure a resampling the real window never does.
    juce::Rectangle<int> aligned (juce::Rectangle<int> r)
    {
        const int x0 = r.getX() & ~3, y0 = r.getY() & ~3;
        return { x0, y0, (r.getRight() - x0 + 3) & ~3, (r.getBottom() - y0 + 3) & ~3 };
    }

    double ms (juce::int64 t0) { return (double) (juce::Time::getHighResolutionTicks() - t0) * 1000.0 / (double) juce::Time::getHighResolutionTicksPerSecond(); }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    Decu6000AudioProcessor p;
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;

    double worstTick = 0.0;
    for (float size : { 1.0f, 1.25f })
    {
        ed->setSize (juce::roundToInt (Theme::designWidth * size), juce::roundToInt (Theme::designHeight * size));
        // one tick's repaint areas, in the editor's coordinates (whatever its scale)
        std::vector<juce::Rectangle<int>> tick;
        if (auto* engine = findChild<EnginePanel> (ed.get()))
            tick.push_back (ed->getLocalArea (engine, engine->getLocalBounds()));
        std::vector<LevelMeter*> meters;
        findAll (ed.get(), meters);
        for (auto* m : meters)
            if (m->isShowing() || m->isVisible())
                tick.push_back (ed->getLocalArea (m, m->getLocalBounds()));
        std::vector<StripPad*> pads;
        findAll (ed.get(), pads);
        for (size_t i = 0; i < pads.size() && i < 4; ++i)
            tick.push_back (ed->getLocalArea (pads[i], pads[i]->getLocalBounds()));

        for (float hidpi : { 1.0f, 1.5f })
        {
            double whole = 0.0, part = 0.0;
            const int frames = 30;
            for (int f = 0; f < frames + 3; ++f)
            {
                p.processBlock (buf, midi);
                auto t0 = juce::Time::getHighResolutionTicks();
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, hidpi);
                const double w = ms (t0);
                t0 = juce::Time::getHighResolutionTicks();
                for (auto r : tick)
                    auto piece = ed->createComponentSnapshot (aligned (r), true, hidpi);
                const double t = ms (t0);
                if (f >= 3) { whole += w; part += t; }
            }
            whole /= frames;
            part /= frames;
            worstTick = juce::jmax (worstTick, part);
            std::printf ("window %4dx%-4d at %.1fx: whole window %6.1f ms, a tick %5.1f ms\n",
                         ed->getWidth(), ed->getHeight(), hidpi, whole, part);
        }
    }
    // SEQ VIEW: until 0.10.2 its tick repainted the whole view; now a playing track repaints its own row
    auto* editor = dynamic_cast<Decu6000AudioProcessorEditor*> (ed.get());
    editor->showView (2);
    for (float size : { 1.0f, 1.25f })
    {
        ed->setSize (juce::roundToInt (Theme::designWidth * size), juce::roundToInt (Theme::designHeight * size));
        auto* sv = findChild<SeqView> (ed.get());
        const auto whole = aligned (ed->getLocalArea (sv, sv->getLocalBounds()));
        const auto row = aligned (ed->getLocalArea (sv, juce::Rectangle<int> (0, 117, sv->getWidth(), 31)));
        for (float hidpi : { 1.0f, 1.5f })
        {
            double a = 0.0, b = 0.0;
            for (int f = 0; f < 23; ++f)
            {
                auto t0 = juce::Time::getHighResolutionTicks();
                auto i1 = ed->createComponentSnapshot (whole, true, hidpi);
                const double x = ms (t0);
                t0 = juce::Time::getHighResolutionTicks();
                auto i2 = ed->createComponentSnapshot (row, true, hidpi);
                if (f >= 3) { a += x; b += ms (t0); }
            }
            std::printf ("SEQ VIEW %4dx%-4d at %.1fx: the whole view %6.1f ms, one row %5.1f ms\n",
                         ed->getWidth(), ed->getHeight(), hidpi, a / 20.0, b / 20.0);
        }
    }
    std::printf ("worst tick %.1f ms\n", worstTick);
    return 0;
}
