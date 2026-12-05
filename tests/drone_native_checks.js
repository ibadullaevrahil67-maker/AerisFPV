// Runs in the shipped native Frida JS engine, inside an owned child process.
// No game objects, game APIs or input. Node is a separate, additional test.
let nativeGuidanceChecks=0;
const nativeAssert=(ok,why)=>{nativeGuidanceChecks++;if(!ok)throw Error(why);};
const nativeInput={position:[0,0,1000],velocity:[0,0,0],target:[5000,0,1000],targetVelocity:[0,0,0],speed:2000,now:Date.now()};
const nativeTrace=(a,b)=>(b[0]>100&&Math.abs(b[1])<1&&Math.abs(b[2]-1000)<1)?100:DroneGuidance.norm(DroneGuidance.sub(b,a));
const nativeRoute=DroneGuidance.navigate(null,nativeInput,nativeTrace);
nativeAssert(nativeRoute.state.plans>0,'native_obstacle_search_never_started');
nativeAssert(nativeRoute.mode==='detour'&&Array.isArray(nativeRoute.waypoint),'native_clear_detour_not_selected');
nativeAssert(Number.isFinite(nativeRoute.state.planned),'native_planner_timestamp_not_finite');
nativeAssert(nativeRoute.probes<=30,'native_unbounded_search');
let nativeAttitude=null,nativePrevious=[0,0,0];
for(let n=0;n<120;n++){
 const r=DroneGuidance.attitude([0,0,0,1],[1,0,0],n%2?[2500,0,-1500]:[-2500,0,3500],nativeAttitude,nativeInput.now+n*17);
 nativeAssert(r.up[2]>0,'native_attitude_inverted_during_braking');
 nativeAssert(DroneGuidance.norm(DroneGuidance.sub(r.velocity,nativePrevious))<=240*.017+1e-7,'native_angular_command_jerk');
 nativePrevious=r.velocity;nativeAttitude=r.state;
}

// Run obstacle/terminal models in the same engine that will execute the agent.
const nativeBoxTrace=(boxes,extent)=>(a,b)=>{
 const delta=DroneGuidance.sub(b,a),length=DroneGuidance.norm(delta);let closest=length;
 for(const box of boxes){
  let lo=0,hi=1,hit=true;
  for(let axis=0;axis<3;axis++){
   const min=box[0][axis]-extent[axis],max=box[1][axis]+extent[axis];
   if(Math.abs(delta[axis])<1e-9){if(a[axis]<min||a[axis]>max){hit=false;break;}}
   else {let x=(min-a[axis])/delta[axis],y=(max-a[axis])/delta[axis];if(x>y){const t=x;x=y;y=t;}lo=Math.max(lo,x);hi=Math.min(hi,y);if(lo>hi){hit=false;break;}}
  }
  if(hit&&hi>=0&&lo<=1)closest=Math.min(closest,Math.max(0,lo)*length);
 }
 return closest;
};
const nativeModelReports=[];
for(const scene of [
 {name:'building',start:[0,0,1000],target:[5000,0,1000],boxes:[[[1800,-650,0],[2800,650,2300]]]},
 {name:'roof_from_above',start:[3000,0,3500],target:[3000,0,1000],boxes:[[[1700,-650,1900],[3700,650,2100]]]},
 {name:'terminal',start:[0,0,1000],target:[2000,0,1000],boxes:[]}
]){
 let position=scene.start.slice(),velocity=[0,0,0],state=null,collisions=0,arrival=null;
 const trace=nativeBoxTrace(scene.boxes,[17,17,12]);
 for(let n=0;n<600;n++){
  const plan=DroneGuidance.navigate(state,{position,velocity,target:scene.target,targetVelocity:[0,0,0],speed:2000,now:nativeInput.now+n*1000/60},trace);state=plan.state;
  const acceleration=DroneGuidance.acceleration(velocity,plan.desired,-980,.1);
  velocity=DroneGuidance.mul(DroneGuidance.add(velocity,DroneGuidance.mul(DroneGuidance.add(acceleration,[0,0,-980]),1/60)),1-.1/60);
  const next=DroneGuidance.add(position,DroneGuidance.mul(velocity,1/60));
  if(trace(position,next)<DroneGuidance.norm(DroneGuidance.sub(next,position))-1e-5)collisions++;
  position=next;
  nativeAssert([...position,...velocity].every(Number.isFinite),'native_nonfinite_physics_model');
  if(arrival===null&&DroneGuidance.norm(DroneGuidance.sub(position,scene.target))<100)arrival=n/60;
 }
 nativeAssert(collisions===0,'native_model_collision_'+scene.name);
 nativeAssert(arrival!==null,'native_model_did_not_reach_'+scene.name);
 nativeModelReports.push({scene:scene.name,arrival_seconds:arrival,collisions});
}
