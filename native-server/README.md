# Jitsi Broadcast Studio — native headless server (Phase 3)

The server uses the project's native C++20 architecture. A browser is **not** the Jitsi client or media engine. Python/Aiohttp provides the remote control gateway; decoded video and audio are processed in the C++ library, and FFmpeg handles native output.

## Implemented and verified
- Stable, thread-safe C receiver ABI, per-participant decoded RGB24 video and 48 kHz stereo PCM, bounded source count and audio buffers, 2-second stale-video timeout.
- Independent source, program, and preview frames; cut switches the real frame selector. Per-source gain/mute and silence/black fallback. 30-Hz server render clock and non-consuming read interfaces.
- Existing Remote v0.2 authenticated WebSocket protocol, state revisions, role restrictions, guest management and invitation coordination. Real source and output controls reject unavailable operations instead of simulating success.
- Native FFmpeg MKV recording; optional RTMP(S) output and hardware H.264 encoder selection. DeckLink and legacy FFmpeg NDI profiles require a host build/SDK providing those muxers.
- Authenticated BMP still-frame diagnostics: GET /native/frame/program, /native/frame/preview, /native/frame/{native-id}. These are not low-latency WebRTC monitors.
- Linux native unit test, native control integration test, and actual FFmpeg output with both video/audio streams verified using FFprobe.

## Important remaining dependency: native Jitsi receiver
The existing upstream Jitsi Broadcast Studio repository only contained a C++ version scaffold. It did not contain a functional native Jitsi client. This phase defines and consumes the native receiver plugin ABI, but **does not implement Jitsi XMPP/Jingle, ICE/DTLS/SRTP or SFU interoperability**. The native server executable refuses to start without the receiver plugin. There is no browser fallback.

Implement the receiver using the project's planned native WebRTC + XMPP/Jingle client and the deployment's Jitsi signalling/authentication. The plugin must export:
- `jbs_receiver_start_v1(const jbs_receiver_host_v1*, const char* config_json)` — returns a non-null opaque receiver if initialized successfully.
- `jbs_receiver_stop_v1(void*)` — synchronously disconnects and joins every media/event callback thread.

Use the callbacks in include/jbs_native.h. Register participant endpoints with stable ASCII IDs, submit decoded frames in configured RGB24 dimensions and 48 kHz stereo signed PCM, and unregister sources when participants leave. Pass actual Jitsi participant identity and permissions through a separate future metadata/control extension; the first version uses endpoint IDs as labels. The plugin must rescale, resample, manage jitter, remote track changes, authenticating and joining the room; the core is not a Jitsi Videobridge replacement. Jitsi guests enter the normal Jitsi room. Coordination portal links are not Jitsi meeting links, and automatic association between guest invitations and native conference endpoints is not implemented.

## Build
```sh
cmake -S native-server -B native-server/build
cmake --build native-server/build --config Release
ctest --test-dir native-server/build --output-on-failure
```
Linux fallback:
```sh
cd native-server
mkdir -p build
g++ -std=c++20 -fPIC -shared -Iinclude src/native.cpp -o build/libjbs_native.so -pthread
g++ -std=c++20 -Iinclude tests/native_test.cpp -Lbuild -ljbs_native -Wl,-rpath,'$ORIGIN' -o build/test_native
./build/test_native
python3 -m pip install -r requirements.txt
python3 -m unittest discover -s tests -v
```
Tests use explicit raw-frame fixtures; they do not establish Jitsi calls.

## Run on a native server
Linux/POSIX first. Install FFmpeg, configure a real receiver plugin and protected JSON receiver config, then:
```sh
export STUDIO_TOKEN="$(python3 -c 'import secrets; print(secrets.token_urlsafe(32))')"
export PUBLIC_GUEST_URL=https://studio.example.org:8765
export STUDIO_RECORDINGS=/var/lib/jbs/recordings
python3 native-server/server.py --library native-server/build/libjbs_native.so \
  --receiver /opt/jbs/libjbs_jitsi_receiver.so --receiver-config /etc/jbs/receiver.json \
  --host 0.0.0.0 --port 8765 --cert /etc/jbs/cert.pem --key /etc/jbs/key.pem
```
The receiver file in this command is an integration dependency, not supplied. Supply the Remote mobile app with wss://studio.example.org:8765/remote and the token. Use a unique optional COORDINATOR_TOKEN for the constrained guest role. Do not expose the prototype publicly: shared tokens, in-memory invitations and no persistent operator identity/audit/rate limiting.

Output settings:
- STUDIO_OUTPUT_KIND=rtmp (default), decklink, or ndi
- STUDIO_OUTPUT_DESTINATION=rtmps://... or native hardware device name
- STUDIO_ENCODER=libx264 (default), h264_nvenc, h264_qsv, h264_vaapi, h264_videotoolbox, h264_amf
- STUDIO_VAAPI_DEVICE optional device path

The output runs with bounded pipe queues and stops on backpressure. FFmpeg process startup is not confirmation that a remote endpoint accepted the stream. An actual device/driver/SDK test is required for hardware operation; direct NDI/SDI input not included. No native RTP/WebRTC remote video monitors yet, no intercom, genlock, persistent guest database, provisioning or shipping binaries. This phase does not modify the browser-based prototype and uses the native engine path exclusively. Production timing, long-duration encoding, load, multi-camera, jitter buffering and hardware integration need further tests. Native C++ library is portable; the FFmpeg pipe writer is POSIX only.
