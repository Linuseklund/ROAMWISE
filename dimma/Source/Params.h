#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Values.h"

namespace dimma
{
using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout createParameterLayout();
} // namespace dimma
