#pragma once

#include "Logger.h"

#include <optional>
#include <string>

namespace rialto_refplayer
{

// Rialto's decoder capabilities as JSON. Field names and enumerator names are the ones in
// Rialto's AudioDecoderCapabilities.h and VideoDecoderCapabilities.h.
struct DecoderCapabilitiesJson
{
    std::string audio;
    std::string video;
};

// Queries IMediaCapabilities once: two blocking IPC round trips. Returns nullopt when the factory
// or the capabilities object cannot be created. Rialto reports an IPC failure as an empty list, so
// an empty "capabilities" array may mean either no decoders or a failed call.
std::optional<DecoderCapabilitiesJson> fetchDecoderCapabilities(Logger &logger);

} // namespace rialto_refplayer
