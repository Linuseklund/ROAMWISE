#pragma once

#include <initializer_list>
#include <memory>

#include "Values.h"

namespace dimma
{
// Makes up new sounds and rhythms that are worth hearing.
class Dice
{
public:
    static constexpr auto everything = { Module::rhythm, Module::chord, Module::oscillators, Module::filter,
                                         Module::distortion, Module::phaser, Module::delay, Module::reverb };

    Steps  pattern (int length);
    Values roll (const Values& before, std::initializer_list<Module>);

    juce::Random random;

private:
    void  rollOne (Values&, Module);
    float level (const Values&);

    std::unique_ptr<Engine> probe;
};
} // namespace dimma
