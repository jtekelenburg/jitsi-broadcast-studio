#include <jbs/invitation.h>
#include "../core/engine_internal.hpp"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <algorithm>

namespace {
using Digest = std::array<unsigned char, 32>;
struct Secret {
    Digest bytes{};
    ~Secret() { OPENSSL_cleanse(bytes.data(), bytes.size()); }
};
bool hash(const char* token, Digest& out) {
    unsigned int size=0;
    return EVP_Digest(token,64,out.data(),&size,EVP_sha256(),nullptr)==1 && size==out.size();
}
bool valid(const char* token) {
    if (!token) return false;
    for (size_t i=0;i<64;++i) {
        const char c=token[i];
        if (!((c>='0' && c<='9') || (c>='a' && c<='f'))) return false;
    }
    return token[64]=='\0';
}
bool eligible(const jbs_guest_info& g) {
    return g.id && (g.state==JBS_GUEST_INVITED || g.state==JBS_GUEST_DISCONNECTED);
}
size_t index_of(const jbs_engine* e,jbs_guest_id id) {
    for (size_t i=0;i<e->guests.size();++i) if (e->guests[i].id==id) return i;
    return e->guests.size();
}
}

jbs_result jbs_invitation_issue(jbs_engine* e, jbs_guest_id id, uint32_t ttl, char* token) {
    if (!token) return JBS_INVALID;
    token[0]='\0';
    if (!e || !id || !ttl || ttl>JBS_INVITATION_MAX_TTL_SECONDS) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (e->state.load()!=JBS_RUNNING) return JBS_STATE;
    const auto i=index_of(e,id);
    if (i==e->guests.size()) return JBS_NOT_FOUND;
    if (!eligible(e->guests[i])) return JBS_STATE;
    Secret secret;
    if (RAND_bytes(secret.bytes.data(),static_cast<int>(secret.bytes.size()))!=1) return JBS_ERROR;
    constexpr char hex[]="0123456789abcdef";
    for (size_t j=0;j<secret.bytes.size();++j) {
        token[2*j]=hex[secret.bytes[j]>>4];
        token[2*j+1]=hex[secret.bytes[j]&15];
    }
    token[64]='\0';
    jbs_invitation_record record;
    if (!hash(token,record.digest)) {
        OPENSSL_cleanse(token,JBS_INVITATION_TOKEN_CAPACITY);
        return JBS_ERROR;
    }
    record.expires=std::chrono::steady_clock::now()+std::chrono::seconds(ttl);
    record.active=true;
    e->invitations[i]=record;
    return JBS_OK;
}
jbs_result jbs_invitation_revoke(jbs_engine* e,jbs_guest_id id) {
    if (!e || !id) return JBS_INVALID;
    std::lock_guard lock(e->mutex);
    if (e->state.load()!=JBS_RUNNING) return JBS_STATE;
    const auto i=index_of(e,id);
    if (i==e->guests.size()) return JBS_NOT_FOUND;
    e->invitations[i]={};
    return JBS_OK;
}
jbs_result jbs_invitation_redeem(jbs_engine* e,const char* token,jbs_guest_id* out) {
    if (!out) return JBS_INVALID;
    *out=0;
    if (!e) return JBS_INVALID;
    if (!valid(token)) return JBS_NOT_FOUND;
    Digest digest{};
    if (!hash(token,digest)) return JBS_ERROR;
    std::lock_guard lock(e->mutex);
    if (e->state.load()!=JBS_RUNNING) return JBS_STATE;
    const auto now=std::chrono::steady_clock::now();
    size_t match=e->guests.size();
    for (size_t i=0;i<e->invitations.size();++i) {
        auto& record=e->invitations[i];
        // Compare every digest, including inactive entries.
        const bool equal=CRYPTO_memcmp(record.digest.data(),digest.data(),digest.size())==0;
        if (record.active && now>=record.expires) record={};
        if (equal && record.active && eligible(e->guests[i])) match=i;
    }
    if (match==e->guests.size()) return JBS_NOT_FOUND;
    auto& g=e->guests[match];
    e->invitations[match]={};
    g.state=JBS_GUEST_GREEN_ROOM;
    g.channel=0;
    *out=g.id;
    return JBS_OK;
}
