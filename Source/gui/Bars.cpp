/*
  ==============================================================================
    SEVIATANO EQ - Bars.cpp
  ==============================================================================
*/
#include "Bars.h"

namespace sevgui
{
//==============================================================================
TopBar::TopBar (EditorContext& c) : ctx (c)
{
    logo = getFishLogo();

    for (auto* b : { &prevBtn, &nextBtn, &saveBtn, &deleteBtn, &undoBtn, &redoBtn })
        addAndMakeVisible (*b);

    presetButton.setTooltip ("Libreria preset");
    presetButton.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible (presetButton);

    prevBtn.onClick = [this] { ctx.proc.presets.loadPrevious(); refresh(); };
    nextBtn.onClick = [this] { ctx.proc.presets.loadNext(); refresh(); };
    presetButton.onClick = [this] { showPresetMenu(); };
    saveBtn.onClick = [this] { showSaveDialog(); };
    deleteBtn.onClick = [this] { confirmDelete(); };
    undoBtn.onClick = [this] { ctx.proc.undoManager.undo(); };
    redoBtn.onClick = [this] { ctx.proc.undoManager.redo(); };

    for (auto* b : { &aButton, &bButton, &copyAB })
        addAndMakeVisible (*b);
    aButton.setTooltip ("Configurazione A");
    bButton.setTooltip ("Configurazione B");
    copyAB.setTooltip ("Copia la configurazione attiva nell'altra");
    aButton.onClick = [this] { ctx.proc.stateManager.switchTo (0); refresh(); };
    bButton.onClick = [this] { ctx.proc.stateManager.switchTo (1); refresh(); };
    copyAB.onClick  = [this]
    {
        ctx.proc.stateManager.copyActiveToOther();
        ctx.showMessage (ctx.proc.stateManager.getActiveSlot() == 0 ? "A copiata in B" : "B copiata in A");
    };

    osBox.addItem ("OS Off", 1);
    osBox.addItem ("OS 2x", 2);
    osBox.addItem ("OS 4x", 3);
    osBox.addItem ("OS 8x", 4);
    osBox.setTooltip (juce::CharPointer_UTF8 ("Oversampling: filtri fino a 30 kHz anche a 44.1/48 kHz, pi\xc3\xb9 precisione vicino a Nyquist (aggiunge latenza)"));
    addAndMakeVisible (osBox);
    osAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (ctx.proc.apvts, sevp::ID::oversampling, osBox);

    addAndMakeVisible (mascot);
    refresh();
}

void TopBar::refresh()
{
    auto& pm = ctx.proc.presets;
    const auto name = pm.getCurrentPresetName();
    presetButton.setButtonText (name.isEmpty() ? "(nessun preset)" : name);
    deleteBtn.setEnabled (pm.getCurrentIndex() >= pm.getNumFactoryPresets());
    undoBtn.setEnabled (ctx.proc.undoManager.canUndo());
    redoBtn.setEnabled (ctx.proc.undoManager.canRedo());

    const int slot = ctx.proc.stateManager.getActiveSlot();
    aButton.setToggleState (slot == 0, juce::dontSendNotification);
    bButton.setToggleState (slot == 1, juce::dontSendNotification);
    copyAB.setButtonText (slot == 0 ? "A > B" : "B > A");
}

void TopBar::showPresetMenu()
{
    auto& pm = ctx.proc.presets;
    pm.refreshUserPresets();

    juce::PopupMenu m;
    m.setLookAndFeel (ctx.lnf);
    m.addSectionHeader ("Preset di fabbrica");
    for (int i = 0; i < pm.getNumFactoryPresets(); ++i)
        m.addItem (1000 + i, pm.getPresetName (i), true, pm.getCurrentIndex() == i);

    m.addSectionHeader ("Preset utente");
    if (pm.getNumPresets() == pm.getNumFactoryPresets())
        m.addItem (-1, "(nessuno ancora)", false);
    for (int i = pm.getNumFactoryPresets(); i < pm.getNumPresets(); ++i)
        m.addItem (1000 + i, pm.getPresetName (i), true, pm.getCurrentIndex() == i);

    m.addSeparator();
    m.addItem (1, "Salva preset utente...");
    m.addItem (2, "Apri cartella preset");

    juce::Component::SafePointer<TopBar> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->ctx.proc.presets;
        if (r >= 1000)      p.loadPreset (r - 1000);
        else if (r == 1)    safe->showSaveDialog();
        else if (r == 2)
        {
            auto dir = p.getUserPresetFolder();
            dir.createDirectory();
            dir.startAsProcess();
        }
        safe->refresh();
    });
}

void TopBar::showSaveDialog()
{
    auto* w = new juce::AlertWindow ("Salva preset", "Nome del preset utente:", juce::MessageBoxIconType::NoIcon, this);
    if (ctx.lnf != nullptr) w->setLookAndFeel (ctx.lnf);
    auto current = ctx.proc.presets.getCurrentPresetName();
    w->addTextEditor ("name", current.isEmpty() ? juce::String ("Il mio preset") : current + " (mio)");
    w->addButton ("Salva", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TopBar> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (safe == nullptr || result != 1) return;
        const auto name = w->getTextEditorContents ("name");
        if (safe->ctx.proc.presets.saveUserPreset (name))
            safe->ctx.showMessage ("Preset salvato: " + name);
        else
            safe->ctx.showMessage ("Impossibile salvare il preset");
        safe->refresh();
    }), true);
}

void TopBar::confirmDelete()
{
    auto& pm = ctx.proc.presets;
    const int idx = pm.getCurrentIndex();
    if (idx < pm.getNumFactoryPresets())
        return;

    auto* w = new juce::AlertWindow ("Elimina preset", "Eliminare \"" + pm.getPresetName (idx) + "\"?", juce::MessageBoxIconType::NoIcon, this);
    if (ctx.lnf != nullptr) w->setLookAndFeel (ctx.lnf);
    w->addButton ("Elimina", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Annulla", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TopBar> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, idx] (int result)
    {
        if (safe == nullptr || result != 1) return;
        safe->ctx.proc.presets.deleteUserPreset (idx);
        safe->refresh();
    }), true);
}

void TopBar::paint (juce::Graphics& g)
{
    drawPanel (g, getLocalBounds().toFloat().reduced (2.0f), 14.0f);

    auto t = titleArea;
    if (logo.isValid())
    {
        auto lr = t.removeFromLeft (t.getHeight() + 8).toFloat().reduced (2.0f);
        g.drawImage (logo, lr, juce::RectanglePlacement::centred);
    }

    auto textArea = t.toFloat();
    juce::GlyphArrangement ga;
    ga.addLineOfText (Fonts::bold (24.0f), "SEVIATANO", textArea.getX(), textArea.getCentreY() + 4.0f);
    juce::Path textPath;
    ga.createPath (textPath);
    const auto tb = textPath.getBounds();
    g.setColour (Pal::neon.withAlpha (0.25f));
    g.fillPath (textPath, juce::AffineTransform::translation (0.0f, 1.5f));
    g.setGradientFill (juce::ColourGradient (Pal::shocking, tb.getX(), tb.getY(), Pal::neon, tb.getRight(), tb.getBottom(), false));
    g.fillPath (textPath);

    g.setColour (Pal::violet);
    g.setFont (Fonts::bold (24.0f));
    g.drawText ("EQ", juce::Rectangle<float> (tb.getRight() + 6.0f, textArea.getY(), 40.0f, textArea.getHeight()), juce::Justification::centredLeft);

    auto badge = juce::Rectangle<float> (tb.getRight() + 46.0f, textArea.getCentreY() - 9.0f, 40.0f, 18.0f);
    g.setGradientFill (juce::ColourGradient (Pal::lilac, badge.getX(), 0.0f, Pal::pastel, badge.getRight(), 0.0f, false));
    g.fillRoundedRectangle (badge, 9.0f);
    g.setColour (Pal::text);
    g.setFont (Fonts::bold (10.5f));
    g.drawText ("30K", badge, juce::Justification::centred);
}

void TopBar::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    mascot.setBounds (r.removeFromRight (r.getHeight() + 4).expanded (0, 4));
    r.removeFromRight (8);

    titleArea = r.removeFromLeft (juce::jmin (300, r.getWidth() / 4));
    r.removeFromLeft (8);

    auto right = r.removeFromRight (juce::jmin (330, r.getWidth() / 2));   // A | B | A>B | undo | redo | OS need 324 px
    osBox.setBounds (right.removeFromRight (96).reduced (0, 6));
    right.removeFromRight (10);
    redoBtn.setBounds (right.removeFromRight (32).reduced (0, 5));
    right.removeFromRight (4);
    undoBtn.setBounds (right.removeFromRight (32).reduced (0, 5));
    right.removeFromRight (12);
    copyAB.setBounds (right.removeFromRight (62).reduced (0, 6));
    right.removeFromRight (4);
    bButton.setBounds (right.removeFromRight (36).reduced (0, 6));
    aButton.setBounds (right.removeFromRight (36).reduced (0, 6));

    auto mid = r.reduced (juce::jmax (0, (r.getWidth() - 420) / 2), 0);
    prevBtn.setBounds (mid.removeFromLeft (32).reduced (0, 5));
    mid.removeFromLeft (4);
    deleteBtn.setBounds (mid.removeFromRight (32).reduced (0, 5));
    mid.removeFromRight (4);
    saveBtn.setBounds (mid.removeFromRight (32).reduced (0, 5));
    mid.removeFromRight (4);
    nextBtn.setBounds (mid.removeFromRight (32).reduced (0, 5));
    mid.removeFromRight (4);
    presetButton.setBounds (mid.reduced (0, 5));
}

//==============================================================================
ModeBar::ModeBar (EditorContext& c) : ctx (c)
{
    const char* tips[] = { "Curva EQ e controlli della banda selezionata", "Tutte le 24 bande in tabella",
                           "Analizzatore ingrandito, impostazioni FFT ed EQ Match", "Curve e spettri Mid e Side separati",
                           "Variazioni dinamiche in tempo reale" };
    for (int i = 0; i < 5; ++i)
    {
        addAndMakeVisible (tabs[i]);
        tabs[i].setTooltip (tips[i]);
        tabs[i].onClick = [this, i] { ctx.setMode ((ViewMode) i); refresh(); };
    }

    struct Q { PillButton* b; const char* tip; };
    for (auto q : { Q { &pre, "Spettro prima dell'EQ" }, Q { &post, "Spettro dopo l'EQ" }, Q { &sc, "Spettro del sidechain" },
                    Q { &hold, "Peak hold" }, Q { &freeze, "Congela l'analizzatore" }, Q { &grab, "Spectrum Grab: clicca un picco per creare una banda" } })
    {
        addAndMakeVisible (*q.b);
        q.b->setTooltip (q.tip);
        q.b->setAccent (Pal::violet);
    }
    grab.setAccent (Pal::neon);

    pre.onClick    = [this] { ctx.analyzer.settings.showPre  = pre.getToggleState();  ctx.saveUiState(); };
    post.onClick   = [this] { ctx.analyzer.settings.showPost = post.getToggleState(); ctx.saveUiState(); };
    sc.onClick     = [this] { ctx.analyzer.settings.showSc   = sc.getToggleState();   ctx.saveUiState(); };
    hold.onClick   = [this]
    {
        ctx.analyzer.settings.peakHold = hold.getToggleState();
        if (! ctx.analyzer.settings.peakHold) ctx.analyzer.resetPeakHold();
        ctx.saveUiState();
    };
    freeze.onClick = [this] { ctx.analyzer.settings.freeze = freeze.getToggleState(); };
    grab.onClick   = [this] { ctx.analyzer.settings.grab   = grab.getToggleState(); };

    info.setFont (Fonts::medium (11.5f));
    info.setColour (juce::Label::textColourId, Pal::textDim);
    info.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (info);
    refresh();
}

void ModeBar::refresh()
{
    for (int i = 0; i < 5; ++i)
        tabs[i].setToggleState ((int) ctx.mode == i, juce::dontSendNotification);

    const auto& s = ctx.analyzer.settings;
    pre.setToggleState (s.showPre, juce::dontSendNotification);
    post.setToggleState (s.showPost, juce::dontSendNotification);
    sc.setToggleState (s.showSc, juce::dontSendNotification);
    sc.setEnabled (ctx.proc.sidechainActive.load() || s.showSc);
    hold.setToggleState (s.peakHold, juce::dontSendNotification);
    freeze.setToggleState (s.freeze, juce::dontSendNotification);
    grab.setToggleState (s.grab, juce::dontSendNotification);

    juce::String t;
    t << juce::String (ctx.proc.hostRate.load() / 1000.0, 1) << " kHz";
    const int os = ctx.proc.osFactor.load();
    if (os > 1) t << "  |  interno " << juce::String (ctx.proc.internalRate.load() / 1000.0, 1) << " kHz";
    t << "  |  latenza " << ctx.proc.latencySamples.load() << " smp";
    if (ctx.proc.sidechainActive.load()) t << "  |  SC attivo";
    info.setText (t, juce::dontSendNotification);
}

void ModeBar::paint (juce::Graphics&) {}

void ModeBar::resized()
{
    auto r = getLocalBounds().reduced (2, 2);
    const int tabW = juce::jmin (104, r.getWidth() / 10);
    for (auto& t : tabs)
    {
        t.setBounds (r.removeFromLeft (tabW));
        r.removeFromLeft (5);
    }
    r.removeFromLeft (14);
    const int qw = juce::jmin (64, r.getWidth() / 10);
    for (auto* b : { &pre, &post, &sc, &hold, &freeze, &grab })
    {
        b->setBounds (r.removeFromLeft (qw));
        r.removeFromLeft (4);
    }
    info.setBounds (r);
}

} // namespace sevgui
