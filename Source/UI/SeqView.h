// Decu6000 - Copyright (C) 2026 LexLongcoding
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once
#include "Views.h"

// SEQ VIEW: the step sequencer, ported from Dzira's GRID view and drawn in Decu6000's colours.
// One row per pad (machine voices orange, bio-neural voices cyan), one column per step of the bar shown.
// Header: pattern number, BAR 1-4, SOURCE, TEMPO, live ROLL rate, SWING, PLAY, REC, CLEAR.
//  - cell: click cycles off -> on -> accent, drag sideways paints along the row, drag up / down sets the
//    velocity (the bar's height; keep dragging sideways to draw velocities across the row),
//    right-click: probability, roll, shift
//  - copy / paste: right-click a slot (whole pattern) or a pad name (one line); the clipboard is shared
//    by every Decu6000 in the project
//  - pad name: click to hear it, right-click for copy / paste / clear and "edit in PAD VIEW"
//  - note: pick a note or LEARN it from a pad
//  - M / S / SW / R: mute, solo, swing (this line follows the pattern's swing), live roll (hold)
//  - length: drag up/down, mouse wheel or right-click for a list
//  - slot: click selects it, right-click for its trigger key, copy / paste, clear, pattern set files
//  - SONG strip at the bottom: the song list (64 entries); click past the end adds the pattern shown,
//    click an entry for pattern / LOOP / END / insert / delete; SONG MODE switches it on
// Everything is painted by this one component and hit-tested by region.
class SeqView : public DecuView, public juce::SettableTooltipClient
{
public:
    explicit SeqView (UiContext&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    void collectLearnTargets (std::vector<LearnTarget>&) override {}
    void refreshNotes() override {}
    void flashPad (int pad) override;
    void tick() override;

    std::function<void (int pad)> onEditPad;   // "edit in PAD VIEW"

private:
    enum class Region { None, Slot, Bar, Source, Tempo, RollRate, Swing, Play, Rec, Clear,
                        Name, Note, Mute, Solo, SwingOn, Roll, Cell, Length, Song, SongToggle };
    struct Hit { Region region = Region::None; int index = -1, column = -1; };

    enum HeaderItem { HClear, HRec, HPlay, HSwing, HRoll, HTempo, HSource, numHeaderItems };

    Hit hitAt (juce::Point<int>) const;
    juce::Rectangle<float> headerRect (int item) const;
    juce::Rectangle<float> cellRect (int track, int column) const;
    juce::Rectangle<float> slotRect (int slot) const;
    juce::Rectangle<float> barRect (int bar) const;
    juce::Rectangle<float> nameRect (int track) const;
    juce::Rectangle<float> noteRect (int track) const;
    juce::Rectangle<float> buttonRect (int track, int which) const;   // 0 M, 1 S, 2 SW, 3 R
    juce::Rectangle<float> lengthRect (int track) const;
    juce::Rectangle<float> songRect (int pos) const;
    juce::Rectangle<float> songToggleRect() const;
    float columnX (int column) const;
    float rowY (int track) const { return kTop + static_cast<float> (track) * kRowH; }
    int columnAtX (float x) const;

    int viewedSlot() const;
    decu::Pattern& pattern() const;
    int bar() const { return juce::jlimit (0, 3, ctx.proc.uiBar); }
    void setStep (int track, int step, uint8_t velocity);
    void toggleParam (const juce::String& id);
    bool paramOn (const juce::String& id) const;
    void setParam (const juce::String& id, float plainValue);
    float paramValue (const juce::String& id) const;
    void setLength (int track, int length);
    void changeSwing (int delta);
    void changeTempo (int delta);
    void changeRollRate (int delta);
    void releaseRoll();
    bool usingHostTempo() const;
    void changed() { ctx.proc.markStateChanged(); }

    void showSlotMenu (int slot);
    void showStepMenu (int track, int step);
    void showNoteMenu (int track);
    void showLengthMenu (int track);
    void showLineMenu (int track);
    void showSongMenu (int pos);
    void showSourceMenu();
    void showTempoMenu();
    void showRollMenu();
    void savePatternSet();
    void loadPatternSet();

    static int velocityAtY (juce::Rectangle<float> cell, float y);
    static float barTop (juce::Rectangle<float> cell, int velocity);

    UiContext& ctx;
    decu::Sequencer& seq;

    Hit hover, drag;
    uint8_t paintVelocity = 0;
    enum class CellDrag { Undecided, Paint, Velocity } cellDrag = CellDrag::Undecided;
    juce::Point<float> downPos;
    bool turnedOn = false;
    int velEditColumn = -1;
    float dragAccum = 0.0f, lastDragY = 0.0f;
    int clearArmed = 0, blinkCounter = 0, lastRecorded = 0;
    bool blink = false;
    std::array<int, decu::kPatternSlots> lastKeys {};
    std::array<float, decu::kSeqTracks> flashLevel {};
    std::unique_ptr<juce::FileChooser> chooser;

    // layout (local coordinates, 1440 x 705)
    static constexpr float kLeft = 20.0f, kNameW = 136.0f, kNoteW = 58.0f, kBtn = 24.0f, kBtnStep = 28.0f;
    static constexpr float kGap = 12.0f, kLenW = 46.0f, kColGap = 5.0f;
    static constexpr float kHeaderY = 2.0f, kHeaderH = 32.0f, kSlotY = 48.0f, kSlotH = 22.0f;
    static constexpr float kTop = 118.0f, kRowH = 29.0f, kCellH = 25.0f;
    static constexpr float kLegendY = kTop + decu::kSeqTracks * kRowH + 6.0f;
    static constexpr float kSongTop = kLegendY + 30.0f;   // two rows of 32 entries
};
