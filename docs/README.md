# Rialto

Rialto provides a solution for implementing AV (audio and video) pipelines of containerised native applications and browsers while keeping hardware-specific handles and system resources within the trusted server process. It acts as an out-of-process media pipeline service: applications running inside containers communicate with a trusted server process that has direct access to the underlying media hardware, GStreamer infrastructure, and DRM subsystems.

At the product level, Rialto enables containerised browser runtimes and native applications to perform encrypted and unencrypted AV playback and web audio mixing, with full Media Source Extensions (MSE) support, while keeping hardware access and platform resource management within the trusted server process. At the module level, Rialto is structured as a client library (`RialtoClient`), a session server binary (`RialtoServer`), and a server manager library (`RialtoServerManager`). The production client/server and server-manager/session-server channels use protobuf-based IPC over Unix domain sockets; `RialtoServerManagerSim` is a separate HTTP-based test executable.

```mermaid
flowchart LR

%% Styles
classDef Apps stroke:#00B9F1,fill:#E6F7FD,stroke-width:2px
classDef RDKMW stroke:#75D701,fill:#F1FFE6,stroke-width:2px
classDef VL stroke:#808080,fill:#F2F2F2,stroke-width:2px

%% Apps Layer
    subgraph Apps["Apps & Runtimes"]
        FBApps["Firebolt Apps"]
        WPE_RT["WPE Runtime"]
    end

%% Middleware
    subgraph RDKMW["RDK Core Middleware"]
        AM["App Manager"]
        subgraph RialtoBlock["Rialto"]
            RC["RialtoClient\n(in-container library)"]
            RSM["RialtoServerManager"]
            RS["RialtoServer\n(out-of-container)"]
        end
        Thunder["WPEFramework (Thunder)"]
        Westeros["Westeros"]
    end

%% Vendor Layer
    subgraph VL["Vendor Layer"]
        GST["GStreamer Pipeline"]
        DRM["OpenCDM / DRM Libraries"]
        HAL["Platform Media HAL"]
    end

    Apps -->|Rialto Client API| RC
    RC -->|Protobuf RPC over Unix socket| RS
    RSM -->|spawns & manages| RS
    AM -->|IServerManagerService API| RSM
    RS --> GST
    RS --> DRM
    GST --> HAL

    class Apps Apps
    class RDKMW RDKMW
    class VL VL
```

**Key Features & Responsibilities:**

- **AV Pipeline Management**: Exposes `IMediaPipeline` for creating, loading, and controlling AV playback sessions with support for separate audio and video source attachment, MSE data feeding via shared memory, playback rate control, seeking, and quality-of-service reporting.
- **EME / DRM Key Management**: Exposes `IMediaKeys` for managing Encrypted Media Extension (EME) key sessions, including key generation, licence updates, session persistence, DRM store management, and cipher mode configuration (CENC, CBC1, CENS, CBCS).
- **Web Audio Playback**: Exposes `IWebAudioPlayer` for mixing PCM audio streams into the current audio output, with priority-based resource allocation for platforms with a limited number of concurrent audio mixers.
- **Shared Memory Data Channel**: Provides a shared memory buffer whose file descriptor is passed from server to client via the `GetSharedMemory` control RPC, allowing media segment data to be transferred without redundant data copies across process boundaries.
- **Container Lifecycle Management**: `RialtoServerManager` spawns and manages one `RialtoServer` process per application, applies resource limits (maximum simultaneous playback sessions and web audio players), manages session server states (UNINITIALIZED, INACTIVE, ACTIVE, NOT_RUNNING, SUSPENDED, ERROR), and performs periodic health checks via a ping/ack protocol.
- **Capability Discovery**: Exposes `IMediaCapabilities` — a unified capabilities interface (`mediacapabilitiesmodule.proto`) that reports audio and video decoder capabilities (`getSupportedAudioCapabilities()` / `getSupportedVideoCapabilities()`) — alongside the older `IMediaPipelineCapabilities` and `IMediaKeysCapabilities` interfaces for querying supported MIME types and DRM key systems at runtime. `IMediaCapabilities` supersedes the capability methods of `IMediaPipelineCapabilities`.
- **Subtitle and Text Track Support**: When the platform provides a text track plugin, Rialto attaches a dedicated GStreamer text track sink and manages subtitle rendering through a `TextTrackAccessor`.

---

## Design

Rialto is designed around strict process isolation. The `RialtoClient` library runs inside the containerised application and translates media control operations into protobuf RPC calls sent over a Unix domain socket; encoded media segments use the shared-memory data path described below. The `RialtoServer` process runs outside any container, holds access to GStreamer and DRM resources, and executes those operations on behalf of the client. This split ensures that hardware handles, DRM contexts, and GStreamer pipelines remain contained within the trusted server process.

The IPC layer is purpose-built to meet Rialto's specific requirements: per-connection client identity (pid/uid), in-band file descriptor passing for sharing memory buffer descriptors, and first-class asynchronous event delivery from server to client. The protobuf service definitions in `proto/` describe all RPC methods and events for the media pipeline, DRM, web audio, control, and server manager channels.

Shared memory is used for the media data path. The server creates one per-application `SharedMemoryBuffer` when `PlaybackService` switches to ACTIVE, and passes its fd to the client via a `GetSharedMemory` RPC call. The client library maps this buffer and writes encoded media segments through its frame writer; the server reads from the same buffer to feed GStreamer. This design avoids copying the media payload through the socket.

On the server side, GStreamer integration is managed by `GstGenericPlayer`, which wraps GStreamer pipeline construction and element management. The player is driven by a task queue so GStreamer element state changes and data operations run on a single dedicated worker thread. A separate `GstDispatcherThread` attaches a GLib bus watch (`gstBusCreateWatch`) to a private `GMainContext` and runs a `GMainLoop` on its own thread, translating bus messages (state changes, errors, end-of-stream) into server-side events. DRM operations are handled through the OpenCDM wrapper (`OcdmSystem`/`OcdmSession`).

The `RialtoServerManager` reads its configuration from a JSON file (`rialto-config.json`) at startup and uses it to set environment variables, paths, timeouts, and socket parameters for each spawned `RialtoServer`. It supports pre-loading a configurable number of server processes to reduce application startup latency.

Northbound interaction is through the public C++ factory and interface APIs in `media/public/include/` and `serverManager/public/include/`. Southbound interaction on the server side is through GStreamer, OpenCDM, and optional RDK GStreamer utilities, all abstracted by thin wrapper classes under `wrappers/`.

```mermaid
graph TD

    subgraph Container["Application Container"]
        AppCode["Application / Browser"]
        subgraph RialtoClientLib["RialtoClient Library"]
            ClientMP["MediaPipeline Client"]
            ClientMK["MediaKeys Client"]
            ClientWA["WebAudioPlayer Client"]
            ClientCtrl["Control Client"]
            ClientIPC["IPC Client Channel\n(protobuf over Unix socket)"]
        end
        AppCode -->|IMediaPipeline| ClientMP
        AppCode -->|IMediaKeys| ClientMK
        AppCode -->|IWebAudioPlayer| ClientWA
        AppCode -->|IControl| ClientCtrl
        ClientMP --> ClientIPC
        ClientMK --> ClientIPC
        ClientWA --> ClientIPC
        ClientCtrl --> ClientIPC
    end

    subgraph RSMBlock["Application Manager Process\n(RialtoServerManager library)"]
        RSMService["ServerManagerService\n(IServerManagerService)"]
        RSMConfig["ConfigHelper\n(rialto-config.json)"]
        RSMSpawner["Session Server App Manager\n(spawn / monitor / health-check)"]
        RSMService --> RSMConfig
        RSMService --> RSMSpawner
    end

    subgraph RSBlock["RialtoServer Process (one per app)"]
        IPCServer["IPC Server Channel\n(protobuf over Unix socket)"]
        SessionMgr["SessionServerManager\n(ISessionServerManager)"]
        PlaybackSvc["PlaybackService\n(session lifecycle, shm)"]
        subgraph GstPlayerBlock["GstGenericPlayer"]
            WorkerTh["WorkerThread\n(GStreamer task queue)"]
            GstDisp["GstDispatcherThread\n(bus event handling)"]
            GstPipeline["GStreamer Pipeline"]
        end
        MediaKeys["MediaKeysServerInternal\n(DRM / OpenCDM)"]
        ShmBuffer["SharedMemoryBuffer\n(anon fd, mmap)"]
        IPCServer --> SessionMgr
        SessionMgr --> PlaybackSvc
        PlaybackSvc --> WorkerTh
        PlaybackSvc --> ShmBuffer
        PlaybackSvc --> MediaKeys
        WorkerTh --> GstPipeline
        GstDisp --> GstPipeline
    end

    ClientIPC -->|Unix domain socket| IPCServer
    RSMSpawner -->|spawns| RSBlock
```

#### Threading Model

- **Threading Architecture**: Multi-threaded, with distinct threads for the server's main task dispatch, GStreamer operations, and GStreamer bus event handling.
- **Main Threads (`MainThread`)**: Event-loop threads on the server side that serialise non-GStreamer server operations. Each one accepts tasks from its registered clients via `enqueueTask()` or `enqueueTaskAndWait()` and processes them sequentially from a `std::deque`. Every object is accessed from a single main thread, but different modules use different ones, so a long operation in one module (for example a DRM license request) does not block the main thread of another:
  - One for all `MediaPipelineServerInternal` objects and one for all `WebAudioPlayerServerInternal` objects, both created by `PlaybackService`.
  - One per `MediaKeysServerInternal` object (shared with its `MediaKeySession` objects), created by `CdmService`.
  - One per `ControlServerInternal` object, created by `ControlService`.
- **Worker Threads**:
  - _`WorkerThread`_: One per `GstGenericPlayer` instance; processes GStreamer player tasks (attach source, push buffer, seek, set rate, flush, etc.) from a `std::queue`. All GStreamer element state changes and data operations are posted to this thread.
  - _`GstDispatcherThread`_: One per GStreamer pipeline; attaches a GLib bus watch (`gstBusCreateWatch`) to a private `GMainContext` and runs a `GMainLoop`, delivering bus messages (EOS, errors, state changes, QoS events) to the `GstGenericPlayer` client callbacks.
- **Session IPC Threads**:
  - _Session IPC thread_: Owned by `SessionManagementServer`; reads all requests of the client, and handles those of the control, capabilities and metrics modules itself.
  - _`ServiceExecutor`_: One thread each for the `MediaPipeline`, `MediaKeys` and `WebAudioPlayer` modules. Requests of one module run in order; requests of different modules do not wait for each other on the session IPC thread. The client connected and disconnected callbacks run only when all executors are idle.
- **Real-Time Priority**: The server threads on the web audio data path (session IPC thread, `WebAudioPlayer` executor, web audio `MainThread` and the `GstWebAudioPlayer` `WorkerThread`) request `SCHED_RR` priority 23, so that media streaming threads do not delay the small audio chunks. The request needs `CAP_SYS_NICE` or `RLIMIT_RTPRIO`; if it is refused, a warning is logged and the thread keeps its normal priority. Other threads, including the GStreamer streaming threads, do not inherit it.
- **Synchronization**: `MainThread` uses a `std::mutex` and `std::condition_variable` to protect the task queue. `WorkerThread` uses the same pattern. `GstDispatcherThread` runs a `GMainLoop` on a private `GMainContext`; an atomic `m_isGstreamerDispatcherActive` flag gates shutdown coordination.
- **Async / Event Dispatch**: Client notifications (playback state changes, need-data requests, QoS events) are produced on the worker and dispatcher threads and forwarded over the IPC server channel as protobuf event messages, delivering them asynchronously to the client-side event loop.

### Prerequisites and Dependencies

#### Platform and Integration Requirements

- **Build Dependencies**: `protobuf`, `protobuf-native`, `openssl`, `jsoncpp`, `gstreamer1.0`, `gstreamer1.0-plugins-base`, `glib-2.0`, `rdk-gstreamer-utils`, `virtual/vendor-rdk-gstreamer-utils-platform`. The `servermanager` package additionally depends on `mongoose`.
- **HAL**: Rialto accesses the platform media pipeline directly through GStreamer elements and the RDK GStreamer utilities wrapper (`IRdkGstreamerUtilsWrapper`). DRM access is through the OpenCDM (`open_cdm.h`) interface.
- **Process Launching**: `RialtoServer` is spawned as a child process by `RialtoServerManager`. The manager library is expected to be hosted by an application manager or framework integration layer.
- **Configuration Files**: `rialto-config.json` (installed from `rialto-config.in.json`). The file specifies environment variables for `RialtoServer`, the server binary path, startup timeout, health-check interval, socket permissions, and number of pre-loaded server processes. When `RIALTO_ENABLE_CONFIG_FILE` is enabled (not debug-build specific), a SoC file and a configured `overrides` file are also read, in increasing order of precedence.
- **Startup Order**: `RialtoServerManager` must be running before any application requests `initiateApplication()`. The server manager spawns `RialtoServer` instances on demand; when `numOfPreloadedServers` is configured to a non-zero value, server processes are pre-launched at startup to reduce application connect latency.

---

### Component State Flow

#### Initialization to Active State

The lifecycle begins when an application manager or framework calls `rialto::servermanager::service::create(stateObserver[, config])` to obtain an `IServerManagerService` instance. The server manager reads its configuration, then waits for `initiateApplication()` calls. On each call it selects a pre-loaded server when available or spawns a `RialtoServer` process, sends it a `SetConfigurationRequest` over the server-management socket (carrying resource limits, initial state, socket names, and log levels), and monitors its response. The `RialtoServer` receives the configuration, sets up its IPC server socket for clients, initialises the services and shared-memory buffer when entering ACTIVE, and emits a `StateChangedEvent`. The server manager forwards the state change to any registered `IStateObserver` and records the socket name returned by `getAppConnectionInfo()` for the client to connect to.

The component transitions through the following states during its lifecycle: **Initializing** (read config, allocate resources) → **Spawning** (fork RialtoServer process, send SetConfiguration) → **Active** (client-facing socket ready, accepting IPC connections) → **Shutdown** (deactivate sessions, unmap shared memory, terminate RialtoServer).

```mermaid
sequenceDiagram
    participant AppMgr as Application Manager
    participant RSM as RialtoServerManager
    participant RS as RialtoServer
    participant Client as RialtoClient (in container)

    AppMgr->>RSM: create(stateObserver)
    RSM->>RSM: Read rialto-config.json
    AppMgr->>RSM: initiateApplication(appId, ACTIVE, appConfig)
    RSM->>RS: select preloaded server or spawn RialtoServer process
    RS-->>RSM: StateChangedEvent(UNINITIALIZED)
    RSM->>RS: SetConfigurationRequest (socket, resources, logLevels)
    RS->>RS: Bind client IPC socket + initialise services
    RS-->>RSM: StateChangedEvent(ACTIVE)
    RS-->>RSM: SetConfigurationResponse
    RSM-->>AppMgr: stateChanged(appId, ACTIVE) via IStateObserver
    Client->>RS: Connect to client socket (RegisterClient RPC)
    RS-->>Client: RegisterClientResponse (control_handle, schema_version)
    Client->>RS: GetSharedMemory RPC
    RS-->>Client: GetSharedMemoryResponse (fd, size)
    Client->>Client: mmap shared memory buffer
```

#### Runtime State Changes

During normal operation, the server manager sends periodic `PingRequest` messages to each `RialtoServer`. The server aggregates acknowledgements from its internal session objects and responds with an `AckEvent`. If the configured number of consecutive failed health checks (including timeouts and unsuccessful acknowledgements, `numOfPingsBeforeRecovery`) is reached, the server manager triggers recovery for that server instance.

**State Change Triggers:**

- Application manager calls `changeSessionServerState(appId, INACTIVE)` to suspend an active session; the server manager sends a `SetState` RPC to the corresponding `RialtoServer`, which transitions its services to inactive, releasing active decoder resources.
- Application manager calls `changeSessionServerState(appId, NOT_RUNNING)` to terminate a session; the server manager signals the `RialtoServer` to shut down cleanly.
- A `StateChangedEvent(ERROR)` from `RialtoServer` indicates a server-side failure; the server manager notifies the registered `IStateObserver` and may recover or restart the server process.

**Context Switching Scenarios:**

- Transitioning from ACTIVE to INACTIVE destroys playback and DRM state rather than pausing it: `PlaybackService::switchToInactive()` clears all media pipelines and web audio players, and `CdmService::switchToInactive()` clears all media keys and sessions. The IPC socket stays available but the shared-memory buffer is destroyed; `ClientController` reacquires it automatically on return to ACTIVE, while applications must recreate their pipelines and DRM sessions after reactivation.
- Receiving an updated `setLogLevels()` call propagates new `LoggingLevels` values (named per-component `LoggingLevel` enum entries, converted to logger bitmasks internally) to all running `RialtoServer` instances at runtime via the server manager IPC channel.

---

### Call Flows

#### Initialization Call Flow

```mermaid
sequenceDiagram
    participant AppMgr as Application Manager
    participant RSM as RialtoServerManager
    participant Config as rialto-config.json
    participant RS as RialtoServer

    AppMgr->>RSM: create(stateObserver, config)
    RSM->>Config: Read configuration file
    Config-->>RSM: sessionServerPath, timeouts, socketPermissions, etc.
    AppMgr->>RSM: initiateApplication(appId, ACTIVE, appConfig)
    RSM->>RS: Select preloaded server or fork/exec RialtoServer
    RS-->>RSM: StateChangedEvent(UNINITIALIZED)
    RSM->>RS: SetConfigurationRequest over mgmt socket
    RS->>RS: Bind client IPC socket
    RS->>RS: Initialise services + SharedMemoryBuffer (anon fd) on switch to ACTIVE
    RS-->>RSM: StateChangedEvent(ACTIVE)
    RS-->>RSM: SetConfigurationResponse
    RSM-->>AppMgr: IStateObserver::stateChanged(appId, ACTIVE)
```

#### Request Processing Call Flow

The following shows the data path for an MSE playback session from client API call to GStreamer data injection.

The application supplies encoded media segments to `addSegment()`; RialtoClient's internal frame writer copies them into the mapped shared-memory partition using the request metadata retained internally. The client then calls `haveData()` to notify the server, which reads the frames and pushes them into GStreamer without sending the media payload over the socket.

```mermaid
sequenceDiagram
    participant App as Application
    participant RC as RialtoClient
    participant RS as RialtoServer
    participant SHM as Shared Memory
    participant GST as GStreamer Pipeline

    App->>RC: IMediaPipeline::load(MSE, mimeType, url)
    RC->>RS: LoadRequest (session_id, type, mime_type, url)
    RS-->>RC: LoadResponse
    App->>RC: IMediaPipeline::attachSource(MediaSourceAudio)
    RC->>RS: AttachSourceRequest (session_id, config)
    RS-->>RC: AttachSourceResponse (source_id)
    App->>RC: IMediaPipeline::allSourcesAttached()
    RC->>RS: AllSourcesAttachedRequest (session_id)
    RS-->>RC: AllSourcesAttachedResponse
    RS->>RC: NeedMediaDataEvent (source_id, request_id, frameCount, shmInfo)
    RC->>App: IMediaPipelineClient::notifyNeedMediaData(source_id, frameCount, requestId, nullptr)
    App->>RC: IMediaPipeline::addSegment(needDataRequestId, segment)
    RC->>SHM: Write encoded media segment via frame writer
    App->>RC: IMediaPipeline::haveData(status, needDataRequestId)
    RC->>RS: HaveDataRequest (session_id, status, num_frames, requestId)
    RS->>SHM: Read media data from shared memory
    RS->>GST: Push buffer into GStreamer src element (WorkerThread)
    RS->>RC: NeedMediaDataEvent (next request)
```

---

## Internal Modules

| Module / Class            | Description                                                                                                                                                                                                                                                                                                                           | Key Files                                                                             |
| ------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| `RialtoClient`            | Client-side library providing factory implementations for all public interfaces. Translates API calls into protobuf IPC requests and receives asynchronous event notifications from the server.                                                                                                                                       | `media/client/main/`, `media/client/ipc/`                                             |
| `RialtoServer`            | Server-side binary hosting the media pipeline, DRM, and web audio services. Accepts IPC connections from `RialtoClient` instances, dispatches operations to GStreamer and OpenCDM, and manages the shared memory buffer.                                                                                                              | `media/server/main/`, `media/server/service/`                                         |
| `GstGenericPlayer`        | GStreamer pipeline manager. Constructs and controls a GStreamer pipeline for AV playback, including source, decryption, audio/video sink elements. Uses a `WorkerThread` for all player task execution and a `GstDispatcherThread` for bus message handling.                                                                          | `media/server/gstplayer/include/GstGenericPlayer.h`, `media/server/gstplayer/source/` |
| `GstWebAudioPlayer`       | GStreamer-based web audio player. Manages a separate GStreamer pipeline for PCM audio mixing with the main audio output. Supports priority-based activation.                                                                                                                                                                          | `media/server/gstplayer/include/GstWebAudioPlayer.h`                                  |
| `SharedMemoryBuffer`      | Allocates and manages the anonymous shared memory region used to transfer media segments from client to server. Maintains partitions for multiple concurrent playback sessions and web audio players.                                                                                                                                 | `media/server/main/include/SharedMemoryBuffer.h`                                      |
| `MainThread`              | Task-queue thread on the server. Serialises the server-side operations of the module it is created for, except GStreamer tasks. Supports synchronous (`enqueueTaskAndWait`) and asynchronous (`enqueueTask`) posting.                                                                                                                 | `media/server/main/include/MainThread.h`                                              |
| `RialtoIpc`               | Custom protobuf-based IPC library implementing an RPC client and server over Unix domain sockets, with support for file descriptor passing and asynchronous server-to-client events. Both the client-side and server-side libraries are driven by an external event loop supplied by the caller.                                      | `ipc/client/`, `ipc/server/`, `ipc/common/`                                           |
| `RialtoServerManager`     | Library and simulator (`RialtoServerManagerSim`) that manages the lifecycle of `RialtoServer` processes. Reads `rialto-config.json`, spawns servers on demand, sends configuration, monitors health via ping/ack, and reports state changes to a registered `IStateObserver`.                                                         | `serverManager/service/`, `serverManager/public/`                                     |
| `MediaKeysServerInternal` | Server-side EME/DRM session manager. Manages OpenCDM key sessions, processes licence requests and updates, handles DRM store operations, and supports common encryption (CENC/CBCS).                                                                                                                                                  | `media/server/main/include/MediaKeysServerInternal.h`                                 |
| `Wrappers`                | Thin C++ interface wrappers around GStreamer (`GstWrapper`), GLib (`GlibWrapper`), OpenCDM (`OcdmSystem`, `OcdmSession`), the platform GStreamer utilities (`RdkGstreamerUtilsWrapper`), the text track plugin (`TextTrackPluginWrapper`), and WPEFramework Thunder (`ThunderWrapper`). Used to enable mock injection for unit tests. | `wrappers/include/`, `wrappers/source/`                                               |
| `Logging`                 | Component-scoped logging subsystem providing `RIALTO_LOG_*` macros at FATAL, ERROR, WARNING, MILESTONE, INFO, and DEBUG levels. Supports per-component log level control at runtime via `setLogLevels`.                                                                                                                               | `logging/include/RialtoLogging.h`                                                     |

---

## Component Interactions

Rialto interacts with platform and system components through three main paths: IPC with client applications (northbound), GStreamer and OpenCDM on the server side (southbound), and the server manager IPC channel for process lifecycle control.

### Interaction Matrix

| Target Component / Layer       | Interaction Purpose                                                                                                                   | Key APIs / Topics                                                                                     |
| ------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------- |
| **Application / Browser**      |                                                                                                                                       |                                                                                                       |
| `RialtoClient`                 | Receives media pipeline, DRM, and web audio control calls from the application; delivers state change and data-request callbacks      | `IMediaPipeline`, `IMediaKeys`, `IWebAudioPlayer`, `IControl`                                         |
| **Server Manager**             |                                                                                                                                       |                                                                                                       |
| `IServerManagerService`        | Application manager controls session server lifecycle, state, and log levels                                                          | `initiateApplication()`, `changeSessionServerState()`, `getAppConnectionInfo()`, `setLogLevels()`     |
| `IStateObserver`               | Receives asynchronous state change notifications from RialtoServerManager                                                             | `stateChanged(appId, state)`                                                                          |
| **GStreamer / HAL**            |                                                                                                                                       |                                                                                                       |
| `IGstWrapper`                  | Wraps GStreamer C API for pipeline construction, element state control, buffer push, seek, and bus polling                            | `gst_element_set_state()`, `gst_app_src_push_buffer()`, GStreamer bus                                 |
| `IGlibWrapper`                 | Wraps GLib API for object property access and type system calls needed by GStreamer                                                   | `g_object_set()`, `g_object_get()`                                                                    |
| `IRdkGstreamerUtilsWrapper`    | Wraps platform-specific RDK GStreamer utility functions used for audio/video sink configuration                                       | RDK GStreamer utils functions                                                                         |
| **DRM**                        |                                                                                                                                       |                                                                                                       |
| `IOcdmSystem` / `IOcdmSession` | OpenCDM interface for DRM key system operations: version query, key session creation, key challenge/response, secure store management | `createSession()`, `getLdlSessionsLimit()`, `deleteKeyStore()`, `deleteSecureStore()`, `getDrmTime()` |
| **Text Track (optional)**      |                                                                                                                                       |                                                                                                       |
| `ITextTrackPluginWrapper`      | WPEFramework text track plugin interface for subtitle rendering, enabled when `RIALTO_ENABLE_TEXT_TRACK` is set                       | `TextTrackAccessor`, GStreamer text track sink                                                        |
| **IPC Transport**              |                                                                                                                                       |                                                                                                       |
| `RialtoIpc`                    | Protobuf RPC over Unix domain sockets; carries all media pipeline, DRM, web audio, control, and server manager messages               | Unix domain sockets, protobuf serialisation, fd passing                                               |

### Events Published

| Event Name                    | IPC Topic                   | Trigger Condition                                                          | Subscriber                                                       |
| ----------------------------- | --------------------------- | -------------------------------------------------------------------------- | ---------------------------------------------------------------- |
| `NeedMediaDataEvent`          | `mediapipelinemodule.proto` | Server requires the next batch of encoded frames for a source              | `RialtoClient` → `IMediaPipelineClient::notifyNeedMediaData()`   |
| `PlaybackStateChangeEvent`    | `mediapipelinemodule.proto` | GStreamer pipeline state transitions (PLAYING, PAUSED, EOS, FAILURE, etc.) | `RialtoClient` → `IMediaPipelineClient::notifyPlaybackState()`   |
| `NetworkStateChangeEvent`     | `mediapipelinemodule.proto` | Buffering or network state changes                                         | `RialtoClient` → `IMediaPipelineClient::notifyNetworkState()`    |
| `PositionChangeEvent`         | `mediapipelinemodule.proto` | Periodic playback position update (~every 250 ms)                          | `RialtoClient` → `IMediaPipelineClient::notifyPosition()`        |
| `QosEvent`                    | `mediapipelinemodule.proto` | Video frame or audio sample dropped                                        | `RialtoClient` → `IMediaPipelineClient::notifyQos()`             |
| `BufferUnderflowEvent`        | `mediapipelinemodule.proto` | Audio or video buffer underflow detected                                   | `RialtoClient` → `IMediaPipelineClient::notifyBufferUnderflow()` |
| `PlaybackInfoEvent`           | `mediapipelinemodule.proto` | Periodic playback info sent ~every 32 ms while in PLAYING state            | `RialtoClient` → `IMediaPipelineClient::notifyPlaybackInfo()`    |
| `SourceFlushedEvent`          | `mediapipelinemodule.proto` | Source flush completed                                                     | `RialtoClient` → `IMediaPipelineClient::notifySourceFlushed()`   |
| `PlaybackErrorEvent`          | `mediapipelinemodule.proto` | Non-fatal per-source playback error (playback state unchanged)             | `RialtoClient` → `IMediaPipelineClient::notifyPlaybackError()`   |
| `FirstFrameReceivedEvent`     | `mediapipelinemodule.proto` | First frame received for a source                                          | `RialtoClient` → `IMediaPipelineClient::notifyFirstFrameReceived()` |
| `SetLogLevelsEvent`           | `mediapipelinemodule.proto` | Server requests new component log levels (emitted by `SetLogLevelsService`; `RialtoClient` does not currently subscribe to or handle this event) | `RialtoClient` (no current handler)                              |
| `LicenseRequestEvent`         | `mediakeysmodule.proto`     | DRM licence request challenge generated for a key session                  | `RialtoClient` → `IMediaKeysClient::onLicenseRequest()`          |
| `KeyStatusesChangedEvent`     | `mediakeysmodule.proto`     | DRM key status updated for a key session                                   | `RialtoClient` → `IMediaKeysClient::onKeyStatusesChanged()`      |
| `LicenseRenewalEvent`         | `mediakeysmodule.proto`     | DRM licence renewal required                                               | `RialtoClient` → `IMediaKeysClient::onLicenseRenewal()`          |
| `WebAudioPlayerStateEvent`    | `webaudioplayermodule.proto`| Web audio player state change (IDLE / PLAYING / PAUSED / EOS / FAILURE)    | `RialtoClient` → `IWebAudioPlayerClient::notifyState()`          |
| `ApplicationStateChangeEvent` | `controlmodule.proto`       | Server application state transitions (RUNNING / INACTIVE / UNKNOWN)        | `RialtoClient` → `IControlClient::notifyApplicationState()`      |
| `PingEvent`                   | `controlmodule.proto`       | Periodic server→client keepalive ping                                      | `RialtoClient` control module (responds automatically)           |
| `StateChangedEvent`           | `servermanagermodule.proto` | `RialtoServer` session state changes                                       | `RialtoServerManager` → `IStateObserver::stateChanged()`         |
| `AckEvent`                    | `servermanagermodule.proto` | Response to periodic server health-check ping                              | `RialtoServerManager` health-check handler                       |

### IPC Flow Patterns

**Primary Request / Response Flow:**

The client library serialises each control-plane API call into a protobuf request message and sends it over the per-application Unix domain socket. The server deserialises the request, executes the operation (typically enqueued onto `MainThread` or `WorkerThread`), and serialises the result back as a response message. The shared-memory media path is exempt: `IMediaPipeline::addSegment()` writes frames into the mapped buffer directly, and only the subsequent `haveData()` call sends a `HaveDataRequest` RPC.

```mermaid
sequenceDiagram
    participant App as Application
    participant RC as RialtoClient
    participant IPC as RialtoIpc (Unix socket)
    participant RS as RialtoServer

    App->>RC: IMediaPipeline::play()
    RC->>IPC: PlayRequest (session_id)
    IPC->>RS: Deserialise PlayRequest
    RS->>RS: Enqueue play operation on MainThread
    RS->>RS: MainThread posts GStreamer task to WorkerThread
    RS->>RS: gst_element_set_state(PLAYING)
    RS-->>IPC: PlayResponse
    IPC-->>RC: Deserialise PlayResponse
    RC-->>App: return true
    RS->>IPC: PlaybackStateChangeEvent(PLAYING)
    IPC->>RC: Deserialise event
    RC->>App: IMediaPipelineClient::notifyPlaybackState(PLAYING)
```

**Event Notification Flow:**

GStreamer bus events (EOS, state change, QoS, error) are received by the `GstDispatcherThread`, translated into server-side events, and forwarded over the IPC server channel as unsolicited event messages.

```mermaid
sequenceDiagram
    participant GST as GStreamer Bus
    participant GstDisp as GstDispatcherThread
    participant RS as RialtoServer IPC
    participant RC as RialtoClient
    participant App as Application

    GST->>GstDisp: GST_MESSAGE_EOS
    GstDisp->>RS: Enqueue HandleBusMessage on WorkerThread
    RS->>RS: WorkerThread enqueues EOS notification on MainThread
    RS->>RC: PlaybackStateChangeEvent(END_OF_STREAM)
    RC->>App: IMediaPipelineClient::notifyPlaybackState(END_OF_STREAM)
```

---

## Implementation Details

### Key External Library Integrations

Rialto accesses the platform media subsystem directly through the following wrapped interfaces:

| Wrapper / Interface                     | Purpose                                                                          | Implementation File                            |
| --------------------------------------- | -------------------------------------------------------------------------------- | ---------------------------------------------- |
| `IGstWrapper::gstInit()`                | Initialises the GStreamer library                                                | `wrappers/source/GstWrapper.cpp`               |
| `IGstWrapper::gstElementSetState()`     | Controls GStreamer pipeline and element state (NULL, READY, PAUSED, PLAYING)     | `wrappers/source/GstWrapper.cpp`               |
| `IGstWrapper::gstAppSrcPushBuffer()`    | Pushes encoded media buffers into the GStreamer appsrc element                   | `wrappers/source/GstWrapper.cpp`               |
| `IGstWrapper::gstElementSendEvent()`    | Sends seek and flush events to the GStreamer pipeline                            | `wrappers/source/GstWrapper.cpp`               |
| `IGstWrapper::gstBusCreateWatch()` | Creates a GLib bus watch attached to `GstDispatcherThread`'s private `GMainContext` | `wrappers/source/GstWrapper.cpp`               |
| `IGlibWrapper::gObjectSet()`            | Sets GStreamer element properties (video geometry, audio parameters)             | `wrappers/source/GlibWrapper.cpp`              |
| `IRdkGstreamerUtilsWrapper`             | Provides platform-specific audio/video sink setup functions                      | `wrappers/source/RdkGstreamerUtilsWrapper.cpp` |
| `IOcdmSystem::createSession()`          | Creates an OpenCDM DRM session for a given key system                            | `wrappers/source/OcdmSystem.cpp`               |
| `IOcdmSystem::getLdlSessionsLimit()`    | Queries the maximum number of limited-duration licence sessions                  | `wrappers/source/OcdmSystem.cpp`               |
| `IOcdmSystem::deleteKeyStore()`         | Deletes the key store for the active key system                                  | `wrappers/source/OcdmSystem.cpp`               |
| `IOcdmSystem::deleteSecureStore()`      | Deletes the DRM secure store for the active key system                           | `wrappers/source/OcdmSystem.cpp`               |
| `IOcdmSystem::getDrmTime()`             | Returns the DRM system clock time                                                | `wrappers/source/OcdmSystem.cpp`               |

### Key Implementation Logic

- **State / Lifecycle Management**: Session server state (UNINITIALIZED, INACTIVE, ACTIVE, NOT_RUNNING, SUSPENDED, ERROR) is tracked in the `RialtoServerManager`. On the server side, the `IPlaybackService` interface exposes `switchToActive()` and `switchToInactive()` to change service availability. Playback state (IDLE, PLAYING, PAUSED, SEEKING, SEEK_DONE, STOPPED, END_OF_STREAM, FAILURE) is managed within `GstGenericPlayer` and propagated via the `GstDispatcherThread`.
  - State transition logic: `serverManager/service/source/`, `media/server/service/source/`

- **Event Processing**: GStreamer bus messages are polled by `GstDispatcherThread` in a loop and dispatched to `IGstDispatcherThreadClient` callbacks implemented by `GstGenericPlayer`. The player then enqueues corresponding state or notification events onto the `MainThread` for serialised processing and IPC dispatch. Need-data requests originate from the `GstSrc` element's need-data signal, also handled on the `WorkerThread`.

- **Error Handling Strategy**: GStreamer errors received as `GST_MESSAGE_ERROR` are translated into a `PlaybackState::FAILURE` notification to the client. OpenCDM errors are mapped to `MediaKeyErrorStatus` values (OK, FAIL, BAD_SESSION_ID, NOT_SUPPORTED, INVALID_STATE, INTERFACE_NOT_IMPLEMENTED, BUFFER_TOO_SMALL, OUTPUT_RESTRICTED) returned synchronously from `IMediaKeys` methods. IPC-level failures result in the client receiving a failure response or a disconnect notification.

- **Logging & Diagnostics**: All Rialto components use `RIALTO_LOG_*` macros defined in `logging/include/RialtoLogging.h`. Log output is per-component (CLIENT, SERVER, IPC, SERVER_MANAGER, COMMON) and per-level (FATAL, ERROR, WARNING, MILESTONE, INFO, DEBUG). Log levels can be reconfigured at runtime via the `setLogLevels()` API on `IServerManagerService`. A custom `ILogHandler` can be registered to redirect server manager logs to an external sink.
  - RDK Logger component names: `RIALTO_COMPONENT_CLIENT`, `RIALTO_COMPONENT_SERVER`, `RIALTO_COMPONENT_IPC`, `RIALTO_COMPONENT_SERVER_MANAGER`, `RIALTO_COMPONENT_COMMON`.

---

## Configuration

### Key Configuration Files

| Configuration File                                   | Purpose                                                                                                                                                                                          | Override Mechanism                                                                                                  |
| ---------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------- |
| `/etc/rialto-config.json` and `/etc/rialto-soc.json` | Base and SoC-specific server manager runtime parameters: server binary path, environment variables, timeouts, socket permissions, pre-loaded server count, health-check interval, and log levels | Files are read in order; when `RIALTO_ENABLE_CONFIG_FILE` is enabled, the SoC file and the configured override file can replace earlier values — overrides are not restricted to debug builds |

### Key Configuration Parameters

| Parameter                      | Type   | Default                                                                                                      | Description                                                                                                                                                         |
| ------------------------------ | ------ | ------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `sessionServerPath`            | string | `/usr/bin/RialtoServer`                                                                                      | Path to the `RialtoServer` executable spawned for each application                                                                                                  |
| `startupTimeoutMs`             | int    | `0`                                                                                                          | Maximum milliseconds to wait for a `RialtoServer` to become ready (0 = no timeout)                                                                                  |
| `healthcheckIntervalInSeconds` | int    | `5`                                                                                                          | Interval in seconds between server health-check pings                                                                                                               |
| `socketPermissions`            | int    | `666`                                                                                                        | Chmod-style permissions (e.g. 666) converted to a mode (e.g. 0666) and applied to the client-facing IPC socket file                                                 |
| `socketOwner`                  | string | `""`                                                                                                         | User name applied via `chown` to the client-facing IPC socket file                                                                                                  |
| `socketGroup`                  | string | `""`                                                                                                         | Group name applied via `chown` to the client-facing IPC socket file                                                                                                 |
| `numOfPreloadedServers`        | int    | `0`                                                                                                          | Number of `RialtoServer` processes to pre-launch at startup to reduce application connect latency                                                                   |
| `numOfPingsBeforeRecovery`     | int    | `3`                                                                                                          | Number of consecutive failed health checks (including timeouts and unsuccessful acknowledgements) before the server manager triggers recovery for a server instance |
| `logLevel`                     | uint   | `3`                                                                                                          | Default numeric logging level (0 = FATAL through 5 = DEBUG) applied to all Rialto components at startup                                                             |
| `environmentVariables`         | list   | `XDG_RUNTIME_DIR=/tmp`, `GST_REGISTRY=/opt/.gstreamer/registry.bin`, `WESTEROS_SINK_USE_ESSRMGR=1` | Environment variables set for every spawned `RialtoServer` process                                                                                                  |
| `extraEnvVariables`            | list   | `[]`                                                                                                         | Additional environment variables merged into the server environment                                                                                                 |

### Runtime Configuration

Log levels for the server-side Rialto processes (server manager and session servers) can be changed at runtime without restarting any process. Note that `clientLoggingLevel` is propagated via `SetLogLevelsEvent`, but `RialtoClient` does not currently subscribe to that event, so it does not enable logging inside the application process:

```cpp
// Via IServerManagerService API (called by the application manager integration)
LoggingLevels logLevels;
logLevels.defaultLoggingLevel = LoggingLevel::DEBUG;
logLevels.clientLoggingLevel = LoggingLevel::DEBUG;
logLevels.sessionServerLoggingLevel = LoggingLevel::DEBUG;
logLevels.ipcLoggingLevel = LoggingLevel::DEBUG;
logLevels.serverManagerLoggingLevel = LoggingLevel::DEBUG;
logLevels.commonLoggingLevel = LoggingLevel::DEBUG;
serverManagerService->setLogLevels(logLevels);
```

### Configuration Persistence

Persistent configuration is read from `rialto-config.json` at `RialtoServerManager` startup. Runtime log level changes applied via `setLogLevels()` take effect immediately in the server manager and all active session server processes; they do not affect logging inside client application processes, since `RialtoClient` has no `SetLogLevelsEvent` handler.

---
