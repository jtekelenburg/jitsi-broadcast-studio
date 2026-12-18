#include "jbs_native.h"
#include <cassert>
#include <vector>
int main(){
 auto e=jbs_create(16,16);assert(e);
 assert(jbs_add(e,"alice")==0&&jbs_add(e,"bob")==0);
 assert(jbs_add(e,"program")==JBS_INVALID);
 assert(jbs_preview(e,"alice")==JBS_OFFLINE);
 std::vector<uint8_t> a(768,17),b(768,92),r(768);
 assert(jbs_video(e,"alice",a.data(),a.size())==0);
 assert(jbs_video(e,"bob",b.data(),b.size())==0);
 assert(jbs_preview(e,"alice")==0&&jbs_cut(e)==0);
 assert(jbs_preview(e,"bob")==0);
 assert(jbs_read_video(e,"program",r.data(),r.size())==0&&r==a);
 assert(jbs_read_video(e,"preview",r.data(),r.size())==0&&r==b);
 assert(jbs_read_video(e,"bob",r.data(),r.size())==0&&r==b);
 std::vector<int16_t> pcm(3200,1000),output(3200);
 assert(jbs_audio(e,"alice",pcm.data(),1600)==0);
 assert(jbs_mix(e,"alice",0.5f,0)==0);jbs_tick(e);
 assert(jbs_read_audio(e,"program",output.data(),1600)==0&&output[0]==500);
 assert(jbs_mix(e,"alice",1,1)==0);
 assert(jbs_read_audio(e,"program",output.data(),1600)==0&&output[0]==0);
 assert(jbs_cut(e)==0&&jbs_read_video(e,"program",r.data(),r.size())==0&&r==b);
 assert(jbs_remove(e,"bob")==0);
 assert(jbs_read_video(e,"program",r.data(),r.size())==JBS_OFFLINE&&r[0]==0);
 jbs_destroy(e);
}
