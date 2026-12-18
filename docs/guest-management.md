# Guest management
The native C ABI in `jbs/guest.h` is intended for the trusted studio controller.
An operator creates an invited record, an authenticated arrival moves it to the
green room, and explicit admission permits exclusive TX channel assignment.
Disconnect or return to the green room releases the TX slot. Reconnection
requires green-room admission again. Rejection is terminal; removal deletes the
record. Channel zero unassigns an admitted guest without disconnecting them.

The registry supports 512 records, including invited/disconnected/rejected guests,
and uses the engine's configured channel limit (1–512). IDs are monotonically
allocated per engine instance and are not credentials. Names are copied into
fixed-size snapshots (95 bytes plus NUL; caller supplies UTF-8).
All operations serialize with engine lifecycle; stop clears the registry.
The caller must synchronize destruction with outstanding calls. Permissions
default to zero and are metadata only; this module does not authorize or route media.

## Remaining integration
- Expiring signed guest invitations and authentication/session binding.
- Browser/native guest application, preflight devices and network tests.
- Jitsi XMPP/Jingle participant identity and media track binding.
- Controller authorization, roster events, auditing and persistence.
- Actual private IFB, talkback, return video and microphone/camera enforcement.
- Guest-side quality metrics, ISO recording, fallback and controlled reconnection.
No external transport or UI functionality is implemented by this registry.
