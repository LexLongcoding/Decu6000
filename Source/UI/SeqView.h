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
//  - slot: click selects it, right-click for its trigger key, copy / paste, clear, save / load that pattern
//  - pattern set display + SAVE / LOAD (left of the slots): name the set, save it, load sets or single
//    patterns from the pattern folder, start a new set, import / export files anywhere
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
                        Name, Note, Mute, Solo, SwingOn, Roll, Cell, Length, Song, SongToggle,
                        SetLcd, SetSave, SetLoad };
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
    juce::Rectangle<float> setLcdRect() const  { return { kLeft, kSlotY - 2.0f, 190.0f, 26.0f }; }
    juce::Rectangle<float> setSaveRect() const { return { kLeft + 196.0f, kSlotY - 2.0f, 52.0f, 26.0f }; }
    juce::Rectangle<float> setLoadRect() const { return { kLeft + 254.0f, kSlotY - 2.0f, 52.0f, 26.0f }; }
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
    void showSaveMenu();
    void showLoadMenu();
    void saveSetAs();
    void saveSetTo (const juce::File&);
    void saveSingleAs (int slot);
    void loadFile (const juce::File&, int slotForSingle);
    void exportSet();
    void importFile (int slotForSingle);
    void confirmThen (const juce::String& title, const juce::String& message, const juce::String& button,
                      std::function<void()> action);
    void askName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done);
    void overwriteCheckThen (const juce::String& name, bool isCurrentSet, std::function<void()> action);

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
    bool setModified = false;   // cached ~3x a second (comparing patterns isn't free)
    std::array<int, decu::kPatternSlots> lastKeys {};
    std::array<float, decu::kSeqTracks> flashLevel {};

    // What the drawing shows that changes on its own (the playhead, flashes, blinks, the DAW's tempo...), hashed:
    // tick() repaints a track's row when only that row's changed, the view when anything else did, and the whole
    // view once a second regardless. (Redrawing all of it 30 times a second, with another plugin animating next to
    // it, was enough to starve Cubase's UI thread.)
    juce::uint64 rowSignature (int track) const;
    juce::uint64 viewSignature() const;
    std::array<juce::uint64, decu::kSeqTracks> lastRowSig {};
    juce::uint64 lastViewSig = 0;
    int ticksSinceFull = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    // layout (local coordinates, 1440 x 705)
    static constexpr float kLeft = 20.0f, kNameW = 136.0f, kNoteW = 58.0f, kBtn = 24.0f, kBtnStep = 28.0f;
    static constexpr float kGap = 12.0f, kLenW = 46.0f, kColGap = 5.0f;
    static constexpr float kHeaderY = 2.0f, kHeaderH = 32.0f, kSlotY = 48.0f, kSlotH = 22.0f;
    static constexpr float kTop = 118.0f, kRowH = 29.0f, kCellH = 25.0f;
    static constexpr float kLegendY = kTop + decu::kSeqTracks * kRowH + 6.0f;
    static constexpr float kSongTop = kLegendY + 30.0f;   // two rows of 32 entries
};
