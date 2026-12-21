# Rialto Reference Player

A playback library over the public Rialto client API (`IControl`, `IMediaPipeline`, and `IMediaCapabilities` for the decoder lists), with an AAMP-compatible JavaScript binding for the WPE WebProcess and a command-line front-end for debugging outside a browser.

It was built to the phase-1 component design, `REFERENCE_PLAYER_COMPONENT_DESIGN.md` one level up. Phase 1 plays local non-fragmented MP4 files over MSE: H.264, H.265, VP9 or AV1 video, and AAC, MP3, Opus, E-AC-3, FLAC or integer PCM audio. Phases 2 to 5 are declared in the API and answer `NotSupported` until they are implemented.

## Layout

| Path | Contents |
|------|----------|
| `include/rialto_refplayer/` | Public library API: `IRefPlayer`, `RefPlayerTypes.h` (`PlayerState`, `Result`, `Options`), `RefPlayerEvent.h` (`Event`, `IRefPlayerClient`) |
| `src/core/` | `libRialtoRefPlayer` internals: `RefPlayer` (command validation), `CommandWorker`, `PlayerStateMachine`, `EventBus`, `PositionTracker`, `RialtoSession`, `SourceManager`, `MediaFeeder`, `PipelineCallbacks`, `DecoderCapabilities` (decoder lists as JSON), `Logger` |
| `src/demux/` | `IDemuxer` seam, `TrackModel`, `DemuxerRegistry.cpp` (MP4 adapter), `Mp4Demuxer.{h,cpp}` (parser) |
| `src/frontend/cli/` | `rialto_reference_player`: option parsing and driver (`main.cpp`), contract checks (`ContractValidator`), negative API suite (`NegativeChecks`), and the log helper (`CliLog.h`) |
| `src/frontend/jsbinding/` | `libRialtoPlayerJSBindings.so`: JavaScriptCore class `RialtoMediaPlayer`, exports `RialtoPlayer_LoadJS` and `RialtoPlayer_UnloadJS` only |
| `test/mocks/rialto/` | Mock Rialto headers for building without the client (mock mode) |
| `test/mocks/JavaScriptCore/`, `test/mocks/glib/`, `test/mocks/stubs/` | Compile-time JavaScriptCore and GLib declarations and empty stub definitions, for checking the binding without the WebKit SDK. Not part of the recipe |
| `test/unit/RefPlayerTest.cpp` | Host test for the library against a scripted mock pipeline |

## Threading and lifetime rules

- **Control calls** (`load`, `play`, `pause`, `stop`, `seek`) validate what they can, enqueue on the command worker, and return. Completion and failure are events.
- **Getters** (`positionMs`, `durationMs`, `state`) read cached atomics and never touch Rialto. `durationMs` comes from Rialto's `notifyDuration`; when the server sends none, the library uses the length of the parsed media at PREPARED and logs a warning. A later `notifyDuration` replaces it. The decoder capability getters return JSON that `initialize()` fetched once.
- **State** moves only from Rialto callbacks, except for the states the worker owns (INITIALIZING, PREPARING, PREPARED, STOPPING, RELEASED, IDLE). Callbacks are dropped while INITIALIZING, so a stale PLAYING from the pipeline being replaced cannot land.
- **Teardown order** is fixed: join the feeder, remove the sources, release the pipeline, and keep the control registration.
- **JavaScriptCore** is touched only on the JS thread. Library events hop there with `g_idle_add_full`. Finalize only reads the private pointer.

## How to build

### Yocto (target build)

The recipe is `rialto-reference-player_1.0.bb`. It needs the `enable_rialto` distro feature and links `libRialtoClient`. The JavaScript binding is built with `PACKAGECONFIG = "js-binding"`, which adds `wpe-webkit` to the build dependencies and packages the binding as `${PN}-jsbindings`.

### CMake

```bash
cmake -S . -B build -DRIALTO_INCLUDE_DIR=/usr/include/rialto -DRIALTO_CLIENT_LIB=/usr/lib/libRialtoClient.so
cmake --build build
```

| Option | Default | Meaning |
|--------|---------|---------|
| `REFERENCE_PLAYER_USE_MOCKS` | OFF | Build against `test/mocks/rialto` instead of the installed client. Also selected automatically when the Rialto headers or library are missing |
| `REFERENCE_PLAYER_BUILD_JS_BINDING` | OFF | Build `libRialtoPlayerJSBindings.so`. Needs JavaScriptCore and GLib through pkg-config |
| `REFERENCE_PLAYER_JSC_PKG` | `javascriptcoregtk-4.1` | pkg-config name of the JavaScriptCore package. It is platform-dependent. The Yocto recipe sets `wpe-webkit-1.1` for the WPE target |
| `REFERENCE_PLAYER_BUILD_TESTS` | OFF | Build the host test. Requires mock mode |

`REFERENCE_PLAYER_ENABLE_LOCAL_DEMUXER` is retired. The MP4 demuxer is always built.

## Host test

The host test drives the library against the scripted mock pipeline, which answers each call as a server would, on its own thread. It needs no device and no MP4 file, because a fake demuxer supplies the track model.

```bash
cmake -S . -B build-test -DREFERENCE_PLAYER_USE_MOCKS=ON -DREFERENCE_PLAYER_BUILD_TESTS=ON
cmake --build build-test && ctest --test-dir build-test --output-on-failure
```

It covers play, pause, seek and stop with release, end of stream, reload without stop, an unsupported source, illegal commands, destroy during playback, rapid load and stop, stop immediately followed by load, and the decoder capability JSON, including when `IMediaCapabilities` is unavailable. It has been run under AddressSanitizer, UBSan and ThreadSanitizer.

The mock headers mirror only the subset of the Rialto v0.25.0 public headers that the code calls, plus the v1.0.0 decoder capability types in `IMediaCapabilities.h`. Check them against the real headers before trusting a mock-mode run.

## Running on target

The client connects to the Rialto server through `RIALTO_SOCKET_PATH`. The application must be ACTIVE in the server manager before a media pipeline can be created:

```bash
RialtoServerManagerSim &
curl -X POST -d "refplayer" 127.0.0.1:9008/SetState/RefPlayer/Active
export RIALTO_SOCKET_PATH=/tmp/refplayer
```

The library's `initialize()` fails with `ApplicationNotRunning` when the application is not RUNNING. That is a distinct result, so the failure is not mistaken for a Rialto error.

## Logging

Rialto `notifyMetric` callbacks are logged at debug level (source ID, type and phase)
and forwarded to the application as `metric` events, independently of the logging level.

Lines are `[rialto-ref-player] HH:MM:SS.mmm LEVEL tid=<id> message`. The sink is stdout, which the test app reads from `/package/logs.txt`. Debug detail is enabled with `Options::verboseLogging`.

The tune-time marker is printed once per load, at the first frame:

```
[rialto-ref-player] TUNE_TIME_MS=<n>
```

Its format is a consumed interface for the test app's tune-time panel. Change it only together with `testutils.js`.

## Playback metrics in JavaScript

Register before loading media to receive Rialto metrics through the existing JS-thread
event queue. Metrics are delivered individually, without progress-event coalescing.

```js
player.addEventListener("metric", (event) => {
    console.log(event.sourceId, event.type, event.phase, event.count);
});
```

The payload has numeric `sourceId`, `type` and `phase` fields; `type` and `phase`
are the underlying Rialto `MetricType` and `MetricPhase` values. All 64-bit fields
are decimal strings to preserve integer precision: `presentationTimeStampNs`,
`count`, `durationNs`, `observedAtMonotonicNs` and `observedAtUnixNs`.
The first three are omitted when Rialto supplies no value (a supplied zero is `"0"`).
The two observation timestamps are always present. This forwards notifications
emitted by Rialto. No metric types are subscribed by default.

After `initConfig()`, select the metric types to receive:

```js
player.setMetricSubscription([1, 7]); // video frame drops and buffer underflows
player.setMetricSubscription([]);     // disable all metrics
```

Each call replaces the entire subscription. Values are numeric integers:
1 = `VIDEO_FRAME_DROP`, 2 = `AUDIO_FRAME_DROP`, 3 = `VIDEO_DECODE_ERROR`,
4 = `AUDIO_DECODE_ERROR`, 5 = `VIDEO_FRAME_REPEAT`, 6 = `AUDIO_GAP`,
7 = `BUFFER_UNDERFLOW`. Invalid arguments throw an error without changing the
subscription. The method returns `true` when the command is queued, not when
Rialto has applied it; otherwise it returns `false` and logs the rejection.
A Rialto rejection emits `playbackFailed` without changing playback state or
the saved subscription. Successful selections survive reload/stop and are
reapplied when a pipeline is created; a restore failure fails that load.

## Buffer-underflow notifications in JavaScript

Register for `bufferUnderflow` to receive each Rialto buffer-underflow notification
on the JS thread:

```js
player.addEventListener("bufferUnderflow", (event) => {
    console.log("Buffer underflow on source:", event.sourceId);
});
```

The event contains the numeric `sourceId`. It is forwarded independently from
`metric` events (including metrics whose type is `BUFFER_UNDERFLOW`); receiving
this notification does not itself change playback state or imply recovery.

For a deterministic server-side underflow test, run the contract CLI with
`--underflow-ms <duration>`. The feeder withholds video requests after PLAYING
for that duration and resumes afterwards:

```bash
rialto_reference_player --url file:///media/clip.mp4 --underflow-ms 2000
```

The same listener supports `firstFrameReceived` and `sourceFlushed`. Each carries
the numeric Rialto `sourceId`.

## Decoder capabilities in JavaScript

`RialtoMediaPlayer` has two methods that are not in AAMP: `getSupportedAudioCapabilities()` and `getSupportedVideoCapabilities()`. Each returns a JSON string of Rialto's `IMediaCapabilities` answer, which `initConfig()` fetches once with two blocking IPC calls. Later calls read the cached copy, also after `release()`.

```js
const player = new RialtoMediaPlayer();
player.initConfig({});
const audio = player.getSupportedAudioCapabilities(); // undefined before initConfig()
if (audio !== undefined) {
    const aac = JSON.parse(audio).capabilities.find((entry) => entry.aac)?.aac; // profiles keyed "LC", "HE_V1", ...
}
```

The field names and enumerator names are Rialto's, from `AudioDecoderCapabilities.h` and `VideoDecoderCapabilities.h`. A codec the platform lacks is omitted. Audio profiles are keyed by name in enumerator order. A value outside the enum is `"UNKNOWN"`.

```json
{"interfaceVersion":"","schemaVersion":"","capabilities":[{
  "pcm":{"base":{"maxBitrateInBps":1536000,"maxChannels":8,"maxSampleRateInHz":192000,"maxBitDepth":24}},
  "aac":{"profiles":{"LC":{"maxBitrateInBps":576000,"maxChannels":6,"maxSampleRateInHz":96000,"maxBitDepth":24}}}}]}

{"interfaceVersion":"","schemaVersion":"","capabilities":[{"codecCapabilities":{
  "h265":{"profiles":[{"type":"H265_MAIN_10","maxLevel":"H265_LEVEL_5_1","maxBitrateInBps":40000000}],
          "dynamicRanges":["SDR","HDR10"]}}}]}
```

- `undefined` means the methods were called before `initConfig()`, or Rialto could not create the capabilities factory or object. The library logs a warning, and `initConfig()` still succeeds.
- An empty `capabilities` array means Rialto reported no decoders, or the IPC call failed. Rialto does not tell the two apart.

## Command-line front-end

`rialto_reference_player` drives the library through the public API, with bounded waits, and runs the contract checks and the negative suite. It is a debugging aid, not the acceptance gate.

The pipeline contract checks run on the pipeline that is playing the media, not on a separate one. The library exposes it through `IRefPlayer::runOnPipeline()`, which runs the task on the command worker, so it cannot overlap load, stop or teardown. The CLI loads without autoplay and runs two groups:

- **Before play (at PREPARED):** `setVideoWindow` to demuxed video dimensions, `setMetricSubscription`, `setSyncOff` (documented as valid only before PLAYING), `setSourcePosition`, and `renderFrame`.
- **While PLAYING:** pause/resume state transitions, low latency, playback rate, client retrieval, sync, mute and stream sync mode (on the audio source, and put back afterwards), volume, video sink controls and statistics (`setImmediateOutput` and `setReportDecodeErrors` with read-back, `getStats`, `getFrameCounters`, and `getQueuedFrames`), `processAudioGap`, `flush`, buffering limit, use-buffering, duration, and an advancing position. Subtitle APIs run on a supplementary probe with an attached subtitle source. Audio and video dependent checks are skipped when the corresponding source is absent.

Capability, WebAudio, logging, and supplementary source-switch/subtitle/flush-notification probes do not use the player's pipeline. They run after the pipeline checks. Every group runs even when an earlier one fails.

The capability probe logs the pipeline MIME types, properties and video-master flag, the key systems, and the audio and video decoder capabilities from `IMediaCapabilities`. It fails when a factory or capabilities object is null, or when a decoder list is empty while the pipeline capabilities report MIME types of the same kind.

```bash
rialto_reference_player --url file:///media/clip.mp4 --set-volume 0.5 --seek 2000000000
rialto_reference_player --url file:///media/clip.mp4 --underflow-ms 2000
rialto_reference_player --negative-runs            # contract checks only, no player
rialto_reference_player --play file:///media/clip.mp4   # plain playback, no contract validation
rialto_reference_player --play <stream-url> --live      # plays until Ctrl-C
```

| Option | Default | Meaning |
|--------|---------|---------|
| `--url <url>` | none | Media URL. A local `file://` `.mp4` (H.264, H.265, VP9 or AV1, with optional AAC, MP3, Opus, E-AC-3, FLAC or PCM audio) is demuxed and fed over MSE. Without it, only the checks that do not need a player run; the pipeline checks are skipped |
| `--play <url>` | unset | Plain playback of `<url>` with no contract, pipeline or negative checks. Same as `--play-only --url <url>` |
| `--play-only` | off | Plain playback of `--url`: load, play, wait for end of stream (no ceiling; Ctrl-C stops early, and `--live` plays until Ctrl-C), then stop. `--seek`, `--set-volume` (through the player's own `setVolume`) and `--timeout-ms` still apply. Cannot be combined with `--no-playback`, `--negative-runs`, `--web-audio` or `--underflow-ms`. Exit status is 0 unless playback fails |
| `--mime <mime>` | `video/mp4` | MIME type for the capability probes. Phase 1 plays only `video/mp4`, so playback ignores this value |
| `--live` | off | CLI only: do not wait for end of stream after PLAYING. The library loads as non-live in phase 1 |
| `--web-audio` | included in contract run | Compatibility flag; WebAudio API and state checks run in every contract validation |
| `--negative-runs` | off | Run the negative API suite after the contract checks. Real client only; logs a skip in mock mode |
| `--set-volume <v>` | unset | Volume in `[0.0, 1.0]`. Set and read back on the playing pipeline; the player's own `setVolume` is NotSupported in phase 1. Without it, 0.7 is used |
| `--seek <ns>` | unset | Seek to a position in nanoseconds. Needs `--url`; cannot be combined with `--no-playback` |
| `--underflow-ms <ms>` | unset | Withhold video data for the requested duration after PLAYING; require BufferUnderflow and then resume feeding |
| `--priority <n>` | `1` | Audio player priority used by the WebAudio contract checks |
| `--no-playback` | off | Stop at PREPARED instead of PLAYING; no play(). Only the before-play pipeline group runs |
| `--no-validate-capabilities` | off | Skip the capability probe |
| `--timeout-ms <ms>` | `30000` | Ceiling for each wait on a player state, and for each library call that could block. Playback completion adds the media's own duration |
| `--help` | | Print usage |

Exit status is 0 when every step passes and 1 otherwise, including bad arguments and timeouts. A library call that does not return within its ceiling prints a line and exits with status 1 without unwinding, because the stalled call still holds library state.

## Negative checks

The negative API suite runs only against the real client, and only with `--negative-runs`. It is skipped in mock mode. The cases are documented in [RIALTO_NEGATIVE_CASES.md](../RIALTO_NEGATIVE_CASES.md).

## Open items

- The JavaScript binding is compiled and its exports are checked, but it has not run in a WebProcess. The JavaScriptCore signatures were transcribed from the WebKit C API and need checking against the real headers on target.
- The `UnloadJS` path releases the JSC class while live objects may still reference it. Confirm on target.
- `speedsChanged` uses `playbackSpeeds` as its field name, from AAMP's legacy binding. `httpResponseHeader` carries only `header`, not AAMP's `response`. Both are phase-2 and phase-3 decisions.
- `initialize()` and `destroy()` have no bound inside the library. `destroy()` joins the command worker, which can be inside a Rialto IPC call. The CLI puts a ceiling on both; the browser does not, so a stuck server would block the GC thread that runs finalize.
- `load()` takes no MIME type or live flag. The library plays only non-live `video/mp4` in phase 1.
- The contract checks register a Rialto client-log handler. That can displace the library's client-log forwarding for the rest of the process.
- The injected-bundle hook that calls `RialtoPlayer_LoadJS` is owned by the WPE/browser team and is not in this recipe.
- The decoder capability JSON is tested only against the mock. It has not been read from a real Rialto server, and the two JavaScript methods have not run in JavaScriptCore.
