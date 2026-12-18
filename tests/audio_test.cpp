#include <jbs/audio.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <thread>
#include <chrono>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while (0)
bool near(float a,float b) { return std::abs(a-b)<0.0001f; }
int main() {
    jbs_config c{sizeof(c),2}; jbs_engine* e=nullptr;
    CHECK(jbs_engine_create(&c,&e)==JBS_OK && jbs_engine_start(e)==JBS_OK);
    jbs_guest_id a=0,b=0;
    CHECK(jbs_guest_create(e,"A",&a)==JBS_OK && jbs_guest_create(e,"B",&b)==JBS_OK);
    for(auto id:{a,b}) {
        CHECK(jbs_guest_transition(e,id,JBS_GUEST_ARRIVE)==JBS_OK);
        CHECK(jbs_guest_transition(e,id,JBS_GUEST_ADMIT)==JBS_OK);
    }
    CHECK(jbs_guest_assign_channel(e,a,1)==JBS_OK && jbs_guest_assign_channel(e,b,2)==JBS_OK);
    jbs_audio_config ac{}; jbs_audio_meter meter{};
    CHECK(jbs_audio_get(e,a,&ac,&meter)==JBS_OK && !ac.program_enabled && !meter.fresh);
    ac.program_enabled=1;
    CHECK(jbs_audio_configure(e,a,&ac)==JBS_STATE);
    CHECK(jbs_guest_set_permissions(e,a,JBS_GUEST_MIC)==JBS_OK);
    CHECK(jbs_guest_set_permissions(e,b,JBS_GUEST_MIC|JBS_GUEST_IFB)==JBS_OK);
    CHECK(jbs_audio_configure(e,a,&ac)==JBS_OK && jbs_audio_configure(e,b,&ac)==JBS_OK);
    std::array<float,JBS_AUDIO_BLOCK> aa{},bb{},pgm{},ra{},rb{},tb{};
    aa.fill(.6f);bb.fill(.6f);tb.fill(.2f);
    jbs_audio_input inputs[]={{a,aa.data()},{b,bb.data()}};
    jbs_audio_return returns[]={{a,ra.data()},{b,rb.data()}};
    CHECK(jbs_audio_process(e,inputs,2,nullptr,pgm.data(),returns,2)==JBS_OK);
    CHECK(near(pgm[0],1) && near(ra[0],.6f) && near(rb[0],.6f));
    CHECK(jbs_audio_program_meter(e,&meter)==JBS_OK && meter.fresh && meter.clipped_samples==JBS_AUDIO_BLOCK);
    CHECK(jbs_audio_get(e,a,&ac,&meter)==JBS_OK && near(meter.rms,.6f));
    ac.ifb_enabled=1; ac.duck_gain=0;
    CHECK(jbs_audio_configure(e,a,&ac)==JBS_STATE);
    CHECK(jbs_audio_configure(e,b,&ac)==JBS_OK);
    CHECK(jbs_audio_process(e,inputs,2,tb.data(),pgm.data(),returns,2)==JBS_OK);
    CHECK(near(pgm.back(),1) && near(ra.back(),.6f) && near(rb.back(),.2f));
    CHECK(jbs_audio_process(e,inputs,2,nullptr,pgm.data(),returns,2)==JBS_OK);
    CHECK(near(rb.back(),.024f)); // release, no lingering operator voice
    CHECK(jbs_guest_set_permissions(e,b,JBS_GUEST_MIC)==JBS_OK);
    CHECK(jbs_audio_process(e,inputs,2,tb.data(),pgm.data(),returns,2)==JBS_OK);
    CHECK(near(rb.back(),.6f));
    CHECK(jbs_audio_get(e,a,&ac,&meter)==JBS_OK);
    ac.muted=1;
    CHECK(jbs_audio_configure(e,a,&ac)==JBS_OK);
    CHECK(jbs_audio_process(e,inputs,2,tb.data(),pgm.data(),returns,2)==JBS_OK);
    CHECK(near(pgm[0],.6f) && near(ra[0],.6f) && near(rb[0],0));
    aa[0]=std::numeric_limits<float>::quiet_NaN();
    CHECK(jbs_audio_process(e,inputs,2,nullptr,pgm.data(),returns,2)==JBS_INVALID);
    aa[0]=.6f;
    CHECK(jbs_audio_process(e,inputs,1,nullptr,pgm.data(),returns,2)==JBS_OK && near(pgm[0],0));
    std::this_thread::sleep_for(std::chrono::milliseconds(JBS_AUDIO_METER_FRESH_MS+30));
    CHECK(jbs_audio_program_meter(e,&meter)==JBS_OK && !meter.fresh);
    CHECK(jbs_guest_transition(e,b,JBS_GUEST_DISCONNECT)==JBS_OK);
    CHECK(jbs_audio_process(e,inputs,2,nullptr,pgm.data(),returns,2)==JBS_STATE);
    CHECK(jbs_guest_transition(e,b,JBS_GUEST_ARRIVE)==JBS_OK && jbs_guest_transition(e,b,JBS_GUEST_ADMIT)==JBS_OK);
    CHECK(jbs_guest_assign_channel(e,b,2)==JBS_OK);
    CHECK(jbs_audio_get(e,b,&ac,&meter)==JBS_OK && !ac.program_enabled && !ac.ifb_enabled);
    CHECK(jbs_engine_stop(e)==JBS_OK && jbs_engine_start(e)==JBS_OK);
    CHECK(jbs_audio_program_meter(e,&meter)==JBS_OK && !meter.fresh);
    jbs_engine_destroy(e);
}
