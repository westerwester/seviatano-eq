/*
  ==============================================================================
    SEVIATANO EQ - Panels.cpp
  ==============================================================================
*/
#include "Panels.h"

namespace sevgui
{
using sevp::BP;

static void styleCombo (juce::ComboBox& b, const juce::StringArray& items, const juce::String& tip = {})
{
    b.clear (juce::dontSendNotification);
    for (int i = 0; i < items.size(); ++i)
        b.addItem (items[i], i + 1);
    b.setTooltip (tip);
}

static void setResetFromParam (ValueKnob& k, juce::RangedAudioParameter* p)
{
    if (p != nullptr) k.setResetValue (p->convertFrom0to1 (p->getDefaultValue()));
}

static void setResetFromParam (ValueBar& k, juce::RangedAudioParameter* p)
{
    if (p != nullptr) k.setResetValue (p->convertFrom0to1 (p->getDefaultValue()));
}

static void drawSectionTitle (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t, juce::Colour dot)
{
    g.setColour (dot);
    g.fillEllipse ((float) r.getX(), (float) r.getCentreY() - 4.0f, 8.0f, 8.0f);
    g.setColour (Pal::text);
    g.setFont (Fonts::bold (12.5f));
    g.drawText (t, r.withTrimmedLeft (14), juce::Justification::centredLeft);
}

//==============================================================================
BandPanel::BandPanel (EditorContext& c) : ctx (c)
{
    styleCombo (typeBox,  sevp::filterTypeNames(), "Tipo di filtro");
    styleCombo (slopeBox, sevp::slopeNames(), "Pendenza (filtri Cut / Pass)");
    styleCombo (shapeBox, sevp::shapeNames(), "Forma della campana");
    styleCombo (placeBox, sevp::placementNames(), "Canali su cui agisce la banda");

    for (auto* cb : { &typeBox, &slopeBox, &shapeBox, &placeBox })
        addAndMakeVisible (*cb);
    for (auto* k : { &freqKnob, &gainKnob, &qKnob, &thrKnob, &attKnob, &relKnob, &rangeKnob })
        addAndMakeVisible (*k);
    for (auto* b : { &onButton, &bypassButton, &soloButton, &muteButton, &dynButton, &scButton })
        addAndMakeVisible (*b);

    onButton.setTooltip ("Attiva / disattiva la banda");
    bypassButton.setTooltip ("Bypass della banda (resta sul grafico)");
    soloButton.setTooltip ("Ascolta solo la regione di questa banda");
    muteButton.setTooltip ("Rimuovi la regione di questa banda");
    dynButton.setTooltip ("Rendi dinamica la banda");
    scButton.setTooltip ("Usa il sidechain esterno come detector (instrada un segnale al sidechain nella DAW)");
    soloButton.setAccent (Pal::neon);
    dynButton.setAccent (Pal::violet);
    scButton.setAccent (Pal::violet);

    addAndMakeVisible (copyButton);
    addAndMakeVisible (pasteButton);
    addAndMakeVisible (resetButton);
    addAndMakeVisible (deleteButton);
    copyButton.onClick   = [this] { ctx.copySelected(); };
    pasteButton.onClick  = [this] { ctx.paste(); };
    resetButton.onClick  = [this] { ctx.resetBands (ctx.selection.get()); };
    deleteButton.onClick = [this] { ctx.deleteSelected(); };

    hint.setText ("Seleziona una banda sul grafico, oppure doppio clic per crearne una.", juce::dontSendNotification);
    hint.setFont (Fonts::medium (14.0f));
    hint.setColour (juce::Label::textColourId, Pal::textDim);
    hint.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (hint);

    ctx.selection.listeners.push_back ([safe = juce::Component::SafePointer<BandPanel> (this)]
    {
        if (safe != nullptr && safe->ctx.selection.primary() != safe->band)
            safe->attachToBand (safe->ctx.selection.primary());
    });

    attachToBand (ctx.selection.primary());
}

BandPanel::~BandPanel()
{
    sliderAtt.clear();
    comboAtt.clear();
    buttonAtt.clear();
}

void BandPanel::attachToBand (int b)
{
    sliderAtt.clear();
    comboAtt.clear();
    buttonAtt.clear();
    band = b;

    const bool has = b >= 0;
    hint.setVisible (! has);
    for (auto* comp : std::initializer_list<juce::Component*> { &typeBox, &slopeBox, &shapeBox, &placeBox, &freqKnob, &gainKnob, &qKnob,
                                                              &thrKnob, &attKnob, &relKnob, &rangeKnob, &onButton, &bypassButton,
                                                              &soloButton, &muteButton, &dynButton, &scButton, &copyButton,
                                                              &resetButton, &deleteButton })
        comp->setVisible (has);

    if (! has)
    {
        repaint();
        return;
    }

    auto& st = ctx.proc.apvts;
    auto id = [b] (BP w) { return sevp::bandParamID (b, w); };

    comboAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (st, id (BP::Type),  typeBox));
    comboAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (st, id (BP::Slope), slopeBox));
    comboAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (st, id (BP::Shape), shapeBox));
    comboAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (st, id (BP::Place), placeBox));

    struct KA { ValueKnob* k; BP w; };
    for (auto ka : { KA { &freqKnob, BP::Freq }, KA { &gainKnob, BP::Gain }, KA { &qKnob, BP::Q },
                     KA { &thrKnob, BP::Threshold }, KA { &attKnob, BP::Attack }, KA { &relKnob, BP::Release },
                     KA { &rangeKnob, BP::Range } })
    {
        sliderAtt.push_back (std::make_unique<APVTS::SliderAttachment> (st, id (ka.w), ka.k->getSlider()));
        setResetFromParam (*ka.k, ctx.params.bandParam (b, ka.w));
        ka.k->refreshText();
    }

    struct BA { PillButton* btn; BP w; };
    for (auto ba : { BA { &onButton, BP::On }, BA { &bypassButton, BP::Bypass }, BA { &soloButton, BP::Solo },
                     BA { &muteButton, BP::Mute }, BA { &dynButton, BP::Dyn }, BA { &scButton, BP::Sidechain } })
        buttonAtt.push_back (std::make_unique<APVTS::ButtonAttachment> (st, id (ba.w), *ba.btn));

    onButton.setAccent (Pal::band (b));
    refresh();
    repaint();
}

void BandPanel::refresh()
{
    pasteButton.setEnabled (ctx.hasClipboard());
    if (band < 0)
        return;

    const auto s = ctx.band (band);
    const bool dynOk = sev::typeSupportsDynamics (s.p.type);
    gainKnob.setEnabled (sev::typeUsesGain (s.p.type));
    qKnob.setEnabled (sev::typeUsesQ (s.p.type, s.p.slope));
    slopeBox.setEnabled (sev::typeUsesSlope (s.p.type));
    shapeBox.setEnabled (s.p.type == sev::FilterType::Bell);
    dynButton.setEnabled (dynOk);
    scButton.setEnabled (dynOk && s.dynOn);
    for (auto* k : { &thrKnob, &attKnob, &relKnob, &rangeKnob })
        k->setEnabled (dynOk && s.dynOn);
}

void BandPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat().reduced (2.0f), 12.0f);
    if (band < 0)
        return;

    drawSectionTitle (g, mainArea.withHeight (22).translated (0, 2), "BANDA " + juce::String (band + 1), Pal::band (band));
    drawSectionTitle (g, dynArea.withHeight (22).translated (0, 2), "DYNAMIC EQ", Pal::violet);

    g.setColour (Pal::pastel.withAlpha (0.8f));
    g.fillRect (dynArea.getX() - 10, dynArea.getY() + 6, 1, dynArea.getHeight() - 12);
}

void BandPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    hint.setBounds (r);

    const int dynW = juce::jmin (420, r.getWidth() * 38 / 100);
    dynArea = r.removeFromRight (dynW);
    mainArea = r.withTrimmedRight (20);

    auto m = mainArea;
    auto titleRow = m.removeFromTop (26);
    onButton.setBounds (titleRow.removeFromRight (54).reduced (0, 1));
    titleRow.removeFromRight (8);
    for (auto* ib : { &deleteButton, &resetButton, &pasteButton, &copyButton })
    {
        ib->setBounds (titleRow.removeFromRight (28).reduced (1));
        titleRow.removeFromRight (4);
    }

    m.removeFromTop (6);
    auto combos = m.removeFromLeft (juce::jmin (150, m.getWidth() / 4));
    const int ch = juce::jmin (26, combos.getHeight() / 4 - 4);
    for (auto* cb : { &typeBox, &slopeBox, &shapeBox, &placeBox })
    {
        cb->setBounds (combos.removeFromTop (ch));
        combos.removeFromTop (4);
    }

    m.removeFromLeft (10);
    auto pills = m.removeFromRight (78);
    const int ph = juce::jmin (26, pills.getHeight() / 3 - 5);
    for (auto* p : { &bypassButton, &soloButton, &muteButton })
    {
        p->setBounds (pills.removeFromTop (ph));
        pills.removeFromTop (6);
    }

    const int kw = m.getWidth() / 3;
    for (auto* k : { &freqKnob, &gainKnob, &qKnob })
        k->setBounds (m.removeFromLeft (kw).reduced (4, 0));

    auto d = dynArea;
    auto dTitle = d.removeFromTop (26);
    scButton.setBounds (dTitle.removeFromRight (46).reduced (0, 1));
    dTitle.removeFromRight (6);
    dynButton.setBounds (dTitle.removeFromRight (56).reduced (0, 1));
    d.removeFromTop (6);
    const int dw = d.getWidth() / 4;
    for (auto* k : { &thrKnob, &attKnob, &relKnob, &rangeKnob })
        k->setBounds (d.removeFromLeft (dw).reduced (3, 0));
}

//==============================================================================
GlobalPanel::GlobalPanel (EditorContext& c) : ctx (c)
{
    auto& st = ctx.proc.apvts;
    addAndMakeVisible (inKnob);
    addAndMakeVisible (outKnob);
    for (auto* b : { &autoGain, &gainMatch, &bypass })
        addAndMakeVisible (*b);

    styleCombo (phaseBox, sevp::phaseNames(), "Inversione di fase in uscita");
    addAndMakeVisible (phaseBox);

    inAtt     = std::make_unique<APVTS::SliderAttachment> (st, sevp::ID::inGain, inKnob.getSlider());
    outAtt    = std::make_unique<APVTS::SliderAttachment> (st, sevp::ID::outGain, outKnob.getSlider());
    autoAtt   = std::make_unique<APVTS::ButtonAttachment> (st, sevp::ID::autoGain, autoGain);
    matchAtt  = std::make_unique<APVTS::ButtonAttachment> (st, sevp::ID::gainMatch, gainMatch);
    bypassAtt = std::make_unique<APVTS::ButtonAttachment> (st, sevp::ID::bypass, bypass);
    phaseAtt  = std::make_unique<APVTS::ComboBoxAttachment> (st, sevp::ID::phaseInvert, phaseBox);
    inKnob.setResetValue (0.0);
    outKnob.setResetValue (0.0);
    inKnob.refreshText();
    outKnob.refreshText();

    autoGain.setTooltip ("Compensa il volume in base alla curva EQ (stima su rumore rosa)");
    gainMatch.setTooltip ("Allinea in tempo reale il volume d'uscita a quello d'ingresso (ha priorita su Auto Gain)");
    bypass.setTooltip ("Bypass globale (compensato in latenza)");
    bypass.setAccent (Pal::textDim);

    compLabel.setFont (Fonts::medium (12.0f));
    compLabel.setJustificationType (juce::Justification::centred);
    compLabel.setColour (juce::Label::textColourId, Pal::shocking);
    addAndMakeVisible (compLabel);
}

void GlobalPanel::refresh()
{
    juce::String t = "comp: off";
    if (ctx.params.gainMatchOn())     t = "match " + sevp::formatGain (ctx.proc.gainMatchValueDb.load());
    else if (ctx.params.autoGainOn()) t = "auto " + sevp::formatGain (ctx.proc.autoGainValueDb.load());
    compLabel.setText (t, juce::dontSendNotification);
}

void GlobalPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat().reduced (2.0f), 12.0f);
    drawSectionTitle (g, getLocalBounds().reduced (12, 8).withHeight (22).translated (0, 2), "GLOBALE", Pal::shocking);
}

void GlobalPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    r.removeFromTop (28);
    auto right = r.removeFromRight (juce::jmax (110, r.getWidth() / 2));
    const int kh = r.getHeight();
    auto k = r;
    inKnob.setBounds (k.removeFromLeft (k.getWidth() / 2).reduced (2, 0).withHeight (kh));
    outKnob.setBounds (k.reduced (2, 0));

    const int bh = juce::jmin (24, (right.getHeight() - 20) / 5);
    for (auto* b : std::initializer_list<juce::Component*> { &autoGain, &gainMatch })
    {
        b->setBounds (right.removeFromTop (bh).reduced (4, 0));
        right.removeFromTop (4);
    }
    compLabel.setBounds (right.removeFromTop (bh - 4));
    right.removeFromTop (2);
    phaseBox.setBounds (right.removeFromTop (bh).reduced (4, 0));
    right.removeFromTop (4);
    bypass.setBounds (right.removeFromTop (bh).reduced (4, 0));
}

//==============================================================================
AnalyzerPanel::AnalyzerPanel (EditorContext& c) : ctx (c)
{
    styleCombo (fftBox, { "FFT 2048", "FFT 4096", "FFT 8192", "FFT 16384", "FFT 32768" }, "Risoluzione dell'analizzatore");
    styleCombo (tiltBox, { "Tilt 0 dB/oct", "Tilt 3 dB/oct", "Tilt 4.5 dB/oct", "Tilt 6 dB/oct" }, "Inclinazione della visualizzazione (4.5 = rumore rosa piatto)");
    styleCombo (floorBox, { "Range 60 dB", "Range 90 dB", "Range 120 dB" }, "Gamma dinamica dell'analizzatore");
    styleCombo (channelBox, { "Stereo", "Left", "Right", "Mid", "Side" }, "Canale analizzato");
    styleCombo (scaleBox, { "Frequenze log", "Frequenze lineari" }, "Scala delle frequenze del grafico");
    styleCombo (matchBandsBox, { "4 bande", "6 bande", "8 bande", "12 bande" }, "Numero massimo di bande per EQ Match");
    matchBandsBox.setSelectedId (3, juce::dontSendNotification);

    for (auto* cb : { &fftBox, &tiltBox, &floorBox, &channelBox, &scaleBox, &matchBandsBox })
        addAndMakeVisible (*cb);

    auto& sl = smoothKnob.getSlider();
    sl.setRange (0.0, 0.97, 0.01);
    sl.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; };
    sl.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue() / 100.0; };
    smoothKnob.setResetValue (0.78);
    addAndMakeVisible (smoothKnob);

    fftBox.onChange     = [this] { ctx.analyzer.settings.fftOrder = 10 + fftBox.getSelectedId(); ctx.saveUiState(); };
    tiltBox.onChange    = [this] { const float t[] = { 0.0f, 3.0f, 4.5f, 6.0f }; ctx.analyzer.settings.tiltDbPerOct = t[tiltBox.getSelectedId() - 1]; ctx.saveUiState(); };
    floorBox.onChange   = [this] { const float f[] = { -60.0f, -90.0f, -120.0f }; ctx.analyzer.settings.floorDb = f[floorBox.getSelectedId() - 1]; ctx.saveUiState(); };
    channelBox.onChange = [this] { ctx.analyzer.settings.channel = channelBox.getSelectedId() - 1; ctx.saveUiState(); };
    scaleBox.onChange   = [this] { ctx.linearFrequency = scaleBox.getSelectedId() == 2; ctx.saveUiState();
                                   for (auto& l : ctx.modeListeners) if (l) l(); };
    sl.onValueChange    = [this] { ctx.analyzer.settings.smoothing = (float) smoothKnob.getSlider().getValue(); smoothKnob.refreshText(); ctx.saveUiState(); };

    addAndMakeVisible (resetPeaks);
    resetPeaks.onClick = [this] { ctx.analyzer.resetPeakHold(); };

    for (auto* b : { &learnRef, &learnCur, &applyButton, &clearButton })
        addAndMakeVisible (*b);
    learnRef.setAccent (Pal::violet);
    learnCur.setAccent (Pal::violet);
    learnRef.setTooltip ("Riproduci la traccia di riferimento (nel sidechain, oppure attraverso il plugin) per qualche secondo");
    learnCur.setTooltip ("Riproduci la tua traccia attraverso il plugin per qualche secondo");
    applyButton.setTooltip ("Crea bande Bell che avvicinano il timbro al riferimento (annullabile)");

    learnRef.onClick = [this]
    {
        if (learnRef.getToggleState()) { learnCur.setToggleState (false, juce::dontSendNotification); ctx.analyzer.setLearning (AnalyzerModel::Learn::Reference); }
        else ctx.analyzer.setLearning (AnalyzerModel::Learn::None);
    };
    learnCur.onClick = [this]
    {
        if (learnCur.getToggleState()) { learnRef.setToggleState (false, juce::dontSendNotification); ctx.analyzer.setLearning (AnalyzerModel::Learn::Current); }
        else ctx.analyzer.setLearning (AnalyzerModel::Learn::None);
    };
    applyButton.onClick = [this] { applyMatch(); };
    clearButton.onClick = [this]
    {
        ctx.analyzer.clearMatch();
        learnRef.setToggleState (false, juce::dontSendNotification);
        learnCur.setToggleState (false, juce::dontSendNotification);
    };

    matchStatus.setFont (Fonts::medium (12.0f));
    matchStatus.setColour (juce::Label::textColourId, Pal::text);
    matchStatus.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (matchStatus);

    syncFromSettings();
}

void AnalyzerPanel::syncFromSettings()
{
    const auto& s = ctx.analyzer.settings;
    fftBox.setSelectedId (juce::jlimit (1, 5, s.fftOrder - 10), juce::dontSendNotification);
    tiltBox.setSelectedId (s.tiltDbPerOct < 1.0f ? 1 : s.tiltDbPerOct < 4.0f ? 2 : s.tiltDbPerOct < 5.0f ? 3 : 4, juce::dontSendNotification);
    floorBox.setSelectedId (s.floorDb > -70.0f ? 1 : s.floorDb > -100.0f ? 2 : 3, juce::dontSendNotification);
    channelBox.setSelectedId (juce::jlimit (0, 4, s.channel) + 1, juce::dontSendNotification);
    scaleBox.setSelectedId (ctx.linearFrequency ? 2 : 1, juce::dontSendNotification);
    smoothKnob.getSlider().setValue (s.smoothing, juce::dontSendNotification);
    smoothKnob.refreshText();
}

void AnalyzerPanel::applyMatch()
{
    std::vector<float> ref, cur, grid;
    if (! ctx.analyzer.getMatchSpectra (ref, cur, grid))
    {
        ctx.showMessage ("Prima impara riferimento e traccia attuale");
        return;
    }

    const int maxBands[] = { 4, 6, 8, 12 };
    const int want = maxBands[juce::jlimit (0, 3, matchBandsBox.getSelectedId() - 1)];
    std::vector<sev::MatchBand> out ((size_t) want);
    const int n = sev::computeEqMatch (ref.data(), cur.data(), grid.data(), (int) grid.size(), want, 12.0, out.data());

    ctx.analyzer.setLearning (AnalyzerModel::Learn::None);
    learnRef.setToggleState (false, juce::dontSendNotification);
    learnCur.setToggleState (false, juce::dontSendNotification);

    if (n == 0)
    {
        ctx.showMessage (juce::CharPointer_UTF8 ("I due spettri sono gi\xc3\xa0 molto simili"));
        return;
    }

    ctx.beginTransaction ("EQ Match");
    std::set<int> created;
    for (int i = 0; i < n; ++i)
    {
        const int idx = ctx.params.findFreeBand();
        if (idx < 0) break;
        auto s = sevp::defaultBandSettings (idx);
        s.enabled = true;
        s.p.type = sev::FilterType::Bell;
        s.p.freq = out[(size_t) i].freq;
        s.p.gainDb = std::round (out[(size_t) i].gainDb * 10.0) / 10.0;
        s.p.q = out[(size_t) i].q;
        ctx.params.writeBand (idx, s);
        created.insert (idx);
    }
    if (! created.empty())
        ctx.selection.set (created, *created.begin());
    ctx.showMessage ("EQ Match: " + (created.size() == 1 ? juce::String ("1 banda creata") : juce::String ((int) created.size()) + " bande create") + " (Ctrl+Z per annullare)");
}

void AnalyzerPanel::refresh()
{
    const auto& a = ctx.analyzer;
    const double fps = 30.0;
    juce::String t;
    t << "Riferimento: " << juce::String (a.referenceFrames() / fps, 1) << " s"
      << (a.referenceFrames() > 0 ? (a.referenceFromSidechain() ? " (sidechain)" : " (ingresso)") : juce::String())
      << "     Attuale: " << juce::String (a.currentFrames() / fps, 1) << " s";
    matchStatus.setText (t, juce::dontSendNotification);
    applyButton.setEnabled (a.referenceFrames() >= 5 && a.currentFrames() >= 5);

    if (a.getLearning() == AnalyzerModel::Learn::None)
    {
        learnRef.setToggleState (false, juce::dontSendNotification);
        learnCur.setToggleState (false, juce::dontSendNotification);
    }
}

void AnalyzerPanel::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat().reduced (2.0f), 12.0f);
    drawSectionTitle (g, settingsArea.withHeight (22).translated (0, 2), "ANALIZZATORE", Pal::neon);
    drawSectionTitle (g, matchArea.withHeight (22).translated (0, 2), "EQ MATCH", Pal::violet);
    g.setColour (Pal::pastel.withAlpha (0.8f));
    g.fillRect (matchArea.getX() - 10, matchArea.getY() + 6, 1, matchArea.getHeight() - 12);
}

void AnalyzerPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    matchArea = r.removeFromRight (r.getWidth() * 45 / 100);
    settingsArea = r.withTrimmedRight (20);

    auto s = settingsArea;
    s.removeFromTop (30);
    smoothKnob.setBounds (s.removeFromRight (90));
    s.removeFromRight (8);
    const int colW = s.getWidth() / 2 - 4;
    auto c1 = s.removeFromLeft (colW);
    s.removeFromLeft (8);
    auto c2 = s;
    const int rh = juce::jmin (26, c1.getHeight() / 3 - 4);
    for (auto* cb : { &fftBox, &tiltBox, &floorBox }) { cb->setBounds (c1.removeFromTop (rh)); c1.removeFromTop (6); }
    for (auto* cb : std::initializer_list<juce::Component*> { &channelBox, &scaleBox, &resetPeaks }) { cb->setBounds (c2.removeFromTop (rh)); c2.removeFromTop (6); }

    auto m = matchArea;
    m.removeFromTop (30);
    auto row1 = m.removeFromTop (28);
    learnRef.setBounds (row1.removeFromLeft (row1.getWidth() / 2).reduced (2, 1));
    learnCur.setBounds (row1.reduced (2, 1));
    m.removeFromTop (6);
    auto row2 = m.removeFromTop (28);
    matchBandsBox.setBounds (row2.removeFromLeft (100).reduced (2, 1));
    clearButton.setBounds (row2.removeFromRight (80).reduced (2, 1));
    applyButton.setBounds (row2.reduced (4, 1));
    m.removeFromTop (6);
    matchStatus.setBounds (m.removeFromTop (22));
}

//==============================================================================
void DynamicMeters::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat().reduced (2.0f), 12.0f);
    auto r = getLocalBounds().reduced (12, 8);
    drawSectionTitle (g, r.removeFromTop (22), juce::CharPointer_UTF8 ("ATTIVIT\xc3\x80 DINAMICA"), Pal::violet);
    r.removeFromTop (4);
    hitAreas.clear();

    std::vector<int> dynBands;
    for (int b = 0; b < sev::kMaxBands; ++b)
        if (ctx.band (b).isDynamic())
            dynBands.push_back (b);

    if (dynBands.empty())
    {
        g.setColour (Pal::textDim);
        g.setFont (Fonts::medium (13.0f));
        g.drawText ("Nessuna banda dinamica: seleziona una banda Bell/Shelf e attiva DYN.", r, juce::Justification::centred);
        return;
    }

    const float colW = juce::jmin (64.0f, (float) r.getWidth() / (float) dynBands.size());
    float x = (float) r.getX();
    for (int b : dynBands)
    {
        const auto s = ctx.band (b);
        const float off = ctx.proc.dynOffsetDb[(size_t) b].load();
        auto col = juce::Rectangle<float> (x, (float) r.getY(), colW - 8.0f, (float) r.getHeight());
        hitAreas.push_back ({ b, col });
        auto bar = col.withTrimmedBottom (30.0f).withSizeKeepingCentre (14.0f, col.getHeight() - 30.0f);

        g.setColour (Pal::greyLight);
        g.fillRoundedRectangle (bar, 5.0f);
        const float maxDb = 24.0f;
        auto yOf = [&bar, maxDb] (float db) { return bar.getCentreY() - juce::jlimit (-maxDb, maxDb, db) / maxDb * bar.getHeight() * 0.5f; };

        g.setColour (Pal::lilac);
        g.fillRect (bar.getX() - 3.0f, yOf ((float) s.rangeDb) - 1.0f, bar.getWidth() + 6.0f, 2.0f);
        const float y0 = yOf (0.0f), y1 = yOf (off);
        g.setGradientFill (juce::ColourGradient (Pal::neon, 0.0f, y1, Pal::shocking, 0.0f, y0, false));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (bar.getX(), juce::jmin (y0, y1), bar.getRight(), juce::jmax (y0, y1)));
        g.setColour (Pal::text.withAlpha (0.5f));
        g.fillRect (bar.getX() - 2.0f, y0 - 0.5f, bar.getWidth() + 4.0f, 1.0f);

        g.setColour (ctx.selection.contains (b) ? Pal::band (b) : Pal::text);
        g.setFont (Fonts::bold (11.0f));
        g.drawText (juce::String (b + 1), col.withTop (col.getBottom() - 30.0f).withHeight (14.0f), juce::Justification::centred);
        g.setFont (Fonts::regular (10.0f));
        g.setColour (Pal::textDim);
        g.drawText (juce::String (std::abs (off) < 0.05f ? 0.0f : off, 1), col.withTop (col.getBottom() - 16.0f), juce::Justification::centred);
        x += colW;
    }
}

void DynamicMeters::mouseDown (const juce::MouseEvent& e)
{
    for (auto& h : hitAreas)
        if (h.second.contains (e.position))
            ctx.selection.selectOnly (h.first);
}

//==============================================================================
BandRow::BandRow (EditorContext& c, int b) : ctx (c), band (b), onButton (juce::String (b + 1))
{
    auto& st = ctx.proc.apvts;
    auto id = [b] (BP w) { return sevp::bandParamID (b, w); };

    styleCombo (typeBox,  sevp::filterTypeNames());
    styleCombo (slopeBox, sevp::slopeNames());
    styleCombo (placeBox, sevp::placementNames());

    for (auto* comp : std::initializer_list<juce::Component*> { &onButton, &typeBox, &freq, &gain, &q, &slopeBox, &placeBox, &byp, &solo, &mute, &dyn })
        addAndMakeVisible (comp);

    onButton.setAccent (Pal::band (b));
    solo.setAccent (Pal::neon);
    dyn.setAccent (Pal::violet);
    byp.setTooltip ("Bypass");  solo.setTooltip ("Solo");  mute.setTooltip ("Mute");  dyn.setTooltip ("Dynamic EQ");

    cAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (st, id (BP::Type), typeBox));
    cAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (st, id (BP::Slope), slopeBox));
    cAtt.push_back (std::make_unique<APVTS::ComboBoxAttachment> (st, id (BP::Place), placeBox));
    sAtt.push_back (std::make_unique<APVTS::SliderAttachment> (st, id (BP::Freq), freq.getSlider()));
    sAtt.push_back (std::make_unique<APVTS::SliderAttachment> (st, id (BP::Gain), gain.getSlider()));
    sAtt.push_back (std::make_unique<APVTS::SliderAttachment> (st, id (BP::Q), q.getSlider()));
    setResetFromParam (freq, ctx.params.bandParam (b, BP::Freq));
    setResetFromParam (gain, ctx.params.bandParam (b, BP::Gain));
    setResetFromParam (q, ctx.params.bandParam (b, BP::Q));
    freq.refreshText(); gain.refreshText(); q.refreshText();

    bAtt.push_back (std::make_unique<APVTS::ButtonAttachment> (st, id (BP::On), onButton));
    bAtt.push_back (std::make_unique<APVTS::ButtonAttachment> (st, id (BP::Bypass), byp));
    bAtt.push_back (std::make_unique<APVTS::ButtonAttachment> (st, id (BP::Solo), solo));
    bAtt.push_back (std::make_unique<APVTS::ButtonAttachment> (st, id (BP::Mute), mute));
    bAtt.push_back (std::make_unique<APVTS::ButtonAttachment> (st, id (BP::Dyn), dyn));
}

void BandRow::refresh()
{
    const auto s = ctx.band (band);
    const float a = s.enabled ? 1.0f : 0.45f;
    for (auto* comp : std::initializer_list<juce::Component*> { &typeBox, &freq, &gain, &q, &slopeBox, &placeBox, &byp, &solo, &mute, &dyn })
        comp->setAlpha (a);
    gain.setEnabled (sev::typeUsesGain (s.p.type));
    slopeBox.setEnabled (sev::typeUsesSlope (s.p.type));
    dyn.setEnabled (sev::typeSupportsDynamics (s.p.type));
    repaint();
}

void BandRow::paint (juce::Graphics& g)
{
    if (ctx.selection.contains (band))
    {
        g.setColour (Pal::confetto.withAlpha (0.8f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 6.0f);
    }
    g.setColour (Pal::grid);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
}

void BandRow::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isShiftDown()) ctx.selection.toggle (band);
    else                      ctx.selection.selectOnly (band);
}

void BandRow::resized()
{
    auto r = getLocalBounds().reduced (4, 3);
    const int w = r.getWidth();
    auto take = [&r, w] (int pct) { return r.removeFromLeft (w * pct / 100).reduced (2, 0); };
    onButton.setBounds (take (6));
    typeBox.setBounds (take (14));
    freq.setBounds (take (12));
    gain.setBounds (take (11));
    q.setBounds (take (9));
    slopeBox.setBounds (take (13));
    placeBox.setBounds (take (11));
    const int pw = r.getWidth() / 4;
    for (auto* p : { &byp, &solo, &mute, &dyn })
        p->setBounds (r.removeFromLeft (pw).reduced (2, 0));
}

AdvancedTable::AdvancedTable (EditorContext& c) : ctx (c)
{
    for (int b = 0; b < sev::kMaxBands; ++b)
    {
        rows.push_back (std::make_unique<BandRow> (ctx, b));
        content.addAndMakeVisible (*rows.back());
    }
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    addAndMakeVisible (viewport);
}

void AdvancedTable::refresh()
{
    for (auto& r : rows)
        r->refresh();
}

void AdvancedTable::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat().reduced (2.0f), 12.0f);
    auto h = getLocalBounds().reduced (12, 6).removeFromTop (20).withTrimmedRight (viewport.getScrollBarThickness());
    h.removeFromLeft (4);
    const int w = h.getWidth();
    g.setColour (Pal::textDim);
    g.setFont (Fonts::bold (11.0f));
    const struct { int pct; const char* t; } cols[] = { { 6, "#" }, { 14, "TIPO" }, { 12, "FREQ" }, { 11, "GAIN" }, { 9, "Q" }, { 13, "PENDENZA" }, { 11, "CANALI" } };
    for (auto& cdef : cols)
        g.drawText (cdef.t, h.removeFromLeft (w * cdef.pct / 100), juce::Justification::centred);
    const int pw = h.getWidth() / 4;
    for (auto* t : { "BYP", "SOLO", "MUTE", "DYN" })
        g.drawText (t, h.removeFromLeft (pw), juce::Justification::centred);
}

void AdvancedTable::resized()
{
    auto r = getLocalBounds().reduced (12, 6);
    r.removeFromTop (22);
    viewport.setBounds (r);
    content.setSize (r.getWidth() - viewport.getScrollBarThickness(), kRowHeight * sev::kMaxBands);
    for (int b = 0; b < sev::kMaxBands; ++b)
        rows[(size_t) b]->setBounds (0, b * kRowHeight, content.getWidth(), kRowHeight);
}

} // namespace sevgui
