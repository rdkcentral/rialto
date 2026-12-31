// Mock of the Rialto public media capabilities interface. The decoder capability types mirror
// AudioDecoderCapabilities.h and VideoDecoderCapabilities.h from Rialto v1.0.0, except the unused
// AudioCodec and DecoderCapabilitiesStatus enums. Mock mode only.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace firebolt::rialto::common
{

enum class AacProfile
{
    LC,
    HE_V1,
    HE_V2,
    ELD,
    X_HE
};

enum class DolbyAc3Profile
{
    STANDARD
};

enum class RealAudioProfile
{
    RA8,
    RA10
};

enum class UsacProfile
{
    BASELINE,
    EXTENDED_HE_AAC
};

enum class DtsProfile
{
    CORE,
    HD_HRA,
    HD_MA
};

enum class AvsProfile
{
    AVS1_PART2,
    AVS2,
    AVS3
};

enum class DolbyEac3Profile
{
    PLUS,
    PLUS_JOC
};

enum class MpegAudioProfile
{
    LAYER_1,
    LAYER_2
};

struct AudioProfileCapability
{
    uint64_t maxBitrateInBps;
    uint32_t maxChannels;
    uint32_t maxSampleRateInHz;
    uint32_t maxBitDepth;
};

struct PcmCapability
{
    AudioProfileCapability base;
};

struct AacCapability
{
    std::map<AacProfile, AudioProfileCapability> profiles;
};

struct MpegAudioCapability
{
    std::map<MpegAudioProfile, AudioProfileCapability> profiles;
};

struct Mp3Capability
{
    AudioProfileCapability base;
};

struct AlacCapability
{
    AudioProfileCapability base;
};

struct SbcCapability
{
    AudioProfileCapability base;
};

struct DolbyAc3Capability
{
    std::map<DolbyAc3Profile, AudioProfileCapability> profiles;
};

struct DolbyAc4Capability
{
    AudioProfileCapability base;
};

struct DolbyTruehdCapability
{
    AudioProfileCapability base;
};

struct FlacCapability
{
    AudioProfileCapability base;
};

struct VorbisCapability
{
    AudioProfileCapability base;
};

struct OpusCapability
{
    AudioProfileCapability base;
};

struct RealAudioCapability
{
    std::map<RealAudioProfile, AudioProfileCapability> profiles;
};

struct UsacCapability
{
    std::map<UsacProfile, AudioProfileCapability> profiles;
};

struct DtsCapability
{
    std::map<DtsProfile, AudioProfileCapability> profiles;
};

struct AvsCapability
{
    std::map<AvsProfile, AudioProfileCapability> profiles;
};

struct DolbyEac3Capability
{
    std::map<DolbyEac3Profile, AudioProfileCapability> profiles;
};

struct AudioDecoderCapability
{
    std::optional<PcmCapability> pcm;
    std::optional<AacCapability> aac;
    std::optional<MpegAudioCapability> mpegAudio;
    std::optional<Mp3Capability> mp3;
    std::optional<AlacCapability> alac;
    std::optional<SbcCapability> sbc;
    std::optional<DolbyAc3Capability> dolbyAc3;
    std::optional<DolbyAc4Capability> dolbyAc4;
    std::optional<DolbyEac3Capability> dolbyEac3;
    std::optional<DolbyTruehdCapability> dolbyTruehd;
    std::optional<FlacCapability> flac;
    std::optional<VorbisCapability> vorbis;
    std::optional<OpusCapability> opus;
    std::optional<RealAudioCapability> realAudio;
    std::optional<UsacCapability> usac;
    std::optional<DtsCapability> dts;
    std::optional<AvsCapability> avs;
};

struct AudioDecoderCapabilities
{
    std::string interfaceVersion;
    std::string schemaVersion;
    std::vector<AudioDecoderCapability> capabilities;
};

enum class DynamicRange
{
    SDR,
    HLG,
    HDR10,
    HDR10PLUS,
    DOLBY_VISION
};

enum class Mpeg2ProfileType
{
    MPEG2_MAIN,
    MPEG2_SIMPLE
};

enum class Mpeg2Level
{
    MPEG2_LEVEL_LOW,
    MPEG2_LEVEL_MAIN,
    MPEG2_LEVEL_HIGH
};

enum class H264ProfileType
{
    H264_BASELINE,
    H264_MAIN,
    H264_HIGH
};

enum class H264Level
{
    H264_LEVEL_3,
    H264_LEVEL_3_1,
    H264_LEVEL_4,
    H264_LEVEL_4_1,
    H264_LEVEL_5,
    H264_LEVEL_5_1,
    H264_LEVEL_5_2
};

enum class H265ProfileType
{
    H265_MAIN,
    H265_MAIN_10,
    H265_MAIN_10_HDR10
};

enum class H265Level
{
    H265_LEVEL_4,
    H265_LEVEL_4_1,
    H265_LEVEL_5,
    H265_LEVEL_5_1,
    H265_LEVEL_5_2,
    H265_LEVEL_6,
    H265_LEVEL_6_1,
    H265_LEVEL_6_2
};

enum class Vp9ProfileType
{
    VP9_PROFILE_0,
    VP9_PROFILE_1,
    VP9_PROFILE_2,
    VP9_PROFILE_3
};

enum class Vp9Level
{
    VP9_LEVEL_1,
    VP9_LEVEL_1_1,
    VP9_LEVEL_2,
    VP9_LEVEL_2_1,
    VP9_LEVEL_3,
    VP9_LEVEL_3_1,
    VP9_LEVEL_4,
    VP9_LEVEL_4_1,
    VP9_LEVEL_5,
    VP9_LEVEL_5_1,
    VP9_LEVEL_5_2,
    VP9_LEVEL_6,
    VP9_LEVEL_6_1,
    VP9_LEVEL_6_2
};

enum class Av1ProfileType
{
    AV1_MAIN,
    AV1_HIGH
};

enum class Av1Level
{
    AV1_LEVEL_4_0,
    AV1_LEVEL_4_1,
    AV1_LEVEL_5_0,
    AV1_LEVEL_5_1,
    AV1_LEVEL_5_2,
    AV1_LEVEL_6_0,
    AV1_LEVEL_6_1,
    AV1_LEVEL_6_2
};

struct Mpeg2Profile
{
    Mpeg2ProfileType type;
    Mpeg2Level maxLevel;
    uint64_t maxBitrateInBps;
};

struct H264Profile
{
    H264ProfileType type;
    H264Level maxLevel;
    uint64_t maxBitrateInBps;
};

struct H265Profile
{
    H265ProfileType type;
    H265Level maxLevel;
    uint64_t maxBitrateInBps;
};

struct Vp9Profile
{
    Vp9ProfileType type;
    Vp9Level maxLevel;
    uint64_t maxBitrateInBps;
};

struct Av1Profile
{
    Av1ProfileType type;
    Av1Level maxLevel;
    uint64_t maxBitrateInBps;
};

struct Mpeg2CodecCapability
{
    std::vector<Mpeg2Profile> profiles;
    std::vector<DynamicRange> dynamicRanges;
};

struct H264CodecCapability
{
    std::vector<H264Profile> profiles;
    std::vector<DynamicRange> dynamicRanges;
};

struct H265CodecCapability
{
    std::vector<H265Profile> profiles;
    std::vector<DynamicRange> dynamicRanges;
};

struct Vp9CodecCapability
{
    std::vector<Vp9Profile> profiles;
    std::vector<DynamicRange> dynamicRanges;
};

struct Av1CodecCapability
{
    std::vector<Av1Profile> profiles;
    std::vector<DynamicRange> dynamicRanges;
};

struct VideoCodecCapabilities
{
    std::optional<Mpeg2CodecCapability> mpeg2;
    std::optional<H264CodecCapability> h264;
    std::optional<H265CodecCapability> h265;
    std::optional<Vp9CodecCapability> vp9;
    std::optional<Av1CodecCapability> av1;
};

struct VideoDecoderCapability
{
    VideoCodecCapabilities codecCapabilities;
};

struct VideoDecoderCapabilities
{
    std::string interfaceVersion;
    std::string schemaVersion;
    std::vector<VideoDecoderCapability> capabilities;
};

} // namespace firebolt::rialto::common

namespace firebolt::rialto
{

class IMediaCapabilities
{
public:
    virtual ~IMediaCapabilities() = default;
    virtual common::AudioDecoderCapabilities getSupportedAudioCapabilities() = 0;
    virtual common::VideoDecoderCapabilities getSupportedVideoCapabilities() = 0;
};

// The defaults match the MIME types of the mock pipeline capabilities: audio/mp4 (AAC) and video/mp4 (H.264).
inline common::AudioDecoderCapabilities defaultMockAudioCapabilities()
{
    common::AudioDecoderCapability entry;
    entry.aac = common::AacCapability{{{common::AacProfile::LC, {576000, 2, 48000, 16}}}};
    return {"", "", {entry}};
}

inline common::VideoDecoderCapabilities defaultMockVideoCapabilities()
{
    common::VideoDecoderCapability entry;
    entry.codecCapabilities.h264 = common::H264CodecCapability{
        {{common::H264ProfileType::H264_HIGH, common::H264Level::H264_LEVEL_4_1, 20000000}},
        {common::DynamicRange::SDR}};
    return {"", "", {entry}};
}

// What the mock answers. Tests change it before creating the capabilities object and reset it afterwards.
struct MockMediaCapabilitiesScript
{
    bool factoryAvailable{true};
    bool objectAvailable{true};
    common::AudioDecoderCapabilities audio{defaultMockAudioCapabilities()};
    common::VideoDecoderCapabilities video{defaultMockVideoCapabilities()};
};

inline MockMediaCapabilitiesScript g_mockMediaCapabilities;

inline void resetMockMediaCapabilities()
{
    g_mockMediaCapabilities = MockMediaCapabilitiesScript{};
}

class MockMediaCapabilities final : public IMediaCapabilities
{
public:
    common::AudioDecoderCapabilities getSupportedAudioCapabilities() override { return g_mockMediaCapabilities.audio; }
    common::VideoDecoderCapabilities getSupportedVideoCapabilities() override { return g_mockMediaCapabilities.video; }
};

class IMediaCapabilitiesFactory
{
public:
    virtual ~IMediaCapabilitiesFactory() = default;
    static std::shared_ptr<IMediaCapabilitiesFactory> createFactory();
    virtual std::unique_ptr<IMediaCapabilities> createMediaCapabilities() const = 0;
};

class MockMediaCapabilitiesFactory final : public IMediaCapabilitiesFactory
{
public:
    std::unique_ptr<IMediaCapabilities> createMediaCapabilities() const override
    {
        if (!g_mockMediaCapabilities.objectAvailable)
        {
            return nullptr;
        }
        return std::make_unique<MockMediaCapabilities>();
    }
};

inline std::shared_ptr<IMediaCapabilitiesFactory> IMediaCapabilitiesFactory::createFactory()
{
    if (!g_mockMediaCapabilities.factoryAvailable)
    {
        return nullptr;
    }
    return std::make_shared<MockMediaCapabilitiesFactory>();
}

} // namespace firebolt::rialto
