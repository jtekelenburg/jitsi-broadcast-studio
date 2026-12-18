#include "jbs_native.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <vector>
namespace {
using Clock=std::chrono::steady_clock;
constexpr size_t samples=3200; // 1600 stereo frames per 30 Hz frame.
struct Source {
 std::vector<uint8_t> video;
 std::deque<int16_t> queue;
 std::array<int16_t,samples> audio{};
 Clock::time_point last{};
 float gain=0.5f; bool muted=true;
};
struct Engine {
 explicit Engine(size_t bytes):bytes(bytes){}
 size_t bytes; std::mutex lock; std::map<std::string,Source> sources;
 std::string pgm,pvw;
};
Engine* cast(jbs_engine e){return static_cast<Engine*>(e);}
bool valid(const char* id){
 if(!id)return false;
 std::string s(id);if(s.empty()||s.size()>128||s=="program"||s=="preview")return false;
 return std::all_of(s.begin(),s.end(),[](unsigned char c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.';});
}
bool live(const Source& s){return !s.video.empty()&&Clock::now()-s.last<std::chrono::seconds(2);}
Source* lookup(Engine& e,const char* id){if(!id)return nullptr;std::string k(id);if(k=="program")k=e.pgm;else if(k=="preview")k=e.pvw;auto i=e.sources.find(k);return i==e.sources.end()?nullptr:&i->second;}
}
extern "C" {
jbs_engine jbs_create(int w,int h){if(w<16||h<16||w>3840||h>2160)return nullptr;try{return new Engine(size_t(w)*size_t(h)*3);}catch(...){return nullptr;}}
void jbs_destroy(jbs_engine e){delete cast(e);}
int jbs_add(jbs_engine e,const char* id){if(!e||!valid(id))return JBS_INVALID;try{auto& x=*cast(e);std::lock_guard l(x.lock);if(x.sources.size()>=64)return JBS_CONFLICT;return x.sources.try_emplace(id).second?JBS_OK:JBS_CONFLICT;}catch(...){return JBS_INVALID;}}
int jbs_remove(jbs_engine e,const char* id){if(!e||!valid(id))return JBS_INVALID;auto& x=*cast(e);std::lock_guard l(x.lock);if(!x.sources.erase(id))return JBS_NOT_FOUND;if(x.pgm==id)x.pgm.clear();if(x.pvw==id)x.pvw.clear();return JBS_OK;}
int jbs_video(jbs_engine e,const char* id,const uint8_t* rgb,size_t bytes){if(!e||!valid(id)||!rgb)return JBS_INVALID;try{auto& x=*cast(e);std::lock_guard l(x.lock);if(bytes!=x.bytes)return JBS_INVALID;auto* s=lookup(x,id);if(!s)return JBS_NOT_FOUND;s->video.assign(rgb,rgb+bytes);s->last=Clock::now();return JBS_OK;}catch(...){return JBS_INVALID;}}
int jbs_audio(jbs_engine e,const char* id,const int16_t* pcm,size_t frames){if(!e||!valid(id)||!pcm||frames>48000)return JBS_INVALID;try{auto& x=*cast(e);std::lock_guard l(x.lock);auto* s=lookup(x,id);if(!s)return JBS_NOT_FOUND;constexpr size_t cap=96000;size_t n=frames*2;while(s->queue.size()+n>cap)s->queue.pop_front();s->queue.insert(s->queue.end(),pcm,pcm+n);return JBS_OK;}catch(...){return JBS_INVALID;}}
int jbs_preview(jbs_engine e,const char* id){if(!e||!valid(id))return JBS_INVALID;auto& x=*cast(e);std::lock_guard l(x.lock);auto*s=lookup(x,id);if(!s)return JBS_NOT_FOUND;if(!live(*s))return JBS_OFFLINE;if(x.pgm==id)return JBS_CONFLICT;x.pvw=id;return JBS_OK;}
int jbs_cut(jbs_engine e){if(!e)return JBS_INVALID;auto& x=*cast(e);std::lock_guard l(x.lock);auto*s=lookup(x,"preview");if(!s||!live(*s))return JBS_OFFLINE;std::swap(x.pgm,x.pvw);return JBS_OK;}
int jbs_clear_preview(jbs_engine e){if(!e)return JBS_INVALID;auto& x=*cast(e);std::lock_guard l(x.lock);x.pvw.clear();return JBS_OK;}
int jbs_mix(jbs_engine e,const char* id,float gain,int muted){if(!e||!valid(id)||!std::isfinite(gain)||gain<0||gain>1||(muted!=0&&muted!=1))return JBS_INVALID;auto& x=*cast(e);std::lock_guard l(x.lock);auto*s=lookup(x,id);if(!s)return JBS_NOT_FOUND;s->gain=gain;s->muted=muted;return JBS_OK;}
int jbs_live(jbs_engine e,const char* id){if(!e||!valid(id))return 0;auto& x=*cast(e);std::lock_guard l(x.lock);auto*s=lookup(x,id);return s&&live(*s);}
size_t jbs_sources(jbs_engine e,char* buf,size_t cap){if(!e)return 0;auto& x=*cast(e);std::lock_guard l(x.lock);size_t need=1;for(auto& [id,s]:x.sources)need+=id.size()+1;if(buf&&cap>=need){size_t pos=0;for(auto&[id,s]:x.sources){std::memcpy(buf+pos,id.data(),id.size());pos+=id.size();buf[pos++]='\n';}buf[pos]=0;}return need;}
int jbs_tick(jbs_engine e){if(!e)return JBS_INVALID;auto& x=*cast(e);std::lock_guard l(x.lock);for(auto&[id,s]:x.sources){for(auto& a:s.audio){if(s.queue.empty())a=0;else{a=s.queue.front();s.queue.pop_front();}}}return JBS_OK;}
int jbs_read_video(jbs_engine e,const char* sel,uint8_t* rgb,size_t bytes){if(!e||!sel||!rgb)return JBS_INVALID;auto& x=*cast(e);std::lock_guard l(x.lock);if(bytes!=x.bytes)return JBS_INVALID;auto*s=lookup(x,sel);if(!s||!live(*s)){std::memset(rgb,0,bytes);return JBS_OFFLINE;}std::memcpy(rgb,s->video.data(),bytes);return JBS_OK;}
int jbs_read_audio(jbs_engine e,const char* sel,int16_t* pcm,size_t frames){if(!e||!sel||!pcm||frames!=samples/2)return JBS_INVALID;auto& x=*cast(e);std::lock_guard l(x.lock);auto*s=lookup(x,sel);if(!s||!live(*s)||s->muted){std::fill_n(pcm,samples,0);return s&&live(*s)?JBS_OK:JBS_OFFLINE;}for(size_t i=0;i<samples;i++)pcm[i]=int16_t(std::lround(float(s->audio[i])*s->gain));return JBS_OK;}
}
