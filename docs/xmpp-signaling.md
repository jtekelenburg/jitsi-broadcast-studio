# Native XMPP / Jingle signaling milestone

The new `jbs/xmpp.h` ABI implements a bounded, namespace-aware XMPP WebSocket
signaling state machine in C++20 using Expat. It is a separate single-owner
object from the broadcast engine. The optional Python/aiohttp diagnostic
transport connects to a real TLS WebSocket, requires the `xmpp` subprotocol,
verifies certificate and hostname, disallows redirects, and bounds message
size and the total session duration. It never logs incoming raw XML.

Supported sequence (for compatible guest/anonymous deployments):

- RFC 7395 stream opening and restart over WSS.
- SASL ANONYMOUS only, then resource binding.
- Jicofo focus allocation request, including bounded retries on not-ready.
- MUC presence join, confirmed by self-presence status 110.
- Jingle session-initiate, transport-info, Jitsi source-add/source-remove,
  and session-terminate events. The exact XML input is available to the caller.
- Explicit IQ reply by the consumer. A positive reply acknowledges the IQ,
  not a negotiated WebRTC session or a session-accept.

Trust: the transport must be verified before calling open. The expected room,
focus component, focus occupant nick, and bare focus JID are configured by the
operator. Incoming media offers must be from the configured focus occupant,
with server-supplied MUC presence showing its real JID and moderator role.
Other senders and wrong-session actions are rejected. DTDs, oversized frames,
excessive nesting and unexpected stream transitions are rejected. This is a
restricted parser, not a complete XMPP client. The caller must serialize event
handling and reply before processing the next message. It must not make direct
network access decisions based on untrusted candidate values.

## Build and use

Install Expat development headers in addition to existing OpenSSL dependencies.
Build the engine as usual. On a system with Python 3.11+ and aiohttp installed:

```sh
python tools/xmpp_probe.py --library ./build/libjbs_remote_core.so \
  --url wss://meet.example.org/xmpp-websocket \
  --domain guest.meet.example.org \
  --room production@conference.meet.example.org --nick studio \
  --focus-component focus.meet.example.org \
  --focus-jid focus@auth.meet.example.org --offer-wait 5
```

These are illustrative hostnames; use the deployment's advertised XMPP hosts.
For a private CA, provide `--ca-file` with the trusted CA certificate. The
probe rejects offers instead of pretending media was negotiated. The probe
is not attached to the desktop or mobile UI and does not change guest state.

## Not implemented

No live deployment was available for testing. The fixture simulates the
server, not Jitsi itself. Production Jitsi deployments may require JWT,
SASL mechanisms other than ANONYMOUS, lobby handling, service discovery/caps,
MUC extensions or other focus properties; anonymous MUCs that hide the focus's
real JID will fail closed on offers. Full Jingle RTP descriptions, SDP mapping,
ICE/DTLS/WebRTC negotiation, receiving RTP, source
ownership mapping, and private IFB transport remain unimplemented. The native
conference engine must only be notified CONNECTED after the real media
transport is established and identity validation is complete. The mobile app
project remains separate.

## Protocol references

- RFC 7395: https://www.rfc-editor.org/rfc/rfc7395.html
- RFC 6120: https://www.rfc-editor.org/rfc/rfc6120.html
- XEP-0045: https://xmpp.org/extensions/xep-0045.html
- XEP-0166: https://xmpp.org/extensions/xep-0166.html
- Jicofo: https://github.com/jitsi/jicofo

Restricted outgoing session-accept signaling is now available; see [jingle-answer.md](jingle-answer.md).
