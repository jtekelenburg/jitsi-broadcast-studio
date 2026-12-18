#pragma once
#include <expat.h>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
#include <cstddef>
namespace jbs_xml {
using S=std::string; using V=std::string_view;
struct Node { S name,text; std::vector<std::pair<S,S>> attrs; size_t parent; };
struct Xml { XML_Parser parser{}; std::vector<Node> nodes; std::vector<size_t> stack; bool bad{}; };
inline void stop(Xml& x) { x.bad=true; XML_StopParser(x.parser,XML_FALSE); }
inline void XMLCALL begin(void* u,const char* name,const char** attrs) {
 auto& x=*static_cast<Xml*>(u); try {
  if(x.stack.size()>=32 || x.nodes.size()>=4096) { stop(x); return; }
  Node n{name,{}, {}, x.stack.empty()?size_t(-1):x.stack.back()};
  for(size_t i=0;attrs[i];i+=2) { if(i>=128) { stop(x); return; } n.attrs.emplace_back(attrs[i],attrs[i+1]); }
  x.stack.push_back(x.nodes.size()); x.nodes.push_back(std::move(n));
 } catch(...) { stop(x); }
}
inline void XMLCALL end(void* u,const char*) { static_cast<Xml*>(u)->stack.pop_back(); }
inline void XMLCALL chars(void* u,const char* s,int n) { auto& x=*static_cast<Xml*>(u); try { if(!x.stack.empty()) x.nodes[x.stack.back()].text.append(s,n); } catch(...) { stop(x); } }
inline void XMLCALL doctype(void* u,const char*,const char*,const char*,int) { stop(*static_cast<Xml*>(u)); }
inline bool parse(Xml& x,const char* p,uint32_t size) {
 x.parser=XML_ParserCreateNS("UTF-8",'|'); if(!x.parser) return false;
 XML_SetUserData(x.parser,&x); XML_SetElementHandler(x.parser,begin,end); XML_SetCharacterDataHandler(x.parser,chars); XML_SetStartDoctypeDeclHandler(x.parser,doctype);
 bool ok=XML_Parse(x.parser,p,static_cast<int>(size),XML_TRUE)==XML_STATUS_OK && !x.bad && !x.nodes.empty(); XML_ParserFree(x.parser); return ok;
}
inline bool is(const Node& n,V ns,V local) { return n.name.size()==ns.size()+local.size()+1 && n.name.compare(0,ns.size(),ns)==0 && n.name[ns.size()]=='|' && n.name.compare(ns.size()+1,local.size(),local)==0; }
inline V attr(const Node& n,V key) { for(auto& a:n.attrs) if(a.first==key) return a.second; return {}; }
inline const Node* child(const Xml& x,size_t parent,V ns,V local) { for(auto& n:x.nodes) if(n.parent==parent && is(n,ns,local)) return &n; return nullptr; }
inline size_t pos(const Xml& x,const Node* n) { return static_cast<size_t>(n-x.nodes.data()); }
}
