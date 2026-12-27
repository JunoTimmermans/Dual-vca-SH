#include "PluginEditor.h"
using namespace juce;

namespace ui
{
static const std::vector<double> ratioSteps { 1.2, 2, 3, 4, 6, 20 }, attackSteps { 0.1, 0.5, 1, 5, 10, 30 }, releaseSteps { 100, 250, 500, 800, 1200 };

static Font font (float size, bool = false) { return FontOptions (fontName, "Bold", size * 1.08f); }

Look::Look()
{
    setDefaultSansSerifTypefaceName (fontName);
    setColour (Slider::textBoxTextColourId, ink);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, faint);
    setColour (Label::textColourId, ink);
    setColour (Label::textWhenEditingColourId, ink);
    setColour (TextEditor::textColourId, ink);
    setColour (TextEditor::highlightedTextColourId, ink);
    setColour (CaretComponent::caretColourId, ink);
    setColour (ComboBox::textColourId, ink);
    setColour (PopupMenu::backgroundColourId, card);
    setColour (PopupMenu::textColourId, ink);
    setColour (PopupMenu::highlightedBackgroundColourId, ink);
    setColour (PopupMenu::highlightedTextColourId, card);
}

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s)
{
    const auto area = Rectangle<int> (x, y, w, h).toFloat().reduced (4);
    const float outer = jmin (area.getWidth(), area.getHeight()) * 0.5f, r = outer - 5;
    const auto c = area.getCentre();
    const float angle = start + pos * (end - start);
    const auto accent = s.findColour (Slider::rotarySliderFillColourId);

    Path track, value;
    track.addCentredArc (c.x, c.y, r, r, 0, start, end, true);
    // Two-sided parameters fill from their centre.
    const float from = s.getMinimum() < 0 && s.getMaximum() > 0 ? (start + end) * 0.5f : start;
    value.addCentredArc (c.x, c.y, r, r, 0, jmin (from, angle), jmax (from, angle), true);
    const PathStrokeType stroke (3.0f, PathStrokeType::curved, PathStrokeType::rounded);
    g.setColour (faint);  g.strokePath (track, stroke);
    // Soft glow under the lit part of the ring.
    for (const float width : { 11.0f, 7.0f })
    {
        g.setColour (accent.withAlpha (0.13f));
        g.strokePath (value, PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (accent.brighter (0.15f)); g.strokePath (value, stroke);

    if (auto* stepped = dynamic_cast<SteppedSlider*> (&s))
    {
        g.setColour (ink.withAlpha (0.7f));
        for (const double step : stepped->steps)
        {
            const float a = start + (float) s.valueToProportionOfLength (step) * (end - start);
            g.drawLine ({ c.getPointOnCircumference (r + 3, a), c.getPointOnCircumference (outer + 1, a) }, 1.5f);
        }
    }

    // Black lacquer knob: shadow, chrome rim, domed cap, then reflections that stay put as it turns.
    const float body = r - 6;
    const auto disc = Rectangle<float> (body * 2, body * 2).withCentre (c);
    for (int i = 4; i > 0; --i)
    {
        g.setColour (Colours::black.withAlpha (0.16f));
        g.fillEllipse (disc.translated (0, body * 0.10f).expanded ((float) i));
    }
    Path skirt;
    const int teeth = roundToInt (body * 0.9f) + 10;
    for (int i = 0; i < teeth * 4; ++i)
    {
        const float a = angle + MathConstants<float>::twoPi * (float) i / (float) (teeth * 4);
        const auto point = c.getPointOnCircumference (i % 4 < 2 ? body + 1.2f : body - 0.8f, a);
        if (i == 0) skirt.startNewSubPath (point); else skirt.lineTo (point);
    }
    skirt.closeSubPath();
    ColourGradient rim (Colour (0xffd9dde2), c.x, disc.getY(), Colour (0xff3c4046), c.x, disc.getBottom(), false);
    rim.addColour (0.35, Colour (0xff6b7077));
    rim.addColour (0.55, Colour (0xff17181a));
    rim.addColour (0.85, Colour (0xff25272b));
    g.setGradientFill (rim); g.fillPath (skirt);

    const auto cap = disc.reduced (jmax (3.2f, body * 0.12f));
    g.setGradientFill ({ Colour (0xff3a3d43), c.x, cap.getY() + body * 0.25f, Colour (0xff050506), c.x, cap.getBottom(), true });
    g.fillEllipse (cap);

    const Line<float> pointer (c.getPointOnCircumference (body * 0.42f, angle), c.getPointOnCircumference (body * 0.84f, angle));
    g.setColour (accent.withAlpha (0.35f)); g.drawLine (pointer, 6.0f);
    g.setColour (Colours::white);           g.drawLine (pointer, 2.6f);

    Graphics::ScopedSaveState saved (g);
    Path clip; clip.addEllipse (cap);
    g.reduceClipRegion (clip);
    // Window reflection across the top, with a crisp lower edge.
    const auto gloss = Rectangle<float> (cap.getWidth() * 0.86f, cap.getHeight() * 0.50f).withCentre ({ c.x, cap.getY() + cap.getHeight() * 0.28f });
    g.setGradientFill (ColourGradient::vertical (Colours::white.withAlpha (0.42f), gloss.getY(), Colours::white.withAlpha (0.04f), gloss.getBottom()));
    g.fillEllipse (gloss);
    // Accent light bouncing off the lower edge.
    g.setGradientFill ({ accent.withAlpha (0.30f), c.x, cap.getBottom() + body * 0.15f, accent.withAlpha (0.0f), c.x, cap.getBottom() - body * 0.55f, true });
    g.fillEllipse (cap);
}

void Look::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (2);
    const bool on = b.getToggleState();
    const auto accent = b.findColour (ToggleButton::tickColourId);
    if (on)
    {
        g.setColour (accent.withAlpha (0.22f));
        g.drawRoundedRectangle (r, 3, 4);
    }
    const auto base = on ? accent : (over ? faint : Colour (0xff24272b));
    const float shade = down ? 0.25f : 0.0f;
    g.setGradientFill (ColourGradient::vertical (base.brighter (on ? 0.35f : 0.15f).darker (shade), r.getY(), base.darker (on ? 0.25f : 0.8f).darker (shade), r.getBottom()));
    g.fillRoundedRectangle (r, 2);
    auto shine = r.reduced (1.5f);
    shine = shine.removeFromTop (shine.getHeight() * 0.45f);
    g.setGradientFill (ColourGradient::vertical (Colours::white.withAlpha (on ? 0.38f : 0.16f), shine.getY(), Colours::white.withAlpha (0.03f), shine.getBottom()));
    g.fillRoundedRectangle (shine, 1);
    g.setColour (on ? accent.brighter (0.5f) : Colours::white.withAlpha (0.22f));
    g.drawRoundedRectangle (r, 2, 1);
    g.setColour (on ? panel : ink);
    g.setFont (font (13, on));
    g.drawText (b.getButtonText().toUpperCase(), b.getLocalBounds(), Justification::centred);
}

void Look::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&)
{
    const auto r = Rectangle<int> (w, h).toFloat().reduced (1);
    // Recessed display, darker at the top.
    g.setGradientFill (ColourGradient::vertical (Colours::black, r.getY(), Colour (0xff1c1e22), r.getBottom()));
    g.fillRoundedRectangle (r, 2);
    g.setGradientFill (ColourGradient::vertical (Colours::white.withAlpha (0.10f), r.getY(), Colours::white.withAlpha (0.32f), r.getBottom()));
    g.drawRoundedRectangle (r, 2, 1);
    Path p;
    p.addTriangle ((float) w - 18, (float) h * 0.42f, (float) w - 10, (float) h * 0.42f, (float) w - 14, (float) h * 0.62f);
    g.setColour (ink); g.fillPath (p);
}

Grain::Grain()
{
    Random random (11);
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const float v = random.nextFloat();
            image.setPixelAt (x, y, (v > 0.5f ? Colours::white : Colours::black).withAlpha (std::abs (v - 0.5f) * 0.13f));
        }
}

// Hex socket bolt; each gets its own rotation so the row looks hand-tightened.
static void drawBolt (Graphics& g, Point<float> c, float turn)
{
    const auto head = Rectangle<float> (11, 11).withCentre (c);
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillEllipse (head.expanded (1.5f).translated (0, 0.8f));
    g.setGradientFill (ColourGradient::vertical (Colour (0xffa9adb2), head.getY(), Colour (0xff3b3e43), head.getBottom()));
    g.fillEllipse (head);
    Path socket; socket.addPolygon (c, 6, 3.1f, turn);
    g.setColour (Colour (0xff08090a)); g.fillPath (socket);
    g.setColour (Colours::white.withAlpha (0.25f)); g.strokePath (socket, PathStrokeType (0.6f));
}

// Powder-coated steel plate, bolted at the corners.
static void drawPlate (Graphics& g, Rectangle<float> r, const Image& grain)
{
    g.setColour (Colours::black.withAlpha (0.7f)); g.fillRoundedRectangle (r.translated (0, 2), 3);
    g.setGradientFill (ColourGradient::vertical (card.brighter (0.13f), r.getY(), card.darker (0.12f), r.getBottom()));
    g.fillRoundedRectangle (r, 3);
    g.setTiledImageFill (grain, 0, 0, 1.0f);
    g.fillRoundedRectangle (r, 3);
    g.setColour (Colours::white.withAlpha (0.22f)); g.fillRect (r.getX() + 2, r.getY(), r.getWidth() - 4, 1.0f);
    g.setColour (Colours::white.withAlpha (0.07f)); g.fillRect (r.getX(), r.getY() + 2, 1.0f, r.getHeight() - 4);
    g.setColour (Colours::black.withAlpha (0.6f));  g.fillRect (r.getX() + 2, r.getBottom() - 1, r.getWidth() - 4, 1.0f);
    const auto b = r.reduced (10);
    drawBolt (g, b.getTopLeft(), 0.2f);     drawBolt (g, b.getTopRight(), 0.9f);
    drawBolt (g, b.getBottomLeft(), 0.6f);  drawBolt (g, b.getBottomRight(), 0.05f);
}

double SteppedSlider::snapValue (double value, DragMode mode)
{
    if (steps.empty() || mode == notDragging || ModifierKeys::currentModifiers.isShiftDown()) return value;
    auto distance = [this, value] (double step) { return std::abs (valueToProportionOfLength (step) - valueToProportionOfLength (value)); };
    return *std::min_element (steps.begin(), steps.end(), [&] (double x, double y) { return distance (x) < distance (y); });
}

Knob::Knob (TweespanProcessor& p, const String& id, const String& title, Colour colour, std::vector<double> stepValues)
    : slider (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), attachment (p.state, id, slider)
{
    slider.steps = std::move (stepValues);
    label.setText (title.toUpperCase(), dontSendNotification);
    label.setJustificationType (Justification::centred);
    label.setFont (font (13));
    slider.setColour (Slider::rotarySliderFillColourId, colour);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
    slider.setTitle (p.state.getParameter (id)->getName (64));
    addAndMakeVisible (label);
    addAndMakeVisible (slider);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (18));
    slider.setBounds (r);
}

Toggle::Toggle (TweespanProcessor& p, const String& id, const String& title, Colour colour)
    : ToggleButton (title), attachment (p.state, id, *this)
{
    setColour (ToggleButton::tickColourId, colour);
}

Choice::Choice (TweespanProcessor& p, const String& id, const String& title)
{
    addItemList (p.state.getParameter (id)->getAllValueStrings(), 1);
    setTitle (title);
    attachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.state, id, *this);
}

void ReductionMeter::set (float db)
{
    const float next = db > shown ? db : shown + 0.35f * (db - shown);
    if (std::abs (next - shown) > 0.01f) { shown = next; repaint(); }
}

// Needle meter: rests at 0 on the right and swings left as gain reduction grows.
void ReductionMeter::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (Colours::black); g.fillRoundedRectangle (r, 2);
    Graphics::ScopedSaveState saved (g);
    Path window; window.addRoundedRectangle (r.reduced (2), 1);
    g.reduceClipRegion (window);
    // Lamp glow from below in the stage's colour.
    g.setGradientFill ({ colour.withAlpha (0.55f), r.getCentreX(), r.getBottom(), colour.withAlpha (0.03f), r.getCentreX() + r.getWidth() * 0.5f, r.getY(), true });
    g.fillRect (r);

    const Point<float> pivot (r.getCentreX(), r.getBottom() + 150);
    constexpr float radius = 214, spread = 0.72f;
    // Square-root law gives the first few dB most of the travel.
    auto angleFor = [] (float db) { return spread * (1.0f - 2.0f * std::sqrt (jlimit (0.0f, 20.0f, db) / 20.0f)); };
    Path arc; arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0, -spread, spread, true);
    g.setColour (ink.withAlpha (0.8f)); g.strokePath (arc, PathStrokeType (1.2f));
    g.setFont (font (12));
    for (const int db : { 0, 1, 2, 3, 5, 7, 10, 15, 20 })
    {
        const float a = angleFor ((float) db);
        g.drawLine ({ pivot.getPointOnCircumference (radius, a), pivot.getPointOnCircumference (radius + 7, a) }, 1.5f);
        g.drawText (String (db), Rectangle<float> (26, 14).withCentre (pivot.getPointOnCircumference (radius + 16, a)), Justification::centred);
    }
    const float a = angleFor (shown);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawLine ({ pivot.getPointOnCircumference (100, a).translated (2, 2), pivot.getPointOnCircumference (radius + 4, a).translated (2, 2) }, 2);
    const Line<float> needle (pivot.getPointOnCircumference (100, a), pivot.getPointOnCircumference (radius + 4, a));
    g.setColour (colour.withAlpha (0.25f)); g.drawLine (needle, 6);
    g.setColour (colour.brighter (0.6f));   g.drawLine (needle, 2);

    // Glass: a slanted reflection, then an inner shadow at the top edge.
    Path glass;
    glass.startNewSubPath (r.getX(), r.getY());
    glass.lineTo (r.getX() + r.getWidth() * 0.62f, r.getY());
    glass.lineTo (r.getX() + r.getWidth() * 0.44f, r.getBottom());
    glass.lineTo (r.getX(), r.getBottom());
    glass.closeSubPath();
    g.setGradientFill (ColourGradient::vertical (Colours::white.withAlpha (0.11f), r.getY(), Colours::white.withAlpha (0.015f), r.getBottom()));
    g.fillPath (glass);
    g.setGradientFill (ColourGradient::vertical (Colours::black.withAlpha (0.6f), r.getY(), Colours::transparentBlack, r.getY() + 14));
    g.fillRect (r.withHeight (14));
    g.setColour (Colours::white.withAlpha (0.16f));
    g.drawRoundedRectangle (r.reduced (2), 1, 1);
}

StagePanel::StagePanel (TweespanProcessor& p, bool second)
    : letter (second ? "B" : "A"), colour (second ? teal : coral),
      on (p, letter.toLowerCase() + "On", "In", colour),
      autoRelease (p, letter.toLowerCase() + "Auto", "Two-stage", colour),
      threshold (p, letter.toLowerCase() + "Threshold", "Threshold", colour),
      ratio (p, letter.toLowerCase() + "Ratio", "Ratio", colour, ratioSteps),
      makeup (p, letter.toLowerCase() + "Makeup", "Make-up", colour),
      attack (p, letter.toLowerCase() + "Attack", "Attack", colour, attackSteps),
      release (p, letter.toLowerCase() + "Release", "Release", colour, releaseSteps),
      knee (p, letter.toLowerCase() + "Knee", "Knee", colour)
{
    meter.colour = colour;
    on.setTitle ("Compressor " + letter + " in");
    autoRelease.setTitle ("Compressor " + letter + " two-stage release");
    for (auto* c : std::initializer_list<Component*> { &meter, &on, &autoRelease, &threshold, &ratio, &makeup, &attack, &release, &knee })
        addAndMakeVisible (c);
}

void StagePanel::paint (Graphics& g)
{
    drawPlate (g, getLocalBounds().toFloat().withTrimmedBottom (2), grain->image);
    g.setColour (colour);
    g.setFont (font (34, true));
    g.drawText (letter, 24, 12, 30, 36, Justification::centredLeft);
    g.setColour (ink);
    g.setFont (font (14));
    g.drawText (role.toUpperCase(), 54, 18, 110, 24, Justification::centredLeft);
    g.drawText ("GR  " + String (meter.shown, 1) + " dB", getWidth() - 270, 18, 130, 24, Justification::centredRight);
}

void StagePanel::resized()
{
    on.setBounds (getWidth() - 78, 16, 52, 28);
    meter.setBounds (18, 54, getWidth() - 36, 100);
    const int w = (getWidth() - 36) / 3;
    int x = 18;
    for (auto* k : { &threshold, &ratio, &makeup }) { k->setBounds (x, 162, w, 124); x += w; }
    x = 18;
    for (auto* k : { &attack, &release, &knee }) { k->setBounds (x, 290, w, 100); x += w; }
    autoRelease.setBounds (18 + w + (w - 104) / 2, 393, 104, 24);
}

void LevelMeter::set (float peak)
{
    const float db = jlimit (-60.0f, 6.0f, Decibels::gainToDecibels (peak, -60.0f));
    const float next = jmax (db, shown - 1.2f);
    if (std::abs (next - shown) > 0.01f) { shown = next; repaint(); }
}

void LevelMeter::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float height = r.getHeight() * jlimit (0.0f, 1.0f, (shown + 60) / 66);
    g.setColour (Colours::black); g.fillRoundedRectangle (r, 3);
    const auto lit = r.withTop (r.getBottom() - height).reduced (1.5f, 0);
    ColourGradient level (coral, 0, r.getY(), teal.darker (0.4f), 0, r.getBottom(), false);
    level.addColour (0.12, brass);
    level.addColour (0.40, teal);
    g.setGradientFill (level); g.fillRoundedRectangle (lit, 2);
    g.setGradientFill ({ Colours::white.withAlpha (0.35f), r.getX(), 0, Colours::transparentWhite, r.getCentreX() + 1, 0, false });
    g.fillRoundedRectangle (r.reduced (1.5f, 1), 2);
    g.setColour (Colours::white.withAlpha (0.18f)); g.drawRoundedRectangle (r, 3, 1);
}

Content::Content (TweespanProcessor& p)
    : processor (p), routing (p, "routing", "Routing"), bypass (p, "bypass", "Bypass", ink), a (p, false), b (p, true),
      lowCut (p, "keyHp", "Low cut", brass), tilt (p, "keyTilt", "Tilt", brass), link (p, "link", "Stereo link", brass),
      drive (p, "drive", "Drive", brass), mix (p, "mix", "Mix", brass), output (p, "output", "Output", brass),
      external (p, "keyExt", "External", brass), listen (p, "keyListen", "Listen", brass), autoGain (p, "autoGain", "Auto gain", brass),
      colour (p, "colour", "Colour"), oversampling (p, "oversampling", "Oversampling")
{
    preset.addItemList (TweespanProcessor::presetNames(), 1);
    preset.setTextWhenNothingSelected ("Choose a preset");
    preset.setTitle ("Preset");
    preset.onChange = [this] { processor.applyPreset (preset.getSelectedItemIndex()); };
    lowCut.slider.setTooltip ("Keeps bass from triggering the compressors. Fully left is off.");
    tilt.slider.setTooltip ("Positive values make the compressors react more to highs.");
    link.slider.setTooltip ("How far left and right share gain reduction. Not used in A Mid / B Side.");
    external.setTooltip ("Compress from the track on the plug-in's sidechain input.");
    listen.setTooltip ("Hear the signal the compressors react to.");
    autoGain.setTooltip ("Slowly matches the compressed level to the input.");
    for (auto* c : std::initializer_list<Component*> { &preset, &routing, &bypass, &a, &b, &lowCut, &tilt, &link, &drive, &mix, &output,
                                                       &external, &listen, &autoGain, &colour, &oversampling, &in, &out })
        addAndMakeVisible (c);
    // Faint horizontal brushing, drawn once.
    Random random (7);
    Graphics brush (texture);
    for (int y = 0; y < height; ++y)
        for (int x = -random.nextInt (200); x < width;)
        {
            const int length = 80 + random.nextInt (320);
            brush.setColour (Colours::white.withAlpha (random.nextFloat() * 0.035f));
            brush.fillRect (x, y, length, 1);
            x += length;
        }
    setSize (width, height);
    refresh();
    startTimerHz (30);
}

void Content::refresh()
{
    const bool ms = routing.getSelectedItemIndex() == 2;
    for (auto* s : { &a, &b })
    {
        const String role = ms ? (s == &a ? "Mid" : "Side") : "Discrete VCA";
        const float before = s->meter.shown;
        const bool twoStage = s->autoRelease.getToggleState();
        s->release.setEnabled (! twoStage);
        s->release.setAlpha (twoStage ? 0.4f : 1.0f);
        s->meter.set (s == &a ? processor.reductionA.load() : processor.reductionB.load());
        if (role != s->role || std::abs (before - s->meter.shown) > 0.0f) { s->role = role; s->repaint (0, 0, s->getWidth(), 50); }
    }
    link.setEnabled (! ms);
    link.setAlpha (ms ? 0.4f : 1.0f);
    in.set (processor.inputPeak.exchange (0));
    out.set (processor.outputPeak.exchange (0));
}

void Content::paint (Graphics& g)
{
    g.fillAll (panel);
    g.drawImageAt (texture, 0, 0);
    g.setGradientFill (ColourGradient::vertical (Colours::white.withAlpha (0.09f), 0, Colours::transparentWhite, 60));
    g.fillRect (0, 0, width, 60);
    // Safety stripe along the top edge.
    {
        Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (0, 0, width, 6);
        g.setColour (Colours::black); g.fillRect (0, 0, width, 6);
        g.setColour (brass.withAlpha (0.85f));
        for (int x = -10; x < width; x += 20)
        {
            Path stripe;
            stripe.addQuadrilateral ((float) x, 6, (float) x + 10, 6, (float) x + 16, 0, (float) x + 6, 0);
            g.fillPath (stripe);
        }
    }
    // Cooling slots.
    for (int x = 672; x < 820; x += 12)
    {
        const Rectangle<float> slot ((float) x, 20, 5, 27);
        g.setColour (Colours::white.withAlpha (0.14f)); g.fillRoundedRectangle (slot.translated (0.8f, 1), 2.5f);
        g.setColour (Colours::black); g.fillRoundedRectangle (slot, 2.5f);
    }
    g.setColour (ink);
    g.setFont (font (28, true));
    g.drawText ("DUAL VCA", 22, 16, 200, 36, Justification::centredLeft);
    for (const auto& [x, w, title] : { std::tuple { 16, 356, "Detector" }, { 384, 216, "Colour" }, { 612, 312, "Output" } })
    {
        drawPlate (g, { (float) x, 504, (float) w, 154 }, grain->image);
        g.setColour (ink);
        g.setFont (font (15, true));
        g.drawText (String (title).toUpperCase(), x + 24, 512, 100, 24, Justification::centredLeft);
    }
    g.setFont (font (11));
    g.drawText ("IN", 852, 638, 20, 14, Justification::centred);
    g.drawText ("OUT", 874, 638, 24, 14, Justification::centred);
}

void Content::resized()
{
    preset.setBounds (236, 18, 230, 30);
    routing.setBounds (478, 18, 170, 30);
    bypass.setBounds (840, 18, 84, 30);
    a.setBounds (16, 66, 448, 426);
    b.setBounds (476, 66, 448, 426);
    external.setBounds (190, 512, 76, 24);
    listen.setBounds (272, 512, 72, 24);
    lowCut.setBounds (28, 544, 108, 106);
    tilt.setBounds (140, 544, 108, 106);
    link.setBounds (252, 544, 108, 106);
    colour.setBounds (398, 554, 86, 28);
    oversampling.setBounds (398, 600, 86, 28);
    drive.setBounds (490, 544, 104, 106);
    mix.setBounds (624, 544, 108, 106);
    output.setBounds (738, 544, 108, 106);
    autoGain.setBounds (742, 512, 96, 24);
    in.setBounds (856, 520, 12, 116);
    out.setBounds (880, 520, 12, 116);
}
} // namespace ui

TweespanEditor::TweespanEditor (TweespanProcessor& p) : AudioProcessorEditor (p), content (p)
{
    addAndMakeVisible (content);
    setLookAndFeel (&look); // after adding, so existing value boxes pick up the colours
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) ui::Content::width / ui::Content::height);
    setResizeLimits (705, 504, 1880, 1344);
    setSize (ui::Content::width, ui::Content::height);
}
