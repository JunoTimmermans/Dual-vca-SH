#pragma once
#include "PluginProcessor.h"

namespace ui
{
// Both are DIN designs that ship with the system.
#if JUCE_WINDOWS
constexpr auto fontName = "Bahnschrift";
#else
constexpr auto fontName = "DIN Alternate";
#endif

const juce::Colour panel { 0xff0b0c0e }, card { 0xff25282b }, ink { 0xffe9e4d8 }, faint { 0xff3a3d42 },
                   coral { 0xfff07030 }, teal { 0xff3db3a8 }, brass { 0xffcba45a };

// Fine paint texture, shared by every open editor.
struct Grain
{
    Grain();
    juce::Image image { juce::Image::ARGB, 128, 128, true };
};

class Look final : public juce::LookAndFeel_V4
{
public:
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (fontName, "Bold", 15.0f); }
    juce::Font getLabelFont (juce::Label& l) override { return juce::FontOptions (fontName, "Bold", l.getFont().getHeight()); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (fontName, "Bold", 15.0f); }
};

// Clicks into fixed positions while dragging; hold Shift, type a value or automate for anything in between.
struct SteppedSlider final : juce::Slider
{
    using Slider::Slider;
    double snapValue (double, DragMode) override;
    std::vector<double> steps;
};

struct Knob final : juce::Component
{
    Knob (TweespanProcessor&, const juce::String& id, const juce::String& title, juce::Colour, std::vector<double> steps = {});
    void resized() override;
    juce::Label label;
    SteppedSlider slider;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

struct Toggle final : juce::ToggleButton
{
    Toggle (TweespanProcessor&, const juce::String& id, const juce::String& title, juce::Colour);
    juce::AudioProcessorValueTreeState::ButtonAttachment attachment;
};

struct Choice final : juce::ComboBox
{
    Choice (TweespanProcessor&, const juce::String& id, const juce::String& title);
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

struct ReductionMeter final : juce::Component
{
    void set (float db);
    void paint (juce::Graphics&) override;
    juce::Colour colour;
    float shown = 0;
};

struct StagePanel final : juce::Component
{
    StagePanel (TweespanProcessor&, bool second);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::SharedResourcePointer<Grain> grain;
    juce::String letter, role;
    juce::Colour colour;
    ReductionMeter meter;
    Toggle on, autoRelease;
    Knob threshold, ratio, makeup, attack, release, knee;
};

struct LevelMeter final : juce::Component
{
    void set (float peak);
    void paint (juce::Graphics&) override;
    float shown = -60;
};

struct Content final : juce::Component, private juce::Timer
{
    static constexpr int width = 940, height = 672;
    explicit Content (TweespanProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void timerCallback() override { refresh(); }

    TweespanProcessor& processor;
    juce::ComboBox preset;
    Choice routing;
    Toggle bypass;
    StagePanel a, b;
    Knob lowCut, tilt, link, drive, mix, output;
    Toggle external, listen, autoGain;
    Choice colour, oversampling;
    LevelMeter in, out;
    juce::SharedResourcePointer<Grain> grain;
    juce::Image texture { juce::Image::ARGB, width, height, true };
};
} // namespace ui

class TweespanEditor final : public juce::AudioProcessorEditor
{
public:
    explicit TweespanEditor (TweespanProcessor&);
    ~TweespanEditor() override { setLookAndFeel (nullptr); }
    void resized() override { content.setTransform (juce::AffineTransform::scale ((float) getWidth() / ui::Content::width)); }

private:
    ui::Look look;
    ui::Content content;
    juce::TooltipWindow tooltips { this };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TweespanEditor)
};
