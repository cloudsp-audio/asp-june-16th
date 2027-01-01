#include "FactoryPresets.h"

#include "June16thPresetData.h"

#include <algorithm>

namespace analog::june_16th::shell {

namespace {

// The host program order. Never reorder or remove entries: hosts store program numbers.
// Append new presets at the end. Files in presets/ missing from this list are still embedded and
// follow the listed ones in alphabetical order.
const char *const programOrder[] = {
    "Default.aspreset",
    "Chorus I/Light.aspreset",
    "Chorus I/Rich.aspreset",
    "Chorus I/Heavy.aspreset",
    "Chorus I/Retro.aspreset",
    "Chorus II/Standard II.aspreset",
    "Chorus II/Easy.aspreset",
    "Chorus II/Dance.aspreset",
    "Chorus II/Thick.aspreset",
    "Chorus I+II/Standard I+II.aspreset",
    "Chorus I+II/Light + Busy.aspreset",
    "Chorus I+II/Heavy Vibe.aspreset",
    "Chorus I+II/Max Stress.aspreset",
};

juce::MemoryBlock resourceNamed(const juce::String &fileName) {
    for (int i = 0; i < June16thPresetData::namedResourceListSize; ++i)
        if (fileName == June16thPresetData::originalFilenames[i]) {
            int size = 0;
            const char *data = June16thPresetData::getNamedResource(
                June16thPresetData::namedResourceList[i], size);
            return juce::MemoryBlock(data, static_cast<size_t>(size));
        }
    return {};
}

std::vector<std::pair<juce::String, juce::MemoryBlock>> buildFactoryPresetFiles() {
    std::vector<std::pair<juce::String, juce::MemoryBlock>> files;
    juce::StringArray listed;
    for (const char *path : programOrder) {
        const juce::String relativePath(path);
        auto bytes = resourceNamed(relativePath.fromLastOccurrenceOf("/", false, false));
        if (bytes.getSize() == 0)
            continue;
        listed.add(relativePath.fromLastOccurrenceOf("/", false, false));
        files.emplace_back(relativePath, std::move(bytes));
    }
    juce::StringArray unlisted;
    for (int i = 0; i < June16thPresetData::namedResourceListSize; ++i)
        if (!listed.contains(June16thPresetData::originalFilenames[i]))
            unlisted.add(June16thPresetData::originalFilenames[i]);
    unlisted.sort(true);
    for (const auto &name : unlisted)
        files.emplace_back(name, resourceNamed(name));
    return files;
}

} // namespace

const std::vector<std::pair<juce::String, juce::MemoryBlock>> &factoryPresetFiles() {
    static const auto files = buildFactoryPresetFiles();
    return files;
}

} // namespace analog::june_16th::shell
