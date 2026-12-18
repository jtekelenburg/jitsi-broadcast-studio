#include <jbs/invitation.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main() {
    jbs_config c{sizeof(c),4}; jbs_engine* e=nullptr;
    CHECK(jbs_engine_create(&c,&e)==JBS_OK);
    CHECK(jbs_engine_start(e)==JBS_OK);
    jbs_guest_id g=0,out=0;
    CHECK(jbs_guest_create(e,"Guest",&g)==JBS_OK);
    char a[JBS_INVITATION_TOKEN_CAPACITY]{},b[JBS_INVITATION_TOKEN_CAPACITY]{};
    CHECK(jbs_invitation_issue(e,g,0,a)==JBS_INVALID);
    CHECK(jbs_invitation_issue(e,g,86401,a)==JBS_INVALID);
    CHECK(jbs_invitation_issue(e,g,60,a)==JBS_OK && std::strlen(a)==64);
    CHECK(jbs_invitation_issue(e,g,60,b)==JBS_OK && std::strcmp(a,b)!=0);
    CHECK(jbs_invitation_redeem(e,a,&out)==JBS_NOT_FOUND && out==0);
    CHECK(jbs_invitation_redeem(e,"bad",&out)==JBS_NOT_FOUND);
    std::atomic<int> wins{0};
    auto redeem=[&] { jbs_guest_id id=0; if (jbs_invitation_redeem(e,b,&id)==JBS_OK && id==g) ++wins; };
    std::thread t1(redeem),t2(redeem); t1.join(); t2.join();
    CHECK(wins==1);
    CHECK(jbs_invitation_redeem(e,b,&out)==JBS_NOT_FOUND);
    jbs_guest_info info{};
    CHECK(jbs_guest_get(e,g,&info)==JBS_OK && info.state==JBS_GUEST_GREEN_ROOM && info.channel==0);
    CHECK(jbs_invitation_issue(e,g,60,a)==JBS_STATE);
    CHECK(jbs_guest_transition(e,g,JBS_GUEST_DISCONNECT)==JBS_OK);
    CHECK(jbs_invitation_issue(e,g,1,a)==JBS_OK);
    std::this_thread::sleep_for(std::chrono::milliseconds(1150));
    CHECK(jbs_invitation_redeem(e,a,&out)==JBS_NOT_FOUND);
    CHECK(jbs_invitation_issue(e,g,60,a)==JBS_OK);
    CHECK(jbs_invitation_revoke(e,g)==JBS_OK);
    CHECK(jbs_invitation_redeem(e,a,&out)==JBS_NOT_FOUND);
    CHECK(jbs_invitation_issue(e,g,60,a)==JBS_OK);
    CHECK(jbs_guest_transition(e,g,JBS_GUEST_REJECT)==JBS_OK);
    CHECK(jbs_invitation_redeem(e,a,&out)==JBS_NOT_FOUND);
    CHECK(jbs_guest_remove(e,g)==JBS_OK);
    CHECK(jbs_guest_create(e,"New",&g)==JBS_OK);
    CHECK(jbs_invitation_issue(e,g,60,a)==JBS_OK);
    CHECK(jbs_guest_remove(e,g)==JBS_OK);
    CHECK(jbs_guest_create(e,"Replacement",&g)==JBS_OK);
    CHECK(jbs_invitation_redeem(e,a,&out)==JBS_NOT_FOUND);
    CHECK(jbs_invitation_issue(e,g,60,a)==JBS_OK);
    CHECK(jbs_engine_stop(e)==JBS_OK && jbs_engine_start(e)==JBS_OK);
    CHECK(jbs_invitation_redeem(e,a,&out)==JBS_NOT_FOUND);
    jbs_engine_destroy(e);
}
