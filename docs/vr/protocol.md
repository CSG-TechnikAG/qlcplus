# QLC+ VR IPC Protocol v1

Local-only protocol between the main QLC+ process (client/supervisor) and the
isolated `qlcplus-vr-host` helper process. It is implemented in
`ui/src/preview3d/core/protocol/vrprotocol.*` and uses QtCore only.

## Transport and endpoint

- Linux: `QLocalSocket`/`QLocalServer` Unix domain socket under
  `XDG_RUNTIME_DIR` (or the session temp directory), directory `0700`, socket
  readable/writable by the owner only. The endpoint name includes the main PID
  and a random session nonce: `qlcplus-vr-<pid>-<nonce>`.
- Windows: local named pipe (`QLocalServer`), user-scoped by the OS.
- The main process creates and listens before spawning the host; the host
  connects using `--endpoint <name>` and `--token <token>`.
- The host never reads project files. Environment assets are read from the
  session cache directory by SHA-256 hash and verified before use.

## Framing

Little-endian fixed header (20 bytes) followed by the payload:

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `QLCV` |
| 4 | 2 | protocol version (`1`) |
| 6 | 2 | message type |
| 8 | 8 | sequence |
| 16 | 4 | payload size in bytes |
| 20 | N | payload |

Limits: 80 MiB total message (64 MiB scene snapshot + envelope), 4 MiB control
payload (including live-state snapshot), 16 levels CBOR nesting, 200,000 CBOR
items, 1 MiB strings. Unknown message types, version mismatches, oversized or
truncated frames, non-CBOR control payloads, tags, and trailing bytes are
rejected with an error. Every decoded frame belongs to exactly one message.

Framing is stream oriented: `decodeFrameFromBuffer` consumes one complete frame
or returns `NeedMore` without modifying the buffer.

## Handshake

1. Main spawns host with endpoint + random 32-byte hex token and connects as
   listener. Host connects and sends `hello` containing its protocol version,
   token, build/platform/runtime/Vulkan/passthrough probe data and PID.
2. Main verifies version and token; a mismatch is rejected with code
   `protocolVersionMismatch` or `tokenMismatch` and a clear diagnostic. Main
   replies `welcome` with its protocol version, token, initial revision, mode,
   settings, asset manifest (cache directory + hashes), animation epoch in the
   shared steady-clock nanosecond domain, and main identity.
3. Host verifies `welcome` and replies `ready` (or `state`) when the render
   thread and OpenXR session are initialized. Main enters `Running`.

All structured control messages are CBOR maps encoded with `QCborStreamWriter`.
Variant values support null/bool/int/double/string/bytes/list/map plus typed
maps for `QColor` (`{"$color": rgba}`), `QVector3D` (`{"$vec3":[x,y,z]}`), and
`QQuaternion` (`{"$quat":[w,x,y,z]}`). Scene and live-state payloads are byte
arrays inside their CBOR envelope containing the versioned core snapshots.

## Messages

Main to host:

| Type | Name | Payload |
|---|---|---|
| 1 | `welcome` | protocolVersion, token, revision, mode, settings, cacheDir, assetHashes, animationEpochNs, mainIdentity |
| 2 | `scene_snapshot` | revision, scene bytes (immutable `SceneSnapshotCodec`) |
| 3 | `live_state` | sequence, source (`None`/`Operate`/`DesignLivePreview`), live bytes |
| 4 | `edit_result` | transactionId, accepted, code, reason, revision, extra |
| 5 | `settings` | values map, mode, stop, pause, recenter |
| 6 | `pong` | sequence, steadyNs |
| 7 | `stop` | empty CBOR map |

Host to main:

| Type | Name | Payload |
|---|---|---|
| 100 | `hello` | protocolVersion, token, hostBuild, platform, runtime/Vulkan info, extensions, passthrough capability + reason, tier, gpu, hostPid, warnings |
| 101 | `ready` | same fields as `state` |
| 102 | `state` | state, tier, renderScale, frameMs, gpuMs, tracking, warnings, errors |
| 103 | `edit_request` | transactionId, baseRevision, commandType, params map |
| 104 | `selection` | objectType, id, subPart |
| 105 | `ui_event` | name, data map |
| 106 | `heartbeat` | frameNumber, frameMs, gpuMs, steadyNs |
| 107 | `diagnostics` | text, fields map |
| 108 | `fatal` | code, message |
| 109 | `bye` | reason |

`ready` uses the `state` payload schema. `state` names follow the host session
state (`starting`, `ready`, `running`, `synchronized`, `visible`, `focused`,
`stopping`, `failed`).

## Queueing and ownership

- Each direction uses a bounded queue (`BoundedMessageQueue`). `scene_snapshot`,
  `live_state`, `state`, `heartbeat`, `selection`, and `diagnostics` are
  latest-wins: older queued values of the same type are replaced.
- `edit_request`, `edit_result`, `welcome`, `hello`, `settings`, `ui_event`,
  `fatal`, `bye`, `pong`, and `stop` are reliable FIFO. Edits and results are
  never dropped; if the queue cannot accept a reliable message the supervisor
  treats it as backpressure/failure instead of silently discarding it.
- Main applies edit requests on its GUI thread with transaction ID
  deduplication and revision checks; host never mutates project state.
- Heartbeats carry the render thread's last frame number. Main marks a host
  hung when no new frame arrives for 5 s while the session is in a rendering
  state; the host exits if main stops answering pings for 5 s.
