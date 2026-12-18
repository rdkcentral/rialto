#include "PlayerStateMachine.h"

#include "RialtoNames.h"

namespace rialto_refplayer
{

using firebolt::rialto::NetworkState;
using firebolt::rialto::PlaybackState;

PlayerStateMachine::PlayerStateMachine(std::shared_ptr<EventBus> bus, std::shared_ptr<Logger> logger)
    : m_bus(std::move(bus)), m_logger(std::move(logger))
{
}

void PlayerStateMachine::setState(PlayerState next, const std::string &reason)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        transitionLocked(next, reason);
    }
    drain();
}

void PlayerStateMachine::fail(const std::string &description)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        failLocked(description);
    }
    drain();
}

void PlayerStateMachine::reject(const std::string &description)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        logLocked("rejected: " + description);
        Event event;
        event.type = EventType::Failed;
        event.description = description;
        publishLocked(event);
    }
    drain();
}

void PlayerStateMachine::onPlaybackState(PlaybackState rialtoState)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const PlayerState current = m_state.load();

        // Initializing: the callback belongs to the pipeline being replaced.
        // Stopping: a stop finishes on STOPPED alone, so a late PLAYING or PAUSED must not undo it.
        if (current == PlayerState::Initializing)
        {
            logLocked("ignoring Rialto " + toString(rialtoState) + " while initializing");
        }
        else if (current == PlayerState::Stopping && rialtoState != PlaybackState::STOPPED &&
                 rialtoState != PlaybackState::FAILURE)
        {
            logLocked("ignoring Rialto " + toString(rialtoState) + " while stopping");
        }
        else
        {
            switch (rialtoState)
            {
            case PlaybackState::PLAYING:
                transitionLocked(PlayerState::Playing, "Rialto PLAYING");
                break;
            case PlaybackState::PAUSED:
                transitionLocked(PlayerState::Paused, "Rialto PAUSED");
                break;
            case PlaybackState::SEEKING:
                if (current != PlayerState::Seeking)
                {
                    m_preSeekState = current;
                }
                transitionLocked(PlayerState::Seeking, "Rialto SEEKING");
                break;
            case PlaybackState::SEEK_DONE:
                transitionLocked(resolveSeekLocked(), "Rialto SEEK_DONE");
                break;
            case PlaybackState::STOPPED:
                transitionLocked(PlayerState::Stopped, "Rialto STOPPED");
                break;
            case PlaybackState::END_OF_STREAM:
                transitionLocked(PlayerState::Complete, "Rialto END_OF_STREAM");
                break;
            case PlaybackState::FAILURE:
                failLocked("Rialto reported FAILURE");
                break;
            case PlaybackState::IDLE:
            case PlaybackState::UNKNOWN:
                logLocked("Rialto playback state " + toString(rialtoState) + " ignored");
                break;
            }
        }
    }
    drain();
}

void PlayerStateMachine::onPlaybackError(const std::string &description)
{
    if (!acceptingRialto())
    {
        m_logger->info("ignoring playback error while initializing: " + description);
        return;
    }
    fail(description);
}

void PlayerStateMachine::onNetworkState(NetworkState rialtoState)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_state.load() == PlayerState::Initializing)
        {
            logLocked("ignoring Rialto network state " + toString(rialtoState) + " while initializing");
        }
        else
        switch (rialtoState)
        {
        case NetworkState::BUFFERING:
        case NetworkState::BUFFERING_PROGRESS:
        case NetworkState::STALLED:
            setBufferingLocked(true);
            break;
        case NetworkState::BUFFERED:
        case NetworkState::IDLE:
            setBufferingLocked(false);
            break;
        case NetworkState::FORMAT_ERROR:
        case NetworkState::NETWORK_ERROR:
        case NetworkState::DECODE_ERROR:
            failLocked("Rialto network state " + toString(rialtoState));
            break;
        case NetworkState::UNKNOWN:
            logLocked("Rialto network state UNKNOWN ignored");
            break;
        }
    }
    drain();
}

bool PlayerStateMachine::waitForState(PlayerState target, std::chrono::milliseconds timeout)
{
    std::unique_lock<std::mutex> lock(m_mutex);
    return m_cv.wait_for(lock, timeout, [this, target] { return m_state.load() == target; });
}

void PlayerStateMachine::resetForLoad()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_buffering = false;
    m_preSeekState = PlayerState::Playing;
    m_stateBeforeBuffering = PlayerState::Playing;
}

void PlayerStateMachine::transitionLocked(PlayerState next, const std::string &reason)
{
    const PlayerState previous = m_state.load();
    if (previous == next)
    {
        return;
    }
    m_state.store(next);
    logLocked(std::string("state ") + toString(previous) + " -> " + toString(next) + " (" + reason + ")");

    Event event;
    event.type = EventType::StateChanged;
    event.state = next;
    publishLocked(event);
    m_cv.notify_all();
}

void PlayerStateMachine::failLocked(const std::string &description)
{
    transitionLocked(PlayerState::Error, description);

    Event event;
    event.type = EventType::Failed;
    event.description = description;
    publishLocked(event);
}

void PlayerStateMachine::setBufferingLocked(bool buffering)
{
    if (buffering == m_buffering)
    {
        return;
    }
    m_buffering = buffering;

    Event event;
    event.type = EventType::BufferingChanged;
    event.buffering = buffering;
    publishLocked(event);

    const PlayerState current = m_state.load();
    if (buffering && current == PlayerState::Playing)
    {
        m_stateBeforeBuffering = current;
        transitionLocked(PlayerState::Buffering, "buffering");
    }
    else if (!buffering && current == PlayerState::Buffering)
    {
        transitionLocked(m_stateBeforeBuffering, "buffered");
    }
}

PlayerState PlayerStateMachine::resolveSeekLocked() const
{
    switch (m_preSeekState)
    {
    case PlayerState::Paused:
        return PlayerState::Paused;
    case PlayerState::Prepared:
        return PlayerState::Prepared;
    default:
        return PlayerState::Playing;
    }
}

void PlayerStateMachine::logLocked(const std::string &line)
{
    Outgoing out;
    out.isLog = true;
    out.log = line;
    m_outbox.push_back(std::move(out));
}

void PlayerStateMachine::publishLocked(const Event &event)
{
    Outgoing out;
    out.event = event;
    m_outbox.push_back(std::move(out));
}

void PlayerStateMachine::drain()
{
    std::unique_lock<std::mutex> lock(m_mutex);
    if (m_draining)
    {
        return;
    }
    m_draining = true;
    while (!m_outbox.empty())
    {
        Outgoing out = std::move(m_outbox.front());
        m_outbox.pop_front();
        lock.unlock();
        if (out.isLog)
        {
            m_logger->info(out.log);
        }
        else
        {
            m_bus->publish(out.event);
        }
        lock.lock();
    }
    m_draining = false;
}

} // namespace rialto_refplayer
