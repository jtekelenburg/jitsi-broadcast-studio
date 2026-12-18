# Jitsi Broadcast Studio Remote (Flutter v0.1) integration

Use the mobile gateway in place of the original standalone guest gateway. Both
the web controller and native mobile controller connect to a single engine instance.
The existing gateway and this gateway must not be run as two independent engines
if the operators should share a roster.

## Start
Build the studio with CMake/OpenSSL. Install the gateway dependency:
    
    python -m pip install -r remote/guest_service/requirements.txt

Set JBS_OPERATOR_TOKEN to an independently generated URL-safe secret (minimum 43 characters).
Use a certificate trusted by the mobile device and matching the hostname.

    python remote/guest_service/mobile_gateway.py --library build/libjbs_remote_core.so --cert server.crt --key server.key --bind 0.0.0.0 --port 8443

Use a private VPN or restricted LAN/firewall; do not expose this prototype publicly.
On the Flutter app's Connect screen enter wss://HOST:8443/remote and the operator token.
The browser controller is at https://HOST:8443/ and guest check-in at /guest.

## Compatibility
The adapter uses the v0.1 full-state snapshot/revision/ack protocol, including
broadcast before success acknowledgment; stale requests get a state refresh and
negative acknowledgment; duplicate command IDs are rejected per connection.
The roster is backed by native jbs_guest_* APIs, not the reference simulator.
All browser REST mutations and guest invitation redemptions broadcast to the
mobile sessions. The existing browser controller can refresh to observe mobile changes.

| Mobile command | Result |
|---|---|
| guest.invite | Creates native guest and one-use invitation (default 3600 s) |
| guest.admit | Native green-room admission |
| guest.greenroom | Native return to green room, releases TX |
| guest.remove | Native record removal |
| guest.source | Numeric TX assignment, zero unassigns |
| guest.disconnect, guest.reject, guest.permissions, guest.revoke | Supported extensions for future app UI |
| guest.invite.reissue | Issues new one-use link for invited/disconnected guest |
| guest.mute, guest.gain, guest.ifb | Explicit negative acknowledgment; no connected media engine |
| preview.select, preview.clear, production.cut, production.clear | Native CPU routing; cut requires actual fresh frame. See [production-routing.md](production-routing.md). |
| streaming.set, recording.set | Explicit negative acknowledgment; no connected media engine |

The v0.1 state schema only recognizes waiting/ready. Active green-room/admitted
guests map to those values; invited/disconnected/rejected entries appear in the
invitations list with native lifecycle status. Unassigned TX is represented by
source string "0". Program/preview are null; mute/gain/IFB fields are conservative
unavailable placeholders (true/0/false), not actual measured or configured media.
The capabilities object and media_status are additive; old client ignores them. The new productionRouting capability and production_routing object expose native bus state separately; programPreview remains false until live monitoring/output is available.
A future app update should disable unsupported controls using these flags.

Invitation creation/reissue returns a relative join_path in ack.result only to the
requesting operator, not other connected controllers. v0.1 does not expose this
ack result in the UI. The independent Jitsi Remote App Project v0.2 introduces link copying; older clients can access the browser controller, refresh and reissue the invitation there.
Reissuing invalidates the previous token. No credential is included in snapshots.
The guest page provides local device preflight and check-in, not a media session.
    
The server uses a shared bearer credential, TLS, bounded WS message size and
controller/duplicate-ID limits. No individual operator identity/roles, persistence,
multi-studio federation or actual live media are implemented. Rate-limit traffic
at the network edge. Tests use loopback only, whereas the CLI requires TLS.

## Native PCM audio routing
The additive audioRouting flag and audio_routing snapshot expose native gain, mute, program route and IFB destination policy, plus sampled meters. Use audio.configure or the authenticated /api/audio routes; see [audio-routing.md](audio-routing.md). Live mediaControl and ifbRouting remain false until real media adapters exist. No mobile app source files are part of this change.
