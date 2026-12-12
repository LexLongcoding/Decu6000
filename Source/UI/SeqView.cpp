// Decu6000 - Copyright (C) 2026 LexLongcoding
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "SeqView.h"

using namespace Theme;

namespace
{
    const juce::Colour ink { 0xff0d0b22 };   // dark lettering on lit controls

    juce::String padName (int t) { return juce::String (PadMap::names[static_cast<size_t> (t)]).toUpperCase(); }
    juce::String shortNote (int note) { return juce::MidiMessage::getMidiNoteName (note, true, true, 3); }
    bool isBio (int t) { return t >= PadMap::BioBurst; }
    juce::Colour rowColour (int t) { return isBio (t) ? cyan : orange; }

    /** Shuffle 0-127 as a swing percentage: odd 16ths move up to 2/3 of a step (50% .. 83%). */
    int swingPercent (int shuffle) { return juce::roundToInt (50.0 * (1.0 + shuffle / 127.0 * 2.0 / 3.0)); }

    void pill (juce::Graphics& g, juce::Rectangle<float> r, bool on, const juce::String& label, bool hot,
               juce::Colour onColour = cyan)
    {
        g.setColour (on ? onColour : (hot ? panel.brighter (0.15f) : panelLo));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? onColour.brighter (0.3f) : (hot ? onColour.withAlpha (0.7f) : dim.withAlpha (0.35f)));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (on ? ink : text);
        g.setFont (display (11.0f, true));
        g.drawText (label, r, juce::Justification::centred);
    }

    /** Copied pattern or line. Static: shared by every Decu6000 instance in the DAW. */
    struct Clipboard
    {
        decu::Pattern pattern;
        int kind = 0;       // 0 empty, 1 whole pattern, 2 one line (track)
        int track = 0;
        int slot = 0;
    };
    Clipboard& clipboard() { static Clipboard c; return c; }

    const char* const rollNames[decu::kRollOptions] = { "Off", "x2  (1/32)", "x3  (1/32 triplets)", "x4  (1/64)",
                                                        "x6  (1/64 triplets)", "x8  (1/128)" };
}

SeqView::SeqView (UiContext& c) : ctx (c), seq (c.proc.sequencer)
{
    lastKeys.fill (-2);
    lastRecorded = ctx.proc.recordedHits.load();
}

int SeqView::viewedSlot() const
{
    // the grid follows a held trigger key or the playing song entry, otherwise shows the selected slot
    const int held = seq.uiHeldSlot.load();
    if (held >= 0) return held;
    if (seq.songMode.load() && seq.uiPlayingSlot.load() >= 0) return seq.uiPlayingSlot.load();
    return juce::jlimit (0, decu::kPatternSlots - 1, seq.selectedSlot.load());
}

decu::Pattern& SeqView::pattern() const { return seq.patterns[static_cast<size_t> (viewedSlot())]; }

//==============================================================================
// layout
float SeqView::columnX (int column) const
{
    const float x0 = kLeft + kNameW + kNoteW + 6.0f + 4.0f * kBtnStep + kGap;
    const float w = static_cast<float> (getWidth()) - kLeft - kLenW - kGap - x0;
    const float cw = (w - 15.0f * kColGap) / 16.0f;
    return x0 + static_cast<float> (column) * (cw + kColGap);
}

juce::Rectangle<float> SeqView::cellRect (int track, int column) const
{
    return { columnX (column), rowY (track), columnX (1) - columnX (0) - kColGap, kCellH };
}

juce::Rectangle<float> SeqView::slotRect (int slot) const
{
    return { columnX (slot), kSlotY, columnX (1) - columnX (0) - kColGap, kSlotH };
}

juce::Rectangle<float> SeqView::headerRect (int item) const
{
    static constexpr float widths[numHeaderItems] = { 76.0f, 56.0f, 64.0f, 116.0f, 104.0f, 132.0f, 156.0f };
    float right = static_cast<float> (getWidth()) - kLeft;
    for (int i = 0; i < item; ++i)
        right -= widths[i] + 8.0f;
    return { right - widths[item], kHeaderY, widths[item], kHeaderH };
}

juce::Rectangle<float> SeqView::barRect (int b) const
{
    const float right = headerRect (HSource).getX() - 16.0f;
    return { right - static_cast<float> (4 - b) * 50.0f + 4.0f, kHeaderY, 46.0f, kHeaderH };
}

juce::Rectangle<float> SeqView::nameRect (int track) const { return { kLeft, rowY (track), kNameW, kCellH }; }
juce::Rectangle<float> SeqView::noteRect (int track) const { return { kLeft + kNameW, rowY (track), kNoteW, kCellH }; }

juce::Rectangle<float> SeqView::buttonRect (int track, int which) const
{
    const float x = kLeft + kNameW + kNoteW + 6.0f + static_cast<float> (which) * kBtnStep;
    return { x, rowY (track) + (kCellH - kBtn) * 0.5f, kBtn, kBtn };
}

juce::Rectangle<float> SeqView::lengthRect (int track) const
{
    return { static_cast<float> (getWidth()) - kLeft - kLenW, rowY (track), kLenW, kCellH };
}

juce::Rectangle<float> SeqView::songRect (int pos) const
{
    const float x0 = columnX (0), x1 = cellRect (0, 15).getRight();
    const float w = (x1 - x0) / 32.0f;
    return { x0 + static_cast<float> (pos % 32) * w + 1.5f, kSongTop + static_cast<float> (pos / 32) * 26.0f, w - 3.0f, 22.0f };
}

juce::Rectangle<float> SeqView::songToggleRect() const
{
    return { kLeft, kSongTop, columnX (0) - kGap - kLeft - 30.0f, 22.0f };
}

int SeqView::columnAtX (float x) const
{
    for (int c = 0; c < 16; ++c)
    {
        const auto r = cellRect (0, c).expanded (kColGap * 0.5f, 0.0f);
        if (x >= r.getX() && x < r.getRight()) return c;
    }
    return x < columnX (0) ? 0 : 15;
}

SeqView::Hit SeqView::hitAt (juce::Point<int> pi) const
{
    const auto p = pi.toFloat();
    for (int i = 0; i < decu::kPatternSlots; ++i)
        if (slotRect (i).expanded (2.0f, 2.0f).withBottom (kSlotY + kSlotH + 16.0f).contains (p)) return { Region::Slot, i };
    for (int i = 0; i < 4; ++i)
        if (barRect (i).contains (p)) return { Region::Bar, i };

    const Region header[numHeaderItems] = { Region::Clear, Region::Rec, Region::Play, Region::Swing,
                                            Region::RollRate, Region::Tempo, Region::Source };
    for (int i = 0; i < numHeaderItems; ++i)
        if (headerRect (i).contains (p))
        {
            if (i == HSource)   // INT / MIDI / BOTH
                return { Region::Source, juce::jlimit (0, 2, static_cast<int> ((p.x - headerRect (i).getX()) / (headerRect (i).getWidth() / 3.0f))) };
            return { header[i] };
        }

    if (setLcdRect().contains (p))  return { Region::SetLcd };
    if (setSaveRect().contains (p)) return { Region::SetSave };
    if (setLoadRect().contains (p)) return { Region::SetLoad };
    if (songToggleRect().contains (p)) return { Region::SongToggle };
    for (int i = 0; i < decu::kSongLength; ++i)
        if (songRect (i).expanded (1.5f, 2.0f).contains (p)) return { Region::Song, i };

    for (int t = 0; t < decu::kSeqTracks; ++t)
    {
        if (p.y < rowY (t) - 2.0f || p.y >= rowY (t) + kRowH - 2.0f)
            continue;
        if (nameRect (t).contains (p)) return { Region::Name, t };
        if (noteRect (t).contains (p)) return { Region::Note, t };
        const Region buttons[] = { Region::Mute, Region::Solo, Region::SwingOn, Region::Roll };
        for (int b = 0; b < 4; ++b)
            if (buttonRect (t, b).expanded (2.0f).contains (p)) return { buttons[b], t };
        if (lengthRect (t).contains (p)) return { Region::Length, t };
        for (int c = 0; c < 16; ++c)
            if (cellRect (t, c).expanded (kColGap * 0.5f, 2.0f).contains (p)) return { Region::Cell, t, c };
    }
    return {};
}

//==============================================================================
// actions
int SeqView::velocityAtY (juce::Rectangle<float> cell, float y)
{
    // the bar's top edge follows the mouse: top of the cell = 127, bottom = 1
    const float minH = 6.0f;
    const float h = juce::jlimit (minH, cell.getHeight(), cell.getBottom() - y);
    return juce::jlimit (1, 127, 1 + juce::roundToInt ((h - minH) / (cell.getHeight() - minH) * 126.0f));
}

float SeqView::barTop (juce::Rectangle<float> cell, int velocity)
{
    const float minH = 6.0f;
    return cell.getBottom() - (minH + (cell.getHeight() - minH) * static_cast<float> (velocity - 1) / 126.0f);
}

void SeqView::setStep (int track, int step, uint8_t velocity)
{
    auto& cell = pattern().velocity[track][step];
    if (cell.load() != velocity)
    {
        cell = velocity;
        changed();
    }
}

bool SeqView::paramOn (const juce::String& id) const
{
    return paramValue (id) > 0.5f;
}

float SeqView::paramValue (const juce::String& id) const
{
    auto* v = ctx.proc.apvts.getRawParameterValue (id);
    return v != nullptr ? v->load() : 0.0f;
}

void SeqView::setParam (const juce::String& id, float plainValue)
{
    if (auto* prm = ctx.proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plainValue));
        prm->endChangeGesture();
    }
}

void SeqView::toggleParam (const juce::String& id)
{
    setParam (id, paramOn (id) ? 0.0f : 1.0f);
}

void SeqView::setLength (int track, int length)
{
    length = juce::jlimit (1, decu::kSeqSteps, length);
    if (pattern().length[track].load() != length)
    {
        pattern().length[track] = static_cast<uint8_t> (length);
        changed();
    }
}

void SeqView::changeSwing (int delta)
{
    pattern().shuffle = static_cast<uint8_t> (juce::jlimit (0, 127, static_cast<int> (pattern().shuffle.load()) + delta));
    changed();
}

void SeqView::changeTempo (int delta)
{
    setParam (Decu6000AudioProcessor::seqTempoId,
              juce::jlimit (40.0f, 300.0f, std::round (paramValue (Decu6000AudioProcessor::seqTempoId)) + static_cast<float> (delta)));
}

void SeqView::changeRollRate (int delta)
{
    seq.rollRate = juce::jlimit (0, decu::kLiveRollRates - 1, seq.rollRate.load() + delta);
    changed();
}

void SeqView::releaseRoll()
{
    seq.rollHeld = 0u;
}

bool SeqView::usingHostTempo() const
{
    // the DAW's tempo while it plays, or with SYNC on when it reports one
    return (seq.uiPlayingSlot.load() >= 0 && ! ctx.proc.uiFreeRunning.load())
        || (paramOn (Decu6000AudioProcessor::seqSyncId) && ctx.proc.uiHostTempoKnown.load());
}

void SeqView::showLineMenu (int track)
{
    auto& clip = clipboard();
    juce::PopupMenu m;
    m.addSectionHeader (padName (track) + ", PATTERN " + juce::String (viewedSlot() + 1));
    m.addItem (1, "Edit this voice in PAD VIEW");
    m.addSeparator();
    m.addItem (2, "Copy line");
    m.addItem (3, clip.kind == 2 ? "Paste line (" + padName (clip.track) + ", pattern " + juce::String (clip.slot + 1) + ")"
                                 : juce::String ("Paste line"),
               clip.kind == 2);
    m.addItem (4, "Clear line");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (nameRect (track).toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this), track] (int r)
                     {
                         if (safe == nullptr) return;
                         auto& c = clipboard();
                         if (r == 1 && safe->onEditPad) safe->onEditPad (track);
                         if (r == 2) { c.pattern.copyTrack (safe->pattern(), track, c.track = track); c.kind = 2; c.slot = safe->viewedSlot(); }
                         if (r == 3 && c.kind == 2) { safe->pattern().copyTrack (c.pattern, c.track, track); safe->changed(); }
                         if (r == 4) { safe->pattern().clearTrack (track); safe->changed(); }
                         safe->repaint();
                     });
}

void SeqView::showSlotMenu (int slot)
{
    const int key = ctx.proc.getSlotKey (slot);
    juce::PopupMenu m;
    m.addSectionHeader ("PATTERN " + juce::String (slot + 1) + ": TRIGGER KEY " + (key >= 0 ? noteName (key) : juce::String ("NONE")));
    m.addItem (1, "Learn trigger key (play it next)");
    juce::PopupMenu keys;
    keys.addItem (99, "None", true, key < 0);
    for (int n = 0; n < 128; ++n)
        keys.addItem (100 + n, noteName (n), true, key == n);
    m.addSubMenu ("Set trigger key", keys);
    m.addItem (2, "Reset all trigger keys (" + noteName (Decu6000AudioProcessor::firstSlotKey) + " up)");
    m.addSeparator();
    auto& clip = clipboard();
    m.addItem (3, "Copy pattern");
    m.addItem (5, clip.kind == 1 ? "Paste pattern (from pattern " + juce::String (clip.slot + 1) + ")" : juce::String ("Paste pattern"),
               clip.kind == 1);
    juce::PopupMenu lines;
    if (clip.kind == 2)
        for (int t = 0; t < decu::kSeqTracks; ++t)
            lines.addItem (300 + t, padName (t), true, t == clip.track);
    m.addSubMenu (clip.kind == 2 ? "Paste line (" + padName (clip.track) + ") into" : juce::String ("Paste line into"),
                  lines, clip.kind == 2);
    m.addItem (4, "Clear pattern");
    m.addSeparator();
    m.addItem (6, "Save pattern " + juce::String (slot + 1) + " as...");
    juce::PopupMenu singles;
    const auto files = Decu6000AudioProcessor::listPatternFiles();
    for (int i = 0; i < static_cast<int> (files.size()); ++i)
        if (files[static_cast<size_t> (i)].single)
            singles.addItem (1000 + i, files[static_cast<size_t> (i)].name);
    singles.addSeparator();
    singles.addItem (7, "From a file anywhere...");
    m.addSubMenu ("Load a pattern into slot " + juce::String (slot + 1), singles);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (slotRect (slot).toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this), slot, files] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         if (r >= 1000 && r < 1000 + static_cast<int> (files.size()))
                         {
                             safe->loadFile (files[static_cast<size_t> (r - 1000)].file, slot);
                             return;
                         }
                         auto& proc = safe->ctx.proc;
                         auto& sq = safe->seq;
                         auto& c = clipboard();
                         if (r == 1)
                         {
                             proc.armSlotLearn (slot);
                             safe->ctx.setLcd ("LEARN: PLAY THE TRIGGER KEY FOR PATTERN " + juce::String (slot + 1) + "  //  ESC CANCELS", learn);
                         }
                         if (r == 2) proc.resetSlotKeys();
                         if (r >= 99 && r < 228) proc.assignSlotKey (slot, r - 100);
                         if (r == 3) { c.pattern.copyFrom (sq.patterns[static_cast<size_t> (slot)]); c.kind = 1; c.slot = slot; }
                         if (r == 5 && c.kind == 1) sq.patterns[static_cast<size_t> (slot)].copyFrom (c.pattern);
                         if (r >= 300 && r < 300 + decu::kSeqTracks && c.kind == 2)
                             sq.patterns[static_cast<size_t> (slot)].copyTrack (c.pattern, c.track, r - 300);
                         if (r == 4) sq.patterns[static_cast<size_t> (slot)].clear();
                         if (r == 6) safe->saveSingleAs (slot);
                         if (r == 7) safe->importFile (slot);
                         safe->changed();
                         safe->repaint();
                     });
}

//==============================================================================
// pattern files
void SeqView::confirmThen (const juce::String& title, const juce::String& message, const juce::String& button,
                           std::function<void()> action)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle (title).withMessage (message)
                                      .withButton (button).withButton ("CANCEL")
                                      .withAssociatedComponent (this),
                                  [safe = juce::Component::SafePointer<SeqView> (this), action] (int r)
                                  { if (safe != nullptr && r == 1) action(); });
}

void SeqView::askName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done)
{
    auto* w = new juce::AlertWindow (title, "Name:", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", initial);
    w->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<SeqView> (this), w, done] (int result)
        {
            if (safe == nullptr || result != 1) return;
            const auto name = PatchManager::sanitiseName (w->getTextEditorContents ("name"));
            if (name.isEmpty()) { safe->ctx.setLcd ("THE NAME CAN'T BE EMPTY", pink); return; }
            done (name);
        }), true);
}

void SeqView::overwriteCheckThen (const juce::String& name, bool isCurrentSet, std::function<void()> action)
{
    if (Decu6000AudioProcessor::patternFileFor (name).existsAsFile() && ! isCurrentSet)
        confirmThen ("REPLACE FILE?", "A pattern file called \"" + name + "\" already exists. Replace it?", "REPLACE", action);
    else
        action();
}

void SeqView::saveSetTo (const juce::File& file)
{
    if (ctx.proc.savePatternSet (file))
        ctx.setLcd ("PATTERNS SAVED: " + file.getFileNameWithoutExtension().toUpperCase(), orange);
    else
        ctx.setLcd ("COULDN'T SAVE - CHECK THE PATTERN FOLDER", pink);
    setModified = ctx.proc.patternsModified();
    changed();
    repaint();
}

void SeqView::saveSetAs()
{
    const auto current = ctx.proc.getPatternSetName();
    askName ("SAVE PATTERN SET", current.isNotEmpty() ? current : juce::String ("MY PATTERNS"),
             [safe = juce::Component::SafePointer<SeqView> (this)] (juce::String name)
             {
                 if (safe == nullptr) return;
                 safe->overwriteCheckThen (name, name == safe->ctx.proc.getPatternSetName(), [safe, name]
                 {
                     if (safe != nullptr) safe->saveSetTo (Decu6000AudioProcessor::patternFileFor (name));
                 });
             });
}

void SeqView::saveSingleAs (int slot)
{
    askName ("SAVE PATTERN " + juce::String (slot + 1), "PATTERN " + juce::String (slot + 1),
             [safe = juce::Component::SafePointer<SeqView> (this), slot] (juce::String name)
             {
                 if (safe == nullptr) return;
                 safe->overwriteCheckThen (name, false, [safe, name, slot]
                 {
                     if (safe == nullptr) return;
                     if (safe->ctx.proc.saveSinglePattern (slot, Decu6000AudioProcessor::patternFileFor (name)))
                         safe->ctx.setLcd ("PATTERN " + juce::String (slot + 1) + " SAVED: " + name, orange);
                     else
                         safe->ctx.setLcd ("COULDN'T SAVE - CHECK THE PATTERN FOLDER", pink);
                 });
             });
}

void SeqView::loadFile (const juce::File& file, int slotForSingle)
{
    auto doLoad = [safe = juce::Component::SafePointer<SeqView> (this), file, slotForSingle]
    {
        if (safe == nullptr) return;
        const auto result = safe->ctx.proc.loadPatternFile (file, slotForSingle);
        const auto name = file.getFileNameWithoutExtension().toUpperCase();
        if (result == Decu6000AudioProcessor::PatternLoad::Set)
            safe->ctx.setLcd ("PATTERN SET LOADED: " + name, orange);
        else if (result == Decu6000AudioProcessor::PatternLoad::Single)
            safe->ctx.setLcd ("PATTERN " + juce::String (slotForSingle + 1) + " <- " + name, orange);
        else
            safe->ctx.setLcd ("COULDN'T READ THAT PATTERN FILE", pink);
        safe->setModified = safe->ctx.proc.patternsModified();
        safe->changed();
        safe->repaint();
    };

    // a set replaces all 16 slots and the song: ask first if there are unsaved changes
    const auto head = file.loadFileAsString().substring (0, 300);
    const bool single = head.contains ("kind=\"pattern\"");
    if (! single && ctx.proc.patternsModified())
        confirmThen ("LOAD PATTERN SET?", "This replaces all 16 patterns and the song. Your unsaved changes will be lost.", "LOAD", doLoad);
    else if (single && ! pattern().isEmpty() && slotForSingle == viewedSlot())
        confirmThen ("REPLACE PATTERN " + juce::String (slotForSingle + 1) + "?", "Pattern " + juce::String (slotForSingle + 1)
                         + " isn't empty. Replace it with \"" + file.getFileNameWithoutExtension().toUpperCase() + "\"?", "REPLACE", doLoad);
    else
        doLoad();
}

void SeqView::exportSet()
{
    auto folder = Decu6000AudioProcessor::getPatternFolder();
    folder.createDirectory();
    const auto name = ctx.proc.getPatternSetName();
    chooser = std::make_unique<juce::FileChooser> ("Save pattern set to a file",
                                                   folder.getChildFile (name.isNotEmpty() ? name : juce::String ("MY PATTERNS"))
                                                         .withFileExtension (Decu6000AudioProcessor::patternFileExtension),
                                                   juce::String ("*") + Decu6000AudioProcessor::patternFileExtension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<SeqView> (this)] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != juce::File())
                                  safe->saveSetTo (fc.getResult().withFileExtension (Decu6000AudioProcessor::patternFileExtension));
                          });
}

void SeqView::importFile (int slotForSingle)
{
    auto folder = Decu6000AudioProcessor::getPatternFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Load a pattern set or pattern", folder,
                                                   juce::String ("*") + Decu6000AudioProcessor::patternFileExtension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<SeqView> (this), slotForSingle] (const juce::FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != juce::File())
                                  safe->loadFile (fc.getResult(), slotForSingle);
                          });
}

void SeqView::showSaveMenu()
{
    const auto name = ctx.proc.getPatternSetName();
    const int slot = viewedSlot();
    juce::PopupMenu m;
    m.addSectionHeader ("SAVE PATTERNS");
    m.addItem (1, name.isNotEmpty() ? "Save set \"" + name + "\"" : juce::String ("Save set..."));
    m.addItem (2, "Save set as...");
    m.addItem (3, "Save pattern " + juce::String (slot + 1) + " only, as...");
    m.addSeparator();
    m.addItem (4, "Save set to a file anywhere...");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (setSaveRect().toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this), name, slot] (int r)
                     {
                         if (safe == nullptr) return;
                         if (r == 1)
                         {
                             if (name.isNotEmpty()) safe->saveSetTo (Decu6000AudioProcessor::patternFileFor (name));
                             else                   safe->saveSetAs();
                         }
                         if (r == 2) safe->saveSetAs();
                         if (r == 3) safe->saveSingleAs (slot);
                         if (r == 4) safe->exportSet();
                     });
}

void SeqView::showLoadMenu()
{
    const auto files = Decu6000AudioProcessor::listPatternFiles();   // re-read: picks up saves from other instances
    const auto current = ctx.proc.getPatternSetName();
    const int slot = viewedSlot();
    juce::PopupMenu m;
    m.addSectionHeader ("PATTERN SETS (ALL 16 SLOTS + SONG)");
    bool anySet = false, anySingle = false;
    for (int i = 0; i < static_cast<int> (files.size()); ++i)
        if (const auto& f = files[static_cast<size_t> (i)]; ! f.single)
        {
            anySet = true;
            m.addItem (1000 + i, f.name, true, f.name == current);
        }
    if (! anySet)
        m.addItem (-1, "(none saved yet - use SAVE)", false);
    m.addSectionHeader ("SINGLE PATTERNS (INTO SLOT " + juce::String (slot + 1) + ")");
    for (int i = 0; i < static_cast<int> (files.size()); ++i)
        if (files[static_cast<size_t> (i)].single)
        {
            anySingle = true;
            m.addItem (1000 + i, files[static_cast<size_t> (i)].name);
        }
    if (! anySingle)
        m.addItem (-2, "(none saved yet)", false);
    m.addSeparator();
    m.addItem (1, "New set (clear all patterns and the song)...");
    m.addItem (2, "Load from a file anywhere...");
    m.addItem (3, "Delete set \"" + current + "\"...", current.isNotEmpty() && Decu6000AudioProcessor::patternFileFor (current).existsAsFile());
    m.addItem (4, "Open pattern folder");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (setLoadRect().toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this), current, slot, files] (int r)
                     {
                         if (safe == nullptr) return;
                         if (r >= 1000 && r < 1000 + static_cast<int> (files.size()))
                         {
                             const auto& f = files[static_cast<size_t> (r - 1000)];
                             safe->loadFile (f.file, f.single ? slot : -1);
                             return;
                         }
                         if (r == 1)
                             safe->confirmThen ("NEW PATTERN SET?", "Clear all 16 patterns and the song?"
                                                    + juce::String (safe->ctx.proc.patternsModified() ? " Your unsaved changes will be lost." : ""),
                                                "CLEAR", [safe]
                                                {
                                                    if (safe == nullptr) return;
                                                    safe->ctx.proc.newPatternSet();
                                                    safe->setModified = false;
                                                    safe->ctx.setLcd ("NEW PATTERN SET", orange);
                                                    safe->changed();
                                                });
                         if (r == 2) safe->importFile (slot);
                         if (r == 3)
                             safe->confirmThen ("DELETE PATTERN SET?", "Delete the file \"" + current + "\"? The patterns stay loaded.", "DELETE", [safe, current]
                                                {
                                                    if (safe == nullptr) return;
                                                    if (Decu6000AudioProcessor::patternFileFor (current).deleteFile())
                                                        safe->ctx.setLcd ("DELETED: " + current, orange);
                                                });
                         if (r == 4)
                         {
                             const auto folder = Decu6000AudioProcessor::getPatternFolder();
                             folder.createDirectory();
                             folder.startAsProcess();
                         }
                     });
}

void SeqView::showSongMenu (int pos)
{
    const int end = seq.songEnd();
    pos = juce::jmin (pos, end, decu::kSongLength - 1);   // past the end: the entry after the last
    const int e = seq.song[static_cast<size_t> (pos)].load();
    juce::PopupMenu m;
    m.addSectionHeader ("SONG ENTRY " + juce::String (pos + 1));
    for (int i = 0; i < decu::kPatternSlots; ++i)
        m.addItem (1 + i, "Pattern " + juce::String (i + 1) + (seq.patterns[static_cast<size_t> (i)].isEmpty() ? "  (empty)" : ""), true, e == i);
    m.addSeparator();
    m.addItem (30, "LOOP here (back to the start)", true, e == decu::kSongLoop);
    m.addItem (31, "END here (stop)", true, e == decu::kSongEnd);
    m.addSeparator();
    m.addItem (40, "Insert a copy before this", pos < end);
    m.addItem (41, "Delete this entry", pos < end);
    m.addItem (42, "Clear the song");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (songRect (pos).toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this), pos] (int r)
                     {
                         if (safe == nullptr) return;
                         auto& sq = safe->seq;
                         if (r >= 1 && r <= decu::kPatternSlots) sq.song[static_cast<size_t> (pos)] = static_cast<int8_t> (r - 1);
                         if (r == 30) sq.song[static_cast<size_t> (pos)] = decu::kSongLoop;
                         if (r == 31) sq.song[static_cast<size_t> (pos)] = decu::kSongEnd;
                         if (r == 40) sq.songInsert (pos, sq.song[static_cast<size_t> (pos)].load());
                         if (r == 41) sq.songDelete (pos);
                         if (r == 42) sq.clearSong();
                         if (r > 0) safe->changed();
                         safe->repaint();
                     });
}

void SeqView::showStepMenu (int track, int step)
{
    auto& p = pattern();
    const int vel = p.velocity[track][step].load();
    const int prob = p.probability[track][step].load();
    juce::PopupMenu m;
    m.addSectionHeader (padName (track) + ", STEP " + juce::String (step + 1));
    m.addItem (1, "Off", true, vel == 0);
    m.addItem (2, "On", true, vel > 0 && vel < decu::kVelocityAccent);
    m.addItem (3, "Accent", true, vel >= decu::kVelocityAccent);
    m.addSeparator();
    static constexpr int probs[] = { 100, 75, 50, 25, 10 };
    for (int i = 0; i < 5; ++i)
        m.addItem (10 + i, "Probability " + juce::String (probs[i]) + "%", true, prob == probs[i]);

    // roll: extra hits inside the step, at the same velocity
    const int roll = p.roll[track][step].load();
    juce::PopupMenu rolls;
    for (int i = 0; i < decu::kRollOptions; ++i)
        rolls.addItem (20 + i, rollNames[i], true, roll == i);
    m.addSeparator();
    m.addSubMenu ("Roll" + (roll > 0 ? "  (x" + juce::String (decu::kRollHits[roll]) + ")" : juce::String()), rolls);

    // shift: play the step up to 7/8 of a step early or late
    const int sh = p.shift[track][step].load();
    juce::PopupMenu shifts;
    for (int v = -decu::kMaxShift; v <= decu::kMaxShift; ++v)
        shifts.addItem (40 + v + decu::kMaxShift,
                        v == 0 ? juce::String ("On the beat")
                               : juce::String (std::abs (v)) + "/8 step " + (v < 0 ? "early" : "late"),
                        true, sh == v);
    m.addSubMenu ("Shift" + (sh != 0 ? "  (" + juce::String (sh > 0 ? "+" : "") + juce::String (sh) + "/8)" : juce::String()), shifts);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
                     [safe = juce::Component::SafePointer<SeqView> (this), track, step] (int r)
    {
        if (safe == nullptr) return;
        auto& pt = safe->pattern();
        auto turnOn = [&] { if (pt.velocity[track][step].load() == 0) pt.velocity[track][step] = decu::kVelocityOn; };
        if ((r >= 20 && r < 20 + decu::kRollOptions) || (r >= 40 && r <= 40 + 2 * decu::kMaxShift))
        {
            if (r < 40) pt.roll[track][step] = static_cast<uint8_t> (r - 20);
            else        pt.shift[track][step] = static_cast<int8_t> (r - 40 - decu::kMaxShift);
            turnOn();   // choosing a roll / shift turns the step on
            safe->changed();
        }
        if (r == 1) safe->setStep (track, step, 0);
        if (r == 2) safe->setStep (track, step, decu::kVelocityOn);
        if (r == 3) safe->setStep (track, step, decu::kVelocityAccent);
        if (r >= 10 && r < 15)
        {
            pt.probability[track][step] = static_cast<uint8_t> (probs[r - 10]);
            turnOn();
            safe->changed();
        }
        safe->repaint();
    });
}

void SeqView::showNoteMenu (int track)
{
    auto& proc = ctx.proc;
    const auto notes = proc.noteMap.notesForPad (track);
    juce::PopupMenu m;
    m.addSectionHeader (padName (track) + ": NOTE " + padNoteText (proc.noteMap, track, true));
    m.addItem (1, "LEARN: hit a pad or key next");
    juce::PopupMenu list;
    for (int n = 0; n < 128; ++n)
        list.addItem (100 + n, noteName (n) + (proc.slotForNote (n) >= 0 ? "  (pattern key)" : ""), true,
                      proc.noteMap.padForNote (n) == track);
    m.addSubMenu ("Set note (replaces this pad's notes)", list);
    m.addItem (2, "Clear this pad's notes", notes.count > 0);
    m.addSeparator();
    juce::PopupMenu layouts;
    for (int i = 0; i < static_cast<int> (NoteMap::Layout::numLayouts); ++i)
        layouts.addItem (10 + i, NoteMap::layoutName (static_cast<NoteMap::Layout> (i)));
    m.addSubMenu ("Pad layout (all pads)", layouts);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (noteRect (track).toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this), track] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         auto& pr = safe->ctx.proc;
                         if (r == 1)
                         {
                             pr.armLearn (track);
                             safe->ctx.setLcd ("LEARN: HIT A KEY OR PAD FOR " + padName (track) + "  //  ESC CANCELS", learn);
                         }
                         if (r == 2) pr.noteMap.clearPad (track);
                         if (r >= 10 && r < 10 + static_cast<int> (NoteMap::Layout::numLayouts))
                         {
                             pr.noteMap.applyLayout (static_cast<NoteMap::Layout> (r - 10));
                             safe->ctx.setLcd (juce::String ("LAYOUT: ") + NoteMap::layoutName (static_cast<NoteMap::Layout> (r - 10)), orange);
                         }
                         if (r >= 100) pr.assignPadNote (track, r - 100);
                         safe->changed();
                         safe->repaint();
                     });
}

void SeqView::showLengthMenu (int track)
{
    const int len = pattern().length[track].load();
    juce::PopupMenu m;
    m.addSectionHeader (padName (track) + ": LENGTH");
    static constexpr int common[] = { 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64 };
    for (int n : common)
        m.addItem (n, juce::String (n) + " steps", true, len == n);
    juce::PopupMenu all;
    for (int n = 1; n <= decu::kSeqSteps; ++n)
        all.addItem (n, juce::String (n), true, len == n);
    m.addSubMenu ("Other", all);
    m.addSeparator();
    m.addItem (1000, "Set all tracks to " + juce::String (len));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (lengthRect (track).toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this), track, len] (int r)
                     {
                         if (safe == nullptr) return;
                         if (r == 1000)
                             for (int t = 0; t < decu::kSeqTracks; ++t) safe->setLength (t, len);
                         else if (r > 0)
                             safe->setLength (track, r);
                         safe->repaint();
                     });
}

void SeqView::showSourceMenu()
{
    const int src = juce::roundToInt (paramValue (Decu6000AudioProcessor::seqSourceId));
    juce::PopupMenu m;
    m.addSectionHeader ("WHAT PLAYS THE PADS");
    m.addItem (1, "Internal: the sequencer only (MIDI notes play patterns by trigger key)", true, src == 0);
    m.addItem (2, "MIDI: notes only (patterns play only while a trigger key is held)", true, src == 1);
    m.addItem (3, "Both: the sequencer and MIDI notes", true, src == 2);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (headerRect (HSource).toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this)] (int r)
                     {
                         if (safe != nullptr && r > 0) safe->setParam (Decu6000AudioProcessor::seqSourceId, static_cast<float> (r - 1));
                     });
}

void SeqView::showTempoMenu()
{
    const bool sync = paramOn (Decu6000AudioProcessor::seqSyncId);
    juce::PopupMenu m;
    m.addSectionHeader ("TEMPO FOR PLAY (DAW STOPPED)");
    m.addItem (1, "Sync to the DAW's tempo when it reports one", true, sync);
    m.addSeparator();
    static constexpr int tempos[] = { 70, 85, 90, 100, 110, 120, 128, 135, 140, 160, 174 };
    const int own = juce::roundToInt (paramValue (Decu6000AudioProcessor::seqTempoId));
    for (int t : tempos)
        m.addItem (t, juce::String (t) + " BPM", true, own == t);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (headerRect (HTempo).toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this)] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         if (r == 1) safe->toggleParam (Decu6000AudioProcessor::seqSyncId);
                         else        safe->setParam (Decu6000AudioProcessor::seqTempoId, static_cast<float> (r));
                     });
}

void SeqView::showRollMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("LIVE ROLL RATE (HOLD R ON A LINE)");
    for (int i = 0; i < decu::kLiveRollRates; ++i)
        m.addItem (1 + i, i == 0 ? juce::String ("One hit") : juce::String (decu::kLiveRollNames[i]), true, seq.rollRate.load() == i);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (headerRect (HRoll).toNearestInt())),
                     [safe = juce::Component::SafePointer<SeqView> (this)] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         safe->seq.rollRate = r - 1;
                         safe->changed();
                     });
}

//==============================================================================
// mouse
void SeqView::mouseDown (const juce::MouseEvent& e)
{
    drag = hitAt (e.getPosition());
    lastDragY = e.position.y;
    dragAccum = 0.0f;
    const bool popup = e.mods.isPopupMenu();

    switch (drag.region)
    {
        case Region::Slot:
            if (popup) showSlotMenu (drag.index);
            else { seq.selectedSlot = drag.index; changed(); }
            break;
        case Region::Bar: ctx.proc.uiBar = drag.index; break;
        case Region::Source:
            if (popup) showSourceMenu();
            else setParam (Decu6000AudioProcessor::seqSourceId, static_cast<float> (drag.index));
            break;
        case Region::Tempo:    if (popup) showTempoMenu(); break;
        case Region::RollRate: if (popup) showRollMenu(); break;
        case Region::Swing: break;
        case Region::Play: ctx.proc.playRequested = ! ctx.proc.playRequested.load(); break;
        case Region::Rec:  ctx.proc.recEnabled = ! ctx.proc.recEnabled.load(); break;
        case Region::Clear:
            if (clearArmed > 0) { pattern().clear(); changed(); clearArmed = 0; }
            else clearArmed = 60;
            break;
        case Region::Name:
            if (popup) showLineMenu (drag.index);
            else if (ctx.padClicked) ctx.padClicked (drag.index);   // hear it
            break;
        case Region::Note: showNoteMenu (drag.index); break;
        case Region::SongToggle: seq.songMode = ! seq.songMode.load(); changed(); break;
        case Region::SetSave: showSaveMenu(); break;
        case Region::SetLcd:
        case Region::SetLoad: showLoadMenu(); break;
        case Region::Song:
        {
            const int end = seq.songEnd();
            if (! popup && drag.index >= end && end < decu::kSongLength)
            {
                // click past the end: add the pattern shown
                const bool wasLoop = seq.song[static_cast<size_t> (end)].load() == decu::kSongLoop;
                seq.song[static_cast<size_t> (end)] = static_cast<int8_t> (viewedSlot());
                if (wasLoop && end + 1 < decu::kSongLength) seq.songInsert (end + 1, decu::kSongLoop);
                changed();
            }
            else
                showSongMenu (drag.index);
            break;
        }
        case Region::Mute: toggleParam (Decu6000AudioProcessor::seqMuteId (drag.index)); break;
        case Region::Solo: toggleParam (Decu6000AudioProcessor::seqSoloId (drag.index)); break;
        case Region::SwingOn:
        {
            auto& sw = pattern().swing[drag.index];
            sw = ! sw.load();
            changed();
            break;
        }
        case Region::Roll:
        {
            // live roll: held while the mouse is down; with nothing playing, one hit
            const uint32_t bit = 1u << drag.index;
            seq.rollHeld = seq.rollHeld.load() | bit;
            if (seq.uiPlayingSlot.load() < 0)
                ctx.proc.rollShots = ctx.proc.rollShots.load() | bit;
            break;
        }
        case Region::Length: if (popup) showLengthMenu (drag.index); break;
        case Region::Cell:
        {
            const int step = bar() * 16 + drag.column;
            if (popup) { showStepMenu (drag.index, step); drag = {}; break; }
            const int vel = pattern().velocity[drag.index][step].load();
            paintVelocity = vel == 0 ? decu::kVelocityOn : (vel < decu::kVelocityAccent ? decu::kVelocityAccent : 0);
            downPos = e.position;
            cellDrag = CellDrag::Undecided;
            turnedOn = vel == 0;
            if (turnedOn)
                setStep (drag.index, step, paintVelocity);   // an empty cell comes on straight away
            break;
        }
        case Region::None: break;
    }
    repaint();
}

void SeqView::mouseDrag (const juce::MouseEvent& e)
{
    const float dy = lastDragY - e.position.y;
    lastDragY = e.position.y;

    if (drag.region == Region::Cell)
    {
        if (cellDrag == CellDrag::Undecided)
        {
            const auto d = e.position - downPos;
            if (std::abs (d.x) < 4.0f && std::abs (d.y) < 4.0f)
                return;
            // up / down first: velocity; sideways first: paint along the row
            cellDrag = std::abs (d.y) > std::abs (d.x) ? CellDrag::Velocity : CellDrag::Paint;
            if (cellDrag == CellDrag::Paint && ! turnedOn)
                setStep (drag.index, bar() * 16 + drag.column, paintVelocity);
        }
        if (cellDrag == CellDrag::Paint)
        {
            const int c = columnAtX (e.position.x);
            setStep (drag.index, bar() * 16 + c, paintVelocity);
        }
        else
        {
            // the cell under the mouse (in this row) that is on gets the velocity of the mouse height
            const int c = columnAtX (e.position.x);
            const int step = bar() * 16 + c;
            if (pattern().velocity[drag.index][step].load() > 0)
            {
                setStep (drag.index, step, static_cast<uint8_t> (velocityAtY (cellRect (drag.index, c), e.position.y)));
                velEditColumn = c;
            }
        }
    }
    else if (drag.region == Region::Length || drag.region == Region::Swing
             || drag.region == Region::Tempo || drag.region == Region::RollRate)
    {
        dragAccum += dy;
        const float perStep = drag.region == Region::Length ? 6.0f : (drag.region == Region::RollRate ? 14.0f : 2.0f);
        int steps = 0;
        while (dragAccum >= perStep) { dragAccum -= perStep; ++steps; }
        while (dragAccum <= -perStep) { dragAccum += perStep; --steps; }
        if (steps != 0)
        {
            if (drag.region == Region::Length)      setLength (drag.index, pattern().length[drag.index].load() + steps);
            else if (drag.region == Region::Swing)  changeSwing (steps);
            else if (drag.region == Region::Tempo)  changeTempo (steps);
            else                                    changeRollRate (steps);
        }
    }
    repaint();
}

void SeqView::mouseUp (const juce::MouseEvent& e)
{
    // a click (no drag) on a cell that was on: on -> accent -> off
    if (drag.region == Region::Cell && cellDrag == CellDrag::Undecided && ! turnedOn)
        setStep (drag.index, bar() * 16 + drag.column, paintVelocity);
    if (drag.region == Region::Roll)
        releaseRoll();
    if (drag.region == Region::RollRate && ! e.mods.isPopupMenu() && e.getDistanceFromDragStart() < 3)
        showRollMenu();   // a click (no drag) opens the list
    if (drag.region == Region::Tempo && ! e.mods.isPopupMenu() && e.getDistanceFromDragStart() < 3)
        showTempoMenu();
    drag = {};
    velEditColumn = -1;
    repaint();
}

void SeqView::mouseMove (const juce::MouseEvent& e)
{
    const auto h = hitAt (e.getPosition());
    if (h.region == hover.region && h.index == hover.index && h.column == hover.column)
        return;
    hover = h;
    const bool vertical = h.region == Region::Length || h.region == Region::Swing || h.region == Region::Tempo || h.region == Region::RollRate;
    setMouseCursor (vertical ? juce::MouseCursor::UpDownResizeCursor
                    : h.region != Region::None ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    switch (h.region)
    {
        case Region::Slot:     setTooltip ("Pattern " + juce::String (h.index + 1) + ": click to show and select it, hold its trigger key to play it. Right-click: key, copy / paste, clear, pattern set files."); break;
        case Region::Cell:     setTooltip ("Click: off > on > accent. Drag sideways to paint, up/down for velocity. Right-click: probability, roll, shift."); break;
        case Region::Length:   setTooltip ("Track length (polymeter): drag up/down or use the mouse wheel. Right-click for a list."); break;
        case Region::Swing:    setTooltip ("Swing: drag up/down or use the mouse wheel."); break;
        case Region::Tempo:    setTooltip ("Tempo for PLAY while the DAW is stopped: drag up/down or wheel. Click for SYNC and presets. While the DAW plays, its tempo is used."); break;
        case Region::RollRate: setTooltip ("Live roll rate: drag up/down, wheel or click for a list. Hold R on a line to roll it."); break;
        case Region::Source:
            setTooltip (h.index == 0 ? "INTERNAL: the selected pattern follows the DAW; MIDI notes only start patterns by trigger key (pad notes are ignored)"
                      : h.index == 1 ? "MIDI: the DAW plays only what your MIDI notes ask for - pads, and patterns while their trigger key is held"
                                     : "BOTH: the selected pattern follows the DAW, and MIDI notes play pads and patterns too");
            break;
        case Region::Name:     setTooltip ("Click: hear this pad. Right-click: copy / paste / clear this line, or edit it in PAD VIEW."); break;
        case Region::Note:     setTooltip ("MIDI note that plays this pad: click to learn it or pick one"); break;
        case Region::Mute:     setTooltip ("Mute in the sequencer"); break;
        case Region::Solo:     setTooltip ("Solo in the sequencer (only soloed lines play)"); break;
        case Region::SwingOn:  setTooltip ("Swing: lit = this line follows the pattern's SWING, off = it plays straight. Saved with the pattern."); break;
        case Region::Roll:     setTooltip ("Live roll: hold to repeat this pad at the ROLL rate, on the grid (plays even when muted)"); break;
        case Region::Play:     setTooltip ("Play the pattern without starting the DAW"); break;
        case Region::Rec:      setTooltip ("REC: pads you play while the sequencer runs are written into the playing pattern"); break;
        case Region::Clear:    setTooltip ("Clear this pattern (click twice)"); break;
        case Region::Song:     setTooltip ("Song: click past the end to add the pattern shown; click an entry to change, insert or delete it"); break;
        case Region::SongToggle: setTooltip ("Song mode: the DAW (or PLAY) plays the song list instead of one pattern"); break;
        case Region::Bar:      setTooltip ("Show bar " + juce::String (h.index + 1) + " of the pattern (steps " + juce::String (h.index * 16 + 1) + "-" + juce::String (h.index * 16 + 16) + ")"); break;
        case Region::SetLcd:   setTooltip ("The pattern set: all 16 patterns and the song. * = changed since it was saved. Click to load another."); break;
        case Region::SetSave:  setTooltip ("Save the pattern set (or just the pattern shown) to the pattern folder"); break;
        case Region::SetLoad:  setTooltip ("Load a pattern set, or a single pattern into the slot shown; start a new set"); break;
        case Region::None:     setTooltip ({}); break;
    }
    repaint();
}

void SeqView::mouseExit (const juce::MouseEvent&)
{
    hover = {};
    repaint();
}

void SeqView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto h = hitAt (e.getPosition());
    const int dir = w.deltaY > 0 ? 1 : -1;
    if (h.region == Region::Length)        setLength (h.index, pattern().length[h.index].load() + dir);
    else if (h.region == Region::Swing)    changeSwing (dir * 2);
    else if (h.region == Region::Tempo)    changeTempo (dir);
    else if (h.region == Region::RollRate) changeRollRate (dir);
    repaint();
}

void SeqView::flashPad (int pad)
{
    if (pad >= 0 && pad < decu::kSeqTracks)
        flashLevel[static_cast<size_t> (pad)] = 1.0f;
}

void SeqView::tick()
{
    if (++blinkCounter >= 8)
    {
        blinkCounter = 0;
        blink = ! blink;
    }
    if (clearArmed > 0)
        --clearArmed;
    for (auto& f : flashLevel)
        f = juce::jmax (0.0f, f - 0.12f);

    // trigger keys aren't DAW parameters: tell the host when one changes (LEARN happens on the audio thread)
    bool keysChanged = false;
    for (int s = 0; s < decu::kPatternSlots; ++s)
    {
        const int k = ctx.proc.getSlotKey (s);
        if (lastKeys[static_cast<size_t> (s)] != -2 && lastKeys[static_cast<size_t> (s)] != k)
            keysChanged = true;
        lastKeys[static_cast<size_t> (s)] = k;
    }
    if (const int n = ctx.proc.recordedHits.load(); n != lastRecorded)
    {
        lastRecorded = n;
        keysChanged = true;
    }
    if (keysChanged)
        changed();
    if (blinkCounter % 10 == 0)
        setModified = ctx.proc.patternsModified();
    if (! isShowing())
        return;

    const auto view = viewSignature();
    if (view != lastViewSig || ++ticksSinceFull >= 30)
    {
        lastViewSig = view;
        ticksSinceFull = 0;
        for (int t = 0; t < decu::kSeqTracks; ++t)
            lastRowSig[static_cast<size_t> (t)] = rowSignature (t);
        repaint();
        return;
    }
    for (int t = 0; t < decu::kSeqTracks; ++t)
        if (const auto row = rowSignature (t); row != lastRowSig[static_cast<size_t> (t)])
        {
            lastRowSig[static_cast<size_t> (t)] = row;
            repaint (juce::Rectangle<float> (0.0f, rowY (t) - 1.0f, static_cast<float> (getWidth()), kRowH + 2.0f)
                         .getSmallestIntegerContainer());
        }
}

namespace
{
    // FNV-1a over the values, enough to notice a change
    struct Hash
    {
        juce::uint64 h = 1469598103934665603ull;
        Hash& add (juce::int64 v)
        {
            for (int i = 0; i < 8; ++i) { h ^= static_cast<juce::uint64> ((v >> (8 * i)) & 0xff); h *= 1099511628211ull; }
            return *this;
        }
    };
}

juce::uint64 SeqView::rowSignature (int t) const
{
    const int playing = seq.uiPlayingSlot.load();
    const bool learning = ctx.proc.getArmedPad() == t;
    Hash h;
    h.add (playing == viewedSlot() ? seq.uiStep[static_cast<size_t> (t)].load() : -1)
     .add (juce::roundToInt (flashLevel[static_cast<size_t> (t)] * 50.0f))
     .add (learning ? (blink ? 2 : 1) : 0)
     .add (paramOn (Decu6000AudioProcessor::seqMuteId (t)) ? 1 : 0)
     .add (paramOn (Decu6000AudioProcessor::seqSoloId (t)) ? 1 : 0)
     .add (pattern().length[t].load());
    return h.h;
}

juce::uint64 SeqView::viewSignature() const
{
    const int armedSlot = ctx.proc.getArmedSlot();
    Hash h;
    h.add (seq.uiPlayingSlot.load()).add (seq.uiHeldSlot.load()).add (seq.songMode.load() ? 1 : 0)
     .add (ctx.proc.recEnabled.load() ? 1 : 0).add (seq.rollRate.load()).add (seq.rollHeld.load())
     .add (seq.selectedSlot.load()).add (seq.uiSongPos.load()).add (viewedSlot()).add (bar())
     .add (juce::roundToInt (ctx.proc.uiTempo.load())).add (usingHostTempo() ? 1 : 0)
     .add (ctx.proc.uiFreeRunning.load() ? 1 : 0).add (ctx.proc.playRequested.load() ? 1 : 0)
     .add (armedSlot).add (armedSlot >= 0 ? (blink ? 1 : 0) : 0)
     .add (clearArmed > 0 ? 1 : 0).add (setModified ? 1 : 0).add (lastRecorded)
     .add (ctx.proc.getPatternSetName().hashCode64());
    for (int s = 0; s < decu::kPatternSlots; ++s)
        h.add (ctx.proc.getSlotKey (s));
    return h.h;
}

//==============================================================================
// drawing
void SeqView::paint (juce::Graphics& g)
{
    auto& pat = pattern();
    const int viewed = viewedSlot();
    const int playing = seq.uiPlayingSlot.load();
    const int armedSlot = ctx.proc.getArmedSlot();
    const int armedPad = ctx.proc.getArmedPad();
    const float w = static_cast<float> (getWidth());

    // --- header: pattern number + state
    g.setColour (text);
    g.setFont (display (22.0f, true));
    const juce::String title = "PATTERN " + juce::String (viewed + 1).paddedLeft ('0', 2);
    g.drawText (title, juce::Rectangle<float> (kLeft, kHeaderY, 200.0f, kHeaderH), juce::Justification::centredLeft);
    const float subX = kLeft + static_cast<float> (juce::GlyphArrangement::getStringWidthInt (display (22.0f, true), title)) + 16.0f;
    juce::String sub = "BAR " + juce::String (bar() + 1) + " OF 4";
    if (seq.uiHeldSlot.load() >= 0) sub << "  //  KEY HELD";
    else if (playing >= 0) sub << "  //  PLAYING " << juce::String (playing + 1).paddedLeft ('0', 2);
    if (seq.songMode.load()) sub << "  //  SONG";
    if (ctx.proc.recEnabled.load()) sub << "  //  REC";
    g.setColour (playing >= 0 ? orange : dim);
    g.setFont (mono (12.0f));
    g.drawFittedText (sub, juce::Rectangle<float> (subX, kHeaderY, juce::jmax (40.0f, barRect (0).getX() - subX - 10.0f), kHeaderH).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.8f);

    // BAR 1-4
    for (int b = 0; b < 4; ++b)
        pill (g, barRect (b), bar() == b, "BAR " + juce::String (b + 1), hover.region == Region::Bar && hover.index == b);

    // LCD-style readouts: SOURCE, TEMPO, ROLL, SWING
    auto readout = [&] (int item, Region region, const juce::String& label, juce::Colour colour)
    {
        const auto r = headerRect (item);
        g.setColour (lcdBg);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (hover.region == region ? colour : colour.withAlpha (0.45f));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (colour);
        g.setFont (mono (13.0f));
        g.drawText (label, r, juce::Justification::centred);
    };
    {
        // SOURCE: a three-way switch, INT / MIDI / BOTH
        const auto r = headerRect (HSource);
        const int src = juce::jlimit (0, 2, juce::roundToInt (paramValue (Decu6000AudioProcessor::seqSourceId)));
        g.setColour (lcdBg);
        g.fillRoundedRectangle (r, 4.0f);
        static const char* const sourceNames[] = { "INT", "MIDI", "BOTH" };
        const float segW = r.getWidth() / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            const auto seg = juce::Rectangle<float> (r.getX() + segW * static_cast<float> (i), r.getY(), segW, r.getHeight()).reduced (2.0f);
            const bool hot = hover.region == Region::Source && hover.index == i;
            if (src == i)
            {
                g.setColour (cyan);
                g.fillRoundedRectangle (seg, 3.0f);
            }
            else if (hot)
            {
                g.setColour (panel.brighter (0.15f));
                g.fillRoundedRectangle (seg, 3.0f);
            }
            g.setColour (src == i ? ink : (hot ? cyan : dim));
            g.setFont (display (11.0f, true));
            g.drawText (sourceNames[i], seg, juce::Justification::centred);
        }
        g.setColour (cyan.withAlpha (hover.region == Region::Source ? 0.9f : 0.45f));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    }
    readout (HTempo, Region::Tempo, juce::String (juce::roundToInt (ctx.proc.uiTempo.load())) + " BPM" + (usingHostTempo() ? "  DAW" : ""), cyan);
    readout (HRoll, Region::RollRate, "ROLL " + juce::String (seq.rollRate.load() == 0 ? "ONE" : decu::kLiveRollNames[seq.rollRate.load()]), cyan);
    readout (HSwing, Region::Swing, "SWING " + juce::String (swingPercent (pat.shuffle.load())) + "%", cyan);

    const bool running = playing >= 0 || ctx.proc.uiFreeRunning.load();
    {
        const auto r = headerRect (HPlay);
        const bool req = ctx.proc.playRequested.load();
        g.setColour (running ? orange : (req ? orange.withAlpha (0.4f) : (hover.region == Region::Play ? panel.brighter (0.15f) : panelLo)));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (running ? orange.brighter (0.3f) : dim.withAlpha (0.35f));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (running ? ink : text);
        g.setFont (display (11.0f, true));
        g.drawText (req ? "STOP" : "PLAY", r, juce::Justification::centred);
    }
    pill (g, headerRect (HRec), ctx.proc.recEnabled.load(), "REC", hover.region == Region::Rec, pink);
    pill (g, headerRect (HClear), clearArmed > 0, clearArmed > 0 ? "SURE?" : "CLEAR", hover.region == Region::Clear, pink);

    // --- pattern slots, one above each column, trigger key under each
    {
        // pattern set: name (+ * when changed), SAVE, LOAD
        const auto r = setLcdRect();
        g.setColour (lcdBg);
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (hover.region == Region::SetLcd ? cyan : cyan.withAlpha (0.45f));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        const auto name = ctx.proc.getPatternSetName();
        g.setColour (cyan);
        g.setFont (mono (12.0f));
        g.drawFittedText ("SET // " + (name.isNotEmpty() ? name : juce::String ("UNSAVED")) + (setModified && name.isNotEmpty() ? " *" : ""),
                          r.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        pill (g, setSaveRect(), false, "SAVE", hover.region == Region::SetSave, orange);
        pill (g, setLoadRect(), false, "LOAD", hover.region == Region::SetLoad, orange);
        g.setColour (dim);
        g.setFont (mono (10.0f));
        g.drawText ("HOLD A SLOT'S KEY TO PLAY IT", juce::Rectangle<float> (kLeft, kSlotY + 26.0f, 300.0f, 12.0f), juce::Justification::centredLeft);
    }
    for (int s = 0; s < decu::kPatternSlots; ++s)
    {
        const auto r = slotRect (s);
        const bool sel = seq.selectedSlot.load() == s;
        const bool isPlaying = playing == s;
        const bool used = ! seq.patterns[static_cast<size_t> (s)].isEmpty();
        const bool hot = hover.region == Region::Slot && hover.index == s;
        g.setColour (isPlaying ? orange : (sel ? cyan.withAlpha (0.35f) : (hot ? panel.brighter (0.15f) : panelLo)));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (s == viewed ? text : (isPlaying ? orange.brighter (0.3f) : dim.withAlpha (0.35f)));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, s == viewed ? 1.6f : 1.0f);
        g.setColour (isPlaying ? ink : (used || sel ? text : dim.withAlpha (0.6f)));
        g.setFont (display (11.0f, used));
        g.drawText (juce::String (s + 1), r, juce::Justification::centred);

        const int key = ctx.proc.getSlotKey (s);
        g.setColour (armedSlot == s ? (blink ? text : learn) : dim);
        g.setFont (mono (10.0f));
        g.drawText (armedSlot == s ? "KEY?" : (key >= 0 ? shortNote (key) : juce::String ("--")),
                    r.withY (r.getBottom() + 2.0f).withHeight (12.0f).expanded (4.0f, 0.0f), juce::Justification::centred);
    }

    // --- column header
    const float headY = kTop - 22.0f;
    g.setColour (dim);
    g.setFont (mono (11.0f));
    g.drawText ("PAD", juce::Rectangle<float> (kLeft, headY, kNameW, 14.0f), juce::Justification::centredLeft);
    g.drawText ("NOTE", noteRect (0).withY (headY).withHeight (14.0f), juce::Justification::centredLeft);
    const char* const buttonHeads[] = { "M", "S", "SW", "R" };
    for (int b = 0; b < 4; ++b)
        g.drawText (buttonHeads[b], buttonRect (0, b).withY (headY).withHeight (14.0f).expanded (3.0f, 0.0f), juce::Justification::centred);
    g.drawText ("LEN", lengthRect (0).withY (headY).withHeight (14.0f), juce::Justification::centred);
    for (int c = 0; c < 16; ++c)
    {
        const auto r = cellRect (0, c).withY (headY).withHeight (14.0f);
        g.setColour (c % 4 == 0 ? text : dim);
        g.setFont (mono (11.0f));
        g.drawText (juce::String (bar() * 16 + c + 1), r, juce::Justification::centred);
        g.setColour ((c / 4) % 2 == 0 ? orange.withAlpha (0.55f) : pink.withAlpha (0.55f));
        g.fillRect (r.getX(), r.getBottom() + 2.0f, r.getWidth(), 2.0f);
    }

    // --- rows
    for (int t = 0; t < decu::kSeqTracks; ++t)
    {
        const auto colour = rowColour (t);
        const int len = pat.length[t].load();
        const int playStep = playing == viewed ? seq.uiStep[static_cast<size_t> (t)].load() : -1;
        const bool muted = paramOn (Decu6000AudioProcessor::seqMuteId (t));
        const bool soloed = paramOn (Decu6000AudioProcessor::seqSoloId (t));

        // name, with a flash when the pad is hit
        const auto nr = nameRect (t);
        if (const float f = flashLevel[static_cast<size_t> (t)]; f > 0.0f)
        {
            g.setColour (colour.withAlpha (0.35f * f));
            g.fillRoundedRectangle (nr.withTrimmedRight (6.0f), 3.0f);
        }
        g.setColour (colour);
        g.fillRect (nr.getX(), nr.getY() + 4.0f, 3.0f, nr.getHeight() - 8.0f);
        g.setColour (hover.region == Region::Name && hover.index == t ? colour : text);
        g.setFont (display (10.5f, true));
        g.drawFittedText (padName (t), nr.withTrimmedLeft (9.0f).withTrimmedRight (6.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);

        const bool learning = armedPad == t;
        g.setColour (learning ? (blink ? text : learn) : (hover.region == Region::Note && hover.index == t ? cyan : dim));
        g.setFont (mono (11.0f));
        g.drawText (learning ? juce::String ("LEARN") : padNoteText (ctx.proc.noteMap, t, false) == "--" ? juce::String ("--")
                                                       : shortNote (ctx.proc.noteMap.notesForPad (t).firstNote)
                                                             + (ctx.proc.noteMap.notesForPad (t).count > 1 ? "+" : ""),
                    noteRect (t), juce::Justification::centredLeft);

        auto roundButton = [&] (int which, bool on, juce::Colour onColour, const char* label, Region region)
        {
            const auto r = buttonRect (t, which);
            const bool hot = hover.region == region && hover.index == t;
            g.setColour (on ? onColour : (hot ? panel.brighter (0.2f) : panelLo));
            g.fillEllipse (r);
            g.setColour (on ? onColour.brighter (0.4f) : dim.withAlpha (0.4f));
            g.drawEllipse (r.reduced (0.75f), 1.5f);
            g.setColour (on ? ink : text.withAlpha (0.85f));
            g.setFont (display (label[1] != 0 ? 8.0f : 10.0f, true));
            g.drawText (label, r, juce::Justification::centred);
        };
        roundButton (0, muted, pink, "M", Region::Mute);
        roundButton (1, soloed, learn, "S", Region::Solo);
        roundButton (2, pat.swing[t].load(), cyan, "SW", Region::SwingOn);
        roundButton (3, ((seq.rollHeld.load() >> t) & 1u) != 0, orange, "R", Region::Roll);

        for (int c = 0; c < 16; ++c)
        {
            const int step = bar() * 16 + c;
            const auto r = cellRect (t, c);
            const bool inside = step < len;
            const int vel = pat.velocity[t][step].load();
            const int prob = pat.probability[t][step].load();
            const float alpha = inside ? (muted ? 0.55f : 1.0f) : 0.3f;
            const bool accent = vel >= decu::kVelocityAccent;

            if (accent && inside)
                for (int i = 2; i >= 1; --i)
                {
                    g.setColour (pink.withAlpha (0.13f));
                    g.fillRoundedRectangle (r.expanded (static_cast<float> (i) * 1.5f), 5.0f);
                }

            const auto off = (c / 4) % 2 ? panel : panelLo;
            g.setColour (off.withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (r, 3.0f);
            const float top = vel > 0 ? barTop (r, vel) : r.getBottom();
            if (vel > 0)
            {
                // velocity = the bar's height (and brightness); accent is pink
                const auto fill = accent ? pink : colour.darker (0.6f).interpolatedWith (colour, static_cast<float> (vel) / 126.0f);
                g.setColour (fill.withMultipliedAlpha (alpha));
                g.fillRoundedRectangle (r.withTop (top), 3.0f);
            }

            auto inkAt = [&] (float y) { return (y >= top ? ink.withAlpha (0.9f) : text.withAlpha (0.85f)).withMultipliedAlpha (alpha); };
            const bool showingVel = vel > 0 && drag.region == Region::Cell && cellDrag == CellDrag::Velocity
                                 && drag.index == t && velEditColumn == c;

            if (vel > 0 && prob < 100 && ! showingVel)
            {
                g.setColour (inkAt (r.getY() + 5.0f));
                g.setFont (mono (9.0f));
                g.drawText (juce::String (prob) + "%", r.reduced (3.0f, 1.0f), juce::Justification::topRight);
            }
            if (showingVel)
            {
                g.setColour (inkAt (r.getCentreY()));
                g.setFont (mono (13.0f));
                g.drawText (juce::String (vel), r, juce::Justification::centred);
            }

            const int roll = pat.roll[t][step].load();
            const int sh = pat.shift[t][step].load();
            if (vel > 0 && roll > 0)
            {
                // roll: one tick per hit along the bottom, "x3" etc. in the middle
                const int hits = decu::kRollHits[roll];
                const auto strip = r.reduced (5.0f, 0.0f).removeFromBottom (5.0f).withTrimmedBottom (2.0f);
                const float gap = strip.getWidth() / static_cast<float> (hits);
                g.setColour (inkAt (strip.getY()));
                for (int h = 0; h < hits; ++h)
                    g.fillRect (strip.getX() + static_cast<float> (h) * gap + 0.5f, strip.getY(), juce::jmax (1.5f, gap - 2.0f), strip.getHeight());
                if (! showingVel)
                {
                    g.setColour (inkAt (r.getCentreY()));
                    g.setFont (mono (11.0f));
                    g.drawText ("x" + juce::String (hits), r.withTrimmedBottom (4.0f), juce::Justification::centred);
                }
            }
            if (vel > 0 && sh != 0)
            {
                // shift: an arrow at the side the step moves to, with the amount (eighths of a step)
                const float d = sh < 0 ? -1.0f : 1.0f;
                const float cx = sh < 0 ? r.getX() + 7.0f : r.getRight() - 7.0f;
                const float cy = r.getY() + 7.0f;
                juce::Path arrow;
                arrow.addTriangle (cx + 4.0f * d, cy, cx - 3.0f * d, cy - 4.5f, cx - 3.0f * d, cy + 4.5f);
                g.setColour (inkAt (cy));
                g.fillPath (arrow);
                g.setFont (mono (9.0f));
                g.drawText (juce::String (std::abs (sh)), juce::Rectangle<float> (cx - 7.0f, cy + 4.0f, 14.0f, 10.0f), juce::Justification::centred);
            }

            g.setColour ((vel > 0 ? (accent ? pink : colour).brighter (0.2f) : panel.brighter (0.25f)).withMultipliedAlpha (alpha * 0.8f));
            g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

            if (step == playStep)
            {
                g.setColour (text);
                g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 2.0f);
            }
            else if (hover.region == Region::Cell && hover.index == t && hover.column == c)
            {
                g.setColour (cyan.withAlpha (0.7f));
                g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.5f);
            }
        }

        const auto lr = lengthRect (t);
        g.setColour (lcdBg);
        g.fillRoundedRectangle (lr, 3.0f);
        g.setColour (hover.region == Region::Length && hover.index == t ? cyan : cyan.withAlpha (0.25f));
        g.drawRoundedRectangle (lr.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (cyan);
        g.setFont (mono (13.0f));
        g.drawText (juce::String (len), lr, juce::Justification::centred);
    }

    // --- legend
    {
        float x = kLeft;
        auto swatch = [&] (juce::Colour fill, const char* label)
        {
            g.setColour (fill);
            g.fillRoundedRectangle (x, kLegendY + 3.0f, 14.0f, 14.0f, 3.0f);
            g.setColour (dim);
            g.setFont (mono (11.0f));
            g.drawText (label, juce::Rectangle<float> (x + 20.0f, kLegendY, 70.0f, 20.0f), juce::Justification::centredLeft);
            x += 82.0f;
        };
        swatch (panelLo.brighter (0.2f), "OFF");
        swatch (orange, "ON");
        swatch (cyan, "ON (BIO)");
        swatch (pink, "ACCENT");
        g.setColour (dim);
        g.setFont (mono (11.0f));
        g.drawText ("CLICK A CELL TO CYCLE, DRAG SIDEWAYS TO PAINT, UP/DOWN FOR VELOCITY. RIGHT-CLICK A CELL, A PAD NAME OR A SLOT FOR MORE.",
                    juce::Rectangle<float> (x + 10.0f, kLegendY, w - x - 10.0f - kLeft, 20.0f), juce::Justification::centredLeft);
    }

    // --- song strip
    {
        const bool on = seq.songMode.load();
        pill (g, songToggleRect(), on, on ? "SONG MODE  ON" : "SONG MODE  OFF", hover.region == Region::SongToggle, pink);

        const int end = seq.songEnd();
        const int playPos = on ? seq.uiSongPos.load() : -1;
        int steps = 0;
        for (int k = 0; k < end; ++k) steps += seq.patternSteps (seq.song[static_cast<size_t> (k)].load());
        const bool loops = end < decu::kSongLength && seq.song[static_cast<size_t> (end)].load() == decu::kSongLoop;
        g.setColour (dim);
        g.setFont (mono (11.0f));
        g.drawText (juce::String (end) + (end == 1 ? " ENTRY, " : " ENTRIES, ") + juce::String (steps / 16.0, steps % 16 == 0 ? 0 : 2)
                        + " BARS" + (loops ? ", LOOPS" : ", THEN STOPS"),
                    juce::Rectangle<float> (kLeft, kSongTop + 26.0f, songToggleRect().getWidth() + 30.0f, 22.0f), juce::Justification::centredLeft);

        for (int k = 0; k < decu::kSongLength; ++k)
        {
            const auto r = songRect (k);
            const int e = seq.song[static_cast<size_t> (k)].load();
            const bool hotK = hover.region == Region::Song && hover.index == k;
            juce::String label;
            juce::Colour fill = panelLo, lettering = dim;
            if (k < end)
            {
                fill = e == viewed ? pink : orange;
                lettering = ink;
                label = juce::String (e + 1);
            }
            else if (k == end)
            {
                fill = e == decu::kSongLoop ? learn : panel;
                lettering = e == decu::kSongLoop ? ink : cyan;
                label = e == decu::kSongLoop ? "LP" : "END";
            }
            else
                fill = panelLo.withMultipliedAlpha (0.5f);
            g.setColour (hotK ? fill.brighter (0.25f) : fill);
            g.fillRoundedRectangle (r, 3.0f);
            if (k == playPos)
            {
                g.setColour (text);
                g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 2.0f);
            }
            else if (hotK)
            {
                g.setColour (cyan.withAlpha (0.7f));
                g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            }
            if (label.isNotEmpty())
            {
                g.setColour (lettering);
                g.setFont (mono (label.length() > 2 ? 9.0f : 11.0f));
                g.drawText (label, r, juce::Justification::centred);
            }
        }
    }
}
