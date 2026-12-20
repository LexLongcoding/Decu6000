// Decu6000 - Copyright (C) 2026 LexLongcoding
// SPDX-License-Identifier: AGPL-3.0-or-later

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::AudioParameterFloatAttributes attributesFor (Params::Unit unit)
    {
        using U = Params::Unit;
        auto a = juce::AudioParameterFloatAttributes();
        switch (unit)
        {
            case U::Time:
                return a.withLabel ("s")
                    .withStringFromValueFunction ([] (float v, int)
                    {
                        return v < 1.0f ? juce::String (juce::roundToInt (v * 1000.0f)) + " ms"
                                        : juce::String (v, 2) + " s";
                    })
                    .withValueFromStringFunction ([] (const juce::String& t)
                    {
                        const float v = t.getFloatValue();
                        return t.containsIgnoreCase ("ms") ? v / 1000.0f : v;
                    });
            case U::Hz:
                return a.withLabel ("Hz")
                    .withStringFromValueFunction ([] (float v, int)
                    {
                        return v < 20.0f ? juce::String (v, 1) + " Hz" : juce::String (juce::roundToInt (v)) + " Hz";
                    })
                    .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
            case U::Semitones:   // stored 0..1, shown as -12 .. +12 semitones
                return a.withLabel ("st")
                    .withStringFromValueFunction ([] (float v, int)
                    {
                        const int st = juce::roundToInt (v * 24.0f - 12.0f);
                        return (st > 0 ? "+" : "") + juce::String (st) + " st";
                    })
                    .withValueFromStringFunction ([] (const juce::String& t) { return (t.getFloatValue() + 12.0f) / 24.0f; });
            case U::Toggle:
                return a.withLabel ("")
                    .withStringFromValueFunction ([] (float v, int) { return juce::String (v >= 0.5f ? "ON" : "OFF"); })
                    .withValueFromStringFunction ([] (const juce::String& t)
                    {
                        return t.trim().equalsIgnoreCase ("on") || t.getFloatValue() >= 0.5f ? 1.0f : 0.0f;
                    });
            case U::Integer:
                return a.withLabel ("")
                    .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)); })
                    .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
            case U::Ratio:
                return a.withLabel (":1")
                    .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + ":1"; })
                    .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); });
            case U::Percent:
                break;
        }
        return a.withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; })
            .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue() / 100.0f; });
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout Decu6000AudioProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& s : Params::specs)
    {
        juce::NormalisableRange<float> range (s.min, s.max);
        if (s.centre > 0.0f)
            range.setSkewForCentre (s.centre);
        if (s.unit == Params::Unit::Integer || s.unit == Params::Unit::Toggle)
            range.interval = 1.0f;
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { s.id, 1 }, s.name,
                                                                 range, s.def, attributesFor (s.unit)));
    }

    // Sequencer (not in Params::specs, so patches and knob CC learn leave them alone)
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { seqSourceId, 1 }, "Seq Source",
                                                              juce::StringArray { "Internal", "MIDI", "Both" }, 2));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { seqTempoId, 1 }, "Seq Tempo",
                                                             juce::NormalisableRange<float> (40.0f, 300.0f, 1.0f), 120.0f,
                                                             juce::AudioParameterFloatAttributes().withLabel ("BPM")));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { seqSyncId, 1 }, "Seq Sync Tempo", true));
    for (int t = 0; t < decu::kSeqTracks; ++t)
    {
        const juce::String name (PadMap::names[static_cast<size_t> (t)]);
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { seqMuteId (t), 1 }, "Seq Mute " + name, false));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { seqSoloId (t), 1 }, "Seq Solo " + name, false));
    }
    return layout;
}

const char* Decu6000AudioProcessor::trackKey (int track)
{
    static constexpr const char* keys[decu::kSeqTracks] = {
        "kick", "snare", "hhc", "hho", "lotom", "midtom", "hitom", "crash",
        "ride", "perc1", "perc2", "burst", "crystal", "liquid", "breath", "digital" };
    return keys[juce::jlimit (0, decu::kSeqTracks - 1, track)];
}

juce::String Decu6000AudioProcessor::seqMuteId (int track) { return juce::String ("seq_mute_") + trackKey (track); }
juce::String Decu6000AudioProcessor::seqSoloId (int track) { return juce::String ("seq_solo_") + trackKey (track); }

int Decu6000AudioProcessor::paramIndexForId (const juce::String& id)
{
    for (int i = 0; i < Params::numParams; ++i)
        if (id == Params::specs[i].id)
            return i;
    return -1;
}

Decu6000AudioProcessor::Decu6000AudioProcessor()
    : AudioProcessor (makeBuses()),
      apvts (*this, nullptr, "DECU6000", createLayout())
{
    for (int i = 0; i < Params::numParams; ++i)
    {
        paramList[static_cast<size_t> (i)] = apvts.getParameter (Params::specs[i].id);
        raw[static_cast<size_t> (i)] = apvts.getRawParameterValue (Params::specs[i].id);
    }
    buildIndexTable();
    for (auto& c : ccToParam)
        c.store (-1);

    seqSource = apvts.getRawParameterValue (seqSourceId);
    seqTempo  = apvts.getRawParameterValue (seqTempoId);
    seqSync   = apvts.getRawParameterValue (seqSyncId);
    for (int t = 0; t < decu::kSeqTracks; ++t)
    {
        seqMutes[static_cast<size_t> (t)] = apvts.getRawParameterValue (seqMuteId (t));
        seqSolos[static_cast<size_t> (t)] = apvts.getRawParameterValue (seqSoloId (t));
    }
    for (int s = 0; s < decu::kPatternSlots; ++s)
        slotKeys[static_cast<size_t> (s)].store (firstSlotKey + s);
    noteHolds.fill (-1);
    markPatternsSaved();   // empty patterns count as "not modified"
}

void Decu6000AudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    sendBuffer.assign (static_cast<size_t> (juce::jmax (1, samplesPerBlock)), 0.0f);
    reverb.prepare (sampleRate, samplesPerBlock);
    crystal.prepare (sampleRate);
    liquid.prepare (sampleRate);
    breath.prepare (sampleRate);
    digital.prepare (sampleRate);
    burst.prepare (sampleRate);
    engine.prepare (sampleRate, samplesPerBlock);
    numPending = 0;
    kick.prepare (sampleRate);
    snare.prepare (sampleRate);
    closedHat.prepare (sampleRate);
    openHat.prepare (sampleRate);
    crash.prepare (sampleRate);
    ride.prepare (sampleRate);
    loTom.prepare (sampleRate);
    midTom.prepare (sampleRate);
    hiTom.prepare (sampleRate);
    perc1.prepare (sampleRate);
    perc2.prepare (sampleRate);
}

// Multi-out (as in Dzira): the main stereo output, then one stereo output per pad, off until switched on in
// the DAW. A pad whose output is on plays only there: dry (no reverb send, no Bio-Neural Engine), through MASTER.
juce::AudioProcessor::BusesProperties Decu6000AudioProcessor::makeBuses()
{
    auto buses = BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    for (const char* name : PadMap::names)
        buses = buses.withOutput (name, juce::AudioChannelSet::stereo(), false);
    return buses;
}

bool Decu6000AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()
        || ! layouts.getMainInputChannelSet().isDisabled())
        return false;
    for (int b = 1; b < layouts.outputBuses.size(); ++b)   // each pad's own output: off, stereo or mono
    {
        const auto& set = layouts.outputBuses.getReference (b);
        if (! set.isDisabled() && set != juce::AudioChannelSet::stereo() && set != juce::AudioChannelSet::mono())
            return false;
    }
    return true;
}

void Decu6000AudioProcessor::updateVoiceParams()
{
    // raw[] holds each parameter's atomic value, looked up once in the constructor,
    // so nothing here allocates or searches on the audio thread.
    KickVoice::Params k;
    k.pitchHz  = pv (ix.kickPitch);
    k.decaySec = pv (ix.kickDecay);
    k.level    = pv (ix.kickLevel);
    k.drive    = pv (ix.kickDrive);
    k.drone    = pv (ix.kickDrone);
    kick.setParams (k);

    SnareVoice::Params s;
    s.tuneHz   = pv (ix.snareTune);
    s.decaySec = pv (ix.snareDecay);
    s.snappy   = pv (ix.snareSnappy);
    s.tone     = pv (ix.snareTone);
    s.drive    = pv (ix.snareDrive);
    s.crush    = pv (ix.snareCrush);
    s.level    = pv (ix.snareLevel);
    snare.setParams (s);

    for (size_t i = 0; i < 2; ++i)
    {
        const auto& h = ix.hats[i];
        HatVoice::Params p;
        p.tune = pv (h.tune); p.decaySec = pv (h.decay); p.level = pv (h.level);
        p.tone = pv (h.tone); p.metal = pv (h.metal);    p.crush = pv (h.crush);
        (i == 0 ? closedHat : openHat).setParams (p);
    }

    for (size_t i = 0; i < 2; ++i)
    {
        const auto& c = ix.cymbals[i];
        CymbalVoice::Params p;
        p.tune = pv (c.tune); p.decaySec = pv (c.decay); p.level = pv (c.level);
        p.tone = pv (c.tone); p.ring = pv (c.ring);      p.crush = pv (c.crush);
        (i == 0 ? crash : ride).setParams (p);
    }

    TomVoice* toms[] = { &loTom, &midTom, &hiTom };
    for (size_t i = 0; i < 3; ++i)
    {
        const auto& t = ix.toms[i];
        TomVoice::Params p;
        p.tuneHz = pv (t.tune); p.decaySec = pv (t.decay); p.level = pv (t.level);
        p.bend = pv (t.bend);   p.noise = pv (t.noise);    p.drive = pv (t.drive); p.crush = pv (t.crush);
        toms[i]->setParams (p);
    }

    PercVoice* percs[] = { &perc1, &perc2 };
    for (size_t i = 0; i < 2; ++i)
    {
        const auto& c = ix.percs[i];
        PercVoice::Params p;
        p.pitchHz = pv (c.pitch); p.decaySec = pv (c.decay); p.level = pv (c.level);
        p.ratio = pv (c.ratio);   p.index = pv (c.index);    p.crush = pv (c.crush);
        percs[i]->setParams (p);
    }

    CrystalVoice::Params c;
    c.pitchHz = pv (ix.crystal.pitch); c.decaySec = pv (ix.crystal.decay); c.level = pv (ix.crystal.level);
    c.inharm  = pv (ix.crystal.a);     c.shimmer  = pv (ix.crystal.b);
    crystal.setParams (c);

    LiquidVoice::Params l;
    l.pitchHz = pv (ix.liquid.pitch); l.decaySec = pv (ix.liquid.decay); l.level = pv (ix.liquid.level);
    l.drip    = pv (ix.liquid.a);     l.modRateHz = pv (ix.liquid.b);
    liquid.setParams (l);

    BreathVoice::Params b;
    b.pitchHz = pv (ix.breath.pitch); b.decaySec = pv (ix.breath.decay); b.level = pv (ix.breath.level);
    b.vowel   = pv (ix.breath.a);     b.breath   = pv (ix.breath.b);
    breath.setParams (b);

    DigitalVoice::Params d;
    d.pitchHz = pv (ix.digital.pitch); d.decaySec = pv (ix.digital.decay); d.level = pv (ix.digital.level);
    d.chaos   = pv (ix.digital.a);     d.fold     = pv (ix.digital.b);
    digital.setParams (d);

    BurstVoice::Params u;
    u.pitchHz = pv (ix.burst.pitch); u.decaySec = pv (ix.burst.decay); u.level = pv (ix.burst.level);
    u.swarm   = pv (ix.burst.a);     u.grain    = pv (ix.burst.b);
    burst.setParams (u);

    BioEngine::Params e;
    e.lucid  = pv (ix.engine.lucid);  e.blend = pv (ix.engine.blend);  e.grain = pv (ix.engine.grain); e.crush  = pv (ix.engine.crush);
    e.bits   = pv (ix.engine.bits);   e.rateHz = pv (ix.engine.rate); e.microT = pv (ix.engine.microT);
    e.prob   = pv (ix.engine.prob);   e.seed  = juce::roundToInt (pv (ix.engine.seed));
    engine.setParams (e);
}

int Decu6000AudioProcessor::indexFor (const char* prefix, const char* suffix)
{
    const int i = paramIndexForId (juce::String (prefix) + "_" + suffix);
    jassert (i >= 0);   // every voice parameter must exist in Params::specs
    return juce::jmax (0, i);
}

void Decu6000AudioProcessor::buildIndexTable()
{
    ix.kickPitch = indexFor ("kick", "pitch");   ix.kickDecay = indexFor ("kick", "decay");
    ix.kickLevel = indexFor ("kick", "level");   ix.kickDrive = indexFor ("kick", "drive");
    ix.kickDrone = indexFor ("kick", "drone");
    ix.snareTune = indexFor ("snare", "tune");   ix.snareDecay = indexFor ("snare", "decay");
    ix.snareLevel = indexFor ("snare", "level"); ix.snareSnappy = indexFor ("snare", "snappy");
    ix.snareTone = indexFor ("snare", "tone");   ix.snareDrive = indexFor ("snare", "drive");
    ix.snareCrush = indexFor ("snare", "crush");
    ix.masterLevel = indexFor ("master", "level");

    const char* hatPre[] = { "hhc", "hho" };
    for (size_t i = 0; i < 2; ++i)
        ix.hats[i] = { indexFor (hatPre[i], "tune"), indexFor (hatPre[i], "decay"), indexFor (hatPre[i], "level"),
                       indexFor (hatPre[i], "tone"), indexFor (hatPre[i], "metal"), indexFor (hatPre[i], "crush") };

    const char* cymPre[] = { "crash", "ride" };
    for (size_t i = 0; i < 2; ++i)
        ix.cymbals[i] = { indexFor (cymPre[i], "tune"), indexFor (cymPre[i], "decay"), indexFor (cymPre[i], "level"),
                          indexFor (cymPre[i], "tone"), indexFor (cymPre[i], "ring"), indexFor (cymPre[i], "crush") };

    const char* tomPre[] = { "lotom", "midtom", "hitom" };
    for (size_t i = 0; i < 3; ++i)
        ix.toms[i] = { indexFor (tomPre[i], "tune"), indexFor (tomPre[i], "decay"), indexFor (tomPre[i], "level"),
                       indexFor (tomPre[i], "bend"), indexFor (tomPre[i], "noise"), indexFor (tomPre[i], "drive"),
                       indexFor (tomPre[i], "crush") };

    const char* percPre[] = { "perc1", "perc2" };
    for (size_t i = 0; i < 2; ++i)
        ix.percs[i] = { indexFor (percPre[i], "pitch"), indexFor (percPre[i], "decay"), indexFor (percPre[i], "level"),
                        indexFor (percPre[i], "ratio"), indexFor (percPre[i], "index"), indexFor (percPre[i], "crush") };

    ix.crystal = { indexFor ("crystal", "pitch"), indexFor ("crystal", "decay"), indexFor ("crystal", "level"),
                   indexFor ("crystal", "inharm"), indexFor ("crystal", "shimmer"), indexFor ("crystal", "send") };
    ix.liquid  = { indexFor ("liquid", "pitch"), indexFor ("liquid", "decay"), indexFor ("liquid", "level"),
                   indexFor ("liquid", "drip"), indexFor ("liquid", "modrate"), indexFor ("liquid", "send") };
    ix.breath  = { indexFor ("breath", "pitch"), indexFor ("breath", "decay"), indexFor ("breath", "level"),
                   indexFor ("breath", "vowel"), indexFor ("breath", "breath"), indexFor ("breath", "send") };
    ix.digital = { indexFor ("digital", "pitch"), indexFor ("digital", "decay"), indexFor ("digital", "level"),
                   indexFor ("digital", "chaos"), indexFor ("digital", "fold"), indexFor ("digital", "send") };
    ix.burst   = { indexFor ("burst", "pitch"), indexFor ("burst", "decay"), indexFor ("burst", "level"),
                   indexFor ("burst", "swarm"), indexFor ("burst", "grain"), indexFor ("burst", "send") };
    ix.engine = { indexFor ("engine", "blend"), indexFor ("engine", "lucid"), indexFor ("engine", "grain"), indexFor ("engine", "crush"),
                  indexFor ("engine", "bits"), indexFor ("engine", "rate"), indexFor ("engine", "microt"),
                  indexFor ("engine", "prob"), indexFor ("engine", "seed") };
    ix.reverbReturn = indexFor ("master", "reverb");
    ix.reverbGate   = indexFor ("master", "gate");
    ix.reverbPredelay = indexFor ("master", "predelay");
}

//==============================================================================
void Decu6000AudioProcessor::resetAllVoices()
{
    for (DrumVoice* v : std::initializer_list<DrumVoice*> { &kick, &snare, &closedHat, &openHat, &crash,
                                                            &ride, &loTom, &midTom, &hiTom, &perc1, &perc2,
                                                            &crystal, &liquid, &breath, &digital, &burst })
        v->reset();
    reverb.reset();
    engine.reset();
    numPending = 0;
}

// Handles one MIDI message at sample `pos` of the current block. Note-ons on a pattern trigger key hold
// that slot in the sequencer; other note-ons become trigger events (possibly dropped or delayed by the
// Bio-Neural Engine). `fire` is the sequencer's hit callback (a late trigger key can catch a step).
template <typename Fire>
void Decu6000AudioProcessor::handleMidi (const juce::MidiMessage& m, int pos, int numSamples,
                                         decu::Sequencer::Source source, Fire& fire)
{
    if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        resetAllVoices();
        numEvents = 0;
        sequencer.allKeysUp();
        noteHolds.fill (-1);
        return;
    }

    if (m.isController())
    {
        handleController (m.getControllerNumber(), m.getControllerValue());
        return;
    }

    if (m.isNoteOff())
    {
        // undo exactly what this note's note-on did, even if the keys changed in between
        auto& hold = noteHolds[static_cast<size_t> (m.getNoteNumber())];
        if (hold >= 0)
            sequencer.keyUp (hold);
        hold = -1;
        return;
    }

    if (! m.isNoteOn())
        return;

    const int note = m.getNoteNumber();

    // Trigger key learn: the next note becomes the slot's key (and doesn't start it playing).
    if (const int slot = learnSlot.exchange (-1); slot >= 0)
    {
        assignSlotKey (slot, note);
        lastLearnedNote.store (note);
        learnCount.fetch_add (1);
        return;
    }

    // Pad learn: the first note after a pad is armed gets assigned to it.
    const int armed = learnPad.exchange (-1);
    if (armed >= 0)
    {
        for (auto& k : slotKeys)                 // a pad takes the note from a trigger key
            if (k.load() == note) k.store (-1);
        noteMap.learn (note, armed);
        lastLearnedNote.store (note);
        learnCount.fetch_add (1);
    }

    if (const int slot = slotForNote (note); slot >= 0)
    {
        noteHolds[static_cast<size_t> (note)] = static_cast<int8_t> (slot);
        sequencer.keyDown (slot, pos, currentRate, fire);
        playRequested = false;   // the key takes over from PLAY: its note-off stops the pattern
        return;
    }

    const int pad = noteMap.padForNote (note);
    if (pad < 0 || (source == decu::Sequencer::SourceInternal && armed < 0))
        return;   // SOURCE = Internal: pads play from the sequencer only

    queueHit (pos, pad, m.getFloatVelocity(), numSamples);
    if (recEnabled.load (std::memory_order_relaxed) && sequencer.recordHit (pad, pos, static_cast<uint8_t> (m.getVelocity())))
        recordedHits.fetch_add (1, std::memory_order_relaxed);
}

void Decu6000AudioProcessor::queueHit (int pos, int pad, float velocity, int numSamples)
{
    int delay = 0;
    if (! engine.onHit (delay))      // PROB dropped this hit
        return;

    const int t = pos + delay;
    if (t < numSamples || numPending >= static_cast<int> (pending.size()))
        addEvent (juce::jlimit (0, juce::jmax (0, numSamples - 1), t), pad, velocity);
    else
        pending[static_cast<size_t> (numPending++)] = { sampleClock + t, pad, velocity };
}

void Decu6000AudioProcessor::addEvent (int pos, int pad, float vel)
{
    if (numEvents < static_cast<int> (events.size()))
        events[static_cast<size_t> (numEvents++)] = { pos, pad, vel };
}

void Decu6000AudioProcessor::handleController (int cc, int value)
{
    if (cc < 0 || cc >= numCcs)
        return;

    // Knob learn: the first CC after a knob is armed gets assigned to it.
    const int armed = learnCcParam.exchange (-1);
    if (armed >= 0 && armed < Params::numParams)
    {
        for (auto& c : ccToParam)                  // a knob listens to one CC
            if (c.load() == armed) c.store (-1);
        ccToParam[static_cast<size_t> (cc)].store (armed);
        lastLearnedCc.store (cc);
        ccLearnCount.fetch_add (1);
    }

    const int idx = ccToParam[static_cast<size_t> (cc)].load();
    if (idx >= 0 && idx < Params::numParams)
        paramList[static_cast<size_t> (idx)]->setValueNotifyingHost (static_cast<float> (value) / 127.0f);
}

int Decu6000AudioProcessor::ccForParam (int paramIndex) const
{
    for (int cc = 0; cc < numCcs; ++cc)
        if (ccToParam[static_cast<size_t> (cc)].load() == paramIndex)
            return cc;
    return -1;
}

void Decu6000AudioProcessor::clearCcForParam (int paramIndex)
{
    for (auto& c : ccToParam)
        if (c.load() == paramIndex) c.store (-1);
}

void Decu6000AudioProcessor::clearAllCcs()
{
    for (auto& c : ccToParam) c.store (-1);
}

void Decu6000AudioProcessor::triggerPad (int pad, float vel)
{
    if (pad < 0 || pad >= PadMap::numPads)
        return;

    hitCount[static_cast<size_t> (pad)].fetch_add (1, std::memory_order_relaxed);

    switch (pad)
    {
        case PadMap::Kick:      kick.trigger (vel);  break;
        case PadMap::Snare:     snare.trigger (vel); break;
        case PadMap::ClosedHat: openHat.choke(); closedHat.trigger (vel); break;   // closed chokes open
        case PadMap::OpenHat:   openHat.trigger (vel); break;
        case PadMap::LoTom:     loTom.trigger (vel);  break;
        case PadMap::MidTom:    midTom.trigger (vel); break;
        case PadMap::HiTom:     hiTom.trigger (vel);  break;
        case PadMap::Crash:     crash.trigger (vel);  break;
        case PadMap::Ride:      ride.trigger (vel);   break;
        case PadMap::Perc1:     perc1.trigger (vel);  break;
        case PadMap::Perc2:     perc2.trigger (vel);  break;
        case PadMap::Crystal:   crystal.trigger (vel); break;
        case PadMap::Liquid:    liquid.trigger (vel);  break;
        case PadMap::Breath:    breath.trigger (vel);  break;
        case PadMap::DigitalPerc: digital.trigger (vel); break;
        case PadMap::BioBurst:  burst.trigger (vel);   break;
        default: break;
    }
}

int Decu6000AudioProcessor::slotForNote (int note) const noexcept
{
    if (note < 0)
        return -1;
    for (int s = 0; s < decu::kPatternSlots; ++s)
        if (slotKeys[static_cast<size_t> (s)].load (std::memory_order_relaxed) == note)
            return s;
    return -1;
}

void Decu6000AudioProcessor::assignSlotKey (int slot, int note)
{
    if (slot < 0 || slot >= decu::kPatternSlots)
        return;
    note = juce::jlimit (-1, 127, note);
    const int old = slotKeys[static_cast<size_t> (slot)].load();
    for (int s = 0; s < decu::kPatternSlots; ++s)
        if (s != slot && note >= 0 && slotKeys[static_cast<size_t> (s)].load() == note)
            slotKeys[static_cast<size_t> (s)].store (old);   // swap with the slot that had this key
    slotKeys[static_cast<size_t> (slot)].store (note);
    noteMap.clearNote (note);   // keys stay unique: the note no longer plays a pad
}

void Decu6000AudioProcessor::resetSlotKeys()
{
    for (int s = 0; s < decu::kPatternSlots; ++s)
        slotKeys[static_cast<size_t> (s)].store (-1);
    for (int s = 0; s < decu::kPatternSlots; ++s)
        assignSlotKey (s, firstSlotKey + s);
}

void Decu6000AudioProcessor::markStateChanged()
{
    updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
}

void Decu6000AudioProcessor::auditionPad (int pad)
{
    if (pad >= 0 && pad < PadMap::numPads)
        pendingAudition[static_cast<size_t> (pad)].store (true);
}

//==============================================================================
// render() with some pads on their own outputs: those pads go there (dry), the rest into the mix as usual.
void Decu6000AudioProcessor::renderSplit (const std::array<float*, PadMap::numPads>& own, float* left, int start, int end,
                                          float crystalSend, float liquidSend, float breathSend,
                                          float digitalSend, float burstSend) noexcept
{
    using namespace PadMap;
    auto out = [&own] (int pad, int i, float v) -> float   // the voice's share of the main mix
    {
        if (float* d = own[static_cast<size_t> (pad)]) { d[i] = v; return 0.0f; }
        return v;
    };
    for (int i = start; i < end; ++i)
    {
        const float c = out (Crystal, i, crystal.process()), l = out (Liquid, i, liquid.process()),
                    br = out (Breath, i, breath.process()), dg = out (DigitalPerc, i, digital.process()),
                    bu = out (BioBurst, i, burst.process());
        left[i] = out (Kick, i, kick.process()) + out (Snare, i, snare.process())
                + out (ClosedHat, i, closedHat.process()) + out (OpenHat, i, openHat.process())
                + out (Crash, i, crash.process()) + out (Ride, i, ride.process())
                + out (LoTom, i, loTom.process()) + out (MidTom, i, midTom.process()) + out (HiTom, i, hiTom.process())
                + out (Perc1, i, perc1.process()) + out (Perc2, i, perc2.process()) + c + l + br + dg + bu;
        sendBuffer[static_cast<size_t> (i)] = c * crystalSend + l * liquidSend + br * breathSend
                                            + dg * digitalSend + bu * burstSend;
    }
}

void Decu6000AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    updateVoiceParams();

    // pads clicked in the editor play at the start of the block
    for (size_t p = 0; p < pendingAudition.size(); ++p)
        if (pendingAudition[p].exchange (false))
            triggerPad (static_cast<int> (p), 0.85f);

    const int numSamples = buffer.getNumSamples();
    float* left  = buffer.getWritePointer (0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    if (static_cast<int> (sendBuffer.size()) < numSamples)        // host sent more than it promised
        sendBuffer.resize (static_cast<size_t> (numSamples), 0.0f);
    const float crystalSend = pv (ix.crystal.send), liquidSend = pv (ix.liquid.send), breathSend = pv (ix.breath.send),
                digitalSend = pv (ix.digital.send), burstSend = pv (ix.burst.send);

    // the pads' own outputs that the DAW has switched on (multi-out): channel 0 of each, or null
    std::array<float*, PadMap::numPads> own {};
    bool anyOwn = false;
    for (int pad = 0; pad < PadMap::numPads; ++pad)
        if (auto* bus = getBus (false, pad + 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
        {
            const int ch = getChannelIndexInProcessBlockBuffer (false, pad + 1, 0);
            if (ch >= 2 && ch < buffer.getNumChannels())
            {
                own[static_cast<size_t> (pad)] = buffer.getWritePointer (ch);
                anyOwn = true;
            }
        }

    auto render = [&] (int start, int end)
    {
        if (anyOwn)
        {
            renderSplit (own, left, start, end, crystalSend, liquidSend, breathSend, digitalSend, burstSend);
            return;
        }
        for (int i = start; i < end; ++i)
        {
            const float c = crystal.process(), l = liquid.process(), br = breath.process(),
                        dg = digital.process(), bu = burst.process();
            left[i] = kick.process() + snare.process()
                    + closedHat.process() + openHat.process()
                    + crash.process() + ride.process()
                    + loTom.process() + midTom.process() + hiTom.process()
                    + perc1.process() + perc2.process() + c + l + br + dg + bu;
            sendBuffer[static_cast<size_t> (i)] = c * crystalSend + l * liquidSend + br * breathSend
                                                + dg * digitalSend + bu * burstSend;
        }
    };

    // 1) gather this block's hits: sequencer steps and MIDI note-ons (both via the engine) + delayed hits now due
    numEvents = 0;
    decu::Sequencer::Transport transport;
    if (auto* host = getPlayHead())
    {
        if (auto position = host->getPosition())
        {
            if (auto bpm = position->getBpm(); bpm && *bpm > 0.0)
            {
                hostBpm = *bpm;
                hostTempoKnown = true;
            }
            transport.playing = position->getIsPlaying();
            if (auto ppq = position->getPpqPosition())
                transport.ppq = *ppq;
            else
                transport.playing = false;
            transport.looping = position->getIsLooping();
            if (auto loop = position->getLoopPoints())
            {
                transport.loopStart = loop->ppqStart;
                transport.loopEnd = loop->ppqEnd;
            }
        }
    }

    // tempo: the DAW's while it plays (to stay on its bars); otherwise the DAW's if SYNC is on and it
    // reports one, else the own TEMPO
    const bool syncTempo = seqSync->load() > 0.5f;
    const double tempo = (transport.playing || (syncTempo && hostTempoKnown)) ? hostBpm : static_cast<double> (seqTempo->load());
    transport.ppqPerSample = tempo / 60.0 / currentRate;
    uiTempo = tempo;
    uiHostTempoKnown = hostTempoKnown;

    // DAW start or stop takes over from the PLAY button; stopping also ends pattern play
    const bool hostPlaying = transport.playing;
    if (hostPlaying != wasTransportPlaying)
    {
        if (! hostPlaying)
        {
            sequencer.allKeysUp();
            noteHolds.fill (-1);
        }
        playRequested = false;
    }
    wasTransportPlaying = hostPlaying;

    // DAW stopped: run on the own clock while PLAY is on or a trigger key is held, from step 1 each time
    bool freeRun = false;
    if (! hostPlaying)
    {
        const bool play = playRequested.load();
        if (play || sequencer.hasHeldKeys())
        {
            if (! freeRunning)
                freePpq = 0.0;
            freeRun = true;
            transport.playing = true;
            transport.ppq = freePpq;
            transport.looping = false;
            transport.freeRunning = true;
            transport.playSelected = play;
            freePpq += numSamples * transport.ppqPerSample;
        }
    }
    freeRunning = freeRun;
    uiFreeRunning = freeRun;

    const auto source = static_cast<decu::Sequencer::Source> (juce::jlimit (0, 2, juce::roundToInt (seqSource->load())));
    uint32_t muteMask = 0, soloMask = 0;
    for (int t = 0; t < decu::kSeqTracks; ++t)
    {
        if (seqMutes[static_cast<size_t> (t)]->load (std::memory_order_relaxed) > 0.5f) muteMask |= 1u << t;
        if (seqSolos[static_cast<size_t> (t)]->load (std::memory_order_relaxed) > 0.5f) soloMask |= 1u << t;
    }
    if (soloMask != 0)
        muteMask |= ~soloMask;   // any track soloed: only soloed tracks play (sequencer only, like mute)
    sequencer.beginBlock (transport, numSamples, source, muteMask);

    // live roll pressed while nothing plays: one hit each
    if (const auto shots = rollShots.exchange (0); shots != 0 && ! transport.playing)
        for (int t = 0; t < decu::kSeqTracks; ++t)
            if ((shots >> t) & 1u)
                queueHit (0, t, 100.0f / 127.0f, numSamples);

    auto fire = [this, numSamples] (int sample, int track, uint8_t velocity)
    {
        queueHit (sample, track, static_cast<float> (velocity) / 127.0f, numSamples);
    };

    int seqPos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, juce::jmax (0, numSamples - 1), meta.samplePosition);
        if (at > seqPos)   // steps strictly before this event, then the event (so a key at a step's sample catches it)
        {
            sequencer.run (seqPos, at, fire);
            seqPos = at;
        }
        handleMidi (meta.getMessage(), at, numSamples, source, fire);
    }
    sequencer.run (seqPos, numSamples, fire);
    if (sequencer.songFinished.exchange (false) && freeRun)
        playRequested = false;   // a song's END stops the own clock

    for (int i = 0; i < numPending;)
    {
        auto& p = pending[static_cast<size_t> (i)];
        if (p.time < sampleClock + numSamples)
        {
            addEvent (static_cast<int> (juce::jmax<juce::int64> (0, p.time - sampleClock)), p.pad, p.velocity);
            p = pending[static_cast<size_t> (--numPending)];
        }
        else ++i;
    }

    // 2) sort by position (small list - insertion sort)
    for (int i = 1; i < numEvents; ++i)
        for (int j = i; j > 0 && events[static_cast<size_t> (j - 1)].pos > events[static_cast<size_t> (j)].pos; --j)
            std::swap (events[static_cast<size_t> (j - 1)], events[static_cast<size_t> (j)]);

    // 3) render, triggering each hit at its exact sample
    int pos = 0;
    for (int e = 0; e < numEvents; ++e)
    {
        const auto& ev = events[static_cast<size_t> (e)];
        render (pos, ev.pos);
        triggerPad (ev.pad, ev.velocity);
        pos = ev.pos;
    }
    render (pos, numSamples);
    sampleClock += numSamples;

    // dry is mono so far; the gated reverb adds a stereo wet signal
    if (right != nullptr)
        std::copy (left, left + numSamples, right);
    reverb.process (sendBuffer.data(), left, right, numSamples,
                    pv (ix.reverbPredelay), pv (ix.reverbGate), pv (ix.reverbReturn));

    // the Bio-Neural Engine works on the whole mix (bypassed while LUCID is 0)
    engine.process (left, right, numSamples);

    const float master = pv (ix.masterLevel);
    for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
    {
        float* d = buffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            d[i] = Dsp::softLimit (d[i] * master);
    }
    // the pads' own outputs: mono so far, through MASTER and the limiter, then to both channels
    for (int pad = 0; pad < PadMap::numPads; ++pad)
        if (float* d = own[static_cast<size_t> (pad)])
        {
            for (int i = 0; i < numSamples; ++i)
                d[i] = Dsp::softLimit (d[i] * master);
            if (getBus (false, pad + 1)->getNumberOfChannels() > 1)
            {
                const int ch = getChannelIndexInProcessBlockBuffer (false, pad + 1, 1);
                if (ch < buffer.getNumChannels())
                    std::copy (d, d + numSamples, buffer.getWritePointer (ch));
            }
        }

    meters[0].store (buffer.getMagnitude (0, 0, numSamples), std::memory_order_relaxed);
    meters[1].store (buffer.getMagnitude (buffer.getNumChannels() > 1 ? 1 : 0, 0, numSamples), std::memory_order_relaxed);
}

// Patches are NOT exposed to the host as programs. Cubase re-sends program 0 on
// transport stop and loop restart, which reloaded INIT over whatever patch was
// picked in Decu6000's own browser. With a single program JUCE creates no VST3
// program-change parameter, so the host has nothing to send. Patches are chosen
// in the plugin's browser; DAW presets still work because they save the full state.
int Decu6000AudioProcessor::getNumPrograms()                        { return 1; }
int Decu6000AudioProcessor::getCurrentProgram()                     { return 0; }
const juce::String Decu6000AudioProcessor::getProgramName (int)     { return "Decu6000"; }

void Decu6000AudioProcessor::setCurrentProgram (int)
{
    // Ignore host program changes (some hosts still call this with 0, e.g. on load).
}

juce::AudioProcessorEditor* Decu6000AudioProcessor::createEditor()
{
    return new Decu6000AudioProcessorEditor (*this);
}

//==============================================================================
juce::String Decu6000AudioProcessor::ccMapToString() const
{
    juce::StringArray items;
    for (int cc = 0; cc < numCcs; ++cc)
    {
        const int idx = ccToParam[static_cast<size_t> (cc)].load();
        if (idx >= 0 && idx < Params::numParams)
            items.add (juce::String (cc) + "=" + Params::specs[idx].id);
    }
    return items.joinIntoString (",");
}

void Decu6000AudioProcessor::ccMapFromString (const juce::String& text)
{
    clearAllCcs();
    for (const auto& item : juce::StringArray::fromTokens (text, ",", ""))
    {
        const int cc = item.upToFirstOccurrenceOf ("=", false, false).getIntValue();
        const int idx = paramIndexForId (item.fromFirstOccurrenceOf ("=", false, false));
        if (cc >= 0 && cc < numCcs && idx >= 0 && item.containsChar ('='))
            ccToParam[static_cast<size_t> (cc)].store (idx);   // unknown IDs (renamed params) are dropped
    }
}

void Decu6000AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (noteMapProperty, juce::String (noteMap.toString()), nullptr);
    state.setProperty (ccMapProperty, ccMapToString(), nullptr);
    state.setProperty (uiViewProperty, uiView, nullptr);
    state.setProperty (uiScaleProperty, uiScale, nullptr);
    state.setProperty (patchNameProperty, patches.getCurrentName(), nullptr);
    state.setProperty (patchModifiedProperty, patches.isModified(), nullptr);
    state.setProperty (uiBarProperty, uiBar, nullptr);
    state.setProperty (patternSetProperty, patternSetName, nullptr);
    state.setProperty (patternSetModifiedProperty, patternsModified(), nullptr);
    {
        juce::StringArray keys;
        for (int s = 0; s < decu::kPatternSlots; ++s)
            keys.add (juce::String (getSlotKey (s)));
        state.setProperty (slotKeysProperty, keys.joinIntoString (","), nullptr);
    }
    state.appendChild (patternsToTree(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void Decu6000AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);

            const auto mapText = state.getProperty (noteMapProperty).toString();
            if (mapText.isEmpty() || ! noteMap.fromString (mapText.toStdString()))
                noteMap.applyLayout (NoteMap::Layout::PadsFrom36);   // older sessions / bad data
            ccMapFromString (state.getProperty (ccMapProperty).toString());
            uiView  = juce::jlimit (0, 2, static_cast<int> (state.getProperty (uiViewProperty, 0)));
            uiBar   = juce::jlimit (0, 3, static_cast<int> (state.getProperty (uiBarProperty, 0)));

            // sequencer: patterns + song (older sessions have none: empty patterns), trigger keys
            auto seqTree = state.getChildWithName (sequencerTag);
            patternsFromTree (seqTree);
            state.removeChild (seqTree, nullptr);
            patternSetName = state.getProperty (patternSetProperty).toString();
            markPatternsSaved();
            patternsForcedModified = static_cast<bool> (state.getProperty (patternSetModifiedProperty, false));
            for (int s = 0; s < decu::kPatternSlots; ++s)
                slotKeys[static_cast<size_t> (s)].store (firstSlotKey + s);
            if (state.hasProperty (slotKeysProperty))
            {
                const auto keys = juce::StringArray::fromTokens (state.getProperty (slotKeysProperty).toString(), ",", "");
                for (int s = 0; s < decu::kPatternSlots && s < keys.size(); ++s)
                    slotKeys[static_cast<size_t> (s)].store (juce::jlimit (-1, 127, keys[s].getIntValue()));
            }
            uiScale = juce::jlimit (0.5f, 1.25f, static_cast<float> (state.getProperty (uiScaleProperty, 0.8f)));

            const auto patchName = state.getProperty (patchNameProperty).toString();
            const bool patchModified = state.getProperty (patchModifiedProperty, patchName.isEmpty());

            for (auto* p : { noteMapProperty, ccMapProperty, uiViewProperty, uiScaleProperty,
                             patchNameProperty, patchModifiedProperty, uiBarProperty, slotKeysProperty,
                             patternSetProperty, patternSetModifiedProperty })
                state.removeProperty (p, nullptr);
            apvts.replaceState (state);
            patches.restoreSession (patchName, patchModified);   // after replaceState, which marks "modified"
        }
}

//==============================================================================
// Patterns: only slots that differ from empty; steps as hex pairs (velocity, probability), like Dzira.
juce::ValueTree Decu6000AudioProcessor::patternsToTree() const
{
    juce::ValueTree seq (sequencerTag);
    seq.setProperty ("selected", sequencer.selectedSlot.load(), nullptr);
    {
        // song: entries as hex bytes (00-0f = pattern, fe = LOOP, ff = END), trailing ENDs left out
        const int end = sequencer.songEnd();
        juce::String song;
        for (int i = 0; i < juce::jmin (end + 1, decu::kSongLength); ++i)
            song << juce::String::toHexString (static_cast<int> (static_cast<uint8_t> (sequencer.song[static_cast<size_t> (i)].load()))).paddedLeft ('0', 2);
        seq.setProperty ("song", song, nullptr);
        seq.setProperty ("songMode", sequencer.songMode.load(), nullptr);
        seq.setProperty ("rollRate", sequencer.rollRate.load(), nullptr);
    }
    for (int slot = 0; slot < decu::kPatternSlots; ++slot)
    {
        const auto& p = sequencer.patterns[static_cast<size_t> (slot)];
        if (p.isEmpty())
            continue;

        juce::ValueTree pat ("Pattern");
        pat.setProperty ("slot", slot, nullptr);
        pat.setProperty ("swing", static_cast<int> (p.shuffle.load()), nullptr);
        juce::StringArray lengths;
        int swingMask = 0;
        for (int t = 0; t < decu::kSeqTracks; ++t)
        {
            lengths.add (juce::String (static_cast<int> (p.length[t].load())));
            if (p.swing[t].load()) swingMask |= 1 << t;

            juce::String steps;
            bool anyStep = false;
            for (int st = 0; st < decu::kSeqSteps; ++st)
            {
                anyStep = anyStep || p.velocity[t][st].load() != 0 || p.probability[t][st].load() != 100;
                steps << juce::String::toHexString (static_cast<int> (p.velocity[t][st].load())).paddedLeft ('0', 2)
                      << juce::String::toHexString (static_cast<int> (p.probability[t][st].load())).paddedLeft ('0', 2);
            }
            if (anyStep)
                pat.setProperty (trackKey (t), steps, nullptr);

            // roll + shift: one hex pair per step, (roll << 4) | (shift + 7); only if any is set
            juce::String timing;
            bool anyTiming = false;
            for (int st = 0; st < decu::kSeqSteps; ++st)
            {
                const int r = p.roll[t][st].load(), sh = p.shift[t][st].load();
                anyTiming = anyTiming || r != 0 || sh != 0;
                timing << juce::String::toHexString ((r << 4) | (sh + decu::kMaxShift)).paddedLeft ('0', 2);
            }
            if (anyTiming)
                pat.setProperty (juce::String (trackKey (t)) + "_timing", timing, nullptr);
        }
        pat.setProperty ("lengths", lengths.joinIntoString (","), nullptr);
        if (swingMask != (1 << decu::kSeqTracks) - 1)
            pat.setProperty ("swingTracks", swingMask, nullptr);   // only written when a track has swing off
        seq.appendChild (pat, nullptr);
    }
    return seq;
}

void Decu6000AudioProcessor::patternsFromTree (const juce::ValueTree& seq)
{
    for (auto& p : sequencer.patterns)
        p.clear();
    sequencer.clearSong();
    sequencer.songMode = false;
    if (! seq.isValid())
        return;

    sequencer.selectedSlot = juce::jlimit (0, decu::kPatternSlots - 1, static_cast<int> (seq.getProperty ("selected", 0)));
    if (seq.hasProperty ("song"))
    {
        const auto song = seq.getProperty ("song").toString();
        for (int i = 0; i < decu::kSongLength; ++i)
        {
            int8_t e = decu::kSongEnd;
            if ((i + 1) * 2 <= song.length())
            {
                const int b = song.substring (i * 2, i * 2 + 2).getHexValue32();
                e = b < decu::kPatternSlots ? static_cast<int8_t> (b) : (b == 0xfe ? decu::kSongLoop : decu::kSongEnd);
            }
            sequencer.song[static_cast<size_t> (i)] = e;
        }
    }
    sequencer.songMode = static_cast<bool> (seq.getProperty ("songMode", false));
    sequencer.rollRate = juce::jlimit (0, decu::kLiveRollRates - 1, static_cast<int> (seq.getProperty ("rollRate", 5)));

    for (const auto& pat : seq)
    {
        if (! pat.hasType ("Pattern"))
            continue;
        const int slot = static_cast<int> (pat.getProperty ("slot", -1));
        if (slot >= 0 && slot < decu::kPatternSlots)
            patternFromTree (pat, sequencer.patterns[static_cast<size_t> (slot)]);
    }
}

void Decu6000AudioProcessor::patternFromTree (const juce::ValueTree& pat, decu::Pattern& p)
{
    p.clear();
    p.shuffle = static_cast<uint8_t> (juce::jlimit (0, 127, static_cast<int> (pat.getProperty ("swing", 0))));
    const int swingMask = static_cast<int> (pat.getProperty ("swingTracks", (1 << decu::kSeqTracks) - 1));
    const auto lengths = juce::StringArray::fromTokens (pat.getProperty ("lengths").toString(), ",", "");
    for (int t = 0; t < decu::kSeqTracks; ++t)
    {
        p.swing[t] = ((swingMask >> t) & 1) != 0;
        if (t < lengths.size())
            p.length[t] = static_cast<uint8_t> (juce::jlimit (1, decu::kSeqSteps, lengths[t].getIntValue()));
        const auto steps = pat.getProperty (trackKey (t)).toString();
        for (int st = 0; st < decu::kSeqSteps && (st + 1) * 4 <= steps.length(); ++st)
        {
            p.velocity[t][st] = static_cast<uint8_t> (juce::jlimit (0, 127, steps.substring (st * 4, st * 4 + 2).getHexValue32()));
            p.probability[t][st] = static_cast<uint8_t> (juce::jlimit (0, 100, steps.substring (st * 4 + 2, st * 4 + 4).getHexValue32()));
        }
        const auto timing = pat.getProperty (juce::String (trackKey (t)) + "_timing").toString();
        for (int st = 0; st < decu::kSeqSteps && (st + 1) * 2 <= timing.length(); ++st)
        {
            const int b = timing.substring (st * 2, st * 2 + 2).getHexValue32();
            p.roll[t][st] = static_cast<uint8_t> (juce::jlimit (0, decu::kRollOptions - 1, b >> 4));
            p.shift[t][st] = static_cast<int8_t> (juce::jlimit (-decu::kMaxShift, decu::kMaxShift, (b & 15) - decu::kMaxShift));
        }
    }
}

juce::File Decu6000AudioProcessor::getPatternFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Decu6000").getChildFile ("Patterns");
}

std::vector<Decu6000AudioProcessor::PatternFileInfo> Decu6000AudioProcessor::listPatternFiles()
{
    std::vector<PatternFileInfo> out;
    auto files = getPatternFolder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + patternFileExtension);
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; });
    for (const auto& f : files)
    {
        // a single pattern says so in its root tag; read just enough of the file to find out
        const auto head = f.loadFileAsString().substring (0, 300);
        out.push_back ({ f, f.getFileNameWithoutExtension().toUpperCase(), head.contains ("kind=\"pattern\"") });
    }
    return out;
}

juce::String Decu6000AudioProcessor::patternContent() const
{
    auto tree = patternsToTree();
    tree.removeProperty ("selected", nullptr);   // picking a slot isn't a change to the patterns
    return tree.toXmlString();
}

bool Decu6000AudioProcessor::patternsModified() const
{
    return patternsForcedModified || patternContent() != patternSnapshot;
}

void Decu6000AudioProcessor::markPatternsSaved()
{
    patternSnapshot = patternContent();
    patternsForcedModified = false;
}

bool Decu6000AudioProcessor::savePatternSet (const juce::File& file)
{
    file.getParentDirectory().createDirectory();
    auto xml = patternsToTree().createXml();
    if (xml == nullptr || ! xml->writeTo (file))
        return false;
    patternSetName = file.getFileNameWithoutExtension().toUpperCase();
    markPatternsSaved();
    return true;
}

bool Decu6000AudioProcessor::saveSinglePattern (int slot, const juce::File& file)
{
    if (slot < 0 || slot >= decu::kPatternSlots)
        return false;
    // the set format with one pattern in it, marked as a single pattern
    auto full = patternsToTree();
    juce::ValueTree one (sequencerTag);
    one.setProperty ("kind", "pattern", nullptr);
    for (const auto& pat : full)
        if (static_cast<int> (pat.getProperty ("slot", -1)) == slot)
            one.appendChild (pat.createCopy(), nullptr);
    file.getParentDirectory().createDirectory();
    auto xml = one.createXml();
    return xml != nullptr && xml->writeTo (file);
}

Decu6000AudioProcessor::PatternLoad Decu6000AudioProcessor::loadPatternFile (const juce::File& file, int slotForSingle)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (sequencerTag))
        return PatternLoad::Failed;
    const auto tree = juce::ValueTree::fromXml (*xml);

    if (tree.getProperty ("kind").toString() == "pattern")
    {
        // one pattern: into the chosen slot, the rest stays
        if (slotForSingle < 0 || slotForSingle >= decu::kPatternSlots)
            return PatternLoad::Failed;
        static decu::Pattern loaded;   // decoded off to the side (large; message thread only), then copied in
        loaded.clear();
        if (tree.getNumChildren() > 0)
            patternFromTree (tree.getChild (0), loaded);
        sequencer.patterns[static_cast<size_t> (slotForSingle)].copyFrom (loaded);
        return PatternLoad::Single;
    }

    const int keepSelected = sequencer.selectedSlot.load();
    patternsFromTree (tree);
    sequencer.selectedSlot = keepSelected;
    patternSetName = file.getFileNameWithoutExtension().toUpperCase();
    markPatternsSaved();
    return PatternLoad::Set;
}

void Decu6000AudioProcessor::newPatternSet()
{
    const int keepSelected = sequencer.selectedSlot.load();
    patternsFromTree ({});
    sequencer.selectedSlot = keepSelected;
    patternSetName.clear();
    markPatternsSaved();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Decu6000AudioProcessor();
}
