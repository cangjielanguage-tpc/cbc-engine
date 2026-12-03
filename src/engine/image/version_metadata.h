#pragma once

#include "utils/inclusive_range.h"

namespace Image {

struct VersionMetadata {
    static constexpr uint8_t SYNCHRONIZATION_LAYOUT_FILE_VERSION = 2;
    static constexpr InclusiveRange SUPPORTED_FILE_VERSION { 1, SYNCHRONIZATION_LAYOUT_FILE_VERSION };
    static constexpr InclusiveRange SUPPORTED_BYTECODE_VERSION { 1, 1 };

    const uint8_t fileVersion;
    const uint8_t bytecodeVersion;

    VersionMetadata(uint8_t fileVersion, uint8_t bytecodeVersion)
        : fileVersion(fileVersion),
          bytecodeVersion(bytecodeVersion)
    {
        // TODO: throw proper exception
        ASSERTION(SUPPORTED_FILE_VERSION.Covers(fileVersion), "unsupported file version");
        ASSERTION(SUPPORTED_BYTECODE_VERSION.Covers(bytecodeVersion), "unsupported bytecode version");
    }
};

} // namespace Image
