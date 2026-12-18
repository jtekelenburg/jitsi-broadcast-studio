#include <jbs/xmpp.h>
#include <jbs/jingle.h>
#include "xml.hpp"
#include <algorithm>
#include <cstring>
#include <new>
#include <string>
#include <string_view>
#include <vector>
#include <utility>

namespace {
using namespace jbs_xml;
constexpr V framing="urn:ietf:params:xml:ns:xmpp-framing", stream="http://etherx.jabber.org/streams", sasl="urn:ietf:params:xml:ns:xmpp-sasl", bindns="urn:ietf:params:xml:ns:xmpp-bind", client="jabber:client", muc="http://jabber.org/protocol/muc#user", focusns="http://jitsi.org/protocol/focus", jingle="urn:xmpp:jingle:1";
bool ident(V s) { return !s.empty() && s.size()<JBS_XMPP_ID_MAX && std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=33 && c<=126 && c!='<' && c!='>' && c!='&' && c!='\'' && c!='"';}); }
bool bare(V s) { auto a=s.find('@'); return ident(s) && a!=V::npos && a>0 && a+1<s.size() && s.find('@',a+1)==V::npos && s.find('/')==V::npos; }
bool part(V s) { return ident(s) && s.find_first_of("@/")==V::npos; }
V bare_of(V s) { return s.substr(0,s.find('/')); }
S esc(V s) { S out; for(char c:s) { switch(c) { case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;case '\'':out+="&apos;";break;case '"':out+="&quot;";break;default:out+=c; } } return out; }
void reset(jbs_xmpp_output* o) { o->event=JBS_XMPP_NONE; o->size=0; o->frame[0]=0; }
void emit(jbs_xmpp_output* o,const S& s) { std::memcpy(o->frame,s.data(),s.size()); o->size=static_cast<uint32_t>(s.size()); o->frame[o->size]=0; }
}
struct jbs_xmpp {
 S domain,room,nick,focus_component,focus_nick,focus_jid,occupant,focus_occupant,bound;
 S pending_id,pending_from,sid,pending_sid,focus_id,offer,accept_id; jbs_xmpp_event pending=JBS_XMPP_NONE;
 jbs_xmpp_state state=JBS_XMPP_NEW; bool focus_verified=false; unsigned attempts=0; uint64_t accept_sequence=0; bool accept_ack=false;
};
namespace {
jbs_result fail(jbs_xmpp* s) { s->state=JBS_XMPP_FAILED; s->sid.clear(); s->offer.clear(); s->accept_id.clear(); s->accept_ack=false; s->pending=JBS_XMPP_NONE; return JBS_STATE; }
void opening(jbs_xmpp* s,jbs_xmpp_output* o) { emit(o,"<open xmlns='urn:ietf:params:xml:ns:xmpp-framing' to='"+esc(s->domain)+"' version='1.0'/>"); }
void focus_request(jbs_xmpp* s,jbs_xmpp_output* o) { s->focus_id="jbs-focus-"+std::to_string(++s->attempts); s->state=JBS_XMPP_FOCUS; emit(o,"<iq xmlns='jabber:client' type='set' id='"+s->focus_id+"' to='"+esc(s->focus_component)+"'><conference xmlns='http://jitsi.org/protocol/focus' room='"+esc(s->room)+"'/></iq>"); }
void iq_reply(jbs_xmpp_output* o,V id,V from,bool accepted) { emit(o,"<iq xmlns='jabber:client' type='"+S(accepted?"result":"error")+"' id='"+esc(id)+"' to='"+esc(from)+"'>"+(accepted?"":"<error type='cancel'><service-unavailable xmlns='urn:ietf:params:xml:ns:xmpp-stanzas'/></error>")+"</iq>"); }
}
jbs_result jbs_xmpp_create(const jbs_xmpp_config* c,jbs_xmpp** out) {
 if(!out) return JBS_INVALID;
 *out=nullptr;
 if(!c || !c->domain || !c->room || !c->nick || !c->focus_component || !c->focus_nick || !c->focus_jid || !part(c->domain) || !bare(c->room) || !part(c->nick) || !part(c->focus_component) || !part(c->focus_nick) || !bare(c->focus_jid) || V(c->nick)==c->focus_nick || V(c->room).size()+V(c->nick).size()+1>=JBS_XMPP_ID_MAX || V(c->room).size()+V(c->focus_nick).size()+1>=JBS_XMPP_ID_MAX) return JBS_INVALID;
 try { auto s= new jbs_xmpp{}; try { s->domain=c->domain;s->room=c->room;s->nick=c->nick;s->focus_component=c->focus_component;s->focus_nick=c->focus_nick;s->focus_jid=c->focus_jid;s->occupant=s->room+"/"+s->nick;s->focus_occupant=s->room+"/"+s->focus_nick; } catch(...) { delete s; throw; } *out=s;return JBS_OK; } catch(...) {return JBS_ERROR;}
}
void jbs_xmpp_destroy(jbs_xmpp* s) { delete s; }
jbs_xmpp_state jbs_xmpp_get_state(const jbs_xmpp* s) {return s?s->state:JBS_XMPP_FAILED;}
jbs_result jbs_xmpp_open(jbs_xmpp* s,uint32_t tls,jbs_xmpp_output* o) { if(!s||!o||tls>1) return JBS_INVALID;reset(o);if(s->state!=JBS_XMPP_NEW||!tls) return JBS_STATE;try {opening(s,o);s->state=JBS_XMPP_OPENING;return JBS_OK;}catch(...){return fail(s);} }
jbs_result jbs_xmpp_retry_focus(jbs_xmpp* s,jbs_xmpp_output* o) {if(!s||!o)return JBS_INVALID;reset(o);if(s->state!=JBS_XMPP_FOCUS_WAIT)return JBS_STATE;if(s->attempts>=5)return fail(s);try{focus_request(s,o);return JBS_OK;}catch(...){return fail(s);} }
jbs_result jbs_xmpp_receive(jbs_xmpp* s,const char* data,uint32_t size,jbs_xmpp_output* o) {
 if(!s||!data||!size||size>=JBS_XMPP_MAX_FRAME||!o)return JBS_INVALID;
 reset(o); if(s->pending!=JBS_XMPP_NONE || s->state==JBS_XMPP_NEW || s->state==JBS_XMPP_CLOSED || s->state==JBS_XMPP_FAILED)return JBS_STATE;
 try {
 Xml x; if(!parse(x,data,size))return fail(s); const auto& root=x.nodes.front();
 if(is(root,framing,"close")){s->state=JBS_XMPP_CLOSED;s->sid.clear();o->event=JBS_XMPP_ROOM_LEFT;emit(o,"<close xmlns='urn:ietf:params:xml:ns:xmpp-framing'/>");return JBS_OK;}
 if(is(root,stream,"error"))return fail(s);
 switch(s->state) {
 case JBS_XMPP_OPENING: case JBS_XMPP_REOPENING:
  if(!is(root,framing,"open")||attr(root,"from")!=s->domain||attr(root,"version")!="1.0")return fail(s);
  s->state=s->state==JBS_XMPP_OPENING?JBS_XMPP_FEATURES:JBS_XMPP_BIND_FEATURES;return JBS_OK;
 case JBS_XMPP_FEATURES: {
  if(!is(root,stream,"features"))return fail(s);
  auto* m=child(x,0,sasl,"mechanisms"); if(!m)return fail(s);
  bool anonymous=false;for(auto& n:x.nodes)if(n.parent==pos(x,m)&&is(n,sasl,"mechanism")&&n.text=="ANONYMOUS")anonymous=true;
  if(!anonymous)return fail(s);
  emit(o,"<auth xmlns='urn:ietf:params:xml:ns:xmpp-sasl' mechanism='ANONYMOUS'/>");s->state=JBS_XMPP_AUTH;return JBS_OK; }
 case JBS_XMPP_AUTH:
  if(!is(root,sasl,"success"))return fail(s);
  opening(s,o);s->state=JBS_XMPP_REOPENING;return JBS_OK;
 case JBS_XMPP_BIND_FEATURES:
  if(!is(root,stream,"features")||!child(x,0,bindns,"bind"))return fail(s);
  emit(o,"<iq xmlns='jabber:client' type='set' id='jbs-bind'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'/></iq>");s->state=JBS_XMPP_BINDING;return JBS_OK;
 case JBS_XMPP_BINDING: {
  if(!is(root,client,"iq")||attr(root,"id")!="jbs-bind")return JBS_OK;
  if(attr(root,"type")!="result"||(!attr(root,"from").empty()&&attr(root,"from")!=s->domain))return fail(s);
  auto* b=child(x,0,bindns,"bind");auto* j=b?child(x,pos(x,b),bindns,"jid"):nullptr;
  if(!j||!ident(j->text)||!bare(bare_of(j->text))||j->text.find('/')==S::npos||bare_of(j->text).substr(bare_of(j->text).find('@')+1)!=s->domain)return fail(s);
  s->bound=j->text;focus_request(s,o);return JBS_OK; }
 case JBS_XMPP_FOCUS: {
  if(!is(root,client,"iq")||attr(root,"id")!=s->focus_id||attr(root,"from")!=s->focus_component)return JBS_OK;
  if(attr(root,"type")!="result")return fail(s);
  auto* c=child(x,0,focusns,"conference");if(!c)return fail(s);
  if(attr(*c,"ready")=="false"){s->state=JBS_XMPP_FOCUS_WAIT;o->event=JBS_XMPP_FOCUS_RETRY;return JBS_OK;}
  if(attr(*c,"ready")!="true")return fail(s);
  emit(o,"<presence xmlns='jabber:client' to='"+esc(s->occupant)+"'><x xmlns='http://jabber.org/protocol/muc'/></presence>");s->state=JBS_XMPP_JOINING;return JBS_OK; }
 default: break;
 }
 if(s->state!=JBS_XMPP_JOINING&&s->state!=JBS_XMPP_JOINED)return JBS_OK;
 if(is(root,client,"presence")) {
  auto from=attr(root,"from"),type=attr(root,"type");
  if(from==s->focus_occupant){auto* m=child(x,0,muc,"x");auto* i=m?child(x,pos(x,m),muc,"item"):nullptr;s->focus_verified=type.empty()&&i&&bare_of(attr(*i,"jid"))==s->focus_jid&&attr(*i,"role")=="moderator";if(!s->focus_verified&& !s->sid.empty())return fail(s);}
  if(from==s->occupant){if(type=="error")return fail(s);if(type=="unavailable"){s->state=JBS_XMPP_CLOSED;s->sid.clear();o->event=JBS_XMPP_ROOM_LEFT;return JBS_OK;}
   auto* m=child(x,0,muc,"x");if(m&&s->state==JBS_XMPP_JOINING)for(auto& n:x.nodes)if(n.parent==pos(x,m)&&is(n,muc,"status")&&attr(n,"code")=="110"){s->state=JBS_XMPP_JOINED;o->event=JBS_XMPP_ROOM_JOINED;break;}}
  return JBS_OK;
 }
 if(is(root,client,"iq")&&!s->accept_id.empty()&&attr(root,"id")==s->accept_id&&attr(root,"from")==s->focus_occupant&&s->focus_verified) {
  auto to=attr(root,"to"); if(!to.empty()&&to!=s->bound&&to!=s->occupant)return JBS_OK;
  auto type=attr(root,"type");if(type=="result"||type=="error"){
   s->accept_id.clear();s->accept_ack=type=="result";o->event=s->accept_ack?JBS_XMPP_ACCEPT_ACK:JBS_XMPP_ACCEPT_ERROR;
   if(!s->accept_ack){s->sid.clear();s->offer.clear();}return JBS_OK;
  }
 }
 if(!is(root,client,"iq")||attr(root,"type")!="set")return JBS_OK;
 auto* j=child(x,0,jingle,"jingle");if(!j)return JBS_OK;
 auto from=attr(root,"from"),id=attr(root,"id"),sid=attr(*j,"sid"),action=attr(*j,"action"),to=attr(root,"to");
 if(!ident(id)||!ident(from)||!ident(sid))return fail(s);
 if(s->state!=JBS_XMPP_JOINED||!s->focus_verified||from!=s->focus_occupant||(!to.empty()&&to!=s->bound&&to!=s->occupant)){iq_reply(o,id,from,false);return JBS_OK;}
 jbs_xmpp_event event=JBS_XMPP_NONE;
 if(action=="session-initiate"&&s->sid.empty()&&child(x,pos(x,j),jingle,"content"))event=JBS_XMPP_OFFER;
 else if(sid==s->sid&&!s->sid.empty()) {if(action=="transport-info")event=JBS_XMPP_ICE;else if(action=="source-add")event=JBS_XMPP_SOURCE_ADD;else if(action=="source-remove")event=JBS_XMPP_SOURCE_REMOVE;else if(action=="session-terminate")event=JBS_XMPP_TERMINATE;}
 if(event==JBS_XMPP_NONE){iq_reply(o,id,from,false);return JBS_OK;}
 if(event==JBS_XMPP_OFFER)s->offer.assign(data,size);
 s->pending=event;s->pending_id=id;s->pending_from=from;s->pending_sid=sid;o->event=event;return JBS_OK;
 } catch(...) {return fail(s);}
}
jbs_result jbs_xmpp_reply(jbs_xmpp* s,uint32_t accepted,jbs_xmpp_output* o) {
 if(!s||!o||accepted>1)return JBS_INVALID;
 reset(o);if(s->pending==JBS_XMPP_NONE||s->state!=JBS_XMPP_JOINED)return JBS_STATE;
 try{iq_reply(o,s->pending_id,s->pending_from,accepted!=0);if(s->pending==JBS_XMPP_OFFER){if(accepted)s->sid=s->pending_sid;else s->offer.clear();}if(s->pending==JBS_XMPP_TERMINATE){s->sid.clear();s->offer.clear();s->accept_id.clear();s->accept_ack=false;}s->pending=JBS_XMPP_NONE;return JBS_OK;}catch(...){return fail(s);}
}
jbs_result jbs_xmpp_session_accept(jbs_xmpp* s,const char* sdp,uint32_t size,jbs_xmpp_output* o){
 if(!s||!sdp||!size||!o)return JBS_INVALID;
 reset(o);
 if(s->state!=JBS_XMPP_JOINED||!s->focus_verified||s->pending!=JBS_XMPP_NONE||s->sid.empty()||s->offer.empty()||!s->accept_id.empty()||s->accept_ack)return JBS_STATE;
 try{
  if(s->accept_sequence==UINT64_MAX)return fail(s);
  S id="jbs-accept-"+std::to_string(++s->accept_sequence);uint32_t required=0;
  auto r=jbs_jingle_answer_xml(s->offer.data(),static_cast<uint32_t>(s->offer.size()),sdp,size,id.c_str(),s->bound.c_str(),o->frame,JBS_XMPP_MAX_FRAME,&required);
  if(r!=JBS_OK){reset(o);return r;}
  s->accept_id=std::move(id);o->size=required-1;return JBS_OK;
 }catch(...){reset(o);return fail(s);}
}
jbs_result jbs_xmpp_close(jbs_xmpp* s,jbs_xmpp_output* o) {if(!s||!o)return JBS_INVALID;reset(o);if(s->state==JBS_XMPP_NEW||s->state==JBS_XMPP_CLOSED)return JBS_STATE;try{emit(o,"<close xmlns='urn:ietf:params:xml:ns:xmpp-framing'/>");s->state=JBS_XMPP_CLOSED;s->pending=JBS_XMPP_NONE;s->sid.clear();s->offer.clear();s->accept_id.clear();s->accept_ack=false;return JBS_OK;}catch(...){return fail(s);} }
