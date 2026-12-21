// Mock of the Rialto public media pipeline interface. Mirrors the subset of
// /usr/include/rialto/IMediaPipeline.h that the reference player calls. Mock mode only.
//
// MockMediaPipeline behaves like a minimal server. It answers each call with the
// notification a real server would send, on its own callback thread, so the
// library's threading is exercised: play() yields PLAYING, setPosition() yields
// SEEKING then SEEK_DONE, attached sources receive needData, and EOS arrives after
// the last sample is acknowledged. Counters record pipeline lifetime and feed traffic.
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace firebolt::rialto
{

constexpr uint64_t kUndefinedPosition{std::numeric_limits<uint64_t>::max()};

enum class MediaType
{
    UNKNOWN,
    MSE
};

enum class MediaSourceType
{
    UNKNOWN,
    AUDIO,
    VIDEO,
    SUBTITLE
};

enum class SourceConfigType
{
    UNKNOWN,
    AUDIO,
    VIDEO,
    VIDEO_DOLBY_VISION,
    SUBTITLE
};

enum class NetworkState
{
    UNKNOWN,
    IDLE,
    BUFFERING,
    BUFFERING_PROGRESS,
    BUFFERED,
    STALLED,
    FORMAT_ERROR,
    NETWORK_ERROR,
    DECODE_ERROR
};

enum class PlaybackState
{
    UNKNOWN,
    IDLE,
    PLAYING,
    PAUSED,
    SEEKING,
    SEEK_DONE,
    STOPPED,
    END_OF_STREAM,
    FAILURE
};

enum class PlaybackError
{
    UNKNOWN,
    DECRYPTION,
    OUTPUT_PROTECTION
};

enum class SegmentAlignment
{
    UNDEFINED,
    NAL,
    AU
};

enum class StreamFormat
{
    UNDEFINED,
    RAW,
    AVC,
    BYTE_STREAM,
    HVC1,
    HEV1
};

enum class CodecDataType
{
    UNDEFINED,
    BUFFER,
    STRING
};

enum class AddSegmentStatus
{
    OK,
    ERROR,
    NO_SPACE
};

enum class MediaSourceStatus
{
    OK,
    EOS,
    ERROR,
    NO_AVAILABLE_SAMPLES
};

struct VideoRequirements
{
    uint32_t maxWidth{1920};
    uint32_t maxHeight{1080};
};

struct CodecData
{
    std::vector<uint8_t> data;
    CodecDataType type{CodecDataType::UNDEFINED};
};

enum class Format
{
    S8, U8, S16LE, S16BE, U16LE, U16BE, S24_32LE, S24_32BE, U24_32LE, U24_32BE, S32LE, S32BE, U32LE, U32BE,
    S24LE, S24BE, U24LE, U24BE, S20LE, S20BE, U20LE, U20BE, S18LE, S18BE, U18LE, U18BE, F32LE, F32BE, F64LE, F64BE
};

enum class Layout
{
    INTERLEAVED,
    NON_INTERLEAVED
};

struct AudioConfig
{
    uint32_t numberOfChannels{0};
    uint32_t sampleRate{0};
    std::vector<uint8_t> codecSpecificConfig;
    std::optional<Format> format;
    std::optional<Layout> layout;
    std::optional<uint64_t> channelMask;
    std::vector<std::vector<uint8_t>> streamHeader;
    std::optional<bool> framed;
};

struct MediaPlayerShmInfo
{
    uint32_t maxMetadataBytes{0};
    uint32_t metadataOffset{0};
    uint32_t mediaDataOffset{0};
    uint32_t maxMediaBytes{0};
};

struct QosInfo
{
    uint64_t processed{0};
    uint64_t dropped{0};
};

struct PlaybackInfo
{
    int64_t currentPosition{-1};
    double volume{1.0};
};

struct VideoFrameCounters
{
    uint32_t size{sizeof(VideoFrameCounters)};
    uint64_t renderedFrames{0};
    uint64_t droppedFrames{0};
    uint64_t corruptedFrames{0};
};

enum class MetricType : uint32_t
{
    VIDEO_FRAME_DROP = 1,
    AUDIO_FRAME_DROP = 2,
    VIDEO_DECODE_ERROR = 3,
    AUDIO_DECODE_ERROR = 4,
    VIDEO_FRAME_REPEAT = 5,
    AUDIO_GAP = 6,
    BUFFER_UNDERFLOW = 7
};

enum class MetricPhase : uint32_t
{
    OCCURRENCE = 1,
    EPISODE_STARTED = 2,
    EPISODE_RESOLVED = 3
};

struct MetricEvent
{
    MetricType type{MetricType::VIDEO_FRAME_DROP};
    MetricPhase phase{MetricPhase::OCCURRENCE};
    int32_t sourceId{-1};
    std::optional<int64_t> presentationTimeStampNs;
    std::optional<uint64_t> count;
    std::optional<uint64_t> durationNs;
    uint64_t observedAtMonotonicNs{0};
    int64_t observedAtUnixNs{0};
};

class IMediaPipelineClient
{
public:
    virtual ~IMediaPipelineClient() = default;
    virtual void notifyDuration(int64_t duration) = 0;
    virtual void notifyPosition(int64_t position) = 0;
    virtual void notifyNativeSize(uint32_t width, uint32_t height, double aspect = 1.0) = 0;
    virtual void notifyNetworkState(NetworkState state) = 0;
    virtual void notifyPlaybackState(PlaybackState state) = 0;
    virtual void notifyVideoData(bool hasData) = 0;
    virtual void notifyAudioData(bool hasData) = 0;
    virtual void notifyNeedMediaData(int32_t sourceId, size_t frameCount, uint32_t needDataRequestId,
                                     const std::shared_ptr<MediaPlayerShmInfo> &shmInfo) = 0;
    virtual void notifyCancelNeedMediaData(int32_t sourceId) = 0;
    virtual void notifyQos(int32_t sourceId, const QosInfo &qosInfo) = 0;
    virtual void notifyBufferUnderflow(int32_t sourceId) = 0;
    virtual void notifyFirstFrameReceived(int32_t sourceId) = 0;
    virtual void notifyPlaybackError(int32_t sourceId, PlaybackError error) = 0;
    virtual void notifySourceFlushed(int32_t sourceId) = 0;
    virtual void notifyPlaybackInfo(const PlaybackInfo &playbackInfo) = 0;
    virtual void notifyMetric(const MetricEvent &metric) = 0;
};

class IMediaPipeline
{
public:
    class MediaSource
    {
    public:
        virtual ~MediaSource() = default;
        void setId(int32_t id) { m_id = id; }
        int32_t getId() const { return m_id; }
        virtual MediaSourceType getType() const { return MediaSourceType::UNKNOWN; }
        const std::string &getMimeType() const { return m_mimeType; }

    protected:
        MediaSource(SourceConfigType configType, const std::string &mimeType, bool hasDrm)
            : m_configType(configType), m_mimeType(mimeType), m_hasDrm(hasDrm)
        {
        }
        int32_t m_id{0};
        SourceConfigType m_configType{SourceConfigType::UNKNOWN};
        std::string m_mimeType;
        bool m_hasDrm{false};
    };

    class MediaSourceVideo : public MediaSource
    {
    public:
        MediaSourceVideo(const std::string &mimeType, bool hasDrm = true, int32_t width = 1920,
                         int32_t height = 1080, SegmentAlignment alignment = SegmentAlignment::UNDEFINED,
                         StreamFormat format = StreamFormat::UNDEFINED,
                         std::shared_ptr<CodecData> codecData = nullptr)
            : MediaSource(SourceConfigType::VIDEO, mimeType, hasDrm), m_width(width), m_height(height),
              m_alignment(alignment), m_format(format), m_codecData(std::move(codecData))
        {
        }
        MediaSourceType getType() const override { return MediaSourceType::VIDEO; }
        int32_t getWidth() const { return m_width; }
        int32_t getHeight() const { return m_height; }
        SegmentAlignment getSegmentAlignment() const { return m_alignment; }
        StreamFormat getStreamFormat() const { return m_format; }
        const std::shared_ptr<CodecData> &getCodecData() const { return m_codecData; }

    private:
        int32_t m_width{0};
        int32_t m_height{0};
        SegmentAlignment m_alignment{SegmentAlignment::UNDEFINED};
        StreamFormat m_format{StreamFormat::UNDEFINED};
        std::shared_ptr<CodecData> m_codecData;
    };

    class MediaSourceAudio : public MediaSource
    {
    public:
        MediaSourceAudio(const std::string &mimeType, bool hasDrm, const AudioConfig &config,
                         SegmentAlignment alignment = SegmentAlignment::UNDEFINED,
                         StreamFormat format = StreamFormat::UNDEFINED, std::shared_ptr<CodecData> codecData = nullptr)
            : MediaSource(SourceConfigType::AUDIO, mimeType, hasDrm), m_config(config), m_alignment(alignment),
              m_format(format), m_codecData(std::move(codecData))
        {
        }
        MediaSourceType getType() const override { return MediaSourceType::AUDIO; }
        const AudioConfig &getAudioConfig() const { return m_config; }
        SegmentAlignment getSegmentAlignment() const { return m_alignment; }
        StreamFormat getStreamFormat() const { return m_format; }
        const std::shared_ptr<CodecData> &getCodecData() const { return m_codecData; }

    private:
        AudioConfig m_config;
        SegmentAlignment m_alignment{SegmentAlignment::UNDEFINED};
        StreamFormat m_format{StreamFormat::UNDEFINED};
        std::shared_ptr<CodecData> m_codecData;
    };

    class MediaSourceSubtitle : public MediaSource
    {
    public:
        MediaSourceSubtitle(const std::string &mimeType, const std::string &textTrackIdentifier)
            : MediaSource(SourceConfigType::SUBTITLE, mimeType, false), m_textTrackIdentifier(textTrackIdentifier)
        {
        }
        MediaSourceType getType() const override { return MediaSourceType::SUBTITLE; }
        const std::string &getTextTrackIdentifier() const { return m_textTrackIdentifier; }

    private:
        std::string m_textTrackIdentifier;
    };

    class MediaSegment
    {
    public:
        virtual ~MediaSegment() = default;
        void setData(uint32_t size, uint8_t *data)
        {
            m_size = size;
            m_data = data;
        }
        void setSegmentAlignment(SegmentAlignment alignment) { m_alignment = alignment; }
        uint32_t size() const { return m_size; }

    protected:
        MediaSegment(int32_t sourceId, int64_t timestamp, int64_t duration)
            : m_sourceId(sourceId), m_timestamp(timestamp), m_duration(duration)
        {
        }
        int32_t m_sourceId{0};
        int64_t m_timestamp{0};
        int64_t m_duration{0};
        uint32_t m_size{0};
        uint8_t *m_data{nullptr};
        SegmentAlignment m_alignment{SegmentAlignment::UNDEFINED};
    };

    class MediaSegmentVideo : public MediaSegment
    {
    public:
        MediaSegmentVideo(int32_t sourceId, int64_t timestamp, int64_t duration, int32_t width, int32_t height)
            : MediaSegment(sourceId, timestamp, duration), m_width(width), m_height(height)
        {
        }

    private:
        int32_t m_width{0};
        int32_t m_height{0};
    };

    class MediaSegmentAudio : public MediaSegment
    {
    public:
        MediaSegmentAudio(int32_t sourceId, int64_t timestamp, int64_t duration, int32_t sampleRate,
                          int32_t channels)
            : MediaSegment(sourceId, timestamp, duration), m_sampleRate(sampleRate), m_channels(channels)
        {
        }

    private:
        int32_t m_sampleRate{0};
        int32_t m_channels{0};
    };

    virtual ~IMediaPipeline() = default;
    virtual std::weak_ptr<IMediaPipelineClient> getClient() = 0;
    virtual bool load(MediaType type, const std::string &mimeType, const std::string &url, bool isLive) = 0;
    virtual bool attachSource(const std::unique_ptr<MediaSource> &source) = 0;
    virtual bool removeSource(int32_t id) = 0;
    virtual bool allSourcesAttached() = 0;
    virtual bool play(bool &async) = 0;
    virtual bool pause() = 0;
    virtual bool stop() = 0;
    virtual bool setPlaybackRate(double rate) = 0;
    virtual bool setPosition(int64_t position) = 0;
    virtual bool getPosition(int64_t &position) = 0;
    virtual bool setVideoWindow(uint32_t x, uint32_t y, uint32_t width, uint32_t height) = 0;
    virtual bool setVolume(double targetVolume, uint32_t volumeDuration = 0, int easeType = 0) = 0;
    virtual bool getVolume(double &currentVolume) = 0;
    virtual bool setMute(int32_t sourceId, bool mute) = 0;
    virtual bool getMute(int32_t sourceId, bool &mute) = 0;
    virtual bool setTextTrackIdentifier(const std::string &textTrackIdentifier) = 0;
    virtual bool getTextTrackIdentifier(std::string &textTrackIdentifier) = 0;
    virtual bool setLowLatency(bool lowLatency) = 0;
    virtual bool setSync(bool sync) = 0;
    virtual bool getSync(bool &sync) = 0;
    virtual bool setSyncOff(bool syncOff) = 0;
    virtual bool setStreamSyncMode(int32_t sourceId, int32_t streamSyncMode) = 0;
    virtual bool getStreamSyncMode(int32_t &streamSyncMode) = 0;
    virtual bool flush(int32_t sourceId, bool resetTime, bool &async) = 0;
    virtual bool setSourcePosition(int32_t sourceId, int64_t position, bool resetTime = false,
                                   double appliedRate = 1.0, uint64_t stopPosition = 0ULL) = 0;
    virtual bool setSubtitleOffset(int32_t sourceId, int64_t position) = 0;
    virtual bool setBufferingLimit(uint32_t limitBufferingMs) = 0;
    virtual bool getBufferingLimit(uint32_t &limitBufferingMs) = 0;
    virtual bool setUseBuffering(bool useBuffering) = 0;
    virtual bool getUseBuffering(bool &useBuffering) = 0;
    virtual bool getDuration(int64_t &duration) = 0;
    virtual AddSegmentStatus addSegment(uint32_t needDataRequestId,
                                        const std::unique_ptr<MediaSegment> &segment) = 0;
    virtual bool haveData(MediaSourceStatus status, uint32_t needDataRequestId) = 0;
    virtual bool getStats(int32_t sourceId, uint64_t &renderedFrames, uint64_t &droppedFrames) = 0;
    virtual bool setImmediateOutput(int32_t sourceId, bool immediateOutput) = 0;
    virtual bool getImmediateOutput(int32_t sourceId, bool &immediateOutput) = 0;
    virtual bool setReportDecodeErrors(int32_t sourceId, bool reportDecodeErrors) = 0;
    virtual bool setMetricSubscription(const std::vector<MetricType> &types) = 0;
    virtual bool getQueuedFrames(int32_t sourceId, uint32_t &queuedFrames) = 0;
    virtual bool getFrameCounters(int32_t sourceId, VideoFrameCounters &out) const = 0;
    virtual bool processAudioGap(int64_t position, uint32_t duration, int64_t discontinuityGap, bool audioAac) = 0;
    virtual bool switchSource(const std::unique_ptr<MediaSource> &source) = 0;
    virtual bool renderFrame() = 0;
};

// Test-visible counters for the scripted server. Mock mode only.
struct MockPipelineCounters
{
    std::atomic<int> livePipelines{0};
    std::atomic<int> segmentsAccepted{0};
    std::atomic<int> eosAcknowledged{0};
    std::atomic<int> stopsIssued{0};
    // Needdata requests the server will still issue; -1 is unlimited. A test sets a small
    // budget to hold the pipeline in PLAYING without reaching EOS.
    std::atomic<int> requestBudget{-1};
    // Delay before the server acknowledges stop(), in ms. A real server takes time here, which
    // is the window in which a load() can arrive while the stop is still in progress.
    std::atomic<int> stopDelayMs{0};
};
inline MockPipelineCounters g_mockPipelineCounters;

// What attachSource() received, so a test can check the MIME type, stream format and codec data
// that reach the server caps.
struct MockAttachedSource
{
    MediaSourceType type{MediaSourceType::UNKNOWN};
    std::string mimeType;
    SegmentAlignment alignment{SegmentAlignment::UNDEFINED};
    StreamFormat format{StreamFormat::UNDEFINED};
    std::vector<uint8_t> capsCodecData; // empty when no CodecData was passed
    uint32_t channels{0};
    uint32_t sampleRate{0};
    std::vector<uint8_t> audioConfigData;
    std::vector<std::vector<uint8_t>> streamHeader;
    std::optional<Format> pcmFormat;
    std::optional<Layout> layout;
    std::optional<uint64_t> channelMask;
    std::optional<bool> framed;
};
inline std::mutex g_mockAttachedMutex;
inline std::vector<MockAttachedSource> g_mockAttachedSources;

class MockMediaPipeline final : public IMediaPipeline
{
public:
    explicit MockMediaPipeline(std::weak_ptr<IMediaPipelineClient> client) : m_client(std::move(client))
    {
        ++g_mockPipelineCounters.livePipelines;
        m_worker = std::thread(&MockMediaPipeline::workerLoop, this);
        m_underflowWatchdog = std::thread(&MockMediaPipeline::underflowWatchdog, this);
    }

    ~MockMediaPipeline() override
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_shutdown = true;
            m_jobs.clear();
        }
        m_cv.notify_all();
        m_underflowCv.notify_all();
        if (m_worker.joinable())
        {
            m_worker.join();
        }
        if (m_underflowWatchdog.joinable())
        {
            m_underflowWatchdog.join();
        }
        --g_mockPipelineCounters.livePipelines;
    }

    std::weak_ptr<IMediaPipelineClient> getClient() override { return m_client; }
    bool setMetricSubscription(const std::vector<MetricType> &types) override
    {
        if (!metricSubscriptionSucceeds)
        {
            return false;
        }
        metricSubscription = types;
        return true;
    }
    std::vector<MetricType> metricSubscription;
    bool metricSubscriptionSucceeds{true};
    bool getFrameCounters(int32_t sourceId, VideoFrameCounters &out) const override
    {
        if (!hasSource(sourceId))
        {
            return false;
        }
        out.renderedFrames = static_cast<uint64_t>(g_mockPipelineCounters.segmentsAccepted.load());
        out.droppedFrames = 0;
        out.corruptedFrames = 0;
        return true;
    }
    bool processAudioGap(int64_t position, uint32_t duration, int64_t discontinuityGap, bool audioAac) override
    {
        (void)position;
        (void)duration;
        (void)discontinuityGap;
        (void)audioAac;
        return true;
    }
    bool switchSource(const std::unique_ptr<MediaSource> &source) override { return source != nullptr; }

    bool load(MediaType type, const std::string &mimeType, const std::string &url, bool isLive) override
    {
        (void)type; (void)mimeType; (void)url; (void)isLive;
        return true;
    }

    bool attachSource(const std::unique_ptr<MediaSource> &source) override
    {
        if (!source)
        {
            return false;
        }
        source->setId(++m_nextSourceId);
        {
            MockAttachedSource record;
            record.type = source->getType();
            record.mimeType = source->getMimeType();
            if (const auto *video = dynamic_cast<const MediaSourceVideo *>(source.get()))
            {
                record.alignment = video->getSegmentAlignment();
                record.format = video->getStreamFormat();
                if (video->getCodecData())
                {
                    record.capsCodecData = video->getCodecData()->data;
                }
            }
            else if (const auto *audio = dynamic_cast<const MediaSourceAudio *>(source.get()))
            {
                record.alignment = audio->getSegmentAlignment();
                record.format = audio->getStreamFormat();
                if (audio->getCodecData())
                {
                    record.capsCodecData = audio->getCodecData()->data;
                }
                record.channels = audio->getAudioConfig().numberOfChannels;
                record.sampleRate = audio->getAudioConfig().sampleRate;
                record.audioConfigData = audio->getAudioConfig().codecSpecificConfig;
                record.streamHeader = audio->getAudioConfig().streamHeader;
                record.pcmFormat = audio->getAudioConfig().format;
                record.layout = audio->getAudioConfig().layout;
                record.channelMask = audio->getAudioConfig().channelMask;
                record.framed = audio->getAudioConfig().framed;
            }
            std::lock_guard<std::mutex> attachedLock(g_mockAttachedMutex);
            g_mockAttachedSources.push_back(std::move(record));
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        m_sourceIds.push_back(source->getId());
        if (source->getType() == MediaSourceType::VIDEO)
        {
            m_videoSourceId = source->getId();
        }
        else if (source->getType() == MediaSourceType::AUDIO)
        {
            m_audioSourceId = source->getId();
        }
        return true;
    }

    bool removeSource(int32_t id) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_sourceIds.erase(std::remove(m_sourceIds.begin(), m_sourceIds.end(), id), m_sourceIds.end());
        m_streamSyncMode.erase(id);
        if (id == m_audioSourceId)
        {
            m_audioSourceId = -1;
        }
        return true;
    }

    bool allSourcesAttached() override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        for (const int32_t id : m_sourceIds)
        {
            enqueueLocked([this, id](IMediaPipelineClient &c) { requestData(c, id); });
        }
        return true;
    }

    bool play(bool &async) override
    {
        async = true;
        const int64_t position = startPlayingModel();
        const int32_t videoSourceId = m_videoSourceId;
        const bool notifyFirstFrame = videoSourceId > 0 && !m_firstFrameReceived;
        m_firstFrameReceived = m_firstFrameReceived || notifyFirstFrame;
        post([position, videoSourceId, notifyFirstFrame](IMediaPipelineClient &c) {
            c.notifyNetworkState(NetworkState::BUFFERING);
            c.notifyPlaybackState(PlaybackState::PLAYING);
            c.notifyPosition(position);
            if (notifyFirstFrame)
            {
                c.notifyFirstFrameReceived(videoSourceId);
            }
        });
        return true;
    }

    bool pause() override
    {
        freezePositionModel();
        post([](IMediaPipelineClient &c) { c.notifyPlaybackState(PlaybackState::PAUSED); });
        return true;
    }

    bool stop() override
    {
        ++g_mockPipelineCounters.stopsIssued;
        freezePositionModel();
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_jobs.clear(); // a stopped server sends nothing but STOPPED
        }
        const int delayMs = g_mockPipelineCounters.stopDelayMs.load();
        post([delayMs](IMediaPipelineClient &c) {
            if (delayMs > 0)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
            }
            c.notifyPlaybackState(PlaybackState::STOPPED);
        });
        return true;
    }

    bool setPlaybackRate(double rate) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_positionNs = positionLocked();
        m_playStart = std::chrono::steady_clock::now();
        m_rate = rate;
        return true;
    }

    bool setPosition(int64_t position) override
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_positionNs = position;
            m_playStart = std::chrono::steady_clock::now();
        }
        post([position](IMediaPipelineClient &c) {
            c.notifyPlaybackState(PlaybackState::SEEKING);
            c.notifyPosition(position);
            c.notifyPlaybackState(PlaybackState::SEEK_DONE);
        });
        return true;
    }

    bool getPosition(int64_t &position) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        position = positionLocked();
        return true;
    }

    bool setVideoWindow(uint32_t x, uint32_t y, uint32_t width, uint32_t height) override
    {
        (void)x; (void)y; (void)width; (void)height;
        return true;
    }

    bool setVolume(double targetVolume, uint32_t volumeDuration = 0, int easeType = 0) override
    {
        (void)volumeDuration; (void)easeType;
        m_volume = targetVolume;
        return true;
    }

    bool getVolume(double &currentVolume) override { currentVolume = m_volume; return true; }

    bool setMute(int32_t sourceId, bool mute) override
    {
        m_mute[sourceId] = mute;
        return true;
    }

    bool getMute(int32_t sourceId, bool &mute) override
    {
        const auto it = m_mute.find(sourceId);
        mute = it != m_mute.end() && it->second;
        return true;
    }
    bool setTextTrackIdentifier(const std::string &id) override { (void)id; return true; }
    bool getTextTrackIdentifier(std::string &id) override { id = "eng"; return true; }
    bool setLowLatency(bool lowLatency) override { (void)lowLatency; return true; }
    bool setSync(bool sync) override { (void)sync; return true; }
    bool getSync(bool &sync) override { sync = true; return true; }
    bool setSyncOff(bool syncOff) override { (void)syncOff; return true; }
    bool setStreamSyncMode(int32_t sourceId, int32_t mode) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_streamSyncMode[sourceId] = mode;
        return true;
    }

    // Like the server, reads the audio source's mode. Defaults to 1 until one is set.
    bool getStreamSyncMode(int32_t &mode) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto it = m_streamSyncMode.find(m_audioSourceId);
        mode = it != m_streamSyncMode.end() ? it->second : 1;
        return true;
    }
    bool flush(int32_t sourceId, bool resetTime, bool &async) override
    {
        (void)resetTime;
        async = false;
        post([sourceId](IMediaPipelineClient &c) { c.notifySourceFlushed(sourceId); });
        return true;
    }
    bool setSourcePosition(int32_t sourceId, int64_t position, bool resetTime = false, double appliedRate = 1.0,
                           uint64_t stopPosition = 0ULL) override
    {
        (void)sourceId; (void)position; (void)resetTime; (void)appliedRate; (void)stopPosition;
        return true;
    }
    bool setSubtitleOffset(int32_t sourceId, int64_t position) override { (void)sourceId; (void)position; return true; }
    bool setBufferingLimit(uint32_t limitBufferingMs) override { (void)limitBufferingMs; return true; }
    bool getBufferingLimit(uint32_t &limitBufferingMs) override { limitBufferingMs = 1500; return true; }
    bool setUseBuffering(bool useBuffering) override { (void)useBuffering; return true; }
    bool getUseBuffering(bool &useBuffering) override { useBuffering = true; return true; }
    bool getDuration(int64_t &duration) override { duration = 10000000000LL; return true; }

    // Every segment the scripted server accepted counts as a rendered frame.
    bool getStats(int32_t sourceId, uint64_t &renderedFrames, uint64_t &droppedFrames) override
    {
        if (!hasSource(sourceId))
        {
            return false;
        }
        renderedFrames = static_cast<uint64_t>(g_mockPipelineCounters.segmentsAccepted.load());
        droppedFrames = 0;
        return true;
    }

    bool setImmediateOutput(int32_t sourceId, bool immediateOutput) override
    {
        if (!hasSource(sourceId))
        {
            return false;
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        m_immediateOutput[sourceId] = immediateOutput;
        return true;
    }

    bool getImmediateOutput(int32_t sourceId, bool &immediateOutput) override
    {
        if (!hasSource(sourceId))
        {
            return false;
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto it = m_immediateOutput.find(sourceId);
        immediateOutput = it != m_immediateOutput.end() && it->second;
        return true;
    }

    bool setReportDecodeErrors(int32_t sourceId, bool reportDecodeErrors) override
    {
        if (!hasSource(sourceId))
        {
            return false;
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        m_reportDecodeErrors[sourceId] = reportDecodeErrors;
        return true;
    }

    bool getQueuedFrames(int32_t sourceId, uint32_t &queuedFrames) override
    {
        if (!hasSource(sourceId))
        {
            return false;
        }
        queuedFrames = 0;
        return true;
    }

    bool renderFrame() override { return true; }

    AddSegmentStatus addSegment(uint32_t needDataRequestId, const std::unique_ptr<MediaSegment> &segment) override
    {
        (void)needDataRequestId;
        if (!segment)
        {
            return AddSegmentStatus::ERROR;
        }
        ++g_mockPipelineCounters.segmentsAccepted;
        return AddSegmentStatus::OK;
    }

    bool haveData(MediaSourceStatus status, uint32_t needDataRequestId) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto request = m_requestSource.find(needDataRequestId);
        if (request == m_requestSource.end())
        {
            return false;
        }
        const int32_t sourceId = request->second;
        m_requestSource.erase(request);
        m_requestTime.erase(needDataRequestId);
        m_underflowedSources.erase(sourceId);

        if (status == MediaSourceStatus::EOS)
        {
            ++g_mockPipelineCounters.eosAcknowledged;
            m_eosSources.insert(sourceId);
            if (m_eosSources.size() == m_sourceIds.size())
            {
                enqueueLocked([](IMediaPipelineClient &c) { c.notifyPlaybackState(PlaybackState::END_OF_STREAM); });
            }
        }
        else if (status == MediaSourceStatus::OK)
        {
            // The server asks again for the source that was just served.
            enqueueLocked([this, sourceId](IMediaPipelineClient &c) { requestData(c, sourceId); });
        }
        return true;
    }

private:
    using Job = std::function<void(IMediaPipelineClient &)>;

    bool hasSource(int32_t sourceId) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return std::find(m_sourceIds.begin(), m_sourceIds.end(), sourceId) != m_sourceIds.end();
    }

    void requestData(IMediaPipelineClient &client, int32_t sourceId)
    {
        uint32_t requestId = 0;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            int budget = g_mockPipelineCounters.requestBudget.load();
            if (budget == 0)
            {
                return;
            }
            if (budget > 0)
            {
                g_mockPipelineCounters.requestBudget = budget - 1;
            }
            requestId = ++m_nextRequestId;
            m_requestSource[requestId] = sourceId;
            m_requestTime[requestId] = std::chrono::steady_clock::now();
        }
        client.notifyNeedMediaData(sourceId, 8, requestId, nullptr);
        m_cv.notify_all();
    }

    // The position runs from the last play, seek or rate change while playing, and holds otherwise.
    int64_t positionLocked() const
    {
        if (!m_playing)
        {
            return m_positionNs;
        }
        const auto elapsed = std::chrono::steady_clock::now() - m_playStart;
        const auto elapsedNs = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
        return m_positionNs + static_cast<int64_t>(static_cast<double>(elapsedNs) * m_rate);
    }

    int64_t startPlayingModel()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_playing)
        {
            m_playing = true;
            m_playStart = std::chrono::steady_clock::now();
        }
        return positionLocked();
    }

    void freezePositionModel()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_positionNs = positionLocked();
        m_playing = false;
    }

    void post(Job job)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        enqueueLocked(std::move(job));
    }

    void enqueueLocked(Job job)
    {
        m_jobs.push_back(std::move(job));
        m_cv.notify_one();
    }

    void workerLoop()
    {
        while (true)
        {
            Job job;
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_cv.wait(lock, [this] { return m_shutdown || !m_jobs.empty(); });
                if (m_shutdown)
                {
                    return;
                }
                job = std::move(m_jobs.front());
                m_jobs.pop_front();
            }
            if (const auto client = m_client.lock())
            {
                job(*client);
            }
        }
    }

    void underflowWatchdog()
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        while (!m_shutdown)
        {
            m_underflowCv.wait_for(lock, std::chrono::milliseconds(100));
            if (m_shutdown || !m_playing)
            {
                continue;
            }
            const auto now = std::chrono::steady_clock::now();
            std::vector<int32_t> underflowSources;
            for (const auto &[requestId, sourceId] : m_requestSource)
            {
                const auto time = m_requestTime.find(requestId);
                if (time != m_requestTime.end() &&
                    now - time->second >= std::chrono::milliseconds(400) &&
                    m_underflowedSources.insert(sourceId).second)
                {
                    underflowSources.push_back(sourceId);
                }
            }
            const auto client = m_client.lock();
            lock.unlock();
            if (client)
            {
                for (const int32_t sourceId : underflowSources)
                {
                    client->notifyBufferUnderflow(sourceId);
                }
            }
            lock.lock();
        }
    }

    std::weak_ptr<IMediaPipelineClient> m_client;
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::condition_variable m_underflowCv;
    std::deque<Job> m_jobs;
    std::vector<int32_t> m_sourceIds;
    int32_t m_videoSourceId{-1};
    bool m_shutdown{false};
    double m_volume{0.5};
    bool m_playing{false};
    int64_t m_positionNs{0};
    double m_rate{1.0};
    std::chrono::steady_clock::time_point m_playStart{};
    std::map<int32_t, bool> m_mute;
    std::map<int32_t, int32_t> m_streamSyncMode;
    int32_t m_audioSourceId{-1};
    bool m_firstFrameReceived{false};
    std::map<int32_t, bool> m_immediateOutput;
    std::map<int32_t, bool> m_reportDecodeErrors;
    int32_t m_nextSourceId{0};
    uint32_t m_nextRequestId{0};
    std::map<uint32_t, int32_t> m_requestSource;
    std::map<uint32_t, std::chrono::steady_clock::time_point> m_requestTime;
    std::set<int32_t> m_eosSources;
    std::thread m_worker;
    std::thread m_underflowWatchdog;
    std::set<int32_t> m_underflowedSources;
};

class IMediaPipelineFactory
{
public:
    virtual ~IMediaPipelineFactory() = default;
    static std::shared_ptr<IMediaPipelineFactory> createFactory();
    virtual std::unique_ptr<IMediaPipeline> createMediaPipeline(std::weak_ptr<IMediaPipelineClient> client,
                                                                const VideoRequirements &videoRequirements) const = 0;
};

class MockMediaPipelineFactory final : public IMediaPipelineFactory
{
public:
    std::unique_ptr<IMediaPipeline> createMediaPipeline(std::weak_ptr<IMediaPipelineClient> client,
                                                        const VideoRequirements &videoRequirements) const override
    {
        (void)videoRequirements;
        return std::make_unique<MockMediaPipeline>(std::move(client));
    }
};

inline std::shared_ptr<IMediaPipelineFactory> IMediaPipelineFactory::createFactory()
{
    return std::make_shared<MockMediaPipelineFactory>();
}

} // namespace firebolt::rialto
