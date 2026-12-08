## Why

SoC spec v0.96 and the V1.1 proposal at platform-architecture-docs commit 7f35b97 drop the `rdk-` prefix from the westerossink capture properties, rename the two resolution properties, and adopt Rialto's `capture_id` in the capabilities request with its own field numbers. Rialto follows them.

## What Changes

- **Sink properties** (proposal §3.3 steps 4–5, SoC spec §4.2–4.4):
  - `rdk-capture-session` becomes `capture-session`;
  - `rdk-codec` becomes `capture-codec`;
  - `rdk-resolution-width` becomes `capture-width`;
  - `rdk-resolution-height` becomes `capture-height`.

  Types, values and order are unchanged. v0.96 still names the codec property `codec`; Rialto uses `capture-codec`, which the spec authors are expected to adopt.
- **BREAKING (wire)**: `GetVideoFrameCaptureCapabilitiesRequest` becomes `capture_id = 1`, `api = 2`, as in the interim proto. Both fields are varints, so a client and server built from different versions misread each other without an error. They must be deployed together.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `capture-commit-configuration`: the sink property names.
- `video-frame-capture-capabilities`: the field numbers of the capabilities request.

## Impact

- **Server gstplayer**: `GstGenericPlayer::configureCaptureSinkInternal()`, its tests, `GlibWrapperMock` and the server component-test fixture.
- **Proto**: `proto/videoframecapturemodule.proto`. The C++ accessors keep their names.
- **Vendors**: a westerossink must implement the four `capture-` properties. One that lacks any of them fails the commit with a log naming the property, as before.
- **Not affected**: the public headers, the capture HAL and rialto-gstreamer.
- **Not in this change**: the `onLicenseRenewal()` URL that the V1.1 proposal also adds, which is DRM work.
