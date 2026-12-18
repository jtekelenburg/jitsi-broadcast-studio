#pragma once
#include <jbs/engine.h>
#ifdef __cplusplus
extern "C" {
#endif
#define JBS_JINGLE_MAX_XML 65536u
#define JBS_JINGLE_MAX_SDP 131072u
#define JBS_JINGLE_MAX_CANDIDATES 256u
typedef struct {
    char mid[128];
    char ufrag[257];
    char pwd[257];
    char candidate[1024]; /* SDP candidate attribute without "a=" */
} jbs_jingle_candidate;
/* Convert a Jingle session-initiate IQ into a remote RTP SDP offer.
   Input must already have passed signaling sender/session verification.
   required includes NUL; pass NULL/0 to query required size.
   Output is not an SDP answer and does not perform ICE or DTLS. */
jbs_result jbs_jingle_offer_sdp(const char* xml, uint32_t size,
                               char* sdp, uint32_t capacity, uint32_t* required);
/* Convert transport-info IQ to MID-addressed candidates. Caller verifies
   expected session ID and must compare ICE credentials against the negotiated
   generation before handing candidates to WebRTC. NULL/0 queries count.
   Credentials are secret; do not log or export them. */
jbs_result jbs_jingle_transport_info(const char* xml, uint32_t size,
                                    const char* expected_sid,
                                    jbs_jingle_candidate* out, uint32_t capacity,
                                    uint32_t* count);
/* Convert a locally generated SDP answer to a session-accept IQ. The verified
   original offer binds the session, recipient, media order and capabilities.
   The caller supplies an IQ ID and its local full JID. No network I/O.
   Rejects partial/rejected m-lines or unsupported non-RTP media. */
jbs_result jbs_jingle_answer_xml(const char* offer, uint32_t offer_size,
                                const char* sdp, uint32_t sdp_size,
                                const char* iq_id, const char* responder,
                                char* xml, uint32_t capacity, uint32_t* required);
#ifdef __cplusplus
}
#endif
