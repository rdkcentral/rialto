/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2022 Sky UK
 * Copyright 2026 Liberty Global Service B.V.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef FIREBOLT_RIALTO_SERVER_GST_GENERIC_PLAYER_H_
#define FIREBOLT_RIALTO_SERVER_GST_GENERIC_PLAYER_H_

#include "GenericPlayerContext.h"
#include "IFlushWatcher.h"
#include "IGlibWrapper.h"
#include "IGstDispatcherThread.h"
#include "IGstDispatcherThreadClient.h"
#include "IGstGenericPlayer.h"
#include "IGstGenericPlayerPrivate.h"
#include "IGstInitialiser.h"
#include "IGstProtectionMetadataHelperFactory.h"
#include "IGstSrc.h"
#include "IGstWrapper.h"
#include "ITimer.h"
#include "IWorkerThread.h"
#include "tasks/IGenericPlayerTaskFactory.h"
#include "tasks/IPlayerTask.h"
#include <IMediaPipeline.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace firebolt::rialto::server
{
class IRialtoMetrics;

constexpr uint32_t kMinPrimaryVideoWidth{1920};
constexpr uint32_t kMinPrimaryVideoHeight{1080};

/**
 * @brief IGstGenericPlayer factory class definition.
 */
class GstGenericPlayerFactory : public IGstGenericPlayerFactory
{
public:
    /**
     * @brief Weak pointer to the singleton factory object.
     */
    static std::weak_ptr<IGstGenericPlayerFactory> m_factory;

    std::unique_ptr<IGstGenericPlayer> createGstGenericPlayer(
        IGstGenericPlayerClient *client, IDecryptionService &decryptionService, MediaType type,
        const VideoRequirements &videoRequirements, bool isLive,
        const std::shared_ptr<firebolt::rialto::wrappers::IRdkGstreamerUtilsWrapperFactory> &rdkGstreamerUtilsWrapperFactory,
        const std::shared_ptr<IGstProfilerFactory> &gstProfilerFactory) override;
};

/**
 * @brief The definition of the GstGenericPlayer.
 */
class GstGenericPlayer : public IGstGenericPlayer, public IGstGenericPlayerPrivate, public IGstDispatcherThreadClient
{
public:
    /**
     * @brief The constructor.
     *
     * @param[in] client                       : The gstreamer player client.
     * @param[in] decryptionService            : The decryption service
     * @param[in] type                         : The media type the gstreamer player shall support.
     * @param[in] videoRequirements            : The video requirements for the playback.
     * @param[in] gstWrapper                   : The gstreamer wrapper.
     * @param[in] glibWrapper                  : The glib wrapper.
     * @param[in] gstInitialiser               : The gst initialiser
     * @param[in] flushWatcher                 : The flush watcher
     * @param[in] gstSrcFactory                : The gstreamer rialto src factory.
     * @param[in] gstProfilerFactory           : The gstreamer rialto profiler factory.
     * @param[in] timerFactory                 : The Timer factory
     * @param[in] taskFactory                  : The task factory
     * @param[in] workerThreadFactory          : The worker thread factory
     * @param[in] gstDispatcherThreadFactory   : The gst dispatcher thread factory
     */
    GstGenericPlayer(IGstGenericPlayerClient *client, IDecryptionService &decryptionService, MediaType type,
                     const VideoRequirements &videoRequirements, bool isLive,
                     const std::shared_ptr<firebolt::rialto::wrappers::IGstWrapper> &gstWrapper,
                     const std::shared_ptr<firebolt::rialto::wrappers::IGlibWrapper> &glibWrapper,
                     const std::shared_ptr<firebolt::rialto::wrappers::IRdkGstreamerUtilsWrapper> &rdkGstreamerUtilsWrapper,
                     const IGstInitialiser &gstInitialiser, std::unique_ptr<IFlushWatcher> &&flushWatcher,
                     const std::shared_ptr<IGstSrcFactory> &gstSrcFactory,
                     const std::shared_ptr<IGstProfilerFactory> &gstProfilerFactory,
                     std::shared_ptr<common::ITimerFactory> timerFactory,
                     std::unique_ptr<IGenericPlayerTaskFactory> taskFactory,
                     std::unique_ptr<IWorkerThreadFactory> workerThreadFactory,
                     std::unique_ptr<IGstDispatcherThreadFactory> gstDispatcherThreadFactory,
                     std::shared_ptr<IGstProtectionMetadataHelperFactory> gstProtectionMetadataFactory);

    /**
     * @brief Virtual destructor.
     */
    virtual ~GstGenericPlayer();

    std::shared_ptr<IRialtoMetrics> getRialtoMetrics() const override;
    void setMetricSessionId(int32_t sessionId) override;

    void attachSource(const std::unique_ptr<IMediaPipeline::MediaSource> &mediaSource) override;
    void removeSource(const MediaSourceType &mediaSourceType) override;
    void allSourcesAttached() override;
    void play(bool &async) override;
    void pause() override;
    void stop() override;
    void attachSamples(const IMediaPipeline::MediaSegmentVector &mediaSegments) override;
    void attachSamples(const std::shared_ptr<IDataReader> &dataReader) override;
    void setPosition(std::int64_t position) override;
    void setVideoGeometry(int x, int y, int width, int height) override;
    void setEos(const firebolt::rialto::MediaSourceType &type) override;
    void setPlaybackRate(double rate) override;
    bool getPosition(std::int64_t &position) override;
    bool getDuration(std::int64_t &duration) override;
    bool setImmediateOutput(const MediaSourceType &mediaSourceType, bool immediateOutput) override;
    bool setReportDecodeErrors(const MediaSourceType &mediaSourceType, bool reportDecodeErrors) override;
    bool getImmediateOutput(const MediaSourceType &mediaSourceType, bool &immediateOutput) override;
    bool getQueuedFrames(uint32_t &queuedFrames) override;
    bool getStats(const MediaSourceType &mediaSourceType, uint64_t &renderedFrames, uint64_t &droppedFrames) override;
    void setVolume(double targetVolume, uint32_t volumeDuration, firebolt::rialto::EaseType easeType) override;
    bool getVolume(double &volume) override;
    void setMute(const MediaSourceType &mediaSourceType, bool mute) override;
    bool getMute(const MediaSourceType &mediaSourceType, bool &mute) override;
    void setTextTrackIdentifier(const std::string &textTrackIdentifier) override;
    bool getTextTrackIdentifier(std::string &textTrackIdentifier) override;
    bool setLowLatency(bool lowLatency) override;
    bool setSync(bool sync) override;
    bool getSync(bool &sync) override;
    bool setSyncOff(bool syncOff) override;
    bool setStreamSyncMode(const MediaSourceType &mediaSourceType, int32_t streamSyncMode) override;
    bool getStreamSyncMode(int32_t &streamSyncMode) override;
    void ping(std::unique_ptr<IHeartbeatHandler> &&heartbeatHandler) override;
    void flush(const MediaSourceType &mediaSourceType, bool resetTime, bool &async) override;
    void setSourcePosition(const MediaSourceType &mediaSourceType, int64_t position, bool resetTime, double appliedRate,
                           uint64_t stopPosition) override;
    void setSubtitleOffset(int64_t position) override;
    void processAudioGap(int64_t position, uint32_t duration, int64_t discontinuityGap, bool audioAac) override;
    void setBufferingLimit(uint32_t limitBufferingMs) override;
    bool getBufferingLimit(uint32_t &limitBufferingMs) override;
    void setUseBuffering(bool useBuffering) override;
    bool getUseBuffering(bool &useBuffering) override;
    void setBatchDecryption(bool batchDecryption) override;
    void switchSource(const std::unique_ptr<IMediaPipeline::MediaSource> &mediaSource) override;

private:
    void scheduleNeedMediaData(GstAppSrc *src) override;
    void scheduleEnoughData(GstAppSrc *src) override;
    void scheduleAudioUnderflow() override;
    void scheduleVideoUnderflow() override;
    void scheduleFirstVideoFrameReceived() override;
    void scheduleFirstAudioFrameReceived(AudioFirstFrameAction audioAction) override;
    void setAudioFirstFrameFallbackProbe(GstPad *pad, gulong id) override;
    void clearAudioFirstFrameFallbackProbe() override;
    void clearAudioFirstFrameFallbackProbeState() override;
    void scheduleAllSourcesAttached() override;
    bool setVideoSinkRectangle() override;
    bool setImmediateOutput() override;
    bool setLowLatencyAudioDecoder() override;
    bool setLowLatencyAudioSink() override;
    bool setReportDecodeErrors() override;
    bool setShowVideoWindow() override;
    bool setLowLatency() override;
    bool setSync() override;
    bool setSyncOff() override;
    bool setStreamSyncMode(const MediaSourceType &type) override;
    bool setRenderFrame() override;
    bool setBufferingLimit() override;
    bool setUseBuffering() override;
    void notifyNeedMediaData(const MediaSourceType mediaSource) override;
    void notifyNeedMediaDataWithDelay(const MediaSourceType mediaSource) override;
    GstBuffer *createBuffer(const IMediaPipeline::MediaSegment &mediaSegment) const override;
    void attachData(const firebolt::rialto::MediaSourceType mediaType) override;
    void markBatchEnd(const firebolt::rialto::MediaSourceType mediaType, GstBuffer *buffer) override;
    void updateAudioCaps(int32_t rate, int32_t channels, const std::shared_ptr<CodecData> &codecData) override;
    void updateVideoCaps(int32_t width, int32_t height, Fraction frameRate,
                         const std::shared_ptr<CodecData> &codecData) override;
    void addAudioClippingToBuffer(GstBuffer *buffer, uint64_t clippingStart, uint64_t clippingEnd) const override;
    GstStateChangeReturn changePipelineState(GstState newState) override;
    int64_t getPosition(GstElement *element) override;
    void startPositionReportingAndCheckAudioUnderflowTimer() override;
    void stopPositionReportingAndCheckAudioUnderflowTimer() override;
    void startNotifyPlaybackInfoTimer() override;
    void stopNotifyPlaybackInfoTimer() override;
    void startSubtitleClockResyncTimer() override;
    void stopSubtitleClockResyncTimer() override;
    void stopWorkerThread() override;
    void cancelUnderflow(firebolt::rialto::MediaSourceType mediaSource) override;
    void setPendingPlaybackRate() override;
    void renderFrame() override;
    void handleBusMessage(GstMessage *message) override;
    void handleMetricMessage(GstMessage *message) override;
    void updatePlaybackGroup(GstElement *typefind, const GstCaps *caps) override;

    void addAutoVideoSinkChild(GObject *object) override;
    void addAutoAudioSinkChild(GObject *object) override;
    void removeAutoVideoSinkChild(GObject *object) override;
    void removeAutoAudioSinkChild(GObject *object) override;
    bool reattachSource(const std::unique_ptr<IMediaPipeline::MediaSource> &source) override;
    bool hasSourceType(const MediaSourceType &mediaSourceType) const override;
    GstElement *getSink(const MediaSourceType &mediaSourceType) const override;
    void setSourceFlushed(const MediaSourceType &mediaSourceType) override;
    bool isAsync(const MediaSourceType &mediaSourceType) const;
    void notifyPlaybackInfo() override;

private:
    struct PendingMetricElement
    {
        GstElement *element;
        MediaSourceType type;
    };

    void setMetricSourceId(MediaSourceType type, int32_t sourceId);
    int32_t getMetricSourceId(MediaSourceType type) const;
    void trackMetricElement(GstElement *element, MediaSourceType type);
    void untrackMetricElement(GstElement *element) const;
    void registerMetricElement(GstElement *element, MediaSourceType type, int32_t sessionId, int32_t sourceId);
    void registerPendingMetricElements();
    void rebindRegisteredMetricElements(MediaSourceType type);
    std::atomic_int32_t m_metricSessionId{-1};
    std::atomic_int32_t m_metricAudioSourceId{-1};
    std::atomic_int32_t m_metricVideoSourceId{-1};
    mutable std::mutex m_metricMutex;
    mutable std::vector<PendingMetricElement> m_pendingMetricElements;    // Guarded by m_metricMutex
    mutable std::vector<PendingMetricElement> m_registeredMetricElements; // Guarded by m_metricMutex

    /**
     * @brief Initialises the player pipeline for MSE playback.
     */
    void initMsePipeline();

    /**
     * @brief Gets the flag from gstreamer.
     *
     * @param[in] nick : The name of the flag in gstreamer.
     *
     * @retval Value of the flag or 0 on error.
     */
    unsigned getGstPlayFlag(const char *nick);

    /**
     * @brief Callback on source-setup. Called by the Gstreamer thread
     *
     * @param[in] pipeline  : The pipeline the signal was fired from.
     * @param[in] source    : The source to setup.
     * @param[in] self      : Reference to the calling object.
     */
    static void setupSource(GstElement *pipeline, GstElement *source, GstGenericPlayer *self);

    /**
     * @brief Callback on element-setup. Called by the Gstreamer thread
     *
     * @param[in] pipeline  : The pipeline the signal was fired from.
     * @param[in] element   : an element that was added to the playbin hierarchy
     * @param[in] self      : Reference to the calling object.
     */
    static void setupElement(GstElement *pipeline, GstElement *element, GstGenericPlayer *self);

    /**
     * @brief Sets requested immediate-output on video sink. Called by the Gstreamer thread
     *
     * @param[in] element   : an element that was added to the playbin hierarchy
     */
    void applyImmediateOutputInElementSetup(GstElement *element);

    /**
     * @brief Sets requested low latency properties on audio decoder and sink. Called by the Gstreamer thread
     *
     * @param[in] element   : an element that was added to the playbin hierarchy
     */
    void applyLowLatencyAudioInElementSetup(GstElement *element);

    /**
     * @brief Sets vendor specific low latency properties on audio decoder
     *
     * @param[in] decoder        : audio decoder element
     * @param[in] lowLatency     : low latency value
     *
     * @retval true if all properties were found
     */
    bool setLowLatencyAudioDecoderProperties(GstElement *decoder, bool lowLatency);

    /**
     * @brief Sets vendor specific low latency properties on audio sink
     *
     * @param[in] sink           : audio sink element
     * @param[in] lowLatency     : low latency value
     *
     * @retval true if all properties were found
     */
    bool setLowLatencyAudioSinkProperties(GstElement *sink, bool lowLatency);

    /**
     * @brief Callback on element-setup. Called by the Gstreamer thread
     *
     * @param[in] pipeline  : The pipeline the signal was fired from.
     * @param[in] bin       : the GstBin the element was added to
     * @param[in] element   : an element that was added to the playbin hierarchy
     * @param[in] self      : Reference to the calling object.
     */
    static void deepElementAdded(GstBin *pipeline, GstBin *bin, GstElement *element, GstGenericPlayer *self);

    /**
     * @brief Callback on deep-element-removed. Called by the Gstreamer thread
     * Unregisters elements from the metrics mapper to prevent stale address reuse
     *
     * @param[in] pipeline  : The pipeline the signal was fired from.
     * @param[in] bin       : the GstBin the element was removed from
     * @param[in] element   : an element that was removed from the playbin hierarchy
     * @param[in] self      : Reference to the calling object.
     */
    static void deepElementRemoved(GstBin *pipeline, GstBin *bin, GstElement *element, GstGenericPlayer *self);

    /**
     * @brief Creates a Westeros sink and sets the res-usage flag for a secondary video.
     *
     * @retval true on success.
     */
    bool setWesterossinkSecondaryVideo();

    /**
     * @brief Creates an "erm" gstreamer context in the pipeline
     *
     * @retval true on success.
     */
    bool setErmContext();

    /**
     * @brief Terminates the player pipeline.
     */
    void termPipeline();

    /**
     * @brief Shutdown and destroys the worker thread.
     */
    void resetWorkerThread();

    /**
     * @brief Whether native audio should be enabled on the current platform.
     */
    bool shouldEnableNativeAudio();

    /**
     * @brief Sets codec_data in GstCaps if available
     *
     * @retval True if caps were changed
     */
    bool setCodecData(GstCaps *caps, const std::shared_ptr<CodecData> &codecData) const;

    /**
     * @brief Gets the video sink element child sink if present.
     *        Only gets children for GstAutoVideoSink's.
     *
     * @param[in] sink    : Sink element to check.
     *
     * @retval Underlying child video sink or 'sink' if there are no children.
     */
    GstElement *getSinkChildIfAutoVideoSink(GstElement *sink) const;

    /**
     * @brief Gets the audio sink element child sink if present.
     *        Only gets children for GstAutoAudioSink's.
     *
     * @param[in] sink    : Sink element to check.
     *
     * @retval Underlying child audio sink or 'sink' if there are no children.
     */
    GstElement *getSinkChildIfAutoAudioSink(GstElement *sink) const;

    /**
     * @brief Gets the decoder element for source type.
     *
     * @param[in] mediaSourceType : the source type to obtain the decoder for
     *
     * @retval The decoder, NULL if not found
     */
    GstElement *getDecoder(const MediaSourceType &mediaSourceType);

    /**
     * @brief Gets the parser element for source type.
     *
     * @param[in] mediaSourceType : the source type to obtain the parser for
     *
     * @retval The parser, NULL if not found
     */
    GstElement *getParser(const MediaSourceType &mediaSourceType);

    /**
     * @brief Constructs new Audio Attributes structure based on MediaSource
     *        Called by worker thread only!
     *
     * @param[in] source : the media source, which contains params needed by Audio Attributes struct
     *
     * @retval The Audio Attributes structure on success, std::nullopt on failure
     */
    std::optional<firebolt::rialto::wrappers::AudioAttributesPrivate>
    createAudioAttributes(const std::unique_ptr<IMediaPipeline::MediaSource> &source) const;

    /**
     * @brief Configures audio caps based on audio attributes.
     *        Called by worker thread only!
     *
     * @param[in]     pAttrib    : The audio attributes.
     * @param[out]    audioaac   : Set to true if AAC, false otherwise.
     * @param[in]     svpenabled : Whether SVP is enabled.
     * @param[in,out] appsrcCaps : The caps to configure.
     */
    void configAudioCap(firebolt::rialto::wrappers::AudioAttributesPrivate *pAttrib, bool *audioaac, bool svpenabled,
                        GstCaps **appsrcCaps);

    /**
     * @brief Halts audio playback by setting playsink to READY and decodebin to PAUSED.
     *        Called by worker thread only!
     */
    void haltAudioPlayback();

    /**
     * @brief Resumes audio playback by syncing playsink and decodebin with parent.
     *        Called by worker thread only!
     */
    void resumeAudioPlayback();

    /**
     * @brief First-time codec switch from AC3 to AAC when no decoder exists yet.
     *        Called by worker thread only!
     *
     * @param[in] newAudioCaps : The new audio caps to apply.
     */
    void firstTimeSwitchFromAC3toAAC(GstCaps *newAudioCaps);

    /**
     * @brief Switches the audio codec by unlinking old parser/decoder and linking new ones.
     *        Called by worker thread only!
     *
     * @param[in] isAudioAAC   : Whether the new codec is AAC.
     * @param[in] newAudioCaps : The new audio caps to apply.
     *
     * @retval true if codec was switched, false if same codec.
     */
    bool switchAudioCodec(bool isAudioAAC, GstCaps *newAudioCaps);

    /**
     * @brief Top-level audio track codec channel switch, ported from rdk_gstreamer_utils_soc.
     *        Called by worker thread only!
     */
    bool performAudioTrackCodecChannelSwitch(const void *pSampleAttr,
                                             firebolt::rialto::wrappers::AudioAttributesPrivate *pAudioAttr,
                                             uint32_t *pStatus, unsigned int *pui32Delay,
                                             long long *pAudioChangeTargetPts, // NOLINT(runtime/int)
                                             const long long *pcurrentDispPts, // NOLINT(runtime/int)
                                             unsigned int *audioChangeStage, GstCaps **appsrcCaps, bool *audioaac,
                                             bool svpenabled, GstElement *aSrc, bool *ret);

    /**
     * @brief Sets text track position before pushing data
     *
     * @param[in] source : the subtitle media source
     */
    void setTextTrackPositionIfRequired(GstElement *source);

    /**
     * @brief GstAppSrc does not replace segment, if it's the same as previous one.
     *        It causes problems with position reporing in amlogic devices, so we need to push
     *        two segments with different reset time value.
     *
     * @param[in] source : the media source
     */
    void pushAdditionalSegmentIfRequired(GstElement *source);

    /**
     * @brief Sets the audio and video flags on the pipeline based on the input.
     *
     * @param[in] enableAudio : Whether to enable audio flags.
     */
    void setPlaybinFlags(bool enableAudio = true);

    /**
     * @brief Pushes GstSample if playback position has changed or new segment needs to be sent.
     *
     * @param[in] source : The Gst Source element, that should receive new sample
     * @param[in] mediaSourceType : The media source type
     */
    void pushSampleIfRequired(GstElement *source, const MediaSourceType &mediaSourceType);

private:
    /**
     * @brief The player context.
     */
    GenericPlayerContext m_context;

    /**
     * @brief The gstreamer player client.
     */
    IGstGenericPlayerClient *m_gstPlayerClient = nullptr;

    /**
     * @brief The gstreamer wrapper object.
     */
    std::shared_ptr<firebolt::rialto::wrappers::IGstWrapper> m_gstWrapper;

    /**
     * @brief The glib wrapper object.
     */
    std::shared_ptr<firebolt::rialto::wrappers::IGlibWrapper> m_glibWrapper;

    /**
     * @brief The rdk gstreamer utils wrapper object
     */
    std::shared_ptr<firebolt::rialto::wrappers::IRdkGstreamerUtilsWrapper> m_rdkGstreamerUtilsWrapper;

    /**
     * @brief Factory creating gst profilers
     */
    std::shared_ptr<IGstProfilerFactory> m_gstProfilerFactory;

    /**
     * @brief Thread for handling player tasks.
     */
    std::unique_ptr<IWorkerThread> m_workerThread;

    std::shared_ptr<IRialtoMetrics> m_metrics;

    /**
     * @brief Thread for handling gst bus callbacks
     */
    std::unique_ptr<IGstDispatcherThread> m_gstDispatcherThread;

    /**
     * @brief Factory creating timers
     *
     */
    std::shared_ptr<common::ITimerFactory> m_timerFactory;

    /**
     * @brief Timer to trigger FinishSourceSetup
     */
    std::unique_ptr<firebolt::rialto::common::ITimer> m_finishSourceSetupTimer{nullptr};

    /**
     * @brief Timer checking audio underflow
     *
     * Variable can be used only in worker thread
     */
    std::unique_ptr<firebolt::rialto::common::ITimer> m_positionReportingAndCheckAudioUnderflowTimer{nullptr};

    /**
     * @brief Timer reporting playback information
     *
     * Variable can be used only in worker thread
     */
    std::unique_ptr<firebolt::rialto::common::ITimer> m_playbackInfoTimer{nullptr};

    /**
     * @brief Timer to resync subtitle clock with AV clock
     *
     * Variable can be used only in worker thread
     */
    std::unique_ptr<firebolt::rialto::common::ITimer> m_subtitleClockResyncTimer{nullptr};

    /**
     * @brief The GstGenericPlayer task factory
     */
    std::unique_ptr<IGenericPlayerTaskFactory> m_taskFactory;

    /**
     * @brief The protection metadata wrapper
     */
    std::unique_ptr<IGstProtectionMetadataHelper> m_protectionMetadataWrapper;

    /**
     * @brief The object used to check flushing state for all sources
     */
    std::unique_ptr<IFlushWatcher> m_flushWatcher;
};

} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_GST_GENERIC_PLAYER_H_
