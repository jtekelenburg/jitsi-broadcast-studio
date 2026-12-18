# Native audio matrix stage 1

The native C ABI in jbs/audio.h processes synchronous 480-sample mono floating PCM
blocks at 48 kHz. Each admitted TX-assigned guest is independently configurable.
Sources and return destinations are passed by trusted native adapters, not remote
operators. No mic/device/session or Jitsi media adapter exists in this stage.
The explicit program route is off by default. Program contribution requires
JBS_GUEST_MIC permission and an enabled, unmuted route. Return buses are N-1:
subtract each guest's contribution from the **unclipped** program sum before
clipping. Guests without a program route receive the whole program mix.
An admitted, assigned guest can receive the ordinary program return; private
instruction injection additionally requires JBS_GUEST_IFB and an enabled IFB
destination. Operator talkback is a separate, optional per-block input; its
samples never enter program or other guests' nonselected return mixes.
Ducking uses a linear 10 ms attack and approximately 250 ms exponential release
time constant. Duck gain zero implements interruption, one overlays. Final
clipping is a hard bound, not a broadcast loudness processor or lookahead limiter.

Settings: program_enabled, muted, gain, ifb_enabled, ifb_gain, duck_gain.
Gains are normalized linear 0..1. Per-guest meters measure authorized post-fader
PCM before routing; program meter measures clipped output, with separate clipped
sample count. Meter freshness expires at 250 ms. Stale meters are null in JSON.
A missing input in a valid block is silence. Unknown/ineligible endpoints or
invalid samples reject the whole block before mixing. The native process expects
nonoverlapping output buffers and correctly sized PCM arrays. It retains no PCM
between blocks. The engine mutex and per-block endpoint search are not suitable
for hard real-time callbacks; benchmarking and RT threading are deferred.
Lifecycle/channel changes reset config, and permission withdrawal clears relevant
routes. Stop clears all settings and meters.

## Remote gateway / independent mobile app contract
Capability audioRouting is true; legacy mediaControl and ifbRouting remain false
because live end-to-end transport and actual IFB audio delivery are not connected.
Snapshot audio_routing contains channels with id, config, meter, plus
program_meter, sample_rate, block_samples. Read GET /api/audio (authenticated).
POST /api/audio/ID with {revision,config} updates a complete config, validates
boolean fields and gains, and broadcasts authoritative state before acknowledgment.
WebSocket command audio.configure with {id,config} uses existing revision/ack.
Meter freshness is sampled on snapshots or GET, not continuously pushed; no
network PCM injection or remote mic activation is implemented. The separate
Jitsi Remote App Project can integrate this contract without changes here.

Next: native Jitsi WebRTC audio adapters, device capture/playback, clocked block
queue, stereo/multichannel, independent program return paths, authenticated
talkback sessions and actual telemetry events.
