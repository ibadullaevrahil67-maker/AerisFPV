// Shared by Node and the shipped Frida runtime. Deterministic collision models,
// never game acceptance. These include routes that must first move away.
function droneRecoveryChecks(G,check) {
 const boxTrace=(boxes,extent)=>(a,b)=>{
  const d=G.sub(b,a),length=G.norm(d);let closest=length;
  for(const box of boxes){let lo=0,hi=1,hit=true;
   for(let k=0;k<3;k++){
    const min=box[0][k]-extent[k],max=box[1][k]+extent[k];
    if(Math.abs(d[k])<1e-9){if(a[k]<min||a[k]>max){hit=false;break;}}
    else {let x=(min-a[k])/d[k],y=(max-a[k])/d[k];if(x>y){const z=x;x=y;y=z;}lo=Math.max(lo,x);hi=Math.min(hi,y);if(lo>hi){hit=false;break;}}
   }
   if(hit&&hi>=0&&lo<=1)closest=Math.min(closest,Math.max(0,lo)*length);
  }return closest;
 };
 const scenes=[
  {name:'gate_opens_to_side_route',start:[0,0,1000],target:[5000,0,1000],seconds:22,opens:5,boxes:[[[1800,-650,0],[2800,650,2300]]]},
  {name:'wall_contact',start:[1780,0,1000],target:[5000,0,1000],seconds:22,boxes:[[[1800,-650,0],[2800,650,2300]]]},
  {name:'target_near_wall',start:[0,0,1000],target:[1760,500,1000],seconds:15,boxes:[[[1800,-900,0],[1900,900,2300]]]},
  {name:'building_door',start:[0,0,1000],target:[2400,0,1000],seconds:35,boxes:[[[1800,-1000,0],[1900,250,1900]],[[1800,550,0],[1900,1000,1900]],[[2900,-1000,0],[3000,1000,1900]],[[1800,-1000,0],[3000,-900,1900]],[[1800,900,0],[3000,1000,1900]],[[1800,-1000,1800],[3000,1000,1900]]]},
  {name:'roofed_dead_end_exit',start:[2400,0,1000],target:[5000,0,1000],seconds:40,boxes:[[[3000,-1100,0],[3100,1100,1900]],[[1000,-1100,0],[3100,-1000,1900]],[[1000,1000,0],[3100,1100,1900]],[[1000,-1100,1800],[3100,1100,1900]],[[1000,-1100,-100],[3100,1100,0]]]},
  {name:'sealed_room',start:[0,0,1000],target:[4000,0,1000],seconds:12,sealed:true,boxes:[[[200,-400,0],[300,400,2000]],[[-300,-400,0],[-200,400,2000]],[[-400,200,0],[400,300,2000]],[[-400,-300,0],[400,-200,2000]],[[-400,-400,1200],[400,400,1300]],[[-400,-400,700],[400,400,800]]]}
 ];
 const reports=[];
 for(const scene of scenes){
  let position=scene.start.slice(),velocity=[0,0,0],state=null,arrival=null,collisions=0,maxProbes=0,lastMode;
  const geometry=boxTrace(scene.boxes,[17,17,12]);
  for(let n=0;n<scene.seconds*60;n++){
   const t=n/60,trace=t<(scene.opens||0)?()=>0:geometry;
   const r=G.navigate(state,{position,velocity,target:scene.target,targetVelocity:[0,0,0],speed:2000,now:10000+t*1000},trace);state=r.state;lastMode=r.mode;
   maxProbes=Math.max(maxProbes,r.probes);
   check([...r.desired,...r.direction].every(Number.isFinite),'recovery_nonfinite_'+scene.name);
   const a=G.acceleration(velocity,r.desired,-980,.1);
   velocity=G.mul(G.add(velocity,G.mul(G.add(a,[0,0,-980]),1/60)),1-.1/60);
   const next=G.add(position,G.mul(velocity,1/60));
   if(t>=(scene.opens||0)&&geometry(position,next)<G.norm(G.sub(next,position))-1e-5)collisions++;
   position=next;
   if(arrival===null&&G.norm(G.sub(position,scene.target))<100)arrival=t;
  }
  check(collisions===0,'recovery_collision_'+scene.name);
  check(maxProbes<=30,'recovery_unbounded_probes_'+scene.name);
  check(scene.sealed?G.norm(velocity)<1:arrival!==null,'recovery_stuck_'+scene.name);
  reports.push({scene:scene.name,arrival_seconds:arrival,collisions,max_probes:maxProbes,final_mode:lastMode});
 }
 // The engine supplies Normal/Depth. Numeric-only hits and an unqualified
 // reverse contact must never authorize movement through a starting overlap.
 const contact=(a,b)=>{
  const length=G.norm(G.sub(b,a));
  if(a[0]>=0)return {distance:0,penetrating:true,normal:[-1,0,0],depth:a[0]+1,component:'12:44'};
  if(b[0]>=0)return {distance:length*(-a[0])/(b[0]-a[0]),penetrating:false,component:'12:44'};
  return length;
 };
 const input={position:[5,0,1000],velocity:[0,0,0],target:[-500,0,1000],targetVelocity:[0,0,0],speed:2000,now:10000};
 let escape=G.navigate(null,input,contact);
 check(escape.mode==='escaping'&&escape.desired[0]<0&&G.norm(escape.desired)<=150,'shallow_contact_did_not_escape_outward');
 const mismatched=(a,b)=>{const h=contact(a,b);if(a[0]<0&&b[0]>=0&&typeof h==='object')h.component='99:1';return h;};
 escape=G.navigate(null,input,mismatched);
 check(escape.mode!=='escaping','escape_trusted_different_reverse_contact');
 escape=G.navigate(null,{...input,position:[100,0,1000]},contact);
 check(escape.mode!=='escaping','escape_allowed_unbounded_deep_overlap');
 let position=input.position.slice(),velocity=[0,0,0],state=null;
 for(let tick=0;tick<300;tick++){
  const result=G.navigate(state,{...input,position,velocity,now:10000+tick*1000/60},contact);state=result.state;
  const accel=G.acceleration(velocity,result.desired,-980,.1);
  velocity=G.mul(G.add(velocity,G.mul(G.add(accel,[0,0,-980]),1/60)),1-.1/60);
  const next=G.add(position,G.mul(velocity,1/60));
  if(position[0]>=0)check(next[0]<=position[0],'escape_increased_penetration');position=next;
 }
 check(G.norm(G.sub(position,input.target))<100,'contact_escape_did_not_resume_navigation');
 reports.push({scene:'shallow_contact_then_resume',final_distance_cm:G.norm(G.sub(position,input.target))});
 // Interrupted queries remain unknown and must be resumed, rather than cached
 // as clear space or silently closing every neighbour in the route search.
 let interrupted=null;
 for(let tick=0;tick<360;tick++){
  const now=10000+tick*1000/60;
  const r=G.navigate(interrupted,{...input,position:[0,0,1000],target:[5000,0,1000],now},()=>tick%2?null:0);
  interrupted=r.state;
  check(G.norm(r.desired)===0&&r.probes<=30,'unknown_query_produced_motion_or_unbounded_work');
 }
 // A target/context change must retire the previous route/search immediately.
 interrupted.path=[[1,2,3]];interrupted.waypoint=[1,2,3];
 const changed=G.navigate(interrupted,{...input,position:[0,0,1000],target:[0,5000,1000],now:20000},(a,b)=>G.norm(G.sub(b,a)));
 check(changed.state.path.length===0&&changed.waypoint===null&&changed.desired[1]>0,'changed_target_kept_old_route');
 return reports;
}
if(typeof module!=='undefined')module.exports=droneRecoveryChecks;
