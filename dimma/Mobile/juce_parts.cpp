// The few parts of JUCE the sound engine uses, for the phone. JUCE as a whole
// does not build for WebAssembly, and the iPhone app has no need for the rest.
// Compile with JUCE/modules on the include path.
#define JUCE_CORE_INCLUDE_NATIVE_HEADERS 1
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#if JUCE_IOS
 #define JUCE_USE_VDSP_FRAMEWORK 1
 #include <Accelerate/Accelerate.h>
#endif
#if JUCE_USE_ARM_NEON
 #include <arm_neon.h>
#endif

#include <juce_core/containers/juce_AbstractFifo.cpp>
#include <juce_core/maths/juce_Random.cpp>
#include <juce_audio_basics/buffers/juce_FloatVectorOperations.cpp>
#include <juce_audio_basics/midi/juce_MidiBuffer.cpp>
#include <juce_audio_basics/midi/juce_MidiMessage.cpp>
#include <juce_dsp/filter_design/juce_FilterDesign.cpp>
#include <juce_dsp/processors/juce_Oversampling.cpp>
#include <juce_dsp/processors/juce_DelayLine.cpp>
#include <juce_dsp/processors/juce_FIRFilter.cpp>
#include <juce_dsp/processors/juce_IIRFilter.cpp>

namespace juce
{
this_will_fail_to_link_if_some_of_your_compile_units_are_built_in_release_mode
    ::this_will_fail_to_link_if_some_of_your_compile_units_are_built_in_release_mode() noexcept {}

// Only used to seed random numbers, which Core.cpp does itself.
int64  Time::currentTimeMillis() noexcept               { return 0; }
uint32 Time::getMillisecondCounter() noexcept           { return 0; }
int64  Time::getHighResolutionTicks() noexcept          { return 0; }
int64  Time::getHighResolutionTicksPerSecond() noexcept { return 1000000; }
}
