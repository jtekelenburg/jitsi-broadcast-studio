#include <jbs/jingle.h>
#include <cstdio>
#include <string>
#include <vector>
#include <cstring>
#define CHECK(a) do{if(!(a)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#a);return 1;}}while(0)
using S=std::string;
int main(){
 const S fp="01:23:45:67:89:AB:CD:EF:01:23:45:67:89:AB:CD:EF:01:23:45:67:89:AB:CD:EF:01:23:45:67:89:AB:CD:EF";
 const S tr="<transport xmlns='urn:xmpp:jingle:transports:ice-udp:1' ufrag='abcd' pwd='abcdefghijklmnopqrstuv'><fingerprint xmlns='urn:xmpp:jingle:apps:dtls:0' hash='sha-256' setup='actpass'>"+fp+"</fingerprint><candidate foundation='1' component='1' priority='2122260223' protocol='udp' ip='192.0.2.4' port='5000' type='host' generation='0'/></transport>";
 const S audio="<content creator='initiator' name='audio' senders='both'><description xmlns='urn:xmpp:jingle:apps:rtp:1' media='audio'><payload-type id='111' name='opus' clockrate='48000' channels='2'><parameter name='minptime' value='10'/><parameter name='useinbandfec' value='1'/><rtcp-fb xmlns='urn:xmpp:jingle:apps:rtp:rtcp-fb:0' type='transport-cc'/></payload-type><rtcp-mux/><rtp-hdrext xmlns='urn:xmpp:jingle:apps:rtp:rtp-hdrext:0' id='1' uri='urn:ietf:params:rtp-hdrext:ssrc-audio-level'/></description>"+tr+"</content>";
 const S video="<content creator='initiator' name='video' senders='initiator'><description xmlns='urn:xmpp:jingle:apps:rtp:1' media='video'><payload-type id='96' name='VP8' clockrate='90000'><rtcp-fb xmlns='urn:xmpp:jingle:apps:rtp:rtcp-fb:0' type='nack' subtype='pli'/></payload-type><payload-type id='97' name='rtx' clockrate='90000'><parameter name='apt' value='96'/></payload-type><payload-type id='98' name='H264' clockrate='90000'><parameter name='profile-level-id' value='42e01f'/><parameter name='packetization-mode' value='1'/></payload-type><payload-type id='99' name='VP9' clockrate='90000'/><rtcp-mux/><source xmlns='urn:xmpp:jingle:apps:rtp:ssma:0' ssrc='123'><parameter name='cname' value='video-source'/><parameter name='msid' value='stream track'/></source><source xmlns='urn:xmpp:jingle:apps:rtp:ssma:0' ssrc='456'><parameter name='cname' value='video-source'/></source><ssrc-group xmlns='urn:xmpp:jingle:apps:rtp:ssma:0' semantics='FID'><source ssrc='123'/><source ssrc='456'/></ssrc-group></description>"+tr+"</content>";
 const S prefix="<iq xmlns='jabber:client' type='set' id='offer'><jingle xmlns='urn:xmpp:jingle:1' action='session-initiate' sid='abc'>";
 const S bundle="<group xmlns='urn:xmpp:jingle:apps:grouping:0' semantics='BUNDLE'><content name='audio'/><content name='video'/></group>";
 const S end="</jingle></iq>";S offer=prefix+bundle+audio+video+end;
 uint32_t need=0;
 auto convert=[&](const S& in){return jbs_jingle_offer_sdp(in.data(),static_cast<uint32_t>(in.size()),nullptr,0,&need);};
 CHECK(convert(offer)==JBS_OK&&need>0);std::vector<char> sdp(need);
 char small[10]; CHECK(jbs_jingle_offer_sdp(offer.data(),offer.size(),small,sizeof(small),&need)==JBS_CAPACITY&&small[0]==0);
 CHECK(jbs_jingle_offer_sdp(offer.data(),offer.size(),sdp.data(),sdp.size(),&need)==JBS_OK);
 S s(sdp.data());CHECK(s.size()+1==need);
 for(auto needle:{"a=group:BUNDLE audio video\r\n","m=audio 9 UDP/TLS/RTP/SAVPF 111\r\n","a=rtpmap:111 opus/48000/2\r\n","a=fmtp:111 minptime=10;useinbandfec=1\r\n","a=rtcp-fb:111 transport-cc\r\n","a=extmap:1 urn:ietf:params:rtp-hdrext:ssrc-audio-level\r\n","m=video 9 UDP/TLS/RTP/SAVPF 96 97 98 99\r\n","a=sendonly\r\n","a=rtcp-fb:96 nack pli\r\n","a=ssrc:123 msid:stream track\r\n","a=ssrc-group:FID 123 456\r\n","a=candidate:1 1 UDP 2122260223 192.0.2.4 5000 typ host generation 0\r\n","a=setup:actpass\r\n","a=fmtp:98 profile-level-id=42e01f;packetization-mode=1\r\n"})CHECK(s.find(needle)!=S::npos);
 auto replace=[](S in,const S& from,const S& to){auto i=in.find(from);if(i!=S::npos)in.replace(i,from.size(),to);return in;};
 CHECK(convert(replace(offer,"name='opus'","name='opus&#13;&#10;a=sendrecv'"))==JBS_INVALID&&need==0);
 CHECK(convert(replace(offer,"name='video' senders","name='audio' senders"))==JBS_INVALID);
 CHECK(convert(replace(offer,"hash='sha-256'","hash='sha-1'"))==JBS_INVALID);
 CHECK(convert(replace(offer,"ufrag='abcd'","ufrag='efgh'"))==JBS_INVALID);
 CHECK(convert(replace(offer,"<rtcp-mux/>",""))==JBS_INVALID);
 CHECK(convert(replace(offer,"id='99'","id='98'"))==JBS_INVALID);
 CHECK(convert(prefix+"<content creator='initiator' name='data'><description xmlns='urn:xmpp:jingle:apps:dtls:0'/></content>"+end)==JBS_INVALID);
 CHECK(convert("<!DOCTYPE iq [<!ENTITY a 'oops'>]>"+offer)==JBS_INVALID);
 S verified=replace(offer,"id='offer'","id='offer' from='show@conference.test/focus'");
 auto replace_all=[](S in,const S& from,const S& to){size_t pos=0;while((pos=in.find(from,pos))!=S::npos){in.replace(pos,from.size(),to);pos+=to.size();}return in;};
 S answer=replace_all(s,"a=setup:actpass","a=setup:active");
 answer=replace_all(answer,"a=ice-ufrag:abcd","a=ice-ufrag:wxyz");
 answer=replace_all(answer,"a=ice-pwd:abcdefghijklmnopqrstuv","a=ice-pwd:zyxwvutsrqponmlkjihgfe");
 answer=replace_all(answer,"a=sendonly","a=recvonly");
 for(size_t i=0;(i=answer.find("a=ssrc",i))!=S::npos;){auto endline=answer.find("\r\n",i);answer.erase(i,endline-i+2);}
 auto answer_xml=[&](const S& a,char* out,uint32_t cap){return jbs_jingle_answer_xml(verified.data(),verified.size(),a.data(),a.size(),"answer-1","local@test/res",out,cap,&need);};
 CHECK(answer_xml(answer,nullptr,0)==JBS_OK&&need>0);
 std::vector<char> xml(need);CHECK(answer_xml(answer,xml.data(),xml.size())==JBS_OK);
 S ax(xml.data());for(auto v:{"action='session-accept'","sid='abc'","to='show@conference.test/focus'","responder='local@test/res'","name='video' senders='initiator'","setup='active'","ufrag='wxyz'","name='opus'","name='H264'","protocol='udp'","id='jbs-0-0'"})CHECK(ax.find(v)!=S::npos);
 CHECK(answer_xml(answer,small,sizeof(small))==JBS_CAPACITY&&small[0]==0);
 CHECK(answer_xml(replace(answer,"a=recvonly","a=sendonly"),nullptr,0)==JBS_INVALID);
 CHECK(answer_xml(replace(answer,"a=mid:video","a=mid:other"),nullptr,0)==JBS_INVALID);
 CHECK(answer_xml(replace(answer,"a=rtpmap:111 opus","a=rtpmap:111 PCMU"),nullptr,0)==JBS_INVALID);
 CHECK(answer_xml(replace(answer,"a=setup:active","a=setup:actpass"),nullptr,0)==JBS_INVALID);
 CHECK(answer_xml(replace(answer,"m=video 9","m=video 0"),nullptr,0)==JBS_INVALID);
 CHECK(answer_xml(replace(answer,"a=mid:audio","a=mid:audio\r\na=rid:bad"),nullptr,0)==JBS_INVALID);
 S trickle="<iq xmlns='jabber:client' type='set' id='ice'><jingle xmlns='urn:xmpp:jingle:1' action='transport-info' sid='abc'><content creator='initiator' name='video'><transport xmlns='urn:xmpp:jingle:transports:ice-udp:1' ufrag='abcd' pwd='abcdefghijklmnopqrstuv'><candidate foundation='2' component='1' priority='1234' protocol='tcp' ip='2001:db8::1' port='9' type='host' tcptype='active'/><candidate foundation='3' component='1' priority='123' protocol='udp' ip='198.51.100.2' port='6000' type='srflx' rel-addr='192.0.2.4' rel-port='5000'/></transport></content></jingle></iq>";
 uint32_t count=0;
 auto candidates=[&](const S& in,const char* sid,jbs_jingle_candidate* out,uint32_t cap){return jbs_jingle_transport_info(in.data(),in.size(),sid,out,cap,&count);};
 CHECK(candidates(trickle,"abc",nullptr,0)==JBS_OK&&count==2);
 jbs_jingle_candidate list[2]{};
 CHECK(candidates(trickle,"abc",list,1)==JBS_CAPACITY&&count==2&&list[0].mid[0]==0);
 CHECK(candidates(trickle,"abc",list,2)==JBS_OK&&count==2);
 CHECK(!std::strcmp(list[0].mid,"video")&&!std::strcmp(list[0].ufrag,"abcd")&&!std::strcmp(list[0].candidate,"candidate:2 1 TCP 1234 2001:db8::1 9 typ host tcptype active"));
 CHECK(!std::strcmp(list[1].candidate,"candidate:3 1 UDP 123 198.51.100.2 6000 typ srflx raddr 192.0.2.4 rport 5000"));
 CHECK(candidates(trickle,"wrong",nullptr,0)==JBS_INVALID&&count==0);
 CHECK(candidates(replace(trickle,"port='9'","port='65536'"),"abc",nullptr,0)==JBS_INVALID);
 CHECK(candidates(replace(trickle,"tcptype='active'","tcptype='evil'"),"abc",nullptr,0)==JBS_INVALID);
 CHECK(candidates(replace(trickle,"ip='2001:db8::1'","ip='2001:db8::1&#10;bad'"),"abc",nullptr,0)==JBS_INVALID);
}
