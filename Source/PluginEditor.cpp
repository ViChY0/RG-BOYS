#include "PluginEditor.h"

namespace
{
const juce::Colour bg (0xff150a26), panel (0xff24123f), line (0xff4b2a73),
                   ink (0xfffff3d6), amber (0xffffb000), pink (0xffff3d8b), cyan (0xff23e6d8);

const juce::Colour fxColours[rg::numFx] = {
    juce::Colour (0xffb78cff), juce::Colour (0xff5aa9ff), juce::Colour (0xff4df28a), juce::Colour (0xffffd93d),
    juce::Colour (0xffff4d5e), juce::Colour (0xfff4f1ff), juce::Colour (0xffff7ad9), juce::Colour (0xffff9a3d),
    juce::Colour (0xff8affc1), juce::Colour (0xffc6f432), juce::Colour (0xff7fe7ff), juce::Colour (0xff9d7bff) };

// 5x7 pixel font: one byte per row, bit 4 = left column
const uint8_t* glyph (juce::juce_wchar c)
{
    static const uint8_t letters[26][7] = {
        {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4},{31,1,2,4,8,16,31} };
    static const uint8_t digits[10][7] = {
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},
        {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14},{14,17,17,15,1,2,12} };
    static const uint8_t colon[7] = {0,4,0,0,0,4,0}, dot[7] = {0,0,0,0,0,0,4},
                         percent[7] = {24,25,2,4,8,19,3}, dash[7] = {0,0,0,31,0,0,0},
                         blank[7] = {0,0,0,0,0,0,0};
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'];
    if (c >= '0' && c <= '9') return digits[c - '0'];
    if (c == ':') return colon;
    if (c == '.') return dot;
    if (c == '%') return percent;
    if (c == '-') return dash;
    return blank;
}

int textWidth (const juce::String& s, int px) { return s.length() * 6 * px - px; }

void pixText (juce::Graphics& g, const juce::String& s, int x, int y, int px, juce::Colour c)
{
    g.setColour (c);
    for (int i = 0; i < s.length(); ++i)
    {
        const auto* rows = glyph (s[i]);
        for (int r = 0; r < 7; ++r)
            for (int col = 0; col < 5; ++col)
                if (rows[r] & (16 >> col))
                    g.fillRect (x + i * 6 * px + col * px, y + r * px, px, px);
    }
}

// Rectangle with notched pixel corners
void pixBox (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour fill, juce::Colour edge)
{
    g.setColour (edge);
    g.fillRect (r.reduced (3, 0));
    g.fillRect (r.reduced (0, 3));
    g.setColour (fill);
    g.fillRect (r.reduced (3, 3));
}
} // namespace

void rg::PixButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool on = getToggleState() || down;
    pixBox (g, getLocalBounds(), on ? colour : (over ? line : panel), colour);
    const auto t = getName();
    const int px = textWidth (t, 2) <= getWidth() - 8 ? 2 : 1;
    pixText (g, t, (getWidth() - textWidth (t, px)) / 2, (getHeight() - 7 * px) / 2, px, on ? bg : ink);
}

void rg::DragBox::paint (juce::Graphics& g)
{
    pixBox (g, getLocalBounds(), panel, amber);
    const juce::String t ("ARRASTRAR WAV");
    pixText (g, t, (getWidth() - textWidth (t, 2)) / 2, (getHeight() - 14) / 2, 2, amber);
}

void rg::DragBox::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    const auto file = proc.exportWav();
    if (! file.existsAsFile()) return;
    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                               [this] { dragging = false; });
}

RGEditor::RGEditor (RGProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      captureB ("CAPTURAR", pink), undoB ("DESHACER", cyan), redoB ("REHACER", cyan),
      clearB ("LIMPIAR", cyan), snapB ("SNAP", amber), drag (p)
{
    setWantsKeyboardFocus (false); // space bar stays with FL Studio
    setMouseClickGrabsKeyboardFocus (false);

    for (int i = 0; i < rg::numFx; ++i)
    {
        auto* b = fxButtons.add (new rg::PixButton (rg::fxName (i), fxColours[i]));
        b->onClick = [this, i]
        {
            currentFx = i;
            for (int k = 0; k < rg::numFx; ++k) fxButtons[k]->setToggleState (k == i, juce::dontSendNotification);
            repaint();
        };
        addAndMakeVisible (b);
    }
    fxButtons[0]->setToggleState (true, juce::dontSendNotification);

    captureB.onClick = [this] { proc.toggleCapture(); };
    undoB.onClick    = [this] { proc.undo(); };
    redoB.onClick    = [this] { proc.redo(); };
    clearB.onClick   = [this] { proc.clearStrokes(); };
    snapB.setClickingTogglesState (true);

    for (auto* c : std::initializer_list<juce::Component*> { &captureB, &undoB, &redoB, &clearB, &snapB, &drag })
        addAndMakeVisible (c);

    for (auto* s : { &amount, &fade })
    {
        s->setSliderStyle (juce::Slider::LinearBar);
        s->setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s->setColour (juce::Slider::trackColourId, amber);
        s->setColour (juce::Slider::backgroundColourId, panel);
        s->setWantsKeyboardFocus (false);
        s->setMouseClickGrabsKeyboardFocus (false);
        s->onValueChange = [this] { repaint(); };
        addAndMakeVisible (s);
    }
    amount.setRange (0.0, 100.0, 1.0);
    amount.setValue (100.0);
    fade.setRange (2.0, 1000.0, 1.0);
    fade.setSkewFactorFromMidPoint (100.0);
    fade.setValue (20.0);

    proc.addChangeListener (this);
    setSize (900, 500);
    refresh();
    startTimerHz (30);
}

RGEditor::~RGEditor() { proc.removeChangeListener (this); }

void RGEditor::resized()
{
    for (int i = 0; i < fxButtons.size(); ++i)
        fxButtons[i]->setBounds (16 + (i % 2) * 76, 86 + (i / 2) * 51, 72, 45);

    captureB.setBounds (330, 22, 130, 36);
    snapB.setBounds (470, 22, 70, 36);
    undoB.setBounds (550, 22, 110, 36);
    redoB.setBounds (670, 22, 100, 36);
    clearB.setBounds (780, 22, 104, 36);

    amount.setBounds (176, 424, 220, 22);
    fade.setBounds (416, 424, 220, 22);
    drag.setBounds (664, 404, 220, 52);
}

void RGEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    pixText (g, "RG BOYS", 19, 23, 5, pink);   // offset shadow
    pixText (g, "RG BOYS", 16, 20, 5, ink);
    pixText (g, "PINTA TU VOZ", 17, 62, 2, cyan);

    pixBox (g, wave.expanded (6), panel, line);
    const int mid = wave.getCentreY();

    if (lastClipLen == 0)
    {
        const juce::String a = proc.isCapturing() ? "DALE PLAY EN FL STUDIO" : "PULSA CAPTURAR Y DALE PLAY";
        const juce::String b = "O SUELTA AQUI UN WAV";
        pixText (g, a, wave.getCentreX() - textWidth (a, 3) / 2, mid - 30, 3, ink);
        pixText (g, b, wave.getCentreX() - textWidth (b, 2) / 2, mid + 14, 2, cyan);
    }
    else
    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (wave);

        for (const auto& s : strokes)
        {
            const int x1 = xAt (s.start), x2 = xAt (s.end);
            g.setColour (fxColours[s.fx].withAlpha (0.28f));
            g.fillRect (x1, wave.getY(), x2 - x1, wave.getHeight());
            g.setColour (fxColours[s.fx]);
            g.fillRect (x1, wave.getY(), x2 - x1, 4);
            pixText (g, rg::fxName (s.fx), x1 + 3, wave.getY() + 8, 1, fxColours[s.fx]);
        }

        // blocky waveform: 3 px columns, 4 px steps
        for (int i = 0; i < (int) peaks.size(); ++i)
        {
            const int x = wave.getX() + i * 4;
            const int s = sampleAt (x + 1);
            auto col = cyan;
            for (const auto& st : strokes)
                if (s >= st.start && s < st.end) col = fxColours[st.fx];
            const int h = juce::jmax (1, (int) (juce::jmin (1.0f, peaks[(size_t) i]) * 35.0f)) * 4;
            g.setColour (col);
            g.fillRect (x, mid - h, 3, h * 2);
        }

        if (anchor >= 0 && hover >= 0)
        {
            const int x1 = xAt (juce::jmin (anchor, hover)), x2 = xAt (juce::jmax (anchor, hover));
            g.setColour (fxColours[currentFx].withAlpha (0.45f));
            g.fillRect (x1, wave.getY(), x2 - x1, wave.getHeight());
        }

        const int pos = proc.getPlayPosition();
        if (pos >= 0 && ! proc.isCapturing())
        {
            g.setColour (ink);
            g.fillRect (xAt (pos), wave.getY(), 2, wave.getHeight());
        }
    }

    pixText (g, "CANTIDAD " + juce::String ((int) amount.getValue()) + "%", 176, 406, 2, ink);
    pixText (g, "FADE " + juce::String ((int) fade.getValue()) + " MS", 416, 406, 2, ink);

    if (proc.isCapturing())
        pixText (g, "REC " + juce::String (proc.capturedSeconds(), 1) + " S", 176, 472, 2, pink);
    else
        pixText (g, "ARRASTRA: PINTAR   CLIC DERECHO: BORRAR   RUEDA: ZOOM", 176, 472, 2, cyan.withAlpha (0.8f));
}

void RGEditor::refresh()
{
    const int len = proc.clipLength();
    if (len != lastClipLen)
    {
        lastClipLen = len;
        viewStart = 0;
        viewLen = len;
        anchor = -1;
    }
    strokes = proc.getStrokes();
    proc.getPeaks (peaks, wave.getWidth() / 4, viewStart, viewStart + viewLen);
    captureB.setToggleState (proc.isCapturing(), juce::dontSendNotification);
    repaint();
}

void RGEditor::timerCallback()
{
    if (captureB.getToggleState() != proc.isCapturing() || lastClipLen != proc.clipLength())
        refresh();
    else
        repaint();
}

int RGEditor::sampleAt (int x) const
{
    const double t = juce::jlimit (0.0, 1.0, (double) (x - wave.getX()) / wave.getWidth());
    return viewStart + (int) (t * viewLen);
}

int RGEditor::xAt (int sample) const
{
    return wave.getX() + (int) ((double) (sample - viewStart) * wave.getWidth() / juce::jmax (1, viewLen));
}

void RGEditor::mouseDown (const juce::MouseEvent& e)
{
    if (! wave.contains (e.getPosition()) || lastClipLen == 0 || proc.isCapturing()) return;
    if (e.mods.isPopupMenu()) { proc.eraseAt (sampleAt (e.x)); return; }
    anchor = hover = sampleAt (e.x);
}

void RGEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (anchor >= 0) { hover = sampleAt (e.x); repaint(); }
}

void RGEditor::mouseUp (const juce::MouseEvent& e)
{
    if (anchor < 0) return;
    hover = sampleAt (e.x);
    int a = juce::jmin (anchor, hover), b = juce::jmax (anchor, hover);
    anchor = -1;
    if (snapB.getToggleState())
    {
        a = proc.snapSample (a, false);
        b = proc.snapSample (b, true);
    }
    proc.addStroke ({ currentFx, a, b, (float) amount.getValue() / 100.0f, (float) fade.getValue() });
    repaint();
}

void RGEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! wave.contains (e.getPosition()) || lastClipLen == 0) return;
    const int focus = sampleAt (e.x);
    const double t = (double) (e.x - wave.getX()) / wave.getWidth();
    const int minLen = juce::jmin (lastClipLen, (int) (proc.getClipRate() * 0.25));
    viewLen = juce::jlimit (juce::jmax (1, minLen), lastClipLen,
                            (int) (viewLen * (w.deltaY > 0 ? 0.8 : 1.25)));
    viewStart = juce::jlimit (0, lastClipLen - viewLen, focus - (int) (t * viewLen));
    refresh();
}

bool RGEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg");
}

void RGEditor::filesDropped (const juce::StringArray& files, int, int)
{
    proc.loadFile (juce::File (files[0]));
}
