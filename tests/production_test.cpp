#include <jbs/production.h>
#include <array>
#include <cstdio>
#include <chrono>
#include <thread>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
int main() {
    jbs_engine* e=nullptr;
    jbs_config c{sizeof(c),2};
    CHECK(jbs_engine_create(&c,&e)==JBS_OK);
    CHECK(jbs_engine_start(e)==JBS_OK);
    jbs_guest_id a=0,b=0;
    CHECK(jbs_guest_create(e,"A",&a)==JBS_OK && jbs_guest_create(e,"B",&b)==JBS_OK);
    CHECK(jbs_production_select_preview(e,a)==JBS_STATE);
    for(auto id:{a,b}) {
        CHECK(jbs_guest_transition(e,id,JBS_GUEST_ARRIVE)==JBS_OK);
        CHECK(jbs_guest_transition(e,id,JBS_GUEST_ADMIT)==JBS_OK);
    }
    CHECK(jbs_production_select_preview(e,a)==JBS_STATE);
    CHECK(jbs_guest_assign_channel(e,a,1)==JBS_OK && jbs_guest_assign_channel(e,b,2)==JBS_OK);
    CHECK(jbs_production_select_preview(e,a)==JBS_OK);
    CHECK(jbs_production_cut(e)==JBS_STATE);
    jbs_rgba_frame fmt{2,1,8};
    std::array<uint8_t,8> red{255,0,0,255,255,0,0,255},blue{0,0,255,255,0,0,255,255},out{};
    CHECK(jbs_production_submit_rgba(e,b,&fmt,blue.data(),8)==JBS_STATE);
    CHECK(jbs_production_submit_rgba(e,a,&fmt,red.data(),7)==JBS_INVALID);
    CHECK(jbs_production_submit_rgba(e,a,&fmt,red.data(),8)==JBS_OK);
    CHECK(jbs_production_cut(e)==JBS_OK);
    CHECK(jbs_production_select_preview(e,a)==JBS_CONFLICT);
    uint32_t n=0; jbs_rgba_frame got{};
    CHECK(jbs_production_read_rgba(e,JBS_PROGRAM,&got,nullptr,0,&n)==JBS_OK && n==8 && got.width==2);
    CHECK(jbs_production_read_rgba(e,JBS_PROGRAM,&got,out.data(),7,&n)==JBS_CAPACITY && n==8);
    CHECK(jbs_production_read_rgba(e,JBS_PROGRAM,&got,out.data(),8,&n)==JBS_OK && out==red);
    CHECK(jbs_guest_remove(e,a)==JBS_CONFLICT);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_REJECT)==JBS_CONFLICT);
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_RETURN_TO_GREEN_ROOM)==JBS_CONFLICT);
    CHECK(jbs_guest_assign_channel(e,a,0)==JBS_CONFLICT);
    CHECK(jbs_production_select_preview(e,b)==JBS_OK);
    CHECK(jbs_production_submit_rgba(e,b,&fmt,blue.data(),8)==JBS_OK);
    CHECK(jbs_production_cut(e)==JBS_OK);
    jbs_production_state state{};
    CHECK(jbs_production_get(e,&state)==JBS_OK && state.program_id==b && state.preview_id==a);
    CHECK(jbs_production_read_rgba(e,JBS_PROGRAM,&got,out.data(),8,&n)==JBS_OK && out==blue);
    CHECK(jbs_production_read_rgba(e,JBS_PREVIEW,&got,out.data(),8,&n)==JBS_OK && out==red);
    CHECK(jbs_guest_transition(e,b,JBS_GUEST_DISCONNECT)==JBS_OK);
    CHECK(jbs_production_get(e,&state)==JBS_OK && !state.program_id && !state.program_has_frame);
    CHECK(jbs_production_read_rgba(e,JBS_PROGRAM,&got,out.data(),8,&n)==JBS_STATE);
    std::this_thread::sleep_for(std::chrono::milliseconds(JBS_VIDEO_FRESHNESS_MS+50));
    CHECK(jbs_production_cut(e)==JBS_STATE);
    CHECK(jbs_production_get(e,&state)==JBS_OK && !state.preview_has_frame);
    CHECK(jbs_production_submit_rgba(e,a,&fmt,red.data(),8)==JBS_OK);
    CHECK(jbs_production_cut(e)==JBS_OK);
    CHECK(jbs_production_clear_program(e)==JBS_OK);
    CHECK(jbs_guest_remove(e,a)==JBS_OK);
    CHECK(jbs_engine_stop(e)==JBS_OK && jbs_engine_start(e)==JBS_OK);
    CHECK(jbs_production_get(e,&state)==JBS_OK && !state.program_id && !state.preview_id);
    jbs_engine_destroy(e);
}
