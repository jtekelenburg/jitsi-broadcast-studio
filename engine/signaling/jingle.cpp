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
