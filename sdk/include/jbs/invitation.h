#pragma once
#include <jbs/guest.h>
#ifdef __cplusplus
extern "C" {
#endif
#define JBS_INVITATION_TOKEN_CAPACITY 65
#define JBS_INVITATION_MAX_TTL_SECONDS 86400
/* Trusted operator issues/revokes; authenticated HTTPS gateway must rate-limit
   redemption. Token is a bearer credential: never log or persist plaintext.
   Issue replaces any previous invitation for the same guest. */
jbs_result jbs_invitation_issue(jbs_engine*, jbs_guest_id, uint32_t ttl_seconds,
                                char token[JBS_INVITATION_TOKEN_CAPACITY]);
jbs_result jbs_invitation_revoke(jbs_engine*, jbs_guest_id);
/* Single-use redemption atomically places an invited/disconnected guest in the
   green room. Returns JBS_NOT_FOUND for invalid, expired or consumed tokens.
   The returned ID is not a session credential. */
jbs_result jbs_invitation_redeem(jbs_engine*, const char* token, jbs_guest_id*);
#ifdef __cplusplus
}
#endif
