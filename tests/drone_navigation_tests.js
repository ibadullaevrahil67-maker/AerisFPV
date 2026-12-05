'use strict';
const assert=require('assert'),G=require('../agent/drone_guidance'),fs=require('fs');
let checks=0;const check=(ok,why)=>{checks++;assert(ok,why);};
// Swept AABB via Minkowski expansion and the slab intersection method. Tests use
// cm, seconds, measured-body-sized extents and the production guidance functions.
// This is a deliberately bounded numerical model, not UE/server acceptance.
function boxTrace(boxes,extent){return(a,b)=>{
 const delta=G.sub(b,a),length=G.norm(delta);let closest=length;
 for(const box of boxes){
  let lo=0,hi=1,hit=true;
  for(let i=0;i<3;i++){
   const min=box[0][i]-extent[i],max=box[1][i]+extent[i];
   if(Math.abs(delta[i])<1e-9){if(a[i]<min||a[i]>max){hit=false;break;}}
   else {let x=(min-a[i])/delta[i],y=(max-a[i])/delta[i];if(x>y)[x,y]=[y,x];lo=Math.max(lo,x);hi=Math.min(hi,y);if(lo>hi){hit=false;break;}}
  }
  if(hit&&hi>=0&&lo<=1)closest=Math.min(closest,Math.max(0,lo)*length);
 }
 return closest;
};}
const extent=[17,17,12],flat=[0,0,1000],still=()=>({position:[10000,0,1000],velocity:[0,0,0]});
function simulate(name,{start=flat,target=still,boxes=[],seconds=20,speed=2000,hz=60}){
 let position=start.slice(),velocity=[0,0,0],state=null,collisions=0,arrival=null,maxProbes=0,switches=0,lastMode='',postArrivalMax=0;
 const trace=boxTrace(boxes,extent);
 for(let n=0;n<hz*seconds;n++){
  const t=n/hz,goal=target(t);
  const result=G.navigate(state,{position,velocity,target:goal.position,targetVelocity:goal.velocity,speed,now:t*1000},trace);state=result.state;
  check([...result.desired,...result.direction].every(Number.isFinite),name+': nonfinite command');
  maxProbes=Math.max(maxProbes,result.probes);if(lastMode&&lastMode!==result.mode)switches++;lastMode=result.mode;
  const acceleration=G.acceleration(velocity,result.desired,-980,.1);
  velocity=G.mul(G.add(velocity,G.mul(G.add(acceleration,[0,0,-980]),1/hz)),Math.max(0,1-.1/hz));
  const next=G.add(position,G.mul(velocity,1/hz));if(trace(position,next)<G.norm(G.sub(next,position))-1e-5)collisions++;
  position=next;const distance=G.norm(G.sub(position,goal.position));
  if(arrival===null&&distance<100)arrival=t;
  if(arrival!==null)postArrivalMax=Math.max(postArrivalMax,distance);
 }
 const report={name,hz,arrival_seconds:arrival,collisions,max_probes:maxProbes,mode_switches:switches,post_arrival_max_cm:postArrivalMax,final_mode:lastMode};
 check(collisions===0,name+': swept-body collision');check(maxProbes<=30,name+': unbounded planning calls');
 return report;
}
const reports=[];
for(const hz of [30,60,120]){
 const r=simulate('open',{hz,seconds:12});reports.push(r);check(r.arrival_seconds!==null&&r.arrival_seconds<8,'open: slow approach');check(r.post_arrival_max_cm<150,'open: terminal oscillation');
}
for(const [name,options] of [
 ['moving',{target:t=>({position:[8000,200*t,1000],velocity:[0,200,0]})}],
 ['altitude',{target:()=>({position:[5000,0,4000],velocity:[0,0,0]})}],
 ['behind_building',{target:()=>({position:[5000,0,1000],velocity:[0,0,0]}),boxes:[[[1800,-650,0],[2800,650,2300]]]}],
 ['under_roof',{start:[3000,0,3500],target:()=>({position:[3000,0,1000],velocity:[0,0,0]}),boxes:[[[1700,-650,1900],[3700,650,2100]]]}],
 ['narrow_corridor',{boxes:[[[0,70,0],[12000,1000,2500]],[[0,-1000,0],[12000,-70,2500]]]}],
 ['terminal_obstacle',{target:()=>({position:[5000,0,1000],velocity:[0,0,0]}),boxes:[[[3900,-200,0],[4100,200,1800]]]}]
]){
 const r=simulate(name,options);reports.push(r);check(r.arrival_seconds!==null,name+': target not reached in model');check(r.mode_switches<=15,name+': route state chatter');
}
for(const hz of [30,60,120]){
 const fast=simulate('fast_terminal_obstacle',{hz,speed:4000,seconds:15,target:()=>({position:[10000,0,1000],velocity:[0,0,0]}),boxes:[[[7000,-250,0],[7300,250,2500]]]});
 reports.push(fast);check(fast.arrival_seconds!==null,'40m/s approach failed to complete');check(fast.post_arrival_max_cm<150,'40m/s approach oscillated after arrival');
}
reports.push(simulate('turning_target',{target:t=>t<3?{position:[8000,200*t,1000],velocity:[0,200,0]}:{position:[8000-200*(t-3),600,1000],velocity:[-200,0,0]}}));
// Dead end: a surrounding wall cage is explicitly blocked, not an endless fan.
let state=null,result;const cage=boxTrace([[[100,-1000,0],[300,1000,2000]],[[-300,-1000,0],[-100,1000,2000]],[[-1000,100,0],[1000,300,2000]],[[-1000,-300,0],[1000,-100,2000]],[[-1000,-1000,1100],[1000,1000,1300]],[[-1000,-1000,700],[1000,1000,900]]],extent);
for(let t=0;t<=5000;t+=100){result=G.navigate(state,{position:flat,velocity:[0,0,0],target:[5000,0,1000],targetVelocity:[0,0,0],speed:2000,now:t},cage);state=result.state;}
check(result.mode==='unreachable'&&G.norm(result.desired)===0,'sealed target must stop with explicit no-progress state');
check(state.plans<=35,'closed scene must not replan each tick forever');
// Momentum and desired rays differ during turns. A wall in the actual velocity
// direction must cause braking even if the new target is off to the side.
result=G.navigate(null,{position:flat,velocity:[2000,0,0],target:[0,10000,1000],targetVelocity:[0,0,0],speed:2000,now:0},boxTrace([[[800,-10000,0],[1000,10000,3000]]],extent));
check(result.mode==='braking'&&G.norm(result.desired)===0,'braking corridor ignored actual inertia');
// Lost data must not preserve an old detour after resume; native scope and F9
// cancellation are separately exercised by tests/drone_tests.js.
state=result.state;state.waypoint=[123,456,789];
result=G.navigate(state,{position:flat,velocity:[0,0,0],target:[10000,0,1000],targetVelocity:[0,0,0],speed:2000,now:600},()=>0);
check(result.waypoint===null,'stale waypoint survived data gap');
assert.throws(()=>G.navigate(null,{position:[NaN,0,0],velocity:[0,0,0],target:[0,0,0],targetVelocity:[0,0,0],speed:2000,now:0},()=>100));checks++;
let attitudeState=null,lastAngular=[0,0,0];
for(let tick=0;tick<120;tick++){
 const acceleration=tick%2?[2500,-2500,-1500]:[-2500,2500,3500];
 const attitude=G.attitude([0,0,0,1],[1,0,0],acceleration,attitudeState,1793553849455+tick*17);
 check(attitude.up[2]>0&&Math.atan2(Math.hypot(...attitude.up.slice(0,2)),attitude.up[2])<=20*Math.PI/180+1e-8,'attitude flipped or exceeded tilt bound');
 check(G.norm(G.sub(attitude.velocity,lastAngular))<=240*.017+1e-8,'angular command jumped across control ticks');
 check(G.norm(attitude.velocity)<=90+1e-8,'angular rate exceeded bound');
 attitudeState=attitude.state;lastAngular=attitude.velocity;
}
result=G.navigate(null,{position:[0,0,1000],velocity:[2000,0,0],target:[100,0,1000],targetVelocity:[0,0,0],speed:2000,now:1793553849455},(a,b)=>G.norm(G.sub(a,b)));
check(result.desired[0]<0&&result.direction[0]>0,'terminal braking reversed body heading instead of retaining target heading');
console.log(JSON.stringify({scope:'numerical_swept_AABB_not_gameplay',checks,reports},null,2));
if(process.env.AERIS_NAV_REPORT)fs.writeFileSync(process.env.AERIS_NAV_REPORT,JSON.stringify({checks,reports},null,2));

const attackReports=require('./drone_attack_checks')(G,check);
console.log(JSON.stringify({checks,attackReports},null,2));
const recoveryReports=require('./drone_recovery_checks')(G,check);
console.log(JSON.stringify({checks,recoveryReports},null,2));
