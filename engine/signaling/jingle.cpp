#include <jbs/jingle.h>
#include "xml.hpp"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <cstdint>
namespace {
using namespace jbs_xml;
constexpr V jingle="urn:xmpp:jingle:1",client="jabber:client",rtp="urn:xmpp:jingle:apps:rtp:1",ice="urn:xmpp:jingle:transports:ice-udp:1",dtls="urn:xmpp:jingle:apps:dtls:0",grouping="urn:xmpp:jingle:apps:grouping:0",ssma="urn:xmpp:jingle:apps:rtp:ssma:0",fb="urn:xmpp:jingle:apps:rtp:rtcp-fb:0",ext="urn:xmpp:jingle:apps:rtp:rtp-hdrext:0";
struct Invalid{};
void require(bool b){if(!b)throw Invalid{};}
bool safe(V s,size_t max=256,bool space=false) {
 return !s.empty()&&s.size()<=max&&std::all_of(s.begin(),s.end(),[space](unsigned char c){return c>= (space?32:33)&&c<=126;});
}
S token(V s,size_t max=256){require(safe(s,max)&&s.find_first_of(" \\<>") == V::npos);return S(s);}
S param_name(V s){require(safe(s,128)&&std::all_of(s.begin(),s.end(),[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_';}));return S(s);}
S value(V s){require(safe(s,1024,true));return S(s);}
uint32_t number(V s,uint32_t low,uint32_t high){require(!s.empty());uint32_t n{};auto [p,e]=std::from_chars(s.data(),s.data()+s.size(),n);require(e==std::errc{}&&p==s.data()+s.size()&&n>=low&&n<=high);return n;}
S num(V s,uint32_t low,uint32_t high){return std::to_string(number(s,low,high));}
S credential(V s,size_t min){require(s.size()>=min&&s.size()<=256&&std::all_of(s.begin(),s.end(),[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='+'||c=='/';}));return S(s);}
S address(V s){require(safe(s,253)&&std::all_of(s.begin(),s.end(),[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c==':'||c=='-';}));return S(s);}
S fingerprint(V s){require(s.size()==95);for(size_t i=0;i<s.size();++i){char c=s[i];require(i%3==2?c==':':((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')));}return S(s);}
S dir(V senders){if(senders.empty()||senders=="both")return "sendrecv";if(senders=="initiator")return "sendonly";if(senders=="responder")return "recvonly";require(senders=="none");return "inactive";}
std::vector<const Node*> children(const Xml& x,size_t parent,V ns,V local){std::vector<const Node*> result;for(auto& n:x.nodes)if(n.parent==parent&&is(n,ns,local))result.push_back(&n);return result;}
const Node& one(const Xml& x,size_t parent,V ns,V local){auto v=children(x,parent,ns,local);require(v.size()==1);return *v.front();}
const Node& parse_iq(Xml& x,const char* data,uint32_t size,V action){
 require(data&&size&&size<JBS_JINGLE_MAX_XML&&parse(x,data,size));
 auto& root=x.nodes.front();require(is(root,client,"iq")&&attr(root,"type")=="set");
 auto& j=one(x,0,jingle,"jingle");require(attr(j,"action")==action&&safe(attr(j,"sid"),255));return j;
}
S candidate(const Node& n){
 S foundation=token(attr(n,"foundation"),32),component=num(attr(n,"component"),1,1);
 V proto=attr(n,"protocol"),type=attr(n,"type");
 require(proto=="udp"||proto=="tcp");
 require(type=="host"||type=="srflx"||type=="prflx"||type=="relay");
 S s="candidate:"+foundation+" "+component+" "+S(proto=="udp"?"UDP":"TCP")+" "+num(attr(n,"priority"),1,UINT32_MAX)+" "+address(attr(n,"ip"))+" "+num(attr(n,"port"),1,65535)+" typ "+S(type);
 auto ra=attr(n,"rel-addr"),rp=attr(n,"rel-port");
 require(ra.empty()==rp.empty());if(!ra.empty())s+=" raddr "+address(ra)+" rport "+num(rp,1,65535);
 auto tcp=attr(n,"tcptype");if(proto=="tcp"){require(tcp=="active"||tcp=="passive"||tcp=="so");s+=" tcptype "+S(tcp);}else require(tcp.empty());
 auto gen=attr(n,"generation");if(!gen.empty())s+=" generation "+num(gen,0,UINT32_MAX);
 auto network=attr(n,"network");if(!network.empty())s+=" network-id "+num(network,0,65535);
 require(s.size()<1024);return s;
}
struct Transport{S ufrag,pwd,fp,setup;};
Transport transport(const Xml& x,const Node& t){auto& f=one(x,pos(x,&t),dtls,"fingerprint");require(attr(f,"hash")=="sha-256");auto setup=attr(f,"setup");require(setup=="actpass"||setup=="active"||setup=="passive");return {credential(attr(t,"ufrag"),4),credential(attr(t,"pwd"),22),fingerprint(f.text),S(setup)};}
bool same(const Transport& a,const Transport& b){return a.ufrag==b.ufrag&&a.pwd==b.pwd&&a.fp==b.fp&&a.setup==b.setup;}
void line(S& s,V text){require(s.size()+text.size()+2<JBS_JINGLE_MAX_SDP);s+=text;s+="\r\n";}
void feedback(S& s,const Xml& x,size_t parent,V pt){
 for(auto* f:children(x,parent,fb,"rtcp-fb")){S v="a=rtcp-fb:"+S(pt)+" "+param_name(attr(*f,"type"));auto sub=attr(*f,"subtype");if(!sub.empty())v+=" "+param_name(sub);line(s,v);}
 for(auto* f:children(x,parent,fb,"rtcp-fb-trr-int"))line(s,"a=rtcp-fb:"+S(pt)+" trr-int "+num(attr(*f,"value"),0,UINT32_MAX));
}
struct Media{S mid,media,body;Transport t;};
Media media(const Xml& x,const Node& c){
 require(attr(c,"creator")=="initiator");auto mid=token(attr(c,"name"),127);
 auto& d=one(x,pos(x,&c),rtp,"description");auto& t=one(x,pos(x,&c),ice,"transport");
 for(auto& n:x.nodes)if(n.parent==pos(x,&c)&&(&n!=&d)&&(&n!=&t)){auto sep=n.name.rfind('|');auto local=V(n.name).substr(sep==S::npos?0:sep+1);require(local!="description"&&local!="transport");}
 auto dp=pos(x,&d);auto kind=attr(d,"media");require(kind=="audio"||kind=="video");require(children(x,dp,rtp,"rtcp-mux").size()==1);
 auto tr=transport(x,t);auto pts=children(x,dp,rtp,"payload-type");require(!pts.empty()&&pts.size()<=128);
 S out,m="m="+S(kind)+" 9 UDP/TLS/RTP/SAVPF";std::set<S> ids;
 for(auto* p:pts){S id=num(attr(*p,"id"),0,127);require(ids.insert(id).second);m+=" "+id;}
 line(out,m);line(out,"c=IN IP4 0.0.0.0");line(out,"a=rtcp:9 IN IP4 0.0.0.0");line(out,"a=mid:"+mid);line(out,"a="+dir(attr(c,"senders")));line(out,"a=rtcp-mux");
 line(out,"a=ice-ufrag:"+tr.ufrag);line(out,"a=ice-pwd:"+tr.pwd);line(out,"a=fingerprint:sha-256 "+tr.fp);line(out,"a=setup:"+tr.setup);
 for(auto* p:pts){
  S id=num(attr(*p,"id"),0,127),name=param_name(attr(*p,"name")),clock=num(attr(*p,"clockrate"),1,UINT32_MAX);S r="a=rtpmap:"+id+" "+name+"/"+clock;auto chan=attr(*p,"channels");if(!chan.empty()){auto n=number(chan,1,255);require(kind=="audio"||n==1);if(n!=1)r+="/"+std::to_string(n);}line(out,r);
  S parameters;std::set<S> names;for(auto* a:children(x,pos(x,p),rtp,"parameter")){S key=param_name(attr(*a,"name"));require(names.insert(key).second);auto val=attr(*a,"value");require(safe(val,1024,true)&&val.find(';')==V::npos);if(!parameters.empty())parameters+=";";parameters+=key+"="+S(val);}if(!parameters.empty())line(out,"a=fmtp:"+id+" "+parameters);
  feedback(out,x,pos(x,p),id);
 }
 feedback(out,x,dp,"*");
 std::set<S> extensions;
 for(auto* a:children(x,dp,ext,"rtp-hdrext")){auto id=num(attr(*a,"id"),1,255);require(extensions.insert(id).second);auto direction=dir(attr(*a,"senders"));line(out,"a=extmap:"+id+(direction=="sendrecv"?"":"/"+direction)+" "+token(attr(*a,"uri"),1024));}
 std::set<S> sources;
 for(auto* a:children(x,dp,ssma,"source")){S id=num(attr(*a,"ssrc"),1,UINT32_MAX);require(sources.insert(id).second);std::set<S> keys;for(auto* p:children(x,pos(x,a),ssma,"parameter")){S key=param_name(attr(*p,"name"));require(keys.insert(key).second);line(out,"a=ssrc:"+id+" "+key+":"+value(attr(*p,"value")));}}
 for(auto* a:children(x,dp,ssma,"ssrc-group")){S semantics=param_name(attr(*a,"semantics"));require(semantics=="FID"||semantics=="SIM"||semantics=="FEC"||semantics=="FEC-FR");S row="a=ssrc-group:"+semantics;std::set<S> members;for(auto* p:children(x,pos(x,a),ssma,"source")){S id=num(attr(*p,"ssrc"),1,UINT32_MAX);require(sources.count(id)&&members.insert(id).second);row+=" "+id;}require(members.size()>=2);line(out,row);}
 auto cs=children(x,pos(x,&t),ice,"candidate");require(cs.size()<=JBS_JINGLE_MAX_CANDIDATES);for(auto* a:cs)line(out,"a="+candidate(*a));
 return {mid,S(kind),out,tr};
}
template<size_t N>void copy(char (&dest)[N],const S& data){require(data.size()<N);std::memcpy(dest,data.c_str(),data.size()+1);}
}
jbs_result jbs_jingle_offer_sdp(const char* xml,uint32_t size,char* sdp,uint32_t cap,uint32_t* required){
 if(!required||(!sdp&&cap))return JBS_INVALID;
 *required=0;if(sdp&&cap)sdp[0]=0;
 try{
  Xml x;auto& j=parse_iq(x,xml,size,"session-initiate");auto jp=pos(x,&j);
  auto contents=children(x,jp,jingle,"content");require(!contents.empty()&&contents.size()<=32);
  std::vector<Media> ms;std::set<S> mids;for(auto* c:contents){auto m=media(x,*c);require(mids.insert(m.mid).second);ms.push_back(std::move(m));}
  S result="v=0\r\no=- 0 0 IN IP4 0.0.0.0\r\ns=-\r\nt=0 0\r\n";
  auto groups=children(x,jp,grouping,"group");require(groups.size()<=1);
  if(!groups.empty()){auto* g=groups[0];require(attr(*g,"semantics")=="BUNDLE");S row="a=group:BUNDLE";std::set<S> used;const Transport* first=nullptr;
   for(auto* n:children(x,pos(x,g),grouping,"content")){S mid=token(attr(*n,"name"),127);auto it=std::find_if(ms.begin(),ms.end(),[&](const auto& m){return m.mid==mid;});require(it!=ms.end()&&used.insert(mid).second);if(first)require(same(*first,it->t));else first=&it->t;row+=" "+mid;}
   require(!used.empty());line(result,row);
  }
  line(result,"a=ice-options:trickle");line(result,"a=msid-semantic: WMS *");for(auto& m:ms){require(result.size()+m.body.size()<JBS_JINGLE_MAX_SDP);result+=m.body;}
  *required=static_cast<uint32_t>(result.size()+1);if(!sdp)return JBS_OK;if(cap<*required)return JBS_CAPACITY;std::memcpy(sdp,result.c_str(),*required);return JBS_OK;
 }catch(const Invalid&){return JBS_INVALID;}catch(...){return JBS_ERROR;}
}
jbs_result jbs_jingle_transport_info(const char* xml,uint32_t size,const char* expected_sid,jbs_jingle_candidate* out,uint32_t cap,uint32_t* count){
 if(!count||!expected_sid||(!out&&cap))return JBS_INVALID;
 *count=0;
 try{Xml x;auto& j=parse_iq(x,xml,size,"transport-info");require(attr(j,"sid")==expected_sid);auto contents=children(x,pos(x,&j),jingle,"content");require(!contents.empty()&&contents.size()<=32);std::vector<jbs_jingle_candidate> result;std::set<S> mids;
  for(auto* c:contents){S mid=token(attr(*c,"name"),127);require(mids.insert(mid).second);auto& t=one(x,pos(x,c),ice,"transport");S u=credential(attr(t,"ufrag"),4),p=credential(attr(t,"pwd"),22);auto cs=children(x,pos(x,&t),ice,"candidate");for(auto* a:cs){require(result.size()<JBS_JINGLE_MAX_CANDIDATES);jbs_jingle_candidate item{};copy(item.mid,mid);copy(item.ufrag,u);copy(item.pwd,p);copy(item.candidate,candidate(*a));result.push_back(item);}}
  require(!result.empty());*count=static_cast<uint32_t>(result.size());if(!out)return JBS_OK;if(cap<*count)return JBS_CAPACITY;std::copy(result.begin(),result.end(),out);return JBS_OK;
 }catch(const Invalid&){return JBS_INVALID;}catch(...){return JBS_ERROR;}
}

namespace {
S xml_escape(V v){
 S out;for(char c:v){switch(c){case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;case '\'':out+="&apos;";break;case '"':out+="&quot;";break;default:out+=c;}}return out;
}
S xa(V name,V val){return " "+S(name)+"='"+xml_escape(val)+"'";}
V trim(V s){while(!s.empty()&&s.front()==' ')s.remove_prefix(1);while(!s.empty()&&s.back()==' ')s.remove_suffix(1);return s;}
std::vector<V> split(V s,char sep){std::vector<V> out;while(true){auto n=s.find(sep);out.push_back(s.substr(0,n));if(n==V::npos)break;s.remove_prefix(n+1);}return out;}
std::vector<V> words(V s){std::vector<V> out;for(auto v:split(s,' '))if(!v.empty())out.push_back(v);return out;}
void once(S& dest,V val){require(dest.empty()&&!val.empty());dest=val;}
S senders(V direction){if(direction=="sendrecv")return "both";if(direction=="sendonly")return "responder";if(direction=="recvonly")return "initiator";require(direction=="inactive");return "none";}
bool permits(V offer,V answer){return offer=="sendrecv"||answer=="inactive"||(offer=="sendonly"&&answer=="recvonly")||(offer=="recvonly"&&answer=="sendonly");}
struct Codec {S name,clock,channels;std::vector<std::pair<S,S>> fmtp;std::vector<S> feedback;};
struct SdpMedia {
 S kind,mid,dir,ufrag,pwd,fp,setup;bool mux=false;
 std::vector<S> pts,candidates,feedback,groups,candidate_ufrags;std::map<S,Codec> codecs;
 std::map<S,std::pair<S,S>> exts;std::map<S,std::map<S,S>> sources;
};
struct Sdp {SdpMedia session;std::vector<SdpMedia> media;std::vector<S> bundle;};
S normalized_candidate(V v){
 auto w=words(v);require(w.size()>=8&&w[6]=="typ"&&(w.size()-8)%2==0);
 Node n{};auto a=[&](V k,V v2){n.attrs.emplace_back(k,v2);};
 a("foundation",w[0]);a("component",w[1]);a("protocol",w[2]=="UDP"?"udp":w[2]=="TCP"?"tcp":w[2]);
 a("priority",w[3]);a("ip",w[4]);a("port",w[5]);a("type",w[7]);
 std::set<V> keys;
 for(size_t i=8;i<w.size();i+=2){require(keys.insert(w[i]).second);if(w[i]=="raddr")a("rel-addr",w[i+1]);else if(w[i]=="rport")a("rel-port",w[i+1]);else if(w[i]=="tcptype"||w[i]=="generation")a(w[i],w[i+1]);else if(w[i]=="network-id")a("network",w[i+1]);else if(w[i]=="network-cost"){number(w[i+1],0,65535);}else if(w[i]=="ufrag"){credential(w[i+1],4);}else require(false);}
 (void)candidate(n);
 S result="<candidate";for(auto& p:n.attrs)result+=xa(p.first,p.second);
 // XEP-0176 requires an ID; tie it to the bounded local candidate sequence in caller.
 return result;
}
S feedback_xml(V val){
 auto w=words(val);require(w.size()==1||w.size()==2);
 if(w[0]=="trr-int"){require(w.size()==2);return "<rtcp-fb-trr-int xmlns='"+S(fb)+"'"+xa("value",num(w[1],0,UINT32_MAX))+"/>";}
 S out="<rtcp-fb xmlns='"+S(fb)+"'"+xa("type",param_name(w[0]));if(w.size()==2)out+=xa("subtype",param_name(w[1]));return out+"/>";
}
Sdp parse_sdp(const char* data,uint32_t size){
 require(data&&size&&size<JBS_JINGLE_MAX_SDP);Sdp d;auto* m=&d.session;bool version=false;size_t count=0;
 V all(data,size);while(!all.empty()){
  size_t n=all.find('\n');V row=all.substr(0,n);if(n==V::npos)all={};else all.remove_prefix(n+1);
  if(!row.empty()&&row.back()=='\r')row.remove_suffix(1);
  require(++count<=4096&&safe(row,4096,true)&&row.size()>=2&&row[1]=='=');
  if(row=="v=0"){require(!version&&d.media.empty());version=true;continue;}
  if(row.starts_with("m=")){auto w=words(row.substr(2));require(w.size()>=4&&(w[0]=="audio"||w[0]=="video")&&w[2]=="UDP/TLS/RTP/SAVPF"&&d.media.size()<32);number(w[1],1,65535);d.media.emplace_back();m=&d.media.back();m->kind=w[0];std::set<S> ids;for(size_t i=3;i<w.size();++i){S id=num(w[i],0,127);require(ids.insert(id).second);m->pts.push_back(id);m->codecs.emplace(id,Codec{});}continue;}
  if(!row.starts_with("a=")){require(row.starts_with("o=")||row.starts_with("s=")||row.starts_with("t=")||row.starts_with("c=")||row.starts_with("b="));continue;}
  auto v=row.substr(2);auto colon=v.find(':');auto k=v.substr(0,colon),val=colon==V::npos?V{}:v.substr(colon+1);
  if(k=="sendrecv"||k=="sendonly"||k=="recvonly"||k=="inactive"){require(colon==V::npos);once(m->dir,k);}
  else if(k=="ice-ufrag")once(m->ufrag,credential(val,4));
  else if(k=="ice-pwd")once(m->pwd,credential(val,22));
  else if(k=="fingerprint"){auto w=words(val);require(w.size()==2&&w[0]=="sha-256");once(m->fp,fingerprint(w[1]));}
  else if(k=="setup"){require(val=="active"||val=="passive");once(m->setup,val);}
  else if(k=="group"){require(m==&d.session&&d.bundle.empty());auto w=words(val);require(w.size()>=2&&w[0]=="BUNDLE");std::set<S> ids;for(size_t i=1;i<w.size();++i){auto id=token(w[i],127);require(ids.insert(id).second);d.bundle.push_back(id);}}
  else if(k=="ice-options"||k=="msid-semantic"||k=="extmap-allow-mixed"||k=="ice-lite"||k=="end-of-candidates"||k=="rtcp"||k=="rtcp-rsize"||k=="msid") {if(k=="ice-lite")require(false);}
  else{
   require(m!=&d.session);
   if(k=="mid")once(m->mid,token(val,127));
   else if(k=="rtcp-mux"){require(!m->mux&&colon==V::npos);m->mux=true;}
   else if(k=="rtpmap"){auto w=words(val);require(w.size()==2);auto it=m->codecs.find(S(w[0]));require(it!=m->codecs.end()&&it->second.name.empty());auto c=split(w[1],'/');require(c.size()==2||c.size()==3);it->second.name=param_name(c[0]);it->second.clock=num(c[1],1,UINT32_MAX);it->second.channels=c.size()==3?num(c[2],1,255):"1";}
   else if(k=="fmtp"||k=="rtcp-fb"){auto space=val.find(' ');require(space!=V::npos);S id(val.substr(0,space));V rest=trim(val.substr(space+1));if(k=="rtcp-fb"&&id=="*"){m->feedback.emplace_back(rest);continue;}auto it=m->codecs.find(id);require(it!=m->codecs.end());
    if(k=="rtcp-fb")it->second.feedback.emplace_back(rest);else{require(it->second.fmtp.empty());std::set<S> keys;for(auto kv:split(rest,';')){auto eq=kv.find('=');require(eq!=V::npos);auto name=param_name(trim(kv.substr(0,eq)));auto vv=value(trim(kv.substr(eq+1)));require(keys.insert(name).second);it->second.fmtp.emplace_back(name,vv);}}}
   else if(k=="extmap"){auto w=words(val);require(w.size()==2);auto id=split(w[0],'/');require(id.size()==1||id.size()==2);auto dir2=id.size()==2?senders(id[1]):"both";require(m->exts.emplace(num(id[0],1,255),std::make_pair(token(w[1],1024),dir2)).second);}
   else if(k=="candidate"){require(m->candidates.size()<JBS_JINGLE_MAX_CANDIDATES);m->candidates.push_back(normalized_candidate(val));auto w=words(val);for(size_t i=8;i+1<w.size();i+=2)if(w[i]=="ufrag")m->candidate_ufrags.emplace_back(w[i+1]);}
   else if(k=="ssrc"){auto sp=val.find(' ');require(sp!=V::npos);auto id=num(val.substr(0,sp),1,UINT32_MAX);auto rest=val.substr(sp+1);auto sep=rest.find(':');require(sep!=V::npos);require(m->sources[id].emplace(param_name(rest.substr(0,sep)),value(rest.substr(sep+1))).second);}
   else if(k=="ssrc-group"){m->groups.emplace_back(val);}
   else require(false); // Unsupported signaling semantics must not silently disappear.
  }
 }
 require(version&&!d.media.empty());for(auto& v:d.media){if(v.dir.empty())v.dir=d.session.dir.empty()?"sendrecv":d.session.dir;if(v.ufrag.empty())v.ufrag=d.session.ufrag;if(v.pwd.empty())v.pwd=d.session.pwd;if(v.fp.empty())v.fp=d.session.fp;if(v.setup.empty())v.setup=d.session.setup;require(!v.mid.empty()&&v.mux&&!v.ufrag.empty()&&!v.pwd.empty()&&!v.fp.empty()&&!v.setup.empty());for(auto& u:v.candidate_ufrags)require(u==v.ufrag);}
 return d;
}
bool offered_feedback(const Xml& x,size_t parent,V spec){
 auto w=words(spec);if(w.empty()||w.size()>2)return false;
 if(w[0]=="trr-int")return w.size()==2&&std::any_of(x.nodes.begin(),x.nodes.end(),[&](const Node& n){return n.parent==parent&&is(n,fb,"rtcp-fb-trr-int")&&attr(n,"value")==w[1];});
 return std::any_of(x.nodes.begin(),x.nodes.end(),[&](const Node& n){return n.parent==parent&&is(n,fb,"rtcp-fb")&&attr(n,"type")==w[0]&&attr(n,"subtype")== (w.size()==2?w[1]:V{});});
}
S lower(S s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
S make_answer(const Xml& x,const Node& j,const Sdp& answer,V id,V responder){
 auto& root=x.nodes.front();auto from=token(attr(root,"from"),255);require(from.find('/')!=S::npos&&safe(responder,255)&&responder.find('/')!=V::npos);
 auto initiator=attr(j,"initiator");require(initiator.empty()||initiator==from);
 auto contents=children(x,pos(x,&j),jingle,"content");require(contents.size()==answer.media.size());
 std::vector<S> bundle;auto groups=children(x,pos(x,&j),grouping,"group");if(!groups.empty())for(auto* n:children(x,pos(x,groups.front()),grouping,"content"))bundle.emplace_back(attr(*n,"name"));
 require(bundle==answer.bundle); // Restricted initial answer: preserve complete offered BUNDLE group.
 S result="<iq xmlns='jabber:client' type='set'"+xa("id",token(id,255))+xa("to",from)+"><jingle xmlns='"+S(jingle)+"' action='session-accept'"+xa("sid",attr(j,"sid"))+xa("initiator",from)+xa("responder",token(responder,255))+">";
 if(!bundle.empty()){result+="<group xmlns='"+S(grouping)+"' semantics='BUNDLE'>";for(auto& mid:bundle)result+="<content"+xa("name",mid)+"/>";result+="</group>";}
 const SdpMedia* first=nullptr;
 for(size_t i=0;i<contents.size();++i){
  const auto& a=answer.media[i];if(a.dir=="recvonly"||a.dir=="inactive")require(a.sources.empty()&&a.groups.empty());auto& c=*contents[i];auto& d=one(x,pos(x,&c),rtp,"description");auto& t=one(x,pos(x,&c),ice,"transport");auto remote=transport(x,t);
  require(a.mid==attr(c,"name")&&a.kind==attr(d,"media")&&permits(dir(attr(c,"senders")),a.dir)&&((remote.setup=="actpass")||(remote.setup=="active"&&a.setup=="passive")||(remote.setup=="passive"&&a.setup=="active")));
  if(std::find(bundle.begin(),bundle.end(),a.mid)!=bundle.end()){if(first)require(a.ufrag==first->ufrag&&a.pwd==first->pwd&&a.fp==first->fp&&a.setup==first->setup);else first=&a;}
  result+="<content creator='initiator'"+xa("name",a.mid)+xa("senders",senders(a.dir))+"><description xmlns='"+S(rtp)+"'"+xa("media",a.kind)+">";
  auto offered=children(x,pos(x,&d),rtp,"payload-type");
  for(auto& pt:a.pts){auto& codec=a.codecs.at(pt);auto it=std::find_if(offered.begin(),offered.end(),[&](auto* n){return attr(*n,"id")==pt;});require(it!=offered.end()&&!codec.name.empty());auto* p=*it;auto chan=attr(*p,"channels");require(lower(codec.name)==lower(S(attr(*p,"name")))&&codec.clock==attr(*p,"clockrate")&&codec.channels==(chan.empty()?"1":S(chan)));
   result+="<payload-type"+xa("id",pt)+xa("name",codec.name)+xa("clockrate",codec.clock);if(codec.channels!="1")result+=xa("channels",codec.channels);result+=">";
   for(auto& kv:codec.fmtp)result+="<parameter"+xa("name",kv.first)+xa("value",kv.second)+"/>";
   for(auto& f:codec.feedback){require(offered_feedback(x,pos(x,p),f)||offered_feedback(x,pos(x,&d),f));result+=feedback_xml(f);}
   result+="</payload-type>";
  }
  result+="<rtcp-mux/>";for(auto& f:a.feedback){require(offered_feedback(x,pos(x,&d),f));result+=feedback_xml(f);}
  for(auto& e:a.exts){auto offered_ext=children(x,pos(x,&d),ext,"rtp-hdrext");require(std::any_of(offered_ext.begin(),offered_ext.end(),[&](const Node* n){return attr(*n,"id")==e.first&&attr(*n,"uri")==e.second.first&&permits(dir(attr(*n,"senders")),e.second.second=="both"?"sendrecv":e.second.second=="responder"?"sendonly":e.second.second=="initiator"?"recvonly":"inactive");}));result+="<rtp-hdrext xmlns='"+S(ext)+"'"+xa("id",e.first)+xa("uri",e.second.first)+xa("senders",e.second.second)+"/>";}
  for(auto& src:a.sources){result+="<source xmlns='"+S(ssma)+"'"+xa("ssrc",src.first)+">";for(auto& kv:src.second)result+="<parameter"+xa("name",kv.first)+xa("value",kv.second)+"/>";result+="</source>";}
  for(auto& g:a.groups){auto w=words(g);require(w.size()>=3&&(w[0]=="FID"||w[0]=="SIM"||w[0]=="FEC"||w[0]=="FEC-FR"));result+="<ssrc-group xmlns='"+S(ssma)+"'"+xa("semantics",w[0])+">";std::set<S> ids;for(size_t k=1;k<w.size();++k){S src=num(w[k],1,UINT32_MAX);require(a.sources.count(src)&&ids.insert(src).second);result+="<source"+xa("ssrc",src)+"/>";}result+="</ssrc-group>";}
  result+="</description><transport xmlns='"+S(ice)+"'"+xa("ufrag",a.ufrag)+xa("pwd",a.pwd)+"><fingerprint xmlns='"+S(dtls)+"' hash='sha-256'"+xa("setup",a.setup)+">"+a.fp+"</fingerprint>";
  for(size_t k=0;k<a.candidates.size();++k)result+=a.candidates[k]+xa("id","jbs-"+std::to_string(i)+"-"+std::to_string(k))+"/>";
  result+="</transport></content>";require(result.size()<JBS_JINGLE_MAX_XML-32);
 }
 return result+"</jingle></iq>";
}
}
jbs_result jbs_jingle_answer_xml(const char* offer,uint32_t offer_size,const char* sdp,uint32_t size,const char* id,const char* responder,char* xml,uint32_t cap,uint32_t* required){
 if(!required||!id||!responder||(!xml&&cap))return JBS_INVALID;
 *required=0;if(xml&&cap)xml[0]=0;
 try{uint32_t unused=0;require(jbs_jingle_offer_sdp(offer,offer_size,nullptr,0,&unused)==JBS_OK);Xml x;auto& j=parse_iq(x,offer,offer_size,"session-initiate");auto a=parse_sdp(sdp,size);auto output=make_answer(x,j,a,id,responder);require(output.size()<JBS_JINGLE_MAX_XML);*required=static_cast<uint32_t>(output.size()+1);if(!xml)return JBS_OK;if(cap<*required)return JBS_CAPACITY;std::memcpy(xml,output.c_str(),*required);return JBS_OK;}
 catch(const Invalid&){return JBS_INVALID;}catch(...){return JBS_ERROR;}
}
