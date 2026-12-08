#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "PluginEditor.h"

// Dessin commun des panneaux (charte VENOM)
namespace uidraw
{
    // Cadres et titres de panneaux : charte VENOM commune (Source/ui/Venom.*).
    // L'accent est garde dans la signature (appels existants) mais la charte n'en a qu'un.
    inline void drawPanelFrame (juce::Graphics& g, juce::Rectangle<float> a, juce::Colour, float s) { venom::drawPanel (g, a, s); }
    inline void drawPanelTitle (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& t, juce::Colour, float s) { venom::drawPanelTitle (g, a, t, s); }

    inline juce::String noteName (float n)
    {
        if (n < 0.f) return "-";
        return juce::MidiMessage::getMidiNoteName (juce::roundToInt (n), true, true, 3);
    }
}
