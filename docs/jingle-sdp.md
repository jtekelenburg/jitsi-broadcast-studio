# Native Jingle RTP offer conversion

The C ABI in `jbs/jingle.h` converts an authenticated session-initiate IQ to
a bounded remote SDP offer and transport-info IQs to MID-addressed candidate
records. The shared namespace-aware Expat parser rejects DTDs and has depth,
node and input-size limits. No conversion authenticates the sender: use
the XMPP signaling layer first. Do not log raw SDP or ICE credentials.

Supported: audio/video RTP with RTCP mux, explicit payload type/name/clock,
channels, format parameters, RTCP feedback, RTP header extensions, source
SSRC attributes and FID/SIM/FEC groups, BUNDLE with consistent credentials
and fingerprint, ICE UDP/TCP component 1 candidates, SHA-256 DTLS fingerprint
and setup role. Maps Jingle senders to initiator-relative SDP directions.
ICE candidate strings are syntactically checked but not resolved or contacted.

The probe now validates offers without accepting media. A valid offer is
counted separately from the deliberate Jingle rejection; it never prints SDP.
For a future peer-connection adapter, feed SDP to SetRemoteDescription and
only apply candidate records after verifying SID, MID and negotiated ICE
generation credentials. The caller must enforce network policy on candidates.

Limitations: no complete SDP parser, ICE
restart handling, data-channel/SCTP offer conversion, non-RTP content,
separate RTCP components, SHA-1 fingerprints, WebRTC SDK integration, actual
codec decoding or source ownership binding. BUNDLE requires all bundled
media to specify identical transport parameters. Static payloads without
explicit names/clocks and unsupported alternative transports fail closed.
Tested on a Linux C++ compiler with synthetic Jingle and loopback WSS only;
no live Jitsi deployment or real libwebrtc parser was available.

References: XEP-0167, XEP-0176, XEP-0293, XEP-0294, XEP-0320, XEP-0338,
XEP-0339 and RFC 8866.

For restricted initial SDP answer serialization, see [jingle-answer.md](jingle-answer.md).
