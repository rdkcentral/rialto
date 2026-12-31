#include "CliLog.h"
#include "ContractValidator.h"
#include "NegativeChecks.h"

#include "rialto_refplayer/IRefPlayer.h"

#include <array>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

namespace rialto_refplayer_cli
{

namespace
{

using rialto_refplayer::EventType;
using rialto_refplayer::PlayerState;
using rialto_refplayer::Result;

constexpr int64_t kDefaultTimeoutMs = 30000;
// The negative suite has no per-call timeout of its own, so the whole suite gets one ceiling.
constexpr std::chrono::minutes kNegativeSuiteCeiling{5};

struct CliOptions
{
    std::string url;
    std::string mimeType{"video/mp4"};
    bool isLive{false};
    bool validateCapabilities{true};
    bool useWebAudio{false};
    bool enablePlayback{true};
    bool negativeRuns{false};
    bool playOnly{false};
    std::optional<double> desiredVolume;
    std::optional<int64_t> seekNs;
    std::optional<int64_t> underflowMs;
    uint32_t priority{1};
    int64_t timeoutMs{kDefaultTimeoutMs};
};

enum class ParseStatus
{
    Run,
    Help,
    Error
};

struct RunSummary
{
    bool passed{false};
    std::string finalState{"NONE"};
    int64_t events{0};
};

void printUsage(std::ostream &out)
{
    out << "Usage: rialto_reference_player [options]\n"
           "  --url <url>                 Media URL; a local file:// .mp4 (H.264, H.265, VP9 or AV1) is demuxed and fed over MSE\n"
           "  --play <url>                Plain playback of <url> with no contract validation (same as --play-only --url <url>)\n"
           "  --play-only                 Plain playback of --url with no contract, pipeline or negative checks; plays\n"
           "                              until end of stream (or until Ctrl-C with --live)\n"
           "  --mime <mime>               MIME type for the capability probes (default: video/mp4); phase 1 plays\n"
           "                              only video/mp4 MP4 files, so playback ignores this value\n"
           "  --live                      CLI only: do not wait for end of stream after PLAYING\n"
           "  --web-audio                 Compatibility flag; WebAudio checks run in every contract validation\n"
           "  --negative-runs             Run negative API checks after contract validation\n"
           "  --set-volume <v>            Volume in [0.0, 1.0]; set and read back on the playing pipeline\n"
           "  --seek <ns>                 Seek to a position in nanoseconds; needs --url, not --no-playback\n"
           "  --underflow-ms <ms>         Withhold video data after PLAYING and assert BufferUnderflow\n"
           "  --priority <n>              Audio player priority (default: 1)\n"
           "  --no-playback               Validate contract without calling play()\n"
           "  --no-validate-capabilities  Skip capability tests\n"
           "  --timeout-ms <ms>           Ceiling for each wait on a player state (default: 30000)\n"
           "  --help                      Print this help text\n";
}
ParseStatus argumentError(const std::string &message)
{
    std::cerr << "[rialto-ref-player] error: " << message << std::endl;
    return ParseStatus::Error;
}

bool parseDouble(const std::string &text, double &value)
{
    try
    {
        std::size_t used = 0;
        value = std::stod(text, &used);
        return used == text.size();
    }
    catch (const std::logic_error &)
    {
        return false;
    }
}

bool parseInt64(const std::string &text, int64_t &value)
{
    try
    {
        std::size_t used = 0;
        value = std::stoll(text, &used);
        return used == text.size();
    }
    catch (const std::logic_error &)
    {
        return false;
    }
}

ParseStatus parseArguments(int argc, char **argv, CliOptions &options)
{
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--help")
        {
            printUsage(std::cout);
            return ParseStatus::Help;
        }
        if (arg == "--live")
        {
            options.isLive = true;
        }
        else if (arg == "--no-validate-capabilities")
        {
            options.validateCapabilities = false;
        }
        else if (arg == "--web-audio")
        {
            options.useWebAudio = true;
        }
        else if (arg == "--no-playback")
        {
            options.enablePlayback = false;
        }
        else if (arg == "--negative-runs")
        {
            options.negativeRuns = true;
        }
        else if (arg == "--play-only")
        {
            options.playOnly = true;
        }
        else if (arg == "--url" || arg == "--play" || arg == "--mime" || arg == "--set-volume" || arg == "--seek" ||
                 arg == "--underflow-ms" || arg == "--priority" || arg == "--timeout-ms")
        {
            if (i + 1 >= argc)
            {
                return argumentError("missing value for " + arg);
            }
            const std::string value = argv[++i];
            if (arg == "--url")
            {
                options.url = value;
            }
            else if (arg == "--play")
            {
                options.url = value;
                options.playOnly = true;
            }
            else if (arg == "--mime")
            {
                options.mimeType = value;
            }
            else if (arg == "--set-volume")
            {
                double volume = 0.0;
                if (!parseDouble(value, volume) || !(volume >= 0.0 && volume <= 1.0))
                {
                    return argumentError("--set-volume must be a number in [0.0, 1.0]");
                }
                options.desiredVolume = volume;
            }
            else if (arg == "--seek")
            {
                int64_t ns = 0;
                if (!parseInt64(value, ns) || ns < 0)
                {
                    return argumentError("--seek must be a non-negative integer in nanoseconds");
                }
                options.seekNs = ns;
            }
            else if (arg == "--underflow-ms")
            {
                int64_t duration = 0;
                if (!parseInt64(value, duration) || duration <= 0)
                {
                    return argumentError("--underflow-ms must be a positive integer");
                }
                options.underflowMs = duration;
            }
            else if (arg == "--priority")
            {
                int64_t priority = 0;
                if (!parseInt64(value, priority) || priority < 0 ||
                    priority > static_cast<int64_t>(std::numeric_limits<uint32_t>::max()))
                {
                    return argumentError("--priority must be a non-negative integer");
                }
                options.priority = static_cast<uint32_t>(priority);
            }
            else
            {
                int64_t timeout = 0;
                if (!parseInt64(value, timeout) || timeout <= 0)
                {
                    return argumentError("--timeout-ms must be a positive integer");
                }
                options.timeoutMs = timeout;
            }
        }
        else
        {
            return argumentError("unknown option " + arg + " (see --help)");
        }
    }

    if (options.playOnly)
    {
        if (options.url.empty())
        {
            return argumentError("--play-only needs --url (or use --play <url>)");
        }
        if (!options.enablePlayback || options.negativeRuns || options.useWebAudio || options.underflowMs)
        {
            return argumentError("--play/--play-only cannot be combined with --no-playback, --negative-runs or "
                                 "--web-audio or --underflow-ms");
        }
    }
    if (options.seekNs && options.url.empty())
    {
        return argumentError("--seek needs --url");
    }
    if (options.seekNs && !options.enablePlayback)
    {
        return argumentError("--seek cannot be combined with --no-playback");
    }
    if (options.underflowMs && (options.url.empty() || !options.enablePlayback))
    {
        return argumentError("--underflow-ms needs --url and playback enabled");
    }
    return ParseStatus::Run;
}

// Receives events on any library thread and lets the driver wait for a state.
class RecordingClient final : public rialto_refplayer::IRefPlayerClient
{
public:
    enum class Wait
    {
        Reached,
        Failed,
        TimedOut
    };

    void onEvent(const rialto_refplayer::Event &event) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_events;
        if (event.type == EventType::StateChanged)
        {
            const auto index = static_cast<std::size_t>(event.state);
            if (index < m_seen.size())
            {
                m_seen[index] = true;
                ++m_stateCounts[index];
            }
            cliLog(std::string("state: ") + rialto_refplayer::toString(event.state));
        }
        else if (event.type == EventType::Failed)
        {
            m_failed = true;
            cliLog("playbackFailed: " + event.description);
        }
        else if (event.type == EventType::BufferUnderflow)
        {
            ++m_bufferUnderflows;
            m_lastUnderflowSourceId = event.sourceId;
            cliLog("bufferUnderflow: sourceId=" + std::to_string(event.sourceId));
        }
        else if (event.type == EventType::ProgressUpdate)
        {
            ++m_progressUpdates;
        }
        else if (event.type == EventType::BufferingChanged)
        {
            ++m_bufferingChanges;
        }
        else if (event.type == EventType::FirstFrameReceived)
        {
            ++m_firstFrames;
        }
        else if (event.type == EventType::SourceFlushed)
        {
            ++m_sourceFlushes;
        }
        m_cv.notify_all();
    }

    // A state counts once it has been seen, so a short clip that passes PLAYING before the
    // wait starts is still reached. ERROR and a Failed event end the wait early.
    Wait waitForState(PlayerState target, std::chrono::milliseconds ceiling)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cv.wait_for(lock, ceiling,
                      [this, target] { return seen(target) || seen(PlayerState::Error) || m_failed; });
        if (seen(target))
        {
            return Wait::Reached;
        }
        return (m_failed || seen(PlayerState::Error)) ? Wait::Failed : Wait::TimedOut;
    }

    bool waitForBufferUnderflow(std::size_t previousCount, std::chrono::milliseconds ceiling)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        return m_cv.wait_for(lock, ceiling, [this, previousCount] {
            return m_bufferUnderflows > previousCount || seen(PlayerState::Error) || m_failed;
        }) &&
               m_bufferUnderflows > previousCount && m_lastUnderflowSourceId > 0;
    }

    std::size_t bufferUnderflowCount() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_bufferUnderflows;
    }

    bool sawNotification(EventType type) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        switch (type)
        {
        case EventType::ProgressUpdate: return m_progressUpdates > 0;
        case EventType::BufferingChanged: return m_bufferingChanges > 0;
        case EventType::FirstFrameReceived: return m_firstFrames > 0;
        case EventType::SourceFlushed: return m_sourceFlushes > 0;
        default: return false;
        }
    }

    std::size_t stateCount(PlayerState state) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const auto index = static_cast<std::size_t>(state);
        return index < m_stateCounts.size() ? m_stateCounts[index] : 0;
    }

    Wait waitForStateAfter(PlayerState target, std::size_t previousCount, std::chrono::milliseconds ceiling)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        const auto index = static_cast<std::size_t>(target);
        m_cv.wait_for(lock, ceiling, [this, index, previousCount] {
            return (index < m_stateCounts.size() && m_stateCounts[index] > previousCount) ||
                   seen(PlayerState::Error) || m_failed;
        });
        if (index < m_stateCounts.size() && m_stateCounts[index] > previousCount)
        {
            return Wait::Reached;
        }
        return (m_failed || seen(PlayerState::Error)) ? Wait::Failed : Wait::TimedOut;
    }

    int64_t eventCount() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_events;
    }

private:
    // Requires m_mutex to be held.
    bool seen(PlayerState state) const
    {
        const auto index = static_cast<std::size_t>(state);
        return index < m_seen.size() && m_seen[index];
    }

    mutable std::mutex m_mutex;
    std::condition_variable m_cv;
    std::array<bool, 16> m_seen{}; // indexed by PlayerState; the library has 15 states
    std::array<std::size_t, 16> m_stateCounts{};
    std::size_t m_bufferUnderflows{0};
    int32_t m_lastUnderflowSourceId{-1};
    std::size_t m_progressUpdates{0};
    std::size_t m_bufferingChanges{0};
    std::size_t m_firstFrames{0};
    std::size_t m_sourceFlushes{0};
    bool m_failed{false};
    int64_t m_events{0};
};

// Runs a call that may block and waits for it with a ceiling. If the call has not returned
// in time, the process stops with _Exit: the call still holds library state, so unwinding
// or running destructors would be unsafe.
template <typename Fn>
auto runWithCeiling(const std::string &what, std::chrono::milliseconds ceiling, Fn fn) -> decltype(fn())
{
    using Value = decltype(fn());
    auto task = std::make_shared<std::packaged_task<Value()>>(std::move(fn));
    std::future<Value> done = task->get_future();
    std::thread([task] { (*task)(); }).detach();
    if (done.wait_for(ceiling) != std::future_status::ready)
    {
        cliLog(what + " did not return within " + std::to_string(ceiling.count()) + " ms; stopping");
        std::cout.flush();
        std::_Exit(1);
    }
    return done.get();
}

void logResult(const std::string &call, Result result)
{
    cliLog(call + " returned " + rialto_refplayer::toString(result));
}

ContractOptions makeContractOptions(const CliOptions &options)
{
    ContractOptions contract;
    contract.mimeType = options.mimeType;
    contract.validateCapabilities = options.validateCapabilities;
    contract.useWebAudio = options.useWebAudio;
    contract.priority = options.priority;
    contract.volume = options.desiredVolume;
    return contract;
}

bool awaitState(RecordingClient &client, PlayerState target, std::chrono::milliseconds ceiling)
{
    const std::string name = rialto_refplayer::toString(target);
    switch (client.waitForState(target, ceiling))
    {
    case RecordingClient::Wait::Reached:
        cliLog("Reached " + name);
        return true;
    case RecordingClient::Wait::Failed:
        cliLog("Playback failed before reaching " + name);
        return false;
    case RecordingClient::Wait::TimedOut:
        break;
    }
    cliLog("Timed out after " + std::to_string(ceiling.count()) + " ms waiting for " + name);
    return false;
}

bool awaitStateAfter(RecordingClient &client, PlayerState target, std::size_t previousCount,
                     std::chrono::milliseconds ceiling)
{
    const std::string name = rialto_refplayer::toString(target);
    switch (client.waitForStateAfter(target, previousCount, ceiling))
    {
    case RecordingClient::Wait::Reached:
        cliLog("Reached " + name);
        return true;
    case RecordingClient::Wait::Failed:
        cliLog("Playback failed before reaching " + name);
        return false;
    case RecordingClient::Wait::TimedOut:
        cliLog("Timed out after " + std::to_string(ceiling.count()) + " ms waiting for " + name);
        return false;
    }
    return false;
}

// The groups that do not use the player's pipeline, under one ceiling. Every group runs, so a
// failure in one does not hide the rest.
bool runContractChecks(const CliOptions &options)
{
    ContractOptions contract = makeContractOptions(options);

    return runWithCeiling("contract checks", std::chrono::milliseconds(options.timeoutMs), [contract] {
        bool passed = true;
        if (contract.validateCapabilities && !validateCapabilities(contract))
        {
            cliLog("validateCapabilities() failed");
            passed = false;
        }
        if (!validateWebAudio(contract))
        {
            cliLog("validateWebAudio() failed");
            passed = false;
        }
        if (!validateSupplementaryPipelineApis())
        {
            cliLog("validateSupplementaryPipelineApis() failed");
            passed = false;
        }
        if (!validateLogging())
        {
            cliLog("validateLogging() failed");
            passed = false;
        }
        return passed;
    });
}

using PipelineGroup = std::function<bool(firebolt::rialto::IMediaPipeline &, const rialto_refplayer::PipelineSources &)>;

// Runs one group of calls on the pipeline that the player is using, under a ceiling.
bool runPipelineGroup(const std::shared_ptr<rialto_refplayer::IRefPlayer> &player, const std::string &name,
                      std::chrono::milliseconds timeout, const PipelineGroup &group)
{
    bool groupPassed = false;
    const Result result = runWithCeiling("pipeline checks " + name, timeout, [&] {
        return player->runOnPipeline(
            [&](firebolt::rialto::IMediaPipeline &pipeline, const rialto_refplayer::PipelineSources &sources) {
                groupPassed = group(pipeline, sources);
            },
            timeout);
    });
    if (result != Result::Ok)
    {
        logResult("pipeline checks " + name, result);
        return false;
    }
    cliLog(std::string("Pipeline checks ") + name + (groupPassed ? " passed" : " failed"));
    return groupPassed;
}

// Tunes one URL through the public API and runs the pipeline checks on the pipeline that is
// playing it. The load does not autoplay: the calls that are only valid before PLAYING run at
// PREPARED, then play() follows. TUNE_TIME_MS therefore includes that short group.
RunSummary runPlayback(const CliOptions &options)
{
    RunSummary summary;
    const auto timeout = std::chrono::milliseconds(options.timeoutMs);
    const std::shared_ptr<rialto_refplayer::IRefPlayer> player = rialto_refplayer::createRefPlayer();
    if (!player)
    {
        cliLog("createRefPlayer() returned null");
        return summary;
    }

    // The library holds the client weakly, so it is kept alive here for the whole run. It is
    // set before initialize() so that no event is lost.
    const auto client = std::make_shared<RecordingClient>();
    player->setClient(client);

    rialto_refplayer::Options libraryOptions{};
    if (options.underflowMs)
    {
        libraryOptions.testVideoStarvation = std::chrono::milliseconds(*options.underflowMs);
    }
    const Result initResult = runWithCeiling(
        "initialize()", timeout, [player, libraryOptions] { return player->initialize(libraryOptions); });
    logResult("initialize()", initResult);
    bool ok = initResult == Result::Ok;
    // A failed check group is reported, but playback carries on so that the other groups still run.
    bool checksPassed = true;
    const ContractOptions contract = makeContractOptions(options);

    bool loaded = false;
    if (ok)
    {
        const Result loadResult = player->load(options.url, false);
        logResult("load()", loadResult);
        loaded = loadResult == Result::Ok;
        ok = loaded;
    }
    if (ok)
    {
        ok = awaitState(*client, PlayerState::Prepared, timeout);
    }
    if (ok)
    {
        checksPassed = runPipelineGroup(player, "before play", timeout,
                                        [](firebolt::rialto::IMediaPipeline &pipeline,
                                           const rialto_refplayer::PipelineSources &sources) {
                                            return validatePipelineBeforePlay(pipeline, sources);
                                        });
    }
    if (ok && options.enablePlayback)
    {
        const Result playResult = player->play();
        logResult("play()", playResult);
        ok = playResult == Result::Ok && awaitState(*client, PlayerState::Playing, timeout);
    }
    if (ok && options.underflowMs)
    {
        const std::size_t underflowCount = client->bufferUnderflowCount();
        if (!client->waitForBufferUnderflow(underflowCount, timeout))
        {
            cliLog("Timed out waiting for BufferUnderflow from the video source");
            ok = false;
        }
    }
    else if (ok && options.enablePlayback && player->state() == PlayerState::Playing)
    {
        const std::size_t pausedCount = client->stateCount(PlayerState::Paused);
        const Result pauseResult = player->pause();
        logResult("pause()", pauseResult);
        ok = pauseResult == Result::Ok && awaitStateAfter(*client, PlayerState::Paused, pausedCount, timeout);
        if (ok)
        {
            const std::size_t playingCount = client->stateCount(PlayerState::Playing);
            const Result resumeResult = player->play();
            logResult("play() after pause", resumeResult);
            ok = resumeResult == Result::Ok &&
                 awaitStateAfter(*client, PlayerState::Playing, playingCount, timeout);
        }
    }
    else if (ok && options.enablePlayback)
    {
        cliLog("Pause/resume check skipped: playback completed before the check");
    }
    if (ok && options.seekNs)
    {
        // The library seeks in milliseconds; --seek is given in nanoseconds.
        const int64_t positionMs = *options.seekNs / 1000000;
        const std::size_t seekingCount = client->stateCount(PlayerState::Seeking);
        const std::size_t playingCount = client->stateCount(PlayerState::Playing);
        const Result seekResult = player->seek(positionMs);
        logResult("seek(" + std::to_string(positionMs) + " ms)", seekResult);
        ok = seekResult == Result::Ok && awaitStateAfter(*client, PlayerState::Seeking, seekingCount, timeout) &&
             awaitStateAfter(*client, PlayerState::Playing, playingCount, timeout);
        if (ok)
        {
            const int64_t actualPositionMs = player->positionMs();
            const bool reachedTarget = actualPositionMs >= positionMs;
            cliLog("Seek position read back " + std::to_string(actualPositionMs) + " ms, expected at least " +
                   std::to_string(positionMs) + (reachedTarget ? "" : " (MISMATCH)"));
            ok = reachedTarget;
        }
    }
    if (ok && options.desiredVolume)
    {
        const Result volumeResult = player->setVolume(*options.desiredVolume);
        if (volumeResult == Result::NotSupported)
        {
            cliLog("setVolume() is not supported by this library build; the value is validated on the player's pipeline");
        }
        else
        {
            logResult("setVolume()", volumeResult);
            ok = volumeResult == Result::Ok;
        }
    }
    if (ok)
    {
        if (options.enablePlayback)
        {
            checksPassed = runPipelineGroup(player, "while playing", timeout,
                                            [contract](firebolt::rialto::IMediaPipeline &pipeline,
                                                       const rialto_refplayer::PipelineSources &sources) {
                                                return validatePipelineWhilePlaying(pipeline, sources, contract);
                                            }) &&
                           checksPassed;
        }
        else
        {
            cliLog("Pipeline checks while playing skipped: --no-playback");
        }
        checksPassed = runContractChecks(options) && checksPassed;
    }
    if (options.enablePlayback)
    {
        const std::array<std::pair<EventType, const char *>, 3> expectedNotifications{{
            {EventType::ProgressUpdate, "Position"},
            {EventType::BufferingChanged, "NetworkState"},
            {EventType::FirstFrameReceived, "FirstFrameReceived"},
        }};
        for (const auto &[type, name] : expectedNotifications)
        {
            if (!client->sawNotification(type))
            {
                cliLog(std::string("Expected playback notification was not observed: ") + name);
                checksPassed = false;
            }
        }
    }
    if (ok && options.enablePlayback && !options.isLive)
    {
        // The media's own length, when the library knows it, is added to the ceiling.
        const int64_t mediaMs = player->durationMs();
        cliLog("Waiting for playback to complete");
        ok = awaitState(*client, PlayerState::Complete,
                        timeout + std::chrono::milliseconds(mediaMs > 0 ? mediaMs : 0) +
                            std::chrono::milliseconds(options.underflowMs.value_or(0)));
    }

    summary.finalState = rialto_refplayer::toString(player->state());
    if (loaded)
    {
        const Result stopResult = player->stop();
        logResult("stop()", stopResult);
        if (ok)
        {
            ok = stopResult == Result::Ok && awaitState(*client, PlayerState::Stopped, timeout);
        }
    }
    runWithCeiling("destroy()", timeout, [player] { player->destroy(); });

    ok = ok && checksPassed;
    summary.events = client->eventCount();
    summary.passed = ok;
    cliLog(ok ? "Contract validation passed" : "Contract validation failed");
    return summary;
}

volatile std::sig_atomic_t gStopRequested = 0;

void onStopSignal(int)
{
    gStopRequested = 1;
}

enum class PlainWait
{
    Reached,
    Failed,
    Interrupted
};

// Waits with no ceiling, so a stream of any length can play out. Ctrl-C ends the wait.
PlainWait awaitStateOrInterrupt(RecordingClient &client, PlayerState target)
{
    constexpr std::chrono::milliseconds kSlice{200};
    while (gStopRequested == 0)
    {
        switch (client.waitForState(target, kSlice))
        {
        case RecordingClient::Wait::Reached:
            return PlainWait::Reached;
        case RecordingClient::Wait::Failed:
            return PlainWait::Failed;
        case RecordingClient::Wait::TimedOut:
            break;
        }
    }
    return PlainWait::Interrupted;
}

// Plays one URL through the public API with no contract, pipeline or negative checks. Plays until
// end of stream, or until Ctrl-C (always the case with --live), then stops and tears down.
RunSummary runPlainPlayback(const CliOptions &options)
{
    RunSummary summary;
    const auto timeout = std::chrono::milliseconds(options.timeoutMs);
    cliLog("Plain playback of " + options.url + " (no contract validation)");

    const std::shared_ptr<rialto_refplayer::IRefPlayer> player = rialto_refplayer::createRefPlayer();
    if (!player)
    {
        cliLog("createRefPlayer() returned null");
        return summary;
    }
    const auto client = std::make_shared<RecordingClient>();
    player->setClient(client);

    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);

    const rialto_refplayer::Options libraryOptions{};
    const Result initResult = runWithCeiling(
        "initialize()", timeout, [player, libraryOptions] { return player->initialize(libraryOptions); });
    logResult("initialize()", initResult);
    bool ok = initResult == Result::Ok;

    bool loaded = false;
    if (ok)
    {
        const Result loadResult = player->load(options.url, false);
        logResult("load()", loadResult);
        loaded = loadResult == Result::Ok;
        ok = loaded && awaitState(*client, PlayerState::Prepared, timeout);
    }
    if (ok)
    {
        const Result playResult = player->play();
        logResult("play()", playResult);
        ok = playResult == Result::Ok && awaitState(*client, PlayerState::Playing, timeout);
    }
    if (ok && options.seekNs)
    {
        const int64_t positionMs = *options.seekNs / 1000000;
        const Result seekResult = player->seek(positionMs);
        logResult("seek(" + std::to_string(positionMs) + " ms)", seekResult);
        ok = seekResult == Result::Ok;
    }
    if (ok && options.desiredVolume)
    {
        // Volume is a convenience here, so an unsupported setter does not end playback.
        logResult("setVolume()", player->setVolume(*options.desiredVolume));
    }
    if (ok)
    {
        cliLog(options.isLive ? "Playing; press Ctrl-C to stop"
                              : "Playing until end of stream; press Ctrl-C to stop early");
        // A live stream has no end, so it plays until Ctrl-C; reaching ERROR there is a failure.
        PlainWait waited =
            awaitStateOrInterrupt(*client, options.isLive ? PlayerState::Error : PlayerState::Complete);
        if (options.isLive && waited == PlainWait::Reached)
        {
            waited = PlainWait::Failed;
        }
        if (waited == PlainWait::Reached)
        {
            cliLog("Reached COMPLETE");
        }
        else if (waited == PlainWait::Interrupted)
        {
            cliLog("Stop requested");
        }
        else
        {
            cliLog("Playback failed");
            ok = false;
        }
    }

    summary.finalState = rialto_refplayer::toString(player->state());
    if (loaded)
    {
        const Result stopResult = player->stop();
        logResult("stop()", stopResult);
        if (ok)
        {
            ok = stopResult == Result::Ok && awaitState(*client, PlayerState::Stopped, timeout);
        }
    }
    runWithCeiling("destroy()", timeout, [player] { player->destroy(); });

    std::signal(SIGINT, SIG_DFL);
    std::signal(SIGTERM, SIG_DFL);

    summary.events = client->eventCount();
    summary.passed = ok;
    cliLog(ok ? "Playback finished" : "Playback failed");
    return summary;
}

} // namespace

int runCli(int argc, char **argv)
{
    CliOptions options;
    const ParseStatus parsed = parseArguments(argc, argv, options);
    if (parsed == ParseStatus::Help)
    {
        return 0;
    }
    if (parsed == ParseStatus::Error)
    {
        return 1;
    }

    RunSummary summary;
    if (options.playOnly)
    {
        summary = runPlainPlayback(options);
    }
    else if (options.url.empty())
    {
        cliLog("No URL provided; running the contract checks that do not need a player.");
        cliLog("Pipeline checks need --url: they run on the pipeline that is playing the media. Skipped.");
        summary.passed = runContractChecks(options);
        cliLog(summary.passed ? "Contract validation passed" : "Contract validation failed");
    }
    else
    {
        summary = runPlayback(options);
    }

    if (summary.passed && options.negativeRuns)
    {
        const int status =
            runWithCeiling("negative suite", kNegativeSuiteCeiling, [] { return runNegativeChecks(); });
        summary.passed = status == 0;
    }

    cliLog("summary: final state=" + summary.finalState + ", events=" + std::to_string(summary.events) +
           ", result=" + (summary.passed ? "PASS" : "FAIL"));
    return summary.passed ? 0 : 1;
}

} // namespace rialto_refplayer_cli

int main(int argc, char **argv)
{
    return rialto_refplayer_cli::runCli(argc, argv);
}
