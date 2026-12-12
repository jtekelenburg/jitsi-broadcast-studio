# Jitsi Broadcast Studio

Independent cross-platform broadcast contribution and conferencing project. Not affiliated with the Jitsi project.

## Planned architecture
- C++20 shared engine and stable C ABI; native WebRTC and Jitsi XMPP/Jingle signalling.
- Windows WinUI, macOS SwiftUI/AppKit, KDE Kirigami, GNOME GTK; headless server and web/mobile remote clients.
- Independent caller video/audio, NDI, SDI, GPU outputs, recording, frame synchronization and genlock.
- SRT, RIST, RTMP/RTMPS, SIP/RTP and VISCA over IP adapters.
- Private IFB, mix-minus, talkback, partyline, point-to-point intercom, priority, VOX and redundant transport.
- Remote WebRTC previews and authenticated control, independent of conference permissions.

## Status
Initial scaffold only. No conferencing, broadcast or protocol functionality is implemented yet. SDK licensing, trademark review and interoperability testing are pending.

## Build
Once the scaffold is present: `cmake -S . -B build`, `cmake --build build --config Release`, `ctest --test-dir build -C Release --output-on-failure`.
