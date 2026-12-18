"use strict";
const $=id=>document.getElementById(id);
let token=location.hash.slice(1),stream=null,ctx=null,raf=0,generation=0;
history.replaceState(null,"",location.pathname);
$("join").disabled=!/^[a-f0-9]{64}$/.test(token);
$("result").textContent=$("join").disabled?"A valid invitation link is required.":"Ready to check in.";
function network(){ $("network").textContent=navigator.onLine?"Browser reports online (not a bandwidth test).":"Browser reports offline."; }
addEventListener("online",network);addEventListener("offline",network);network();
function stop(){generation++;cancelAnimationFrame(raf);if(stream)stream.getTracks().forEach(t=>t.stop());stream=null;$("preview").srcObject=null;if(ctx)ctx.close().catch(()=>{});ctx=null;$("level").value=0;}
$("stop").onclick=()=>{stop();$("device").textContent="Test stopped.";};
$("start").onclick=async()=>{
 stop();const current=generation;
 if(!$("camera").checked&&!$("mic").checked){$("device").textContent="Select a device first.";return;}
 try{
  const selected=await navigator.mediaDevices.getUserMedia({video:$("camera").checked,audio:$("mic").checked});
  if(current!==generation){selected.getTracks().forEach(t=>t.stop());return;}
  stream=selected;$("preview").srcObject=stream;
  $("device").textContent=stream.getTracks().map(t=>t.kind+": "+(t.label||"available")).join(" · ");
  if(stream.getAudioTracks().length){
   ctx=new AudioContext();await ctx.resume();if(current!==generation)return;
   const analyser=ctx.createAnalyser();analyser.fftSize=1024;ctx.createMediaStreamSource(stream).connect(analyser);
   const buffer=new Float32Array(analyser.fftSize);
   function meter(){if(current!==generation)return;analyser.getFloatTimeDomainData(buffer);$("level").value=Math.min(1,Math.sqrt(buffer.reduce((n,v)=>n+v*v,0)/buffer.length));raf=requestAnimationFrame(meter);}
   meter();
  }
 }catch(e){if(current===generation){stop();$("device").textContent="Device test failed: "+e.message;}}
};
$("join").onclick=async()=>{
 $("join").disabled=true;
 try{
  const response=await fetch("/api/invitations/redeem",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({token})});
  const data=await response.json();
  if(!response.ok)throw Error(data.error||"Check-in failed");
  token="";stop();$("result").textContent="Checked in. Your producer can now see your green-room record.";
 }catch(e){$("result").textContent=e.message;$("join").disabled=false;}
};
addEventListener("pagehide",stop);
