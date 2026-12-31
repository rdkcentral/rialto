#include "ContractValidator.h"

#include "CliLog.h"
#include "NegativeChecks.h"

#include "IClientLogControl.h"
#include "IClientLogHandler.h"
#include "IMediaCapabilities.h"
#include "IMediaKeysCapabilities.h"
#include "IMediaPipelineCapabilities.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace rialto_refplayer_cli
{

namespace
{

constexpr double kDefaultVolume = 0.7;
constexpr double kVolumeTolerance = 0.001;
constexpr uint32_t kBufferingLimitMs = 1500U;
constexpr int32_t kStreamSyncMode = 1;

constexpr int32_t kDefaultStreamSyncMode = 0;
constexpr std::chrono::milliseconds kSettleTimeout{3000};
constexpr std::chrono::milliseconds kSettlePoll{50};

const char *boolText(bool value)
{
    return value ? "true" : "false";
}

// Rialto applies setters on its worker thread while getters read the pipeline directly, so a read-back is
// repeated until it matches or the timeout passes. Returns whether the last getter call succeeded.
template <typename T, typename Get, typename Match> bool readUntil(T &value, Get get, Match matches)
{
    const auto deadline = std::chrono::steady_clock::now() + kSettleTimeout;
    bool got = get(value);
    while (!(got && matches(value)) && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(kSettlePoll);
        got = get(value);
    }
    return got;
}

// Logs each call made on the player's own pipeline and keeps the verdict for the group.
class PipelineChecks
{
public:
    // A call that returns false fails the group.
    bool call(const std::string &name, bool returned)
    {
        cliLog("[pipeline] " + name + " returned " + boolText(returned) + (returned ? "" : " (FAILED)"));
        m_passed = m_passed && returned;
        return returned;
    }

    // A read-back that differs from what was set fails the group.
    void expect(const std::string &name, const std::string &actual, const std::string &expected, bool matches)
    {
        cliLog("[pipeline] " + name + " read back " + actual + ", expected " + expected +
               (matches ? "" : " (MISMATCH)"));
        m_passed = m_passed && matches;
    }

    // The media does not offer what the call needs, so the call is not made and does not fail the group.
    void skip(const std::string &name, const std::string &reason)
    {
        cliLog("[pipeline] " + name + " skipped: " + reason);
    }

    bool passed() const { return m_passed; }

private:
    bool m_passed{true};
};

// Video sink controls and statistics, all on the video source.
void validateVideoSink(PipelineChecks &checks, firebolt::rialto::IMediaPipeline &pipeline, int32_t videoSourceId)
{
    if (videoSourceId == 0)
    {
        checks.skip("video sink controls and statistics", "the media has no video source");
        return;
    }

    // Immediate output is set, read back, and put back so playback keeps its normal timing.
    checks.call("setImmediateOutput(true)", pipeline.setImmediateOutput(videoSourceId, true));
    bool immediateOutput = false;
    const auto getImmediateOutput = [&](bool &v) { return pipeline.getImmediateOutput(videoSourceId, v); };
    if (checks.call("getImmediateOutput()", readUntil(immediateOutput, getImmediateOutput, [](bool v) { return v; })))
    {
        checks.expect("immediate output", boolText(immediateOutput), "true", immediateOutput);
    }
    checks.call("setImmediateOutput(false)", pipeline.setImmediateOutput(videoSourceId, false));
    if (checks.call("getImmediateOutput()", readUntil(immediateOutput, getImmediateOutput, [](bool v) { return !v; })))
    {
        checks.expect("immediate output", boolText(immediateOutput), "false", !immediateOutput);
    }

    // There is no getter for this property, so only the calls are checked. It is turned off again afterwards.
    checks.call("setReportDecodeErrors(true)", pipeline.setReportDecodeErrors(videoSourceId, true));
    checks.call("setReportDecodeErrors(false)", pipeline.setReportDecodeErrors(videoSourceId, false));

    // Frames are being presented, so the rendered count has to be above zero. Dropped and queued frames
    // depend on the stream and the decoder, so they are logged and not judged.
    uint64_t renderedFrames = 0;
    uint64_t droppedFrames = 0;
    const auto getStats = [&](uint64_t &v) { return pipeline.getStats(videoSourceId, v, droppedFrames); };
    if (checks.call("getStats()", readUntil(renderedFrames, getStats, [](uint64_t v) { return v > 0U; })))
    {
        cliLog("[pipeline] stats: renderedFrames=" + std::to_string(renderedFrames) +
               ", droppedFrames=" + std::to_string(droppedFrames));
        checks.expect("rendered frames", std::to_string(renderedFrames), "> 0", renderedFrames > 0U);
    }
    uint32_t queuedFrames = 0U;
    if (checks.call("getQueuedFrames()", pipeline.getQueuedFrames(videoSourceId, queuedFrames)))
    {
        cliLog("[pipeline] queuedFrames=" + std::to_string(queuedFrames));
    }
}

std::vector<const char *> presentCodecs(const std::vector<std::pair<const char *, bool>> &codecs)
{
    std::vector<const char *> names;
    for (const auto &[name, present] : codecs)
    {
        if (present)
        {
            names.push_back(name);
        }
    }
    return names;
}

std::vector<const char *> codecNames(const firebolt::rialto::common::AudioDecoderCapability &entry)
{
    return presentCodecs({{"pcm", entry.pcm.has_value()},
                          {"aac", entry.aac.has_value()},
                          {"mpeg-audio", entry.mpegAudio.has_value()},
                          {"mp3", entry.mp3.has_value()},
                          {"alac", entry.alac.has_value()},
                          {"sbc", entry.sbc.has_value()},
                          {"ac3", entry.dolbyAc3.has_value()},
                          {"ac4", entry.dolbyAc4.has_value()},
                          {"eac3", entry.dolbyEac3.has_value()},
                          {"truehd", entry.dolbyTruehd.has_value()},
                          {"flac", entry.flac.has_value()},
                          {"vorbis", entry.vorbis.has_value()},
                          {"opus", entry.opus.has_value()},
                          {"real-audio", entry.realAudio.has_value()},
                          {"usac", entry.usac.has_value()},
                          {"dts", entry.dts.has_value()},
                          {"avs", entry.avs.has_value()}});
}

std::vector<const char *> codecNames(const firebolt::rialto::common::VideoDecoderCapability &entry)
{
    const auto &codecs = entry.codecCapabilities;
    return presentCodecs({{"mpeg2", codecs.mpeg2.has_value()},
                          {"h264", codecs.h264.has_value()},
                          {"h265", codecs.h265.has_value()},
                          {"vp9", codecs.vp9.has_value()},
                          {"av1", codecs.av1.has_value()}});
}

template <typename T, typename = void> struct HasBaseProfile : std::false_type
{
};
template <typename T> struct HasBaseProfile<T, std::void_t<decltype(std::declval<T>().base)>> : std::true_type
{
};

template <typename Enum> std::string enumText(Enum value)
{
    return std::to_string(static_cast<int>(value));
}

std::string describe(const firebolt::rialto::common::AudioProfileCapability &profile)
{
    return "maxBitrate=" + std::to_string(profile.maxBitrateInBps) + "bps maxChannels=" +
           std::to_string(profile.maxChannels) + " maxSampleRate=" + std::to_string(profile.maxSampleRateInHz) +
           "Hz maxBitDepth=" + std::to_string(profile.maxBitDepth);
}

// Audio codecs carry either a single "base" profile or a map of profiles keyed by profile enum.
template <typename Codec> std::string describeAudioCodec(const Codec &codec)
{
    if constexpr (HasBaseProfile<Codec>::value)
    {
        return describe(codec.base);
    }
    else
    {
        std::string text;
        for (const auto &[profile, capability] : codec.profiles)
        {
            text += " [profile=" + enumText(profile) + " " + describe(capability) + "]";
        }
        return text.empty() ? std::string("<no profiles>") : text;
    }
}

// Video codecs carry a list of profiles and the dynamic ranges supported by the codec.
template <typename Codec> std::string describeVideoCodec(const Codec &codec)
{
    std::string text;
    for (const auto &profile : codec.profiles)
    {
        text += " [profile=" + enumText(profile.type) + " maxLevel=" + enumText(profile.maxLevel) +
                " maxBitrate=" + std::to_string(profile.maxBitrateInBps) + "bps]";
    }
    if (text.empty())
    {
        text = " <no profiles>";
    }
    text += " dynamicRanges:";
    for (const auto &range : codec.dynamicRanges)
    {
        text += " " + enumText(range);
    }
    if (codec.dynamicRanges.empty())
    {
        text += " <none>";
    }
    return text;
}

// Prints every value received from the server so that the decoder capabilities can be checked against the
// platform configuration. Enum values are printed as their numeric value in the Rialto headers.
void logDecoderEntry(const std::string &kind, std::size_t index,
                     const firebolt::rialto::common::AudioDecoderCapability &entry)
{
    const auto log = [&](const char *name, const auto &codec)
    {
        if (codec.has_value())
        {
            cliLog(kind + " decoder[" + std::to_string(index) + "] " + name + ": " + describeAudioCodec(*codec));
        }
    };
    log("pcm", entry.pcm);
    log("aac", entry.aac);
    log("mpeg-audio", entry.mpegAudio);
    log("mp3", entry.mp3);
    log("alac", entry.alac);
    log("sbc", entry.sbc);
    log("ac3", entry.dolbyAc3);
    log("ac4", entry.dolbyAc4);
    log("eac3", entry.dolbyEac3);
    log("truehd", entry.dolbyTruehd);
    log("flac", entry.flac);
    log("vorbis", entry.vorbis);
    log("opus", entry.opus);
    log("real-audio", entry.realAudio);
    log("usac", entry.usac);
    log("dts", entry.dts);
    log("avs", entry.avs);
}

void logDecoderEntry(const std::string &kind, std::size_t index,
                     const firebolt::rialto::common::VideoDecoderCapability &entry)
{
    const auto log = [&](const char *name, const auto &codec)
    {
        if (codec.has_value())
        {
            cliLog(kind + " decoder[" + std::to_string(index) + "] " + name + ":" + describeVideoCodec(*codec));
        }
    };
    const auto &codecs = entry.codecCapabilities;
    log("mpeg2", codecs.mpeg2);
    log("h264", codecs.h264);
    log("h265", codecs.h265);
    log("vp9", codecs.vp9);
    log("av1", codecs.av1);
}

// Rialto returns an empty list both when the IPC call fails and when the server has no decoder of that kind.
// Without a preloaded HFP config the server builds one entry per supported MIME type of the same kind, so an
// empty list fails only when the pipeline capabilities report MIME types of that kind.
template <typename DecoderCapabilities>
bool checkDecoderCapabilities(const std::string &kind, const DecoderCapabilities &capabilities, bool hasMimeTypes)
{
    const auto orNone = [](const std::string &value) { return value.empty() ? std::string("<none>") : value; };

    std::vector<std::string> codecs;
    for (const auto &entry : capabilities.capabilities)
    {
        for (const char *name : codecNames(entry))
        {
            if (std::find(codecs.begin(), codecs.end(), name) == codecs.end())
            {
                codecs.emplace_back(name);
            }
        }
    }
    std::string codecText;
    for (const auto &codec : codecs)
    {
        codecText += " " + codec;
    }

    cliLog(kind + " decoder capabilities: interfaceVersion=" + orNone(capabilities.interfaceVersion) +
           ", schemaVersion=" + orNone(capabilities.schemaVersion) +
           ", entries=" + std::to_string(capabilities.capabilities.size()) +
           ", codecs:" + (codecText.empty() ? std::string(" <none>") : codecText));
    for (std::size_t i = 0; i < capabilities.capabilities.size(); ++i)
    {
        logDecoderEntry(kind, i, capabilities.capabilities[i]);
    }

    if (capabilities.capabilities.empty() && hasMimeTypes)
    {
        std::string lowerKind = kind;
        lowerKind[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(lowerKind[0])));
        cliLog("IMediaCapabilities::getSupported" + kind +
               "Capabilities() returned no decoders, but the pipeline capabilities report " + lowerKind +
               " MIME types");
        return false;
    }
    return true;
}

} // namespace

bool validatePipelineBeforePlay(firebolt::rialto::IMediaPipeline &pipeline,
                                const rialto_refplayer::PipelineSources &sources)
{
    PipelineChecks checks;
    checks.call("setMetricSubscription()",
                pipeline.setMetricSubscription({firebolt::rialto::MetricType::VIDEO_FRAME_DROP,
                                                firebolt::rialto::MetricType::BUFFER_UNDERFLOW}));
    if (sources.videoWidth > 0 && sources.videoHeight > 0)
    {
        checks.call("setVideoWindow()", pipeline.setVideoWindow(0, 0, sources.videoWidth, sources.videoHeight));
    }
    else
    {
        checks.skip("setVideoWindow()", "video dimensions are unavailable");
    }
    // Sync off is documented as "must be set before the pipeline is PLAYING".
    checks.call("setSyncOff(false)", pipeline.setSyncOff(false));
    // Position 0 is the start the stream has anyway. A stop position of 0 would end the video segment at 0 and clip every frame.
    checks.call("setSourcePosition()", pipeline.setSourcePosition(sources.videoSourceId, 0, false, 1.0,
                                                                  firebolt::rialto::kUndefinedPosition));
    // The pipeline is prerolled and paused at PREPARED, so this is where a frame can be rendered without playing.
    checks.call("renderFrame()", pipeline.renderFrame());
    return checks.passed();
}

bool validatePipelineWhilePlaying(firebolt::rialto::IMediaPipeline &pipeline,
                                  const rialto_refplayer::PipelineSources &sources, const ContractOptions &options)
{
    PipelineChecks checks;
    const double targetVolume = options.volume.value_or(kDefaultVolume);
    const bool hasAudio = sources.audioSourceId != 0;

    checks.call("setLowLatency(true)", pipeline.setLowLatency(true));
    // Low latency turns off audio decoding and a/v sync, so it is put back for the rest of playback.
    checks.call("setLowLatency(false)", pipeline.setLowLatency(false));

    checks.call("setPlaybackRate(1.0)", pipeline.setPlaybackRate(1.0));
    checks.call("getClient()", !pipeline.getClient().expired());

    checks.call("setSync(true)", pipeline.setSync(true));
    bool sync = false;
    if (checks.call("getSync()", readUntil(
                                     sync, [&](bool &v) { return pipeline.getSync(v); }, [](bool v) { return v; })))
    {
        checks.expect("sync", boolText(sync), "true", sync);
    }

    if (hasAudio)
    {
        // Mute is set, read back, and put back so the audio stays audible.
        checks.call("setMute(true)", pipeline.setMute(sources.audioSourceId, true));
        bool muted = false;
        const auto getMute = [&](bool &v) { return pipeline.getMute(sources.audioSourceId, v); };
        if (checks.call("getMute()", readUntil(muted, getMute, [](bool v) { return v; })))
        {
            checks.expect("mute", boolText(muted), "true", muted);
        }
        checks.call("setMute(false)", pipeline.setMute(sources.audioSourceId, false));
        if (checks.call("getMute()", readUntil(muted, getMute, [](bool v) { return !v; })))
        {
            checks.expect("mute", boolText(muted), "false", !muted);
        }

        // The getter reads the audio decoder, so the value is set on the audio source.
        checks.call("setStreamSyncMode(audio)", pipeline.setStreamSyncMode(sources.audioSourceId, kStreamSyncMode));
        int32_t streamSyncMode = -1;
        const auto getStreamSyncMode = [&](int32_t &v) { return pipeline.getStreamSyncMode(v); };
        if (checks.call("getStreamSyncMode()", readUntil(streamSyncMode, getStreamSyncMode,
                                                       [](int32_t v) { return v == kStreamSyncMode; })))
        {
            checks.expect("stream sync mode", std::to_string(streamSyncMode), std::to_string(kStreamSyncMode),
                          streamSyncMode == kStreamSyncMode);
        }
        checks.call("setStreamSyncMode(audio, default)",
                    pipeline.setStreamSyncMode(sources.audioSourceId, kDefaultStreamSyncMode));
        if (checks.call("getStreamSyncMode()", readUntil(streamSyncMode, getStreamSyncMode,
                                                       [](int32_t v) { return v == kDefaultStreamSyncMode; })))
        {
            checks.expect("stream sync mode", std::to_string(streamSyncMode),
                          std::to_string(kDefaultStreamSyncMode), streamSyncMode == kDefaultStreamSyncMode);
        }
    }
    else
    {
        checks.skip("mute and stream sync mode", "the media has no audio source");
    }

    checks.call("setVolume()", pipeline.setVolume(targetVolume));
    double volume = 0.0;
    if (checks.call("getVolume()",
                    readUntil(
                        volume, [&](double &v) { return pipeline.getVolume(v); },
                        [&](double v) { return std::fabs(v - targetVolume) <= kVolumeTolerance; })))
    {
        checks.expect("volume", std::to_string(volume), std::to_string(targetVolume),
                      std::fabs(volume - targetVolume) <= kVolumeTolerance);
    }

    validateVideoSink(checks, pipeline, sources.videoSourceId);

    if (sources.audioSourceId != 0)
    {
        int64_t positionNs = 0;
        if (checks.call("getPosition() for processAudioGap", pipeline.getPosition(positionNs)))
        {
            checks.call("processAudioGap()", pipeline.processAudioGap(positionNs, 1, 0, sources.audioAac));
        }
    }
    else
    {
        checks.skip("processAudioGap()", "the media has no audio source");
    }

    if (sources.videoSourceId != 0)
    {
        firebolt::rialto::VideoFrameCounters counters{};
        const bool gotCounters = pipeline.getFrameCounters(sources.videoSourceId, counters);
        if (checks.call("getFrameCounters()", gotCounters))
        {
            cliLog("[pipeline] frame counters: rendered=" + std::to_string(counters.renderedFrames) +
                   ", dropped=" + std::to_string(counters.droppedFrames) +
                   ", corrupted=" + std::to_string(counters.corruptedFrames));
        }
    }

    if (sources.videoSourceId != 0)
    {
        bool async = false;
        checks.call("flush(video)", pipeline.flush(sources.videoSourceId, false, async));
        cliLog("[pipeline] flush(video) async=" + std::string(boolText(async)));
    }
    else
    {
        checks.skip("flush()", "the media has no video source");
    }

    checks.skip("switchSource()", "replacing the active source requires a matching feeder and demuxer");
    checks.skip("text track identifier and subtitle offset", "the media has no subtitle source");

    int64_t durationNs = 0;
    if (checks.call("getDuration()", pipeline.getDuration(durationNs)))
    {
        const bool matches = sources.durationNs <= 0 || durationNs == sources.durationNs;
        checks.expect("duration", std::to_string(durationNs) + " ns",
                      std::to_string(sources.durationNs) + " ns", matches);
    }

    checks.call("setBufferingLimit()", pipeline.setBufferingLimit(kBufferingLimitMs));
    uint32_t bufferingMs = 0U;
    if (checks.call("getBufferingLimit()",
                    readUntil(
                        bufferingMs, [&](uint32_t &v) { return pipeline.getBufferingLimit(v); },
                        [](uint32_t v) { return v == kBufferingLimitMs; })))
    {
        checks.expect("buffering limit", std::to_string(bufferingMs), std::to_string(kBufferingLimitMs),
                      bufferingMs == kBufferingLimitMs);
    }
    checks.call("setUseBuffering()", pipeline.setUseBuffering(true));
    bool useBuffering = false;
    if (checks.call("getUseBuffering()",
                    readUntil(
                        useBuffering, [&](bool &v) { return pipeline.getUseBuffering(v); },
                        [](bool v) { return v; })))
    {
        checks.expect("use buffering", boolText(useBuffering), "true", useBuffering);
    }

    int64_t firstPositionNs = 0;
    if (checks.call("getPosition()", pipeline.getPosition(firstPositionNs)))
    {
        // Playing media moves, so the second reading has to be later than the first.
        int64_t secondPositionNs = 0;
        const auto getPosition = [&](int64_t &v) { return pipeline.getPosition(v); };
        if (checks.call("getPosition()", readUntil(secondPositionNs, getPosition, [&](int64_t v) {
                            return v > firstPositionNs;
                        })))
        {
            checks.expect("position", std::to_string(firstPositionNs) + " ns, then " +
                                          std::to_string(secondPositionNs) + " ns",
                          "advancing", secondPositionNs > firstPositionNs);
        }
    }

    return checks.passed();
}

bool validateCapabilities(const ContractOptions &options)
{
    const auto logMimeTypes = [](const std::string &source, const std::vector<std::string> &mimeTypes)
    {
        std::string message = source + " MIME types:";
        if (mimeTypes.empty())
        {
            message += " <none>";
        }
        else
        {
            for (const auto &mimeType : mimeTypes)
            {
                message += " " + mimeType;
            }
        }
        cliLog(message);
    };

    auto capsFactory = firebolt::rialto::IMediaPipelineCapabilitiesFactory::createFactory();
    if (!capsFactory)
    {
        cliLog("IMediaPipelineCapabilitiesFactory::createFactory() returned null");
        return false;
    }

    auto caps = capsFactory->createMediaPipelineCapabilities();
    if (!caps)
    {
        cliLog("createMediaPipelineCapabilities() returned null");
        return false;
    }

    const auto videoMimeTypes = caps->getSupportedMimeTypes(firebolt::rialto::MediaSourceType::VIDEO);
    const auto audioMimeTypes = caps->getSupportedMimeTypes(firebolt::rialto::MediaSourceType::AUDIO);
    logMimeTypes("Video", videoMimeTypes);
    logMimeTypes("Audio", audioMimeTypes);
    bool supported = caps->isMimeTypeSupported(options.mimeType);
    const auto props = caps->getSupportedProperties(firebolt::rialto::MediaSourceType::VIDEO,
                                                   {"volume", "mute", "low-latency"});
    bool isVideoMaster = false;
    if (!caps->isVideoMaster(isVideoMaster))
    {
        cliLog("IMediaPipelineCapabilities::isVideoMaster() returned false");
        return false;
    }

    cliLog("Media pipeline capabilities: supported=" + std::string(supported ? "true" : "false") +
           ", properties=" + std::to_string(props.size()) +
           ", isVideoMaster=" + std::string(isVideoMaster ? "true" : "false"));

    auto keySystemFactory = firebolt::rialto::IMediaKeysCapabilitiesFactory::createFactory();
    if (!keySystemFactory)
    {
        cliLog("IMediaKeysCapabilitiesFactory::createFactory() returned null");
        return false;
    }

    auto keyCaps = keySystemFactory->getMediaKeysCapabilities();
    if (!keyCaps)
    {
        cliLog("getMediaKeysCapabilities() returned null");
        return false;
    }

    const auto keySystems = keyCaps->getSupportedKeySystems();
    cliLog("Key systems supported: " + std::to_string(keySystems.size()));
    bool keyCapsPassed = true;
    for (const auto &keySystem : keySystems)
    {
        const bool supported = keyCaps->supportsKeySystem(keySystem);
        std::string version;
        const bool gotVersion = keyCaps->getSupportedKeySystemVersion(keySystem, version);
        const bool serverCertificateSupported = keyCaps->isServerCertificateSupported(keySystem);
        std::vector<std::string> robustnessLevels;
        const bool gotRobustness = keyCaps->getSupportedRobustnessLevels(keySystem, robustnessLevels);
        cliLog("Key system " + keySystem + ": supported=" + boolText(supported) +
               ", version=" + (gotVersion ? version : std::string("<unavailable>")) +
               ", serverCertificate=" + boolText(serverCertificateSupported) +
               ", robustnessLevels=" + std::to_string(robustnessLevels.size()));
        keyCapsPassed = keyCapsPassed && supported && gotVersion && gotRobustness;
    }

    auto mediaCapsFactory = firebolt::rialto::IMediaCapabilitiesFactory::createFactory();
    if (!mediaCapsFactory)
    {
        cliLog("IMediaCapabilitiesFactory::createFactory() returned null");
        return false;
    }

    auto mediaCaps = mediaCapsFactory->createMediaCapabilities();
    if (!mediaCaps)
    {
        cliLog("createMediaCapabilities() returned null");
        return false;
    }

    // Both lists are checked so that a failure in one does not hide the other.
    const bool audioPassed =
        checkDecoderCapabilities("Audio", mediaCaps->getSupportedAudioCapabilities(), !audioMimeTypes.empty());
    const bool videoPassed =
        checkDecoderCapabilities("Video", mediaCaps->getSupportedVideoCapabilities(), !videoMimeTypes.empty());
    return audioPassed && videoPassed && keyCapsPassed;
}

bool validateWebAudio(const ContractOptions &options)
{
    const auto probe = std::make_shared<RawProbe>();
    if (!probe->createWebAudio(options.priority))
    {
        cliLog("Web audio player not created");
        return false;
    }
    auto &player = *probe->webAudioPlayer;

    uint32_t preferredFrames = 0;
    uint32_t maximumFrames = 0;
    bool supportDeferredPlay = false;
    if (!player.getDeviceInfo(preferredFrames, maximumFrames, supportDeferredPlay))
    {
        cliLog("IWebAudioPlayer::getDeviceInfo() returned false");
        return false;
    }
    cliLog("WebAudio device info: preferredFrames=" + std::to_string(preferredFrames) + ", maximumFrames=" +
           std::to_string(maximumFrames) +
           ", supportDeferredPlay=" + std::string(supportDeferredPlay ? "true" : "false"));

    if (!player.play())
    {
        cliLog("IWebAudioPlayer::play() returned false");
        return false;
    }
    if (!probe->waitForWebAudioState(firebolt::rialto::WebAudioPlayerState::PLAYING, kSettleTimeout))
    {
        cliLog("IWebAudioPlayer did not notify PLAYING");
        return false;
    }

    double volume = 0.0;
    if (!player.setVolume(0.3) || !player.getVolume(volume))
    {
        cliLog("IWebAudioPlayer volume operations returned false");
        return false;
    }
    if (std::fabs(volume - 0.3) > kVolumeTolerance)
    {
        cliLog("IWebAudioPlayer::getVolume() read back " + std::to_string(volume) + ", expected 0.300000");
        return false;
    }

    uint32_t availableFrames = 0;
    std::shared_ptr<firebolt::rialto::WebAudioShmInfo> shmInfo = std::make_shared<firebolt::rialto::WebAudioShmInfo>();
    if (!player.getBufferAvailable(availableFrames, shmInfo))
    {
        cliLog("IWebAudioPlayer::getBufferAvailable() returned false");
        return false;
    }

    const uint32_t bytesPerFrame = kWebAudioChannels * (kWebAudioSampleSize / 8U);
    if (availableFrames > 0)
    {
        std::vector<uint8_t> audioData(availableFrames * bytesPerFrame, 0);
        if (!player.writeBuffer(availableFrames, audioData.data()))
        {
            cliLog("IWebAudioPlayer::writeBuffer() returned false");
            return false;
        }
    }

    uint32_t bufferDelayFrames = 0;
    if (!player.getBufferDelay(bufferDelayFrames))
    {
        cliLog("IWebAudioPlayer::getBufferDelay() returned false");
        return false;
    }
    cliLog("WebAudio buffer delay: " + std::to_string(bufferDelayFrames) + " frames");

    if (!player.pause() ||
        !probe->waitForWebAudioState(firebolt::rialto::WebAudioPlayerState::PAUSED, kSettleTimeout))
    {
        cliLog("IWebAudioPlayer::pause() did not reach PAUSED");
        return false;
    }
    if (!player.play() ||
        !probe->waitForWebAudioState(firebolt::rialto::WebAudioPlayerState::PLAYING, kSettleTimeout))
    {
        cliLog("IWebAudioPlayer resume did not reach PLAYING");
        return false;
    }
    if (!player.setEos())
    {
        cliLog("IWebAudioPlayer::setEos() returned false");
        return false;
    }
    if (!probe->waitForWebAudioState(firebolt::rialto::WebAudioPlayerState::END_OF_STREAM, kSettleTimeout))
    {
        cliLog("IWebAudioPlayer did not notify END_OF_STREAM");
        return false;
    }

    return true;
}

bool validateLogging()
{
    auto logFactory = firebolt::rialto::IClientLogControlFactory::createFactory();
    if (!logFactory)
    {
        cliLog("IClientLogControlFactory::createFactory() returned null");
        return false;
    }

    auto &logControl = logFactory->createClientLogControl();
    class ConsoleLogHandler final : public firebolt::rialto::IClientLogHandler
    {
    public:
        void log(Level level, const std::string &file, int line, const std::string &function,
                 const std::string &message) override
        {
            (void)level;
            (void)file;
            (void)line;
            (void)function;
            (void)message;
        }
    };

    const auto handler = std::make_shared<ConsoleLogHandler>();
    if (!logControl.registerLogHandler(handler, false))
    {
        cliLog("IClientLogControl::registerLogHandler() returned false");
        return false;
    }

    cliLog("Logging handler registered successfully");
    return true;
}

} // namespace rialto_refplayer_cli
