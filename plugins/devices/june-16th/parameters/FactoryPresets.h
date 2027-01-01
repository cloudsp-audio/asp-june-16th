#pragma once

#include <juce_core/juce_core.h>

#include <utility>
#include <vector>

namespace analog::june_16th::shell {

// Relative path and file bytes of every embedded preset, in the fixed program-list order.
const std::vector<std::pair<juce::String, juce::MemoryBlock>> &factoryPresetFiles();

} // namespace analog::june_16th::shell
