'use strict';
// Reproducible terminal-only comparison against an existing Git checkpoint.
// No game access, obstacle model, network simulation or claim of actual damage.
const fs=require('fs'),vm=require('vm'),cp=require('child_process'),G=require('../agent/drone_guidance');
const revision=process.argv[2]||'33474a2',output=process.argv[3];
if(!/^[0-9a-f]{7,40}$/.test(revision))throw Error('expected Git commit hash');
const sandbox={module:{exports:{}}};vm.runInNewContext(cp.execFileSync('git',['show',revision+':agent/drone_guidance.js'],{encoding:'utf8'}),sandbox);
const old=sandbox.module.exports;
function measure(modern){
 let position=[0,0,1000],velocity=[0,0,0],state=null,first=null,lastOutside=-1,crossings=0,sign=1,maxAfter=0;
 for(let n=0;n<600;n++){
  let desired;
  if(modern){const nav=G.navigate(state,{position,velocity,target:[2000,0,1000],targetVelocity:[0,0,0],speed:2000,now:n/60*1000},(a,b)=>G.norm(G.sub(b,a)));state=nav.state;desired=nav.desired;}
  else {const radius=Math.max(30,Math.hypot(17,17,12)+15),v=G.norm(velocity),lookahead=Math.max(800,Math.min(7000,v*v/3000+v*.35+radius*3));
   const speed=Math.min(2000,Math.sqrt(3000*Math.max(0,lookahead-radius-120)));
   desired=old.mul(old.pursuit(position,velocity,[2000,0,1000],[0,0,0],2000).direction,speed);
  }
  const a=G.acceleration(velocity,desired,-980,.1);
  velocity=G.mul(G.add(velocity,G.mul(G.add(a,[0,0,-980]),1/60)),1-.1/60);position=G.add(position,G.mul(velocity,1/60));
  const error=2000-position[0],distance=G.norm(G.sub([2000,0,1000],position));
  if(Math.sign(error)!==sign){crossings++;sign=Math.sign(error);}
  if(first===null&&distance<100)first=n/60;
  if(first!==null)maxAfter=Math.max(maxAfter,distance);
  if(distance>=100)lastOutside=n;
 }
 return {first_within_1m_seconds:first,within_1m_for_remainder_seconds:lastOutside<599?(lastOutside+1)/60:null,post_first_approach_max_cm:maxAfter,target_crossings:crossings};
}
const report={scope:'terminal_only_numerical_model_not_UE_gameplay',baseline_revision:revision,seconds:10,hz:60,start_distance_m:20,speed_setting_mps:20,baseline:measure(false),current:measure(true)};
if(output)fs.writeFileSync(output,JSON.stringify(report,null,2)+'\n');console.log(JSON.stringify(report,null,2));
