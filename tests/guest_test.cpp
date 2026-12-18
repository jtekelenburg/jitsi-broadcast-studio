#include <jbs/guest.h>
#include <cstdio>
#include <cstring>
#include <array>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main() {
    jbs_engine* e=nullptr;
    jbs_config c{sizeof(c),2};
    CHECK(jbs_engine_create(&c,&e)==JBS_OK);
    jbs_guest_id a=0,b=0;
    CHECK(jbs_guest_create(e,"Alice",&a)==JBS_STATE);
    CHECK(jbs_engine_start(e)==JBS_OK);
    CHECK(jbs_guest_create(e,"",&a)==JBS_INVALID);
    CHECK(jbs_guest_create(e,"Alice",&a)==JBS_OK);
    CHECK(jbs_guest_create(e,"Bob",&b)==JBS_OK && a!=b);
    jbs_guest_info info{};
    CHECK(jbs_guest_get(e,a,&info)==JBS_OK && info.state==JBS_GUEST_INVITED &&
          info.channel==0 && info.permissions==0 && std::strcmp(info.display_name,"Alice")==0);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_ADMIT)==JBS_STATE);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_ARRIVE)==JBS_OK);
    CHECK(jbs_guest_assign_channel(e,a,1)==JBS_STATE);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_ADMIT)==JBS_OK);
    CHECK(jbs_guest_assign_channel(e,a,3)==JBS_INVALID);
    CHECK(jbs_guest_assign_channel(e,a,1)==JBS_OK);
    CHECK(jbs_guest_set_permissions(e,a,JBS_GUEST_MIC|JBS_GUEST_IFB)==JBS_OK);
    CHECK(jbs_guest_set_permissions(e,a,128)==JBS_INVALID);
    CHECK(jbs_guest_transition(e,b,JBS_GUEST_ARRIVE)==JBS_OK);
    CHECK(jbs_guest_transition(e,b,JBS_GUEST_ADMIT)==JBS_OK);
    CHECK(jbs_guest_assign_channel(e,b,1)==JBS_CONFLICT);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_DISCONNECT)==JBS_OK);
    CHECK(jbs_guest_get(e,a,&info)==JBS_OK && info.channel==0);
    CHECK(jbs_guest_assign_channel(e,b,1)==JBS_OK);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_ARRIVE)==JBS_OK);
    CHECK(jbs_guest_get(e,a,&info)==JBS_OK && info.state==JBS_GUEST_GREEN_ROOM);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_REJECT)==JBS_OK);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_ARRIVE)==JBS_STATE);
    uint32_t n=0;
    CHECK(jbs_guest_list(e,nullptr,0,&n)==JBS_OK && n==2);
    CHECK(jbs_guest_list(e,&info,1,&n)==JBS_CAPACITY && n==2);
    std::array<jbs_guest_info,2> entries{};
    CHECK(jbs_guest_list(e,entries.data(),2,&n)==JBS_OK && n==2);
    CHECK(jbs_guest_remove(e,b)==JBS_OK);
    CHECK(jbs_guest_get(e,b,&info)==JBS_NOT_FOUND);
    for (unsigned i=1;i<JBS_GUEST_MAX_RECORDS;++i) {
        CHECK(jbs_guest_create(e,"Guest",&b)==JBS_OK);
    }
    CHECK(jbs_guest_create(e,"Overflow",&b)==JBS_CAPACITY);
    CHECK(jbs_engine_stop(e)==JBS_OK);
    CHECK(jbs_engine_start(e)==JBS_OK);
    CHECK(jbs_guest_list(e,nullptr,0,&n)==JBS_OK && n==0);
    CHECK(jbs_guest_create(e,"New",&b)==JBS_OK && b>a);
    jbs_engine_destroy(e);
}
