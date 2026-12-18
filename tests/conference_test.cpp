#include <jbs/conference.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <thread>
#include <limits>
#define CHECK(x) do { if(!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); return 1; } } while(0)
bool near(float a,float b) { return std::abs(a-b)<0.0001f; }
int main() {
    jbs_config cfg{sizeof(cfg),2}; jbs_engine* e=nullptr;
    CHECK(jbs_engine_create(&cfg,&e)==JBS_OK && jbs_engine_start(e)==JBS_OK);
    jbs_guest_id a=0,b=0;
    CHECK(jbs_guest_create(e,"Same name",&a)==JBS_OK && jbs_guest_create(e,"Same name",&b)==JBS_OK);
    jbs_conference_generation g=0,next=0;
    CHECK(jbs_conference_begin(e,&g)==JBS_OK && g);
    jbs_track_handle ah=0,av=0,bh=0,unused=0;
    CHECK(jbs_conference_bind(e,g,a,"one","audio",JBS_TRACK_AUDIO,&ah)==JBS_STATE);
    CHECK(jbs_conference_notify(e,g,JBS_CONF_CONNECTED)==JBS_OK);
    CHECK(jbs_conference_begin(e,&next)==JBS_STATE && !next);
    CHECK(jbs_conference_bind(e,g,a,"one","audio",JBS_TRACK_AUDIO,&ah)==JBS_STATE);
    for(auto id:{a,b}) {
        CHECK(jbs_guest_transition(e,id,JBS_GUEST_ARRIVE)==JBS_OK);
        CHECK(jbs_guest_transition(e,id,JBS_GUEST_ADMIT)==JBS_OK);
        CHECK(jbs_guest_set_permissions(e,id,JBS_GUEST_MIC|JBS_GUEST_CAMERA|JBS_GUEST_IFB)==JBS_OK);
    }
    CHECK(jbs_guest_assign_channel(e,a,1)==JBS_OK && jbs_guest_assign_channel(e,b,2)==JBS_OK);
    CHECK(jbs_conference_bind(e,g,a,"one","audio",JBS_TRACK_AUDIO,&ah)==JBS_OK && ah);
    CHECK(jbs_conference_bind(e,g,b,"one","other",JBS_TRACK_AUDIO,&unused)==JBS_CONFLICT);
    CHECK(jbs_conference_bind(e,g,a,"two","video",JBS_TRACK_CAMERA,&unused)==JBS_CONFLICT);
    CHECK(jbs_conference_bind(e,g,a,"one","video",JBS_TRACK_SCREEN,&unused)==JBS_STATE);
    CHECK(jbs_conference_bind(e,g,a,"one","audio",JBS_TRACK_CAMERA,&unused)==JBS_CONFLICT);
    CHECK(jbs_conference_bind(e,g,a,"one","video",JBS_TRACK_CAMERA,&av)==JBS_OK);
    CHECK(jbs_conference_bind(e,g,b,"two","audio",JBS_TRACK_AUDIO,&bh)==JBS_OK);
    jbs_conference_status status{};
    CHECK(jbs_conference_get(e,&status)==JBS_OK && status.audio_tracks==2 && status.video_tracks==1);
    jbs_rgba_frame fmt{1,1,4}; uint8_t rgba[]={1,2,3,255};
    CHECK(jbs_conference_submit_rgba(e,g,av,&fmt,rgba,4)==JBS_STATE);
    CHECK(jbs_production_select_preview(e,a)==JBS_OK);
    CHECK(jbs_conference_submit_rgba(e,g,ah,&fmt,rgba,4)==JBS_NOT_FOUND);
    CHECK(jbs_conference_submit_rgba(e,g,av,&fmt,rgba,4)==JBS_OK);
    CHECK(jbs_production_cut(e)==JBS_OK);
    jbs_production_state ps{};
    CHECK(jbs_production_get(e,&ps)==JBS_OK && ps.program_has_frame);
    CHECK(jbs_guest_set_permissions(e,a,JBS_GUEST_MIC|JBS_GUEST_IFB)==JBS_OK);
    CHECK(jbs_production_get(e,&ps)==JBS_OK && ps.program_id==a && !ps.program_has_frame);
    CHECK(jbs_conference_submit_rgba(e,g,av,&fmt,rgba,4)==JBS_NOT_FOUND);
    jbs_audio_config ac{1,0,1,1,1,0};
    CHECK(jbs_audio_configure(e,a,&ac)==JBS_OK && jbs_audio_configure(e,b,&ac)==JBS_OK);
    std::array<float,JBS_AUDIO_BLOCK> aa,bb,pgm,ra,rb,tb;
    aa.fill(.3f); bb.fill(.5f); tb.fill(.2f);
    jbs_audio_return ret[]={{a,ra.data()},{b,rb.data()}};
    CHECK(jbs_conference_submit_pcm(e,g,ah,aa.data(),479)==JBS_INVALID);
    CHECK(jbs_conference_submit_pcm(e,g,ah,aa.data(),480)==JBS_OK);
    CHECK(jbs_conference_submit_pcm(e,g,bh,bb.data(),480)==JBS_OK);
    CHECK(jbs_conference_mix(e,g,nullptr,pgm.data(),ret,2)==JBS_OK);
    CHECK(near(pgm[0],.8f) && near(ra[0],.5f) && near(rb[0],.3f));
    CHECK(jbs_conference_mix(e,g,nullptr,pgm.data(),ret,2)==JBS_OK && near(pgm[0],0));
    CHECK(jbs_conference_submit_pcm(e,g,ah,aa.data(),480)==JBS_OK);
    CHECK(jbs_conference_mix(e,g,tb.data(),pgm.data(),ret,2)==JBS_OK);
    CHECK(near(pgm.back(),.3f) && near(ra.back(),.2f) && near(rb.back(),.2f));
    CHECK(jbs_conference_submit_pcm(e,g,bh,bb.data(),480)==JBS_OK);
    std::this_thread::sleep_for(std::chrono::milliseconds(JBS_CONFERENCE_PCM_FRESH_MS+25));
    CHECK(jbs_conference_mix(e,g,nullptr,pgm.data(),ret,2)==JBS_OK && near(pgm[0],0));
    CHECK(jbs_conference_submit_pcm(e,g,bh,bb.data(),480)==JBS_OK);
    CHECK(jbs_guest_set_permissions(e,b,JBS_GUEST_IFB)==JBS_OK);
    CHECK(jbs_conference_submit_pcm(e,g,bh,bb.data(),480)==JBS_NOT_FOUND);
    CHECK(jbs_conference_mix(e,g,nullptr,pgm.data(),ret,2)==JBS_STATE);
    CHECK(jbs_conference_mix(e,g,nullptr,pgm.data(),ret,1)==JBS_OK && near(pgm[0],0));
    CHECK(jbs_guest_transition(e,a,JBS_GUEST_DISCONNECT)==JBS_OK);
    CHECK(jbs_conference_submit_pcm(e,g,ah,aa.data(),480)==JBS_NOT_FOUND);
    CHECK(jbs_conference_get(e,&status)==JBS_OK && !status.audio_tracks && !status.video_tracks);
    CHECK(jbs_conference_notify(e,g,JBS_CONF_TRANSPORT_FAILED)==JBS_OK);
    CHECK(jbs_conference_get(e,&status)==JBS_OK && status.state==JBS_CONF_FAILED);
    CHECK(jbs_conference_begin(e,&next)==JBS_OK && next>g);
    CHECK(jbs_conference_notify(e,g,JBS_CONF_CONNECTED)==JBS_STATE);
    CHECK(jbs_conference_notify(e,next,JBS_CONF_CONNECTED)==JBS_OK);
    CHECK(jbs_guest_set_permissions(e,b,JBS_GUEST_MIC|JBS_GUEST_SCREEN_SHARE)==JBS_OK);
    CHECK(jbs_conference_bind(e,next,b,"two","screen",JBS_TRACK_SCREEN,&av)==JBS_OK);
    CHECK(jbs_production_select_preview(e,b)==JBS_OK);
    CHECK(jbs_conference_submit_rgba(e,next,av,&fmt,rgba,4)==JBS_OK);
    CHECK(jbs_conference_unbind(e,next,av)==JBS_OK);
    CHECK(jbs_production_get(e,&ps)==JBS_OK && !ps.preview_has_frame);
    CHECK(jbs_conference_bind(e,next,b,"two","screen",JBS_TRACK_SCREEN,&unused)==JBS_OK && unused!=av);
    CHECK(jbs_conference_submit_rgba(e,next,av,&fmt,rgba,4)==JBS_NOT_FOUND);
    CHECK(jbs_conference_submit_rgba(e,next,unused,&fmt,rgba,4)==JBS_OK);
    CHECK(jbs_conference_notify(e,next,JBS_CONF_LEFT)==JBS_OK);
    CHECK(jbs_production_get(e,&ps)==JBS_OK && !ps.preview_has_frame);
    CHECK(jbs_conference_begin(e,&next)==JBS_OK);
    CHECK(jbs_engine_stop(e)==JBS_OK && jbs_engine_start(e)==JBS_OK);
    CHECK(jbs_conference_begin(e,&g)==JBS_OK && g>next);
    CHECK(jbs_conference_notify(e,next,JBS_CONF_CONNECTED)==JBS_STATE);
    jbs_engine_destroy(e);
}
