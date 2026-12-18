# Native conference media adapter

This is the transport-independent, trusted C ABI for the Jitsi Broadcast Studio
native engine. It does not implement XMPP, Jingle, ICE, DTLS-SRTP, WebRTC or a
Jitsi Videobridge connection. No live conference has been tested.

## Adapter lifecycle

1. Begin a conference; retain the returned generation in all callbacks.
2. Join/authenticate through the eventual Jitsi transport. Notify CONNECTED
   only after successful join.
3. Verify the remote endpoint's conference identity and associate it with a
   locally admitted guest with a TX channel. Do not use a display name as an
   identity claim. Bind each decoded track through the trusted ABI.
4. Submit packed RGBA8 for the selected video track and normalized mono float
   PCM (48 kHz, 480 samples). The adapter does decoding, downmix, resampling,
   jitter buffering and 10 ms scheduling. A single latest audio block is
   consumed at most once and times out after 100 ms.
5. Mix on the 10 ms clock. Keep the generation and endpoint association with
   every output; deliver IFB return buffers only to their corresponding
   authenticated endpoints using private media paths, never conference-wide.
   The adapter must synchronize return delivery with endpoint changes and
   discard pending return packets on revocation/disconnect.
6. Unbind removed tracks; notify LEFT/TRANSPORT_FAILED on conference exit.
   Invalidate adapter callbacks before engine destruction. A reconnect starts
   a new generation and must verify identities and bind new handles again.

## Restrictions

One conference, one endpoint per TX-assigned guest, one audio track and one
camera OR screen track per guest. Leaving admission, channel changes and permission
revocations invalidate affected track bindings; unbinding video removes its
retained program/preview pixels without silently cutting to another source.
Previous operator routing selections are retained on transport failure, but
conference media is cleared. The trusted direct media APIs remain available
for local adapters; do not mix direct and conference sources on the same guest.

The existing PCM matrix routes program and private mix-minus; supplied
conference return destinations must be bound and have IFB permission. The
conference API is not remotely exposed and is not a network security boundary.
The independent Jitsi Remote App project remains unchanged.

Next: implement and test XMPP/Jingle signaling, libwebrtc peer connection,
Jitsi endpoint/source mapping, per-endpoint private return transport and
reconnect telemetry against a real deployment.
