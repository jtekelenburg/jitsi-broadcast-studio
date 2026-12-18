# Remote guest control
A native controller or the supplied browser controller can manage the guest roster through an HTTPS JSON API. The Python standard-library gateway owns a JBS engine using the shared C ABI. It is a standalone prototype, not a remote attachment to an existing studio process.

## Run locally
Build with CMake and OpenSSL Crypto (3.x recommended). Use the generated jbs_remote_core shared library (.so, .dylib, or .dll). Set JBS_OPERATOR_TOKEN to a random secret, e.g. via Python secrets.token_urlsafe(32); do not commit it. Provide a TLS certificate and private key trusted by the connecting devices.

    python remote/guest_service/server.py --library build/libjbs_remote_core.so --cert server.crt --key server.key --bind 127.0.0.1

For authorized remote devices bind to an appropriate network address and use a firewall or private VPN. Do not publish this prototype directly on the public internet. Open https://HOST:8443/ using the certificate's hostname. Use one shared operator token for this prototype; individual roles, revocation and audit logs are future work.

## Remote API
All operator calls require Authorization: Bearer OPERATOR_TOKEN. JSON POST requests require Content-Type: application/json. Guest IDs are decimal strings to preserve 64-bit precision.

- GET /api/guests: list.
- POST /api/guests: {"name":"Guest"}
- POST /api/guests/ID/invite: {"ttl":3600}; returns one-use token and expiry seconds. Build guest link https://HOST:8443/guest#TOKEN.
- POST /api/guests/ID/revoke, admit, green-room, disconnect, reject, remove: {}
- POST /api/guests/ID/channel: {"channel":1}; zero unassigns.
- POST /api/guests/ID/permissions: {"permissions":9}; bitmask mic=1 camera=2 screen=4 IFB=8 talkback=16 return video=32.
- POST /api/invitations/redeem: {"token":"..."} (no operator credential; one-use invitation credential). Enters green room, returns guest ID, not a session credential.

Invitation tokens contain 256 random bits from OpenSSL RAND_bytes, stored only as SHA-256 digests with monotonic deadlines. One active token per guest, revoked on removal, lifecycle changes and engine stop. No token in URL path/query or request logs. Invitation links use a fragment removed by the guest page before redemption. Redemption is globally rate-limited (120 attempts/minute); all requests are bounded to 4 KiB and served sequentially. Configure network-layer limits for wider deployments. The gateway does not enforce role separation, persistence, or media access. Do not reuse the operator token for invitations.

The guest page tests local camera/mic and displays a local level meter. It does not send media, test throughput, establish a WebRTC session, or monitor producer admission after check-in. Remote guest management is functional via the roster and API; integration into the native remote controller applications, a persistent guest session, actual Jitsi media and IFB remain outstanding.

## Mobile app support
For the Flutter Jitsi Broadcast Studio Remote v0.1 client, use [the unified mobile gateway](mobile-remote-integration.md) instead of server.py. It serves both browser HTTP routes and the native WebSocket /remote endpoint with one shared guest registry.
