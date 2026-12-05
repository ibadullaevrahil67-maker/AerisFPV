// Deterministic, swept relative contact models. Shared by Node and native Frida.
// These measure guidance, not UE collision, server movement or actual damage.
function droneAgilityChecks(G,check){
 const reports=[];
 const scenes=[
  {name:'stationary',target:t=>({p:[18000,0,1000],v:[0,0,0]})},
  {name:'crossing',target:t=>({p:[15000,1200*t,1000],v:[0,1200,0]})},
  {name:'reversing',target:t=>{const phase=t%1.2;return {p:[14000,1200*(phase<.6?phase:1.2-phase),1000],v:[0,phase<.6?1200:-1200,0]};}},
  {name:'climbing_turns',target:t=>({p:[16000+400*t,700*Math.sin(t*2),3000+600*Math.sin(t*1.5)],v:[400,1400*Math.cos(t*2),900*Math.cos(t*1.5)]})},
  {name:'head_on',target:t=>({p:[15000-1500*t,0,1000],v:[-1500,0,0]})},
  {name:'lateral_momentum',velocity:s=>[0,s,0],target:t=>({p:[5000,0,1000],v:[0,0,0]})},
  {name:'facing_away',velocity:s=>[-s,0,0],target:t=>({p:[6000,0,2000],v:[0,0,0]})},
  {name:'close_crossing',target:t=>({p:[1000,600*t,1000],v:[0,600,0]})}
 ];
 for(const hz of [20,30,60,120])for(const speed of [4000,10000,20000])for(const scene of scenes){
  let position=[0,0,1000],velocity=scene.velocity?scene.velocity(speed):[0,0,0],state=null,motion=null,impact=null,minMiss=Infinity,pauses=0,maxSpeed=0;
  const dt=1/hz;
  for(let n=0;n<hz*15;n++){
   const trajectory=t=>{const q=scene.target(t);if(speed===20000&&scene.name==='stationary')q.p[0]=60000;return q;};
   const t=n*dt,q=trajectory(t);
   motion=G.motion(motion,q.p,q.v,t*1000,'target:1');
   const r=G.navigate(state,{position,velocity,target:q.p,targetVelocity:motion.velocity,speed,now:t*1000,attack:true,targetRadius:30},(a,b)=>G.norm(G.sub(b,a)));state=r.state;
   check([...r.desired,...r.direction].every(Number.isFinite),'agility_nonfinite_'+scene.name);
   check(r.probes<=30,'agility_trace_budget');
   if(G.norm(r.desired)<1)pauses++;
   const a=G.acceleration(velocity,r.desired,-980,.1,true,r.boost);
   const nextV=G.mul(G.add(velocity,G.mul(G.add(a,[0,0,-980]),dt)),1-.1*dt);
   const next=G.add(position,G.mul(nextV,dt)),nextTarget=trajectory(t+dt).p;
   const relative=G.sub(position,q.p),end=G.sub(next,nextTarget),segment=G.sub(end,relative);
   const u=Math.max(0,Math.min(1,-G.dot(relative,segment)/Math.max(1e-9,G.dot(segment,segment))));
   const miss=G.norm(G.add(relative,G.mul(segment,u)));minMiss=Math.min(minMiss,miss);maxSpeed=Math.max(maxSpeed,G.norm(nextV));
   if(miss<30){impact={seconds:t+u*dt,speed_mps:G.norm(nextV)/100,miss_cm:miss};break;}
   position=next;velocity=nextV;
  }
  const label=scene.name+'_'+hz+'_'+speed;
  check(impact!==null,'agility_no_contact_'+label);
  check(pauses===0,'agility_open_space_pause_'+label);
  check(maxSpeed<=speed*1.01,'agility_unbounded_speed_'+label);
  if(impact&&scene.name==='stationary'){
   check(impact.seconds<(speed===20000?60000/speed+speed/24000+.4:18000/speed+.75),'agility_slow_acceleration_'+label);
   check(impact.speed_mps>speed/100*.98,'agility_terminal_slowdown_'+label);
  }
  reports.push({scene:scene.name,hz,speed_setting_mps:speed/100,impact,min_miss_cm:minMiss,pauses});
 }
 // No brake timer may survive a fresh, completely clear corridor.
 const input={position:[0,0,1000],velocity:[4000,0,0],target:[12000,0,1000],targetVelocity:[0,0,0],speed:10000,now:0,attack:true,targetRadius:30};
 const blocked=G.navigate(null,input,()=>0);
 check(G.norm(blocked.desired)===0,'agility_closed_corridor_not_braked');
 const reopened=G.navigate(blocked.state,{...input,now:16},(a,b)=>G.norm(G.sub(b,a)));
 check(reopened.mode==='direct'&&G.acceleration(input.velocity,reopened.desired,0,0,true)[0]>=11999,'agility_stale_brake_timer');
 // Interrupted search must leave enough calls for fresh movement validation.
 let safety=0,planning=0;
 const budget=G.navigate(null,{...input,velocity:[0,0,0]},(a,b,phase)=>{
  if(phase==='planning'){planning++;return null;}
  safety++;return 0;
 });
 check(budget.deferred&&G.norm(budget.desired)===0&&safety>0&&planning>0,'agility_unknown_geometry_not_stopped');
 // A known next leg must not wait for an unrelated search to finish. A short
 // current leg otherwise slows almost to a stop before the planning deadline.
 const routeInput={...input,position:[900,900,1000],velocity:[100,0,0],target:[5000,0,1000],now:100};
 const route=G.navigate(null,routeInput,()=>0).state;
 Object.assign(route,{waypoint:[1000,1000,1000],path:[[3000,1000,1000]],stalled:false,
  search:{open:[],nodes:new Map(),started:100}});
 // Keep the search alive but defer all its work; safety calls still run.
 const routeTrace=(a,b,phase)=>phase==='planning'?null:
  (Math.abs(b[1])<1?0:G.norm(G.sub(b,a)));
 route.search={open:[{}],nodes:new Map(),goal:routeInput.target,started:100,current:{point:[0,0,0]},edge:-1};
 const continued=G.navigate(route,routeInput,routeTrace);
 check(continued.waypoint?.[0]===3000&&G.norm(continued.desired)>1000,'agility_known_route_waited_for_search');
 check(continued.probes<=30,'agility_route_validation_budget');
 const sealed=G.navigate(null,{...input,velocity:[0,0,0]},()=>0).state;
 sealed.search={open:[],nodes:new Map(),started:0};sealed.stalled=false;
 const failed=G.navigate(sealed,{...input,velocity:[0,0,0],now:1},()=>0);
 check(failed.state.stalled&&failed.state.retryAt===151,'agility_search_retry_delay');
 const retried=G.navigate(failed.state,{...input,velocity:[0,0,0],now:152},(a,b,phase)=>phase==='planning'?null:0);
 check(!retried.state.stalled&&retried.state.search?.started===152,'agility_search_retry_not_started');
 // At 200 m/s route planning must see beyond the old 70 m cap, before
 // momentum checks have to stop the drone for an obstacle already in range.
 const cruise=G.navigate(null,{...input,velocity:[20000,0,0],speed:20000,target:[60000,0,1000]},(a,b)=>G.norm(G.sub(b,a)));
 check(cruise.lookahead>35000&&cruise.mode==='direct','agility_high_speed_lookahead');
 return reports;
}
if(typeof module!=='undefined')module.exports=droneAgilityChecks;
