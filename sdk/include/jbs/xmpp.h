#pragma once
#include <jbs/engine.h>
#ifdef __cplusplus
extern "C" {
#endif
#define JBS_XMPP_MAX_FRAME 65536u
#define JBS_XMPP_ID_MAX 256u
/* Single-owner signaling state machine. Caller supplies a verified TLS
   WebSocket with negotiated xmpp subprotocol and complete text messages. */
typedef struct jbs_xmpp jbs_xmpp;
typedef enum { JBS_XMPP_NEW=0, JBS_XMPP_OPENING, JBS_XMPP_FEATURES, JBS_XMPP_AUTH,
 JBS_XMPP_REOPENING, JBS_XMPP_BIND_FEATURES, JBS_XMPP_BINDING, JBS_XMPP_FOCUS,
 JBS_XMPP_FOCUS_WAIT, JBS_XMPP_JOINING, JBS_XMPP_JOINED, JBS_XMPP_CLOSED, JBS_XMPP_FAILED } jbs_xmpp_state;
typedef enum { JBS_XMPP_NONE=0, JBS_XMPP_ROOM_JOINED, JBS_XMPP_OFFER,
 JBS_XMPP_ICE, JBS_XMPP_SOURCE_ADD, JBS_XMPP_SOURCE_REMOVE, JBS_XMPP_TERMINATE,
 JBS_XMPP_ROOM_LEFT, JBS_XMPP_FOCUS_RETRY, JBS_XMPP_ACCEPT_ACK, JBS_XMPP_ACCEPT_ERROR } jbs_xmpp_event;
typedef struct { const char* domain; const char* room; const char* nick;
 const char* focus_component; const char* focus_nick; const char* focus_jid; } jbs_xmpp_config;
typedef struct { jbs_xmpp_event event; uint32_t size; char frame[JBS_XMPP_MAX_FRAME]; } jbs_xmpp_output;
/* Strings are copied; identifiers must be nonempty ASCII without spaces or
   XML markup. room is a bare room JID, focus_jid is the expected bare real JID. */
jbs_result jbs_xmpp_create(const jbs_xmpp_config*, jbs_xmpp**);
void jbs_xmpp_destroy(jbs_xmpp*);
jbs_xmpp_state jbs_xmpp_get_state(const jbs_xmpp*);
jbs_result jbs_xmpp_open(jbs_xmpp*, uint32_t tls_verified, jbs_xmpp_output*);
/* Input may contain credentials/candidates: never log the raw frame. An event
   refers to the current input XML. A Jingle event needs an explicit reply
   before any next frame. A positive IQ reply is not media acceptance. */
jbs_result jbs_xmpp_receive(jbs_xmpp*, const char*, uint32_t, jbs_xmpp_output*);
jbs_result jbs_xmpp_retry_focus(jbs_xmpp*, jbs_xmpp_output*);
jbs_result jbs_xmpp_reply(jbs_xmpp*, uint32_t accepted, jbs_xmpp_output*);
/* After acknowledging a verified offer, serialize the backend-generated SDP
   answer as session-accept. Focus acknowledgement is a signaling event, not
   proof of media connectivity. A new answer cannot replace a pending one. */
jbs_result jbs_xmpp_session_accept(jbs_xmpp*, const char* sdp, uint32_t size, jbs_xmpp_output*);
jbs_result jbs_xmpp_close(jbs_xmpp*, jbs_xmpp_output*);
#ifdef __cplusplus
}
#endif
