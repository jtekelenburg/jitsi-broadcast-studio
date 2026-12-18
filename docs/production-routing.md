# Native production routing (stage 1)
The engine now has two CPU RGBA8 frame buses (program and preview). The C ABI
in jbs/production.h is for trusted decoded-frame producers and output adapters.
This is a functional in-memory hard-cut routing primitive, not a Jitsi receiver
or physical output. Maximum 3840x2160 tightly packed RGBA8 per selected source.
Only the two selected sources retain their latest frame; unselected submissions
return JBS_STATE. Frame freshness uses a monotonic 2-second timeout. Missing or
stale frames return JBS_STATE, so adapters must implement an appropriate slate or
black fallback. Copies allocate memory and hold the engine mutex; do not call
from a hard real-time callback. Zero-copy GPU/video timing and transitions remain
future work.

- Admitted guests with assigned TX channels may be selected for preview.
- Cut requires an actual fresh preview frame and swaps the program/preview
  slots, including their latest frames.
- On-program guest removal, rejection, return to green room and channel change
  require an explicit cut away or clear first. Disconnect releases the program
  route immediately; preview is cleared automatically on lifecycle/channel change.
- Explicit clear removes the program route. Engine stop clears both.
- Frame read supports a size query with caller-owned buffer. If format changes
  between calls, retry using the returned size.

## Remote contract (for independent Jitsi Remote App Project)
The unified gateway exposes production_routing with program_id, preview_id
(decimal string or null), program_has_frame and preview_has_frame.
The additive capability productionRouting is true; programPreview and
mediaControl stay false because no live monitor or physical broadcast output is
connected. Legacy top-level program/preview remain null to avoid false on-air
indicators. Do not treat a selected source as live output.

WebSocket: preview.select {id}, preview.clear {}, production.cut {},
production.clear {}. Existing revision/ack rules apply.
REST (authenticated bearer): GET /api/production; POST /api/production/preview
{id,revision}, /preview-clear {revision}, /cut {revision}, /clear {revision}.
Stale revision returns 409. No remote frame injection endpoint is supplied.
The gateway does not yet receive decoded Jitsi media, so remote cut rejects until
a trusted native adapter has supplied fresh frames. Frame availability is sampled
on snapshots/GET, not pushed at frame rate; automatic frame/tally telemetry
requires a future event bridge. The legacy mobile app is unchanged in this repo.
