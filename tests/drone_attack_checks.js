// Shared Node/native physical intercept scenarios. Stop at contact; no hold test
// is substituted for an attack. No game APIs or network acceptance are modeled.
function droneAttackChecks(G,check){
 const reports=[];
 for(const hz of [30,60,120])for(const scene of ['stationary','crossing','vehicle_turn_hill']){
  let position=[0,0,1000],velocity=[0,0,0],state=null,motion=null,impact=null,minimum=1e9,nearSamples=0;
  const speed=4000,dt=1/hz;
  const target=t=>scene==='stationary'?{p:[14000,0,1000],v:[0,0,0]}:
    scene==='crossing'?{p:[10000,700*t,1000],v:[0,700,0]}:
    {p:[12000+700*t,800*Math.sin(t*.6),1100+100*Math.sin(t*.5)],v:[700,480*Math.cos(t*.6),50*Math.cos(t*.5)]};
  for(let n=0;n<hz*12;n++){
   const t=n*dt,q=target(t);motion=G.motion(motion,q.p,q.v,n*1000/hz,'vehicle:1');
   const plan=G.navigate(state,{position,velocity,target:q.p,targetVelocity:motion.velocity,speed,now:n*1000/hz,attack:true,targetRadius:scene==='vehicle_turn_hill'?80:30},(a,b)=>G.norm(G.sub(b,a)));state=plan.state;
   check([...plan.desired,...plan.direction].every(Number.isFinite),'attack_nonfinite_'+scene);
   check(plan.probes<=30,'attack_unbounded_trace_budget');
   if(G.norm(G.sub(position,q.p))<1000){minimum=Math.min(minimum,G.norm(plan.desired));nearSamples++;}
   const accel=G.acceleration(velocity,plan.desired,-980,.1,true,plan.boost);
   const nextV=G.mul(G.add(velocity,G.mul(G.add(accel,[0,0,-980]),dt)),1-.1*dt);
   const next=G.add(position,G.mul(nextV,dt)),nextTarget=target(t+dt).p;
   const a=G.sub(position,q.p),b=G.sub(next,nextTarget),ab=G.sub(b,a),u=Math.max(0,Math.min(1,-G.dot(a,ab)/Math.max(1e-9,G.dot(ab,ab))));
   const miss=G.norm(G.add(a,G.mul(ab,u)));
   if(miss<(scene==='vehicle_turn_hill'?80:30)){impact={seconds:t+u*dt,speed_cmps:G.norm(nextV),miss_cm:miss};break;}
   position=next;velocity=nextV;
  }
  check(impact!==null,'attack_missed_'+scene+'_'+hz);
  check(impact.speed_cmps>speed*.9,'attack_braked_before_impact_'+scene+'_'+hz);
  check(nearSamples>0&&minimum>speed*.9&&minimum<=speed*1.001,'attack_requested_slow_terminal_'+scene+': '+minimum+'/'+nearSamples);
  reports.push({scene,hz,...impact});
 }

 const boxTrace=boxes=>(a,b)=>{
  const d=G.sub(b,a),length=G.norm(d);let closest=length;
  for(const box of boxes){let lo=0,hi=1,hit=true;
   for(let k=0;k<3;k++){const min=box[0][k]-17,max=box[1][k]+17;
    if(Math.abs(d[k])<1e-9){if(a[k]<min||a[k]>max){hit=false;break;}}
    else {let x=(min-a[k])/d[k],y=(max-a[k])/d[k];if(x>y){const q=x;x=y;y=q;}lo=Math.max(lo,x);hi=Math.min(hi,y);if(lo>hi){hit=false;break;}}
   }if(hit&&hi>=0&&lo<=1)closest=Math.min(closest,Math.max(0,lo)*length);
  }return closest;
 };
 for(const hz of [20,30,60,120])for(const speed of [4000,10000,20000])for(const scene of [
  {name:'attack_building',start:[0,0,1000],target:[5000,0,1000],boxes:[[[1800,-650,0],[2800,650,2300]]]},
  {name:'attack_under_roof',start:[3000,0,3500],target:[3000,0,1000],boxes:[[[1700,-650,1900],[3700,650,2100]]]},
  {name:'attack_corridor',start:[0,0,1000],target:[12000,0,1000],boxes:[[[0,70,0],[13000,1000,2500]],[[0,-1000,0],[13000,-70,2500]]]},
  {name:'attack_door',start:[0,0,1000],target:[2400,0,1000],boxes:[[[1800,-1000,0],[1900,250,1900]],[[1800,550,0],[1900,1000,1900]],[[2900,-1000,0],[3000,1000,1900]],[[1800,-1000,0],[3000,-900,1900]],[[1800,900,0],[3000,1000,1900]],[[1800,-1000,1800],[3000,1000,1900]]]},
  {name:'attack_dead_end_exit',start:[2400,0,1000],target:[5000,0,1000],boxes:[[[3000,-1100,0],[3100,1100,1900]],[[1000,-1100,0],[3100,-1000,1900]],[[1000,1000,0],[3100,1100,1900]],[[1000,-1100,1800],[3100,1100,1900]],[[1000,-1100,-100],[3100,1100,0]]]},
  {name:'attack_terminal_wall',start:[0,0,1000],target:[10000,0,1000],boxes:[[[7000,-250,0],[7300,250,2500]]]}
 ]){
  let position=scene.start.slice(),velocity=[0,0,0],state=null,arrival=null,collisions=0;
  const trace=boxTrace(scene.boxes);
  for(let n=0;n<hz*20;n++){
   const plan=G.navigate(state,{position,velocity,target:scene.target,targetVelocity:[0,0,0],speed,now:10000+n*1000/hz,attack:true,targetRadius:30},trace);state=plan.state;
   const a=G.acceleration(velocity,plan.desired,-980,.1,true,plan.boost);
   velocity=G.mul(G.add(velocity,G.mul(G.add(a,[0,0,-980]),1/hz)),1-.1/hz);
   const next=G.add(position,G.mul(velocity,1/hz));
   if(trace(position,next)<G.norm(G.sub(next,position))-1e-5)collisions++;
   const delta=G.sub(next,position),toward=G.sub(scene.target,position);
   const u=Math.max(0,Math.min(1,G.dot(toward,delta)/Math.max(1e-9,G.dot(delta,delta))));
   const miss=G.norm(G.sub(toward,G.mul(delta,u)));
   position=next;
   check([...position,...velocity].every(Number.isFinite),'attack_obstacle_nonfinite');
   if(miss<30){arrival=(n+u)/hz;break;}
  }
  check(collisions===0,'attack_obstacle_collision_'+scene.name+'_'+hz+'_'+speed);
  check(arrival!==null,'attack_obstacle_never_reached_'+scene.name+'_'+hz+'_'+speed);
  reports.push({scene:scene.name,hz,speed_setting_mps:speed/100,seconds:arrival,collisions,impact_speed_cmps:G.norm(velocity)});
 }
 // A target in front of a wall must be hit before testing a stopping point
 // behind it. Conversely a wall before the target still forces avoidance.
 const input={position:[0,0,1000],velocity:[4000,0,0],target:[400,0,1000],targetVelocity:[0,0,0],speed:4000,now:0,attack:true,targetRadius:30};
 const wall=x=>(a,b)=>a[0]<x&&b[0]>x?(x-a[0])*G.norm(G.sub(b,a))/(b[0]-a[0]):G.norm(G.sub(b,a));
 const behind=G.navigate(null,input,wall(500));check(behind.mode==='direct'&&G.norm(behind.desired)>3900,'attack_braked_for_wall_after_target');
 const before=G.navigate(null,input,wall(200));check(before.mode!=='direct','attack_ignored_wall_before_target');
 // Inertia points at the wall, but the actual turn and subsequent stopping
 // corridor both clear it. An immediate obstacle must still force braking.
 const turn={...input,velocity:[3300,0,0],target:[14000,0,1000],speed:20000};
 const fartherWall=boxTrace([[[1017,-203,0],[1283,203,3000]]]);
 const steer=G.navigate(null,turn,fartherWall);
 check(steer.mode==='detour'&&Math.abs(steer.desired[1])>1000,'attack_braked_instead_of_taking_clear_turn');
 const closeWall=boxTrace([[[217,-203,0],[483,203,3000]]]);
 const brake=G.navigate(null,turn,closeWall);
 check(brake.mode==='braking'&&G.norm(brake.desired)===0,'attack_steered_without_a_clear_turn');

 const progressing={...turn,velocity:[0,0,0],now:0};
 const route=G.navigate(null,progressing,fartherWall).state;
 Object.assign(route,{waypoint:[900,700,1000],path:[],progressAt:0,search:{open:[],nodes:new Map(),started:0}});
 const stillMoving=G.navigate(route,{...progressing,now:16},fartherWall);
 check(stillMoving.mode==='detour'&&G.norm(stillMoving.desired)>1,'attack_dropped_clear_leg_when_search_failed');
 const open=(a,b)=>G.norm(G.sub(b,a));
 const distant={...turn,velocity:[0,0,0],target:[20000,0,1000]};
 const retreat=G.navigate(null,distant,open).state;
 retreat.waypoint=[-2500,0,1000];
 const resumed=G.navigate(retreat,{...distant,now:16},boxTrace([[[9000,-300,0],[9300,300,3000]]]));
 check(resumed.mode==='direct'&&resumed.desired[0]>0,'attack_kept_retreat_when_local_forward_corridor_cleared');
 const leading={...turn,velocity:[2000,0,0],target:[10000,0,1000],targetVelocity:[0,4500,0],speed:10000};
 const leadBlocked=G.navigate(null,leading,boxTrace([[[350,110,0],[1000,600,3000]]]));
 check(leadBlocked.mode==='direct'&&leadBlocked.desired[0]>0,'attack_backtracked_for_blocked_prediction_while_live_target_clear');
 const launch={...turn,velocity:[0,0,0],target:[60000,0,1000]};
 const boost=G.navigate(null,launch,open);
 check(boost.boost&&G.acceleration(launch.velocity,boost.desired,0,0,true,boost.boost)[0]>19000,
  'attack_clear_high_speed_approach_did_not_accelerate');
 const launchWall=G.navigate(null,launch,boxTrace([[[1400,-400,0],[1500,400,3000]]]));
 check(!launchWall.boost,'attack_boosted_when_future_stopping_corridor_was_blocked');
 const crossingLaunch=G.navigate(null,{...launch,targetVelocity:[0,1200,0]},open);
 check(!crossingLaunch.boost,'attack_boosted_into_a_crossing_target');
 const abruptStop=G.navigate(crossingLaunch.state,{...launch,now:16},open);
 check(!abruptStop.boost,'attack_boosted_after_an_abrupt_target_maneuver');
 let m=null;for(let i=0;i<120;i++)m=G.motion(m,[i*10,0,1000],[0,0,0],i*1000/60,'kinematic');
 check(Math.abs(m.velocity[0]-600)<1,'kinematic_zero_velocity_not_recovered');
 m=G.motion(m,[20000,0,1000],[100,0,0],2100,'new_body');check(m.reset&&m.velocity[0]===100,'vehicle_change_kept_stale_filter');
 return reports;
}
if(typeof module!=='undefined')module.exports=droneAttackChecks;
