#include <jbs/xmpp.h>
#include <cstdio>
#include <cstring>
#include <string>
#define CHECK(a) do { if(!(a)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#a);return 1;} } while(0)
int main(){
 jbs_xmpp_config cfg{"meet.test","show@conference.meet.test","studio","focus.meet.test","focus","focus@auth.meet.test"};
 jbs_xmpp* s=nullptr;jbs_xmpp_output out{};
 auto feed=[&](const char* v){return jbs_xmpp_receive(s,v,static_cast<uint32_t>(std::strlen(v)),&out);};
 auto has=[&](const char* v){return std::strstr(out.frame,v)!=nullptr;};
 const char* open="<open xmlns='urn:ietf:params:xml:ns:xmpp-framing' from='meet.test' version='1.0'/>";
 const char* features="<stream:features xmlns:stream='http://etherx.jabber.org/streams'><mechanisms xmlns='urn:ietf:params:xml:ns:xmpp-sasl'><mechanism>ANONYMOUS</mechanism></mechanisms></stream:features>";
 CHECK(jbs_xmpp_create(&cfg,&s)==JBS_OK);
 CHECK(jbs_xmpp_open(s,0,&out)==JBS_STATE);
 CHECK(jbs_xmpp_open(s,1,&out)==JBS_OK&&has("to='meet.test'"));
 CHECK(feed(open)==JBS_OK);
 CHECK(feed(features)==JBS_OK&&has("ANONYMOUS"));
 CHECK(feed("<success xmlns='urn:ietf:params:xml:ns:xmpp-sasl'/>")==JBS_OK&&has("<open"));
 CHECK(feed(open)==JBS_OK);
 CHECK(feed("<features xmlns='http://etherx.jabber.org/streams'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'/></features>")==JBS_OK&&has("jbs-bind"));
 CHECK(feed("<iq xmlns='jabber:client' id='jbs-bind' type='result'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'><jid>anon@meet.test/res</jid></bind></iq>")==JBS_OK&&has("jbs-focus-1"));
 CHECK(feed("<iq xmlns='jabber:client' type='result' id='jbs-focus-1' from='imposter.meet.test'><conference xmlns='http://jitsi.org/protocol/focus' ready='true'/></iq>")==JBS_OK&&out.size==0);
 CHECK(feed("<iq xmlns='jabber:client' type='result' id='jbs-focus-1' from='focus.meet.test'><conference xmlns='http://jitsi.org/protocol/focus' ready='false'/></iq>")==JBS_OK&&out.event==JBS_XMPP_FOCUS_RETRY);
 CHECK(jbs_xmpp_retry_focus(s,&out)==JBS_OK&&has("jbs-focus-2"));
 CHECK(feed("<iq xmlns='jabber:client' type='result' id='jbs-focus-2' from='focus.meet.test'><conference xmlns='http://jitsi.org/protocol/focus' ready='true'/></iq>")==JBS_OK&&has("show@conference.meet.test/studio"));
 CHECK(feed("<presence xmlns='jabber:client' from='show@conference.meet.test/studio'><x xmlns='http://jabber.org/protocol/muc#user'><status code='110'/></x></presence>")==JBS_OK&&out.event==JBS_XMPP_ROOM_JOINED);
 const char* offer="<iq xmlns='jabber:client' type='set' from='show@conference.meet.test/focus' id='iq1'><jingle xmlns='urn:xmpp:jingle:1' action='session-initiate' sid='sid1'><content name='audio'/></jingle></iq>";
 CHECK(feed(offer)==JBS_OK&&has("service-unavailable"));
 CHECK(feed("<presence xmlns='jabber:client' from='show@conference.meet.test/focus'><x xmlns='http://jabber.org/protocol/muc#user'><item jid='focus@auth.meet.test/res' role='moderator'/></x></presence>")==JBS_OK);
 CHECK(feed(offer)==JBS_OK&&out.event==JBS_XMPP_OFFER&&out.size==0);
 CHECK(feed(offer)==JBS_STATE);
 CHECK(jbs_xmpp_reply(s,0,&out)==JBS_OK&&has("service-unavailable"));
 CHECK(feed(offer)==JBS_OK&&out.event==JBS_XMPP_OFFER);
 CHECK(jbs_xmpp_reply(s,1,&out)==JBS_OK&&has("type='result'"));
 CHECK(feed("<iq xmlns='jabber:client' type='set' from='show@conference.meet.test/focus' id='iq2'><jingle xmlns='urn:xmpp:jingle:1' action='transport-info' sid='wrong'/></iq>")==JBS_OK&&has("service-unavailable"));
 CHECK(feed("<iq xmlns='jabber:client' type='set' from='show@conference.meet.test/focus' id='iq3'><jingle xmlns='urn:xmpp:jingle:1' action='transport-info' sid='sid1'/></iq>")==JBS_OK&&out.event==JBS_XMPP_ICE);
 CHECK(jbs_xmpp_reply(s,1,&out)==JBS_OK);
 CHECK(feed("<iq xmlns='jabber:client' type='set' from='show@conference.meet.test/focus' id='iq4'><jingle xmlns='urn:xmpp:jingle:1' action='source-add' sid='sid1'/></iq>")==JBS_OK&&out.event==JBS_XMPP_SOURCE_ADD);
 CHECK(jbs_xmpp_reply(s,1,&out)==JBS_OK);
 CHECK(feed("<iq xmlns='jabber:client' type='set' from='show@conference.meet.test/focus' id='iq5'><jingle xmlns='urn:xmpp:jingle:1' action='session-terminate' sid='sid1'/></iq>")==JBS_OK&&out.event==JBS_XMPP_TERMINATE);
 CHECK(jbs_xmpp_reply(s,1,&out)==JBS_OK);
 CHECK(feed("<close xmlns='urn:ietf:params:xml:ns:xmpp-framing'/>")==JBS_OK&&out.event==JBS_XMPP_ROOM_LEFT);
 CHECK(jbs_xmpp_get_state(s)==JBS_XMPP_CLOSED);jbs_xmpp_destroy(s);
 CHECK(jbs_xmpp_create(&cfg,&s)==JBS_OK&&jbs_xmpp_open(s,1,&out)==JBS_OK);
 CHECK(feed("<!DOCTYPE x [<!ENTITY x 'expansion'>]><x>&x;</x>")==JBS_STATE&&jbs_xmpp_get_state(s)==JBS_XMPP_FAILED);jbs_xmpp_destroy(s);
 CHECK(jbs_xmpp_create(&cfg,&s)==JBS_OK&&jbs_xmpp_open(s,1,&out)==JBS_OK);
 CHECK(feed("<open xmlns='wrong' from='meet.test' version='1.0'/>")==JBS_STATE);jbs_xmpp_destroy(s);
}
