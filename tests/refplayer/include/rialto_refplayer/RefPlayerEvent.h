#pragma once

#include "RefPlayerTypes.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace rialto_refplayer
{

// Event names are AAMP's, except for Rialto-specific events.
enum class EventType
{
    StateChanged,      // playbackStateChanged   -> state
    ProgressUpdate,    // playbackProgressUpdate -> positionMiliseconds
    Failed,            // playbackFailed         -> description
    BufferingChanged,  // bufferingChanged       -> buffering          (phase 2)
    SpeedsChanged,     // speedsChanged          -> speeds             (phase 2)
    HttpResponseHeader, // httpResponseHeader    -> payload            (phase 3)
    Metric,             // metric                -> MetricInfo fields
    BufferUnderflow,    // bufferUnderflow       -> sourceId
    FirstFrameReceived, // firstFrameReceived    -> sourceId
    SourceFlushed       // sourceFlushed         -> sourceId
};

struct MetricInfo
{
    uint32_t type{0};
    uint32_t phase{0};
    int32_t sourceId{-1};
    std::optional<int64_t> presentationTimeStampNs;
    std::optional<uint64_t> count;
    std::optional<uint64_t> durationNs;
    uint64_t observedAtMonotonicNs{0};
    int64_t observedAtUnixNs{0};
};

// One value type for every event. Only the fields named in the comment above are
// meaningful for a given type; the rest keep their defaults.
struct Event
{
    EventType type{EventType::StateChanged};
    PlayerState state{PlayerState::Idle};
    int64_t positionMs{0};
    std::string description;
    bool buffering{false};
    std::vector<double> speeds;
    std::string headerPayload;
    MetricInfo metric;
    int32_t sourceId{-1};
};

class IRefPlayerClient
{
public:
    virtual ~IRefPlayerClient() = default;

    // Called from any library thread. Must not block and must not call back into IRefPlayer.
    virtual void onEvent(const Event &event) = 0;
};

} // namespace rialto_refplayer
