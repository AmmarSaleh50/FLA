// Data taken from the original, see tools/generate_data.js.
#pragma once
#include <vector>

namespace flaci::tdiag {

/// JSON array of the predefined compilers and interpreters in pieces to be concatenated.
const std::vector<const char *> &predefinedCompilerChunks();

/// Characters the run log does not show.
bool isNonPrintable(char16_t character);

} // namespace flaci::tdiag
