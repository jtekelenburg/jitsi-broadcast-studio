"use strict";
const $ = id => document.getElementById(id);
let token = "";
let epoch=0;
function status(s) { $("status").textContent=s; }
async function api(path,body) {
  if(!token) throw Error("Connect with your operator token first.");
  const opts={headers:{Authorization:"Bearer "+token},cache:"no-store"};
  if(body!==undefined){opts.method="POST";opts.headers["Content-Type"]="application/json";opts.body=JSON.stringify(body);}
  const response=await fetch(path,opts);
  const data=await response.json();
  if(!response.ok) throw Error(data.error || "Request failed");
  return data;
}
function el(tag,text){const v=document.createElement(tag);if(text!==undefined)v.textContent=text;return v;}
function action(container,label,fn,disabled=false){const b=el("button",label);b.type="button";b.disabled=disabled;b.addEventListener("click",async()=>{b.disabled=true;try{await fn();}catch(e){status(e.message);}finally{b.disabled=disabled;}});container.append(b);return b;}
async function refresh(){
  const current=epoch;
  const data=await api("/api/guests");
  if(current!==epoch)return;
  const root=$("roster");root.replaceChildren();
  for(const g of data.guests){
    const card=el("article");card.append(el("h3",g.name),el("p",g.state+" · "+(g.channel?"TX "+g.channel:"Unassigned")));
    const bar=el("div");bar.className="actions";
    const change=async(a,body={})=>{await api("/api/guests/"+g.id+"/"+a,body);await refresh();};
    if(g.state==="invited"||g.state==="disconnected"){
      action(bar,"Create invitation",async()=>{const current=epoch;const res=await api("/api/guests/"+g.id+"/invite",{ttl:3600});if(current!==epoch)return;$("link").value=location.origin+"/guest#"+res.token;status("Invitation created for "+g.name);});
      action(bar,"Revoke invitation",async()=>{$("link").value="";await change("revoke");});
    }
    if(g.state==="green-room")action(bar,"Admit",()=>change("admit"));
    if(g.state==="admitted"){
      action(bar,"Return to green room",()=>change("green-room"));
      const channel=el("input");channel.type="number";channel.min="0";channel.max="512";channel.value=g.channel;channel.setAttribute("aria-label","TX channel");bar.append(channel);
      action(bar,"Assign TX",()=>change("channel",{channel:Number(channel.value)}));
    }
    if(g.state==="green-room"||g.state==="admitted")action(bar,"Disconnect guest",()=>change("disconnect"));
    if(g.state!=="rejected"){
      action(bar,"Reject",()=>change("reject"));
      const permissions=el("fieldset");permissions.append(el("legend","Guest permissions (policy only)"));
      const controls=[["Mic",1],["Camera",2],["Screen",4],["IFB",8],["Talkback",16],["Return video",32]].map(([label,bit])=>{const input=el("input");input.type="checkbox";input.checked=Boolean(g.permissions&bit);const l=el("label");l.append(input,document.createTextNode(label));permissions.append(l);return {input,bit};});
      action(permissions,"Save permissions",()=>change("permissions",{permissions:controls.reduce((n,c)=>n|(c.input.checked?c.bit:0),0)}));
      card.append(permissions);
    }
    action(bar,"Remove",()=>change("remove"));card.append(bar);root.append(card);
  }
  if(data.guests.length===0)root.append(el("p","No guests yet."));
  status("Connected · "+data.guests.length+" guest(s)");
}
$("connect").addEventListener("submit",async e=>{e.preventDefault();epoch++;token=$("token").value;$("token").value="";$("link").value="";$("roster").replaceChildren();try{await refresh();}catch(e){status(e.message);}});
$("logout").onclick=()=>{epoch++;token="";$("link").value="";$("token").value="";$("roster").replaceChildren();status("Disconnected");};
$("create").addEventListener("submit",async e=>{e.preventDefault();try{await api("/api/guests",{name:$("name").value});$("name").value="";await refresh();}catch(e){status(e.message);}});
$("refresh").onclick=()=>refresh().catch(e=>status(e.message));
$("copy").onclick=async()=>{if(!$("link").value)return;try{await navigator.clipboard.writeText($("link").value);status("Invitation copied");}catch(e){$("link").select();status("Select and copy the link manually.");}};
