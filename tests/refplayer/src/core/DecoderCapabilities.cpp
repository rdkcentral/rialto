#include "DecoderCapabilities.h"

#include "IMediaCapabilities.h"

#include <cstdio>
#include <utility>
#include <vector>

namespace rialto_refplayer
{
namespace
{

namespace common = firebolt::rialto::common;

// Object members in output order. Each value is already JSON.
using Fields = std::vector<std::pair<std::string, std::string>>;

std::string quoted(const std::string &value)
{
    std::string out = "\"";
    for (const char c : value)
    {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += c;
        }
        else if (byte < 0x20)
        {
            char escaped[7];
            std::snprintf(escaped, sizeof(escaped), "\\u%04x", byte);
            out += escaped;
        }
        else
        {
            out += c;
        }
    }
    return out + '"';
}

std::string object(const Fields &fields)
{
    std::string out = "{";
    for (const auto &[key, value] : fields)
    {
        if (out.size() > 1)
        {
            out += ',';
        }
        out += quoted(key) + ':' + value;
    }
    return out + '}';
}

std::string array(const std::vector<std::string> &items)
{
    std::string out = "[";
    for (const auto &item : items)
    {
        if (out.size() > 1)
        {
            out += ',';
        }
        out += item;
    }
    return out + ']';
}

// The JSON string is the enumerator's name in the Rialto header.
#define RR_ENUM_NAME(Enum, Value) \
    case common::Enum::Value:     \
        return #Value

const char *enumName(common::AacProfile value)
{
    switch (value)
    {
        RR_ENUM_NAME(AacProfile, LC);
        RR_ENUM_NAME(AacProfile, HE_V1);
        RR_ENUM_NAME(AacProfile, HE_V2);
        RR_ENUM_NAME(AacProfile, ELD);
        RR_ENUM_NAME(AacProfile, X_HE);
    }
    return "UNKNOWN";
}

const char *enumName(common::DolbyAc3Profile value)
{
    switch (value)
    {
        RR_ENUM_NAME(DolbyAc3Profile, STANDARD);
    }
    return "UNKNOWN";
}

const char *enumName(common::RealAudioProfile value)
{
    switch (value)
    {
        RR_ENUM_NAME(RealAudioProfile, RA8);
        RR_ENUM_NAME(RealAudioProfile, RA10);
    }
    return "UNKNOWN";
}

const char *enumName(common::UsacProfile value)
{
    switch (value)
    {
        RR_ENUM_NAME(UsacProfile, BASELINE);
        RR_ENUM_NAME(UsacProfile, EXTENDED_HE_AAC);
    }
    return "UNKNOWN";
}

const char *enumName(common::DtsProfile value)
{
    switch (value)
    {
        RR_ENUM_NAME(DtsProfile, CORE);
        RR_ENUM_NAME(DtsProfile, HD_HRA);
        RR_ENUM_NAME(DtsProfile, HD_MA);
    }
    return "UNKNOWN";
}

const char *enumName(common::AvsProfile value)
{
    switch (value)
    {
        RR_ENUM_NAME(AvsProfile, AVS1_PART2);
        RR_ENUM_NAME(AvsProfile, AVS2);
        RR_ENUM_NAME(AvsProfile, AVS3);
    }
    return "UNKNOWN";
}

const char *enumName(common::DolbyEac3Profile value)
{
    switch (value)
    {
        RR_ENUM_NAME(DolbyEac3Profile, PLUS);
        RR_ENUM_NAME(DolbyEac3Profile, PLUS_JOC);
    }
    return "UNKNOWN";
}

const char *enumName(common::MpegAudioProfile value)
{
    switch (value)
    {
        RR_ENUM_NAME(MpegAudioProfile, LAYER_1);
        RR_ENUM_NAME(MpegAudioProfile, LAYER_2);
    }
    return "UNKNOWN";
}

const char *enumName(common::DynamicRange value)
{
    switch (value)
    {
        RR_ENUM_NAME(DynamicRange, SDR);
        RR_ENUM_NAME(DynamicRange, HLG);
        RR_ENUM_NAME(DynamicRange, HDR10);
        RR_ENUM_NAME(DynamicRange, HDR10PLUS);
        RR_ENUM_NAME(DynamicRange, DOLBY_VISION);
    }
    return "UNKNOWN";
}

const char *enumName(common::Mpeg2ProfileType value)
{
    switch (value)
    {
        RR_ENUM_NAME(Mpeg2ProfileType, MPEG2_MAIN);
        RR_ENUM_NAME(Mpeg2ProfileType, MPEG2_SIMPLE);
    }
    return "UNKNOWN";
}

const char *enumName(common::Mpeg2Level value)
{
    switch (value)
    {
        RR_ENUM_NAME(Mpeg2Level, MPEG2_LEVEL_LOW);
        RR_ENUM_NAME(Mpeg2Level, MPEG2_LEVEL_MAIN);
        RR_ENUM_NAME(Mpeg2Level, MPEG2_LEVEL_HIGH);
    }
    return "UNKNOWN";
}

const char *enumName(common::H264ProfileType value)
{
    switch (value)
    {
        RR_ENUM_NAME(H264ProfileType, H264_BASELINE);
        RR_ENUM_NAME(H264ProfileType, H264_MAIN);
        RR_ENUM_NAME(H264ProfileType, H264_HIGH);
    }
    return "UNKNOWN";
}

const char *enumName(common::H264Level value)
{
    switch (value)
    {
        RR_ENUM_NAME(H264Level, H264_LEVEL_3);
        RR_ENUM_NAME(H264Level, H264_LEVEL_3_1);
        RR_ENUM_NAME(H264Level, H264_LEVEL_4);
        RR_ENUM_NAME(H264Level, H264_LEVEL_4_1);
        RR_ENUM_NAME(H264Level, H264_LEVEL_5);
        RR_ENUM_NAME(H264Level, H264_LEVEL_5_1);
        RR_ENUM_NAME(H264Level, H264_LEVEL_5_2);
    }
    return "UNKNOWN";
}

const char *enumName(common::H265ProfileType value)
{
    switch (value)
    {
        RR_ENUM_NAME(H265ProfileType, H265_MAIN);
        RR_ENUM_NAME(H265ProfileType, H265_MAIN_10);
        RR_ENUM_NAME(H265ProfileType, H265_MAIN_10_HDR10);
    }
    return "UNKNOWN";
}

const char *enumName(common::H265Level value)
{
    switch (value)
    {
        RR_ENUM_NAME(H265Level, H265_LEVEL_4);
        RR_ENUM_NAME(H265Level, H265_LEVEL_4_1);
        RR_ENUM_NAME(H265Level, H265_LEVEL_5);
        RR_ENUM_NAME(H265Level, H265_LEVEL_5_1);
        RR_ENUM_NAME(H265Level, H265_LEVEL_5_2);
        RR_ENUM_NAME(H265Level, H265_LEVEL_6);
        RR_ENUM_NAME(H265Level, H265_LEVEL_6_1);
        RR_ENUM_NAME(H265Level, H265_LEVEL_6_2);
    }
    return "UNKNOWN";
}

const char *enumName(common::Vp9ProfileType value)
{
    switch (value)
    {
        RR_ENUM_NAME(Vp9ProfileType, VP9_PROFILE_0);
        RR_ENUM_NAME(Vp9ProfileType, VP9_PROFILE_1);
        RR_ENUM_NAME(Vp9ProfileType, VP9_PROFILE_2);
        RR_ENUM_NAME(Vp9ProfileType, VP9_PROFILE_3);
    }
    return "UNKNOWN";
}

const char *enumName(common::Vp9Level value)
{
    switch (value)
    {
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_1);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_1_1);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_2);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_2_1);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_3);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_3_1);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_4);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_4_1);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_5);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_5_1);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_5_2);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_6);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_6_1);
        RR_ENUM_NAME(Vp9Level, VP9_LEVEL_6_2);
    }
    return "UNKNOWN";
}

const char *enumName(common::Av1ProfileType value)
{
    switch (value)
    {
        RR_ENUM_NAME(Av1ProfileType, AV1_MAIN);
        RR_ENUM_NAME(Av1ProfileType, AV1_HIGH);
    }
    return "UNKNOWN";
}

const char *enumName(common::Av1Level value)
{
    switch (value)
    {
        RR_ENUM_NAME(Av1Level, AV1_LEVEL_4_0);
        RR_ENUM_NAME(Av1Level, AV1_LEVEL_4_1);
        RR_ENUM_NAME(Av1Level, AV1_LEVEL_5_0);
        RR_ENUM_NAME(Av1Level, AV1_LEVEL_5_1);
        RR_ENUM_NAME(Av1Level, AV1_LEVEL_5_2);
        RR_ENUM_NAME(Av1Level, AV1_LEVEL_6_0);
        RR_ENUM_NAME(Av1Level, AV1_LEVEL_6_1);
        RR_ENUM_NAME(Av1Level, AV1_LEVEL_6_2);
    }
    return "UNKNOWN";
}

#undef RR_ENUM_NAME

std::string limitsJson(const common::AudioProfileCapability &limits)
{
    return object({{"maxBitrateInBps", std::to_string(limits.maxBitrateInBps)},
                   {"maxChannels", std::to_string(limits.maxChannels)},
                   {"maxSampleRateInHz", std::to_string(limits.maxSampleRateInHz)},
                   {"maxBitDepth", std::to_string(limits.maxBitDepth)}});
}

// Single-profile audio codec: {"base": {limits}}
template <typename Codec>
void addBaseCodec(Fields &fields, const char *key, const std::optional<Codec> &codec)
{
    if (!codec)
    {
        return;
    }
    fields.emplace_back(key, object({{"base", limitsJson(codec->base)}}));
}

// Audio codec with named profiles: {"profiles": {"<profile>": {limits}, ...}}
template <typename Codec>
void addProfileCodec(Fields &fields, const char *key, const std::optional<Codec> &codec)
{
    if (!codec)
    {
        return;
    }
    Fields profiles;
    for (const auto &[profile, limits] : codec->profiles)
    {
        profiles.emplace_back(enumName(profile), limitsJson(limits));
    }
    fields.emplace_back(key, object({{"profiles", object(profiles)}}));
}

// Video codec: {"profiles": [{"type", "maxLevel", "maxBitrateInBps"}, ...], "dynamicRanges": [...]}
template <typename Codec>
void addVideoCodec(Fields &fields, const char *key, const std::optional<Codec> &codec)
{
    if (!codec)
    {
        return;
    }
    std::vector<std::string> profiles;
    for (const auto &profile : codec->profiles)
    {
        profiles.push_back(object({{"type", quoted(enumName(profile.type))},
                                   {"maxLevel", quoted(enumName(profile.maxLevel))},
                                   {"maxBitrateInBps", std::to_string(profile.maxBitrateInBps)}}));
    }
    std::vector<std::string> ranges;
    for (const common::DynamicRange range : codec->dynamicRanges)
    {
        ranges.push_back(quoted(enumName(range)));
    }
    fields.emplace_back(key, object({{"profiles", array(profiles)}, {"dynamicRanges", array(ranges)}}));
}

std::string versionedList(const std::string &interfaceVersion, const std::string &schemaVersion,
                          const std::vector<std::string> &entries)
{
    return object({{"interfaceVersion", quoted(interfaceVersion)},
                   {"schemaVersion", quoted(schemaVersion)},
                   {"capabilities", array(entries)}});
}

std::string toJson(const common::AudioDecoderCapabilities &capabilities)
{
    std::vector<std::string> entries;
    for (const auto &entry : capabilities.capabilities)
    {
        Fields codecs;
        addBaseCodec(codecs, "pcm", entry.pcm);
        addProfileCodec(codecs, "aac", entry.aac);
        addProfileCodec(codecs, "mpegAudio", entry.mpegAudio);
        addBaseCodec(codecs, "mp3", entry.mp3);
        addBaseCodec(codecs, "alac", entry.alac);
        addBaseCodec(codecs, "sbc", entry.sbc);
        addProfileCodec(codecs, "dolbyAc3", entry.dolbyAc3);
        addBaseCodec(codecs, "dolbyAc4", entry.dolbyAc4);
        addProfileCodec(codecs, "dolbyEac3", entry.dolbyEac3);
        addBaseCodec(codecs, "dolbyTruehd", entry.dolbyTruehd);
        addBaseCodec(codecs, "flac", entry.flac);
        addBaseCodec(codecs, "vorbis", entry.vorbis);
        addBaseCodec(codecs, "opus", entry.opus);
        addProfileCodec(codecs, "realAudio", entry.realAudio);
        addProfileCodec(codecs, "usac", entry.usac);
        addProfileCodec(codecs, "dts", entry.dts);
        addProfileCodec(codecs, "avs", entry.avs);
        entries.push_back(object(codecs));
    }
    return versionedList(capabilities.interfaceVersion, capabilities.schemaVersion, entries);
}

std::string toJson(const common::VideoDecoderCapabilities &capabilities)
{
    std::vector<std::string> entries;
    for (const auto &entry : capabilities.capabilities)
    {
        const auto &codecs = entry.codecCapabilities;
        Fields fields;
        addVideoCodec(fields, "mpeg2", codecs.mpeg2);
        addVideoCodec(fields, "h264", codecs.h264);
        addVideoCodec(fields, "h265", codecs.h265);
        addVideoCodec(fields, "vp9", codecs.vp9);
        addVideoCodec(fields, "av1", codecs.av1);
        entries.push_back(object({{"codecCapabilities", object(fields)}}));
    }
    return versionedList(capabilities.interfaceVersion, capabilities.schemaVersion, entries);
}

} // namespace

std::optional<DecoderCapabilitiesJson> fetchDecoderCapabilities(Logger &logger)
{
    const auto factory = firebolt::rialto::IMediaCapabilitiesFactory::createFactory();
    if (!factory)
    {
        logger.warning("IMediaCapabilitiesFactory::createFactory() returned null; decoder capabilities are unavailable");
        return std::nullopt;
    }
    const auto capabilities = factory->createMediaCapabilities();
    if (!capabilities)
    {
        logger.warning("IMediaCapabilitiesFactory::createMediaCapabilities() returned null; decoder capabilities are "
                       "unavailable");
        return std::nullopt;
    }

    const common::AudioDecoderCapabilities audio = capabilities->getSupportedAudioCapabilities();
    const common::VideoDecoderCapabilities video = capabilities->getSupportedVideoCapabilities();
    logger.info("Decoder capabilities: audio entries=" + std::to_string(audio.capabilities.size()) +
                ", video entries=" + std::to_string(video.capabilities.size()));
    return DecoderCapabilitiesJson{toJson(audio), toJson(video)};
}

} // namespace rialto_refplayer
