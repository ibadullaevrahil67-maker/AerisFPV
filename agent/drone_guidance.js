'use strict';
// Pure world-space guidance, cm / seconds. No Windows input or game memory.
const DroneGuidance = (() => {
  const add=(a,b)=>a.map((v,i)=>v+b[i]), sub=(a,b)=>a.map((v,i)=>v-b[i]);
  const mul=(a,s)=>a.map(v=>v*s), dot=(a,b)=>a.reduce((s,v,i)=>s+v*b[i],0);
  const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
  const norm=a=>Math.hypot(...a), unit=a=>norm(a)>1e-8?mul(a,1/norm(a)):[0,0,0];
  const limit=(a,n)=>norm(a)>n?mul(a,n/norm(a)):a;
  function pursuit(position,velocity,target,targetVelocity,speed){
    if(![...position,...velocity,...target,...targetVelocity,speed].every(Number.isFinite)||speed<=0)throw Error('invalid_guidance_state');
    const delta=sub(target,position), distance=norm(delta);
    // Solve constant-speed intercept. Bound prediction as player motion changes.
    const a=dot(targetVelocity,targetVelocity)-speed*speed,b=2*dot(delta,targetVelocity),c=dot(delta,delta);
    let time=distance/speed;
    if(Math.abs(a)<1e-8){if(b<0)time=-c/b;}
    else {const d=b*b-4*a*c;if(d>=0){const roots=[(-b-Math.sqrt(d))/(2*a),(-b+Math.sqrt(d))/(2*a)].filter(t=>t>=0);if(roots.length)time=Math.min(...roots);}}
    time=Math.max(0,Math.min(1.5,time));
    const direction=unit(sub(add(target,mul(targetVelocity,time)),position));
    return {distance,direction,velocity:mul(direction,speed)};
  }
  const regularThrust=12000, approachThrust=20000;
  function attack(position,velocity,target,targetVelocity,speed,thrust=regularThrust){
    const delta=sub(target,position),distance=norm(delta),radial=unit(delta);
    const targetAlong=dot(targetVelocity,radial),targetLateral=sub(targetVelocity,mul(radial,targetAlong));
    const along=Math.sqrt(Math.max(0,speed*speed-dot(targetLateral,targetLateral)));
    const closing=Math.max(100,along-targetAlong);
    const time=Math.min(4,distance/closing+Math.max(0,along-dot(velocity,radial))/24000);
    // Cancel relative transverse motion before it becomes a terminal miss.
    // Gain increases with time-to-contact, not with a delayed aimpoint chase.
    const relative=sub(velocity,targetVelocity),lateral=sub(relative,mul(radial,dot(relative,radial)));
    const gain=Math.max(8,Math.min(60,3/Math.max(.035,distance/Math.max(100,dot(relative,radial)))));
    const transverse=limit(mul(lateral,-gain),11400);
    const forwardBudget=Math.sqrt(Math.max(0,thrust*thrust-dot(transverse,transverse)));
    // Reserve force for cross-track correction even during full acceleration.
    // Otherwise a huge forward velocity error scales lateral control to zero.
    const forward=Math.min(along,dot(velocity,radial)+forwardBudget/8);
    const desired=limit(add(add(mul(radial,forward),sub(velocity,mul(radial,dot(velocity,radial)))),mul(transverse,1/8)),speed);
    const aim=add(target,mul(targetVelocity,time)),direction=unit(sub(aim,position));
    return {aim,time,desired,direction};
  }
  // Filter velocity, not position: stale seat positions cannot pull a vehicle
  // aimpoint up/down. Reset on ownership/body changes and discontinuities.
  function motion(previous,position,reported,now,key){
    const valid=previous&&previous.key===key&&now>previous.at&&now-previous.at<=250;
    const dt=valid?(now-previous.at)/1000:0;
    let velocity=limit(reported,10000),reset=!valid;
    if(valid){
      const measured=mul(sub(position,previous.position),1/dt);
      if(norm(measured)>10000){reset=true;}
      else {
        // ComponentVelocity may be zero on an attached/kinematic root. Position
        // differences capture that motion without trusting a seat's velocity.
        const observed=norm(sub(measured,reported))>300?measured:reported;
        // Live velocity that agrees with displacement needs no extra 100 ms lag.
        // Differenced kinematic roots still get a short noise filter.
        velocity=norm(sub(measured,reported))<=300?limit(reported,10000):
          add(previous.velocity,mul(sub(limit(observed,10000),previous.velocity),1-Math.exp(-dt/.025)));
      }
    }
    return {position:position.slice(),velocity,at:now,key,reset};
  }
  function feedback(velocity,desired,attacking=false,boost=false){
    return limit(mul(sub(desired,velocity),attacking?8:2.8),attacking?(boost?approachThrust:regularThrust):2500);
  }
  function acceleration(velocity,desired,gravity,damping,attacking=false,boost=false){
    // Velocity feedback brakes existing momentum. Gravity is read from the world.
    const correction=feedback(velocity,desired,attacking,boost);
    return limit(add(add(correction,[0,0,-gravity]),mul(velocity,Math.max(0,Math.min(10,damping)))),attacking?24000:4000);
  }
  function candidates(direction){
    const yaw=Math.atan2(direction[1],direction[0]);
    return [[0,0],[0,.6],[.7,.3],[-.7,.3],[1.4,.2],[-1.4,.2],[0,1.1],[0,-.5]].map(([y,p],i)=>{
      if(i===0)return direction;
      return [Math.cos(yaw+y)*Math.cos(p),Math.sin(yaw+y)*Math.cos(p),Math.sin(p)];
    });
  }
  function route(direction,clearances,lookahead,previous){
    const dirs=candidates(direction);let best=null;
    for(let i=0;i<dirs.length;i++){
      const clear=clearances[i];if(!Number.isFinite(clear)||clear<150)continue;
      const score=dot(direction,dirs[i])*2+Math.min(1,clear/lookahead)*3+(i===previous?.index ? .2 : 0);
      if(!best||score>best.score)best={index:i,direction:dirs[i],clearance:clear,score};
    }
    return best;
  }
  // Incremental collision-checked A*. It spends only the trace budget left by
  // the per-Tick safety checks; nodes/extent are bounded independently of FPS.
  const neighbours=[[1,0,0],[-1,0,0],[0,1,0],[0,-1,0],[0,0,1],[0,0,-1],
    [1,1,0],[1,-1,0],[-1,1,0],[-1,-1,0]];
  function heapPush(search,node){
    const item={node,g:node.g,score:node.g+1.15*norm(sub(search.goal,node.point))},heap=search.open;
    heap.push(item);let i=heap.length-1;
    while(i>0){const parent=(i-1)>>1;if(heap[parent].score<=item.score)break;heap[i]=heap[parent];i=parent;}heap[i]=item;
  }
  function heapPop(search){
    const heap=search.open;
    while(heap.length){
      const first=heap[0],last=heap.pop();
      if(heap.length){let i=0;while(i*2+1<heap.length){let child=i*2+1;if(child+1<heap.length&&heap[child+1].score<heap[child].score)child++;
        if(heap[child].score>=last.score)break;heap[i]=heap[child];i=child;}heap[i]=last;}
      if(!first.node.closed&&first.g===first.node.g)return first.node;
    }return null;
  }
  function searchStart(position,target,now,step=200){
    const root={point:position.slice(),grid:[0,0,0],g:0,parent:null,closed:false};
    const search={origin:position.slice(),goal:target.slice(),step,nodes:new Map([['0,0,0',root]]),open:[],
      current:null,edge:-1,started:now,expanded:0,radius:Math.min(7000,Math.max(2500,norm(sub(target,position))+1500))};
    heapPush(search,root);return search;
  }
  function searchStep(search,sweep,budget,deferred){
    while(budget()>8){
      if(!search.current){
        if(!search.open.length||search.nodes.size>=2048)return {failed:true};
        search.current=heapPop(search);if(!search.current)return {failed:true};
        search.current.closed=true;search.edge=-1;search.expanded++;
      }
      const node=search.current;
      if(search.edge===-1){
        const length=norm(sub(search.goal,node.point));
        const reaches=length<=10000&&sweep(node.point,search.goal)>=length-1;
        if(deferred())return {};
        if(reaches){
          const path=[search.goal.slice()];let n=node;
          while(n.parent){path.unshift(n.point);n=n.parent;}
          return {path};
        }
        search.edge=0;
      }
      while(search.edge<neighbours.length&&budget()>8){
        const d=neighbours[search.edge++],grid=add(node.grid,d),key=grid.join(',');
        const point=add(search.origin,mul(grid,search.step));
        if(norm(sub(point,search.origin))>search.radius)continue;
        const g=node.g+norm(sub(point,node.point)),old=search.nodes.get(key);
        if(old&&(old.closed||old.g<=g))continue;
        const length=norm(sub(point,node.point));
        const free=sweep(node.point,point);
        if(deferred()){search.edge--;return {};}
        if(free<length-1)continue;
        if(old){old.g=g;old.parent=node;heapPush(search,old);}
        else {const next={point,grid,g,parent:node,closed:false};search.nodes.set(key,next);heapPush(search,next);}
      }
      if(search.edge>=neighbours.length)search.current=null;
    }
    return {};
  }
  // Bounded local planner. A waypoint is a measured free-space point, never a
  // replacement for the player's root position. All trace distances are cm.
  function navigate(state,input,trace){
    const {position,velocity,target,targetVelocity,speed,now}=input;
    if(![...position,...velocity,...target,...targetVelocity,speed,now].every(Number.isFinite)||speed<=0)throw Error('invalid_navigation_state');
    const attacking=input.attack===true;
    const distance=norm(sub(target,position)),v=norm(velocity),braking=attacking?6000:1200,margin=45;
    const lookahead=Math.max(800,Math.min(attacking?50000:7000,v*v/(2*braking)+v*.18+margin+300));
    const s=state||{waypoint:null,planned:now-120,progressAt:now,best:distance,goal:target.slice(),stalled:false,plans:0,path:[],progressPosition:position.slice(),retries:0};
    if(now-s.lastTick>250||norm(sub(target,s.goal))>300){s.capture=false;s.maneuvering=false;s.targetVelocity=null;s.waypoint=null;s.path=[];s.search=null;s.detourSince=null;s.routeCommitted=false;s.planned=now-120;s.progressAt=now;s.best=distance;s.stalled=false;s.progressPosition=position.slice();}
    if(attacking){
      if(s.targetVelocity&&norm(sub(targetVelocity,s.targetVelocity))>650)s.maneuvering=true;
      s.targetVelocity=targetVelocity.slice();
    }
    // If a target dodged after the last feasible correction, make the next
    // approach a capture, rather than repeatedly circling at cruise speed.
    if(attacking&&distance<Math.max(1000,v*.4)&&dot(sub(target,position),sub(velocity,targetVelocity))<0)s.capture=true;
    const attackSpeed=s.capture?Math.min(speed,Math.max(1500,Math.sqrt(12000*distance))):speed;
    let interceptVelocity=targetVelocity;
    let intercept=attacking?attack(position,velocity,target,interceptVelocity,attackSpeed):null;
    if(attacking&&s.routeGoal&&norm(sub(target,s.routeGoal))>Math.max(800,speed*.5)){
      s.waypoint=null;s.path=[];s.search=null;s.detourSince=null;s.routeCommitted=false;s.planned=now-120;s.progressAt=now;
      s.routeGoal=target.slice();
    }
    if(!s.routeGoal)s.routeGoal=target.slice();
    s.lastTick=now;s.goal=target.slice();
    if(distance<s.best-40||norm(sub(position,s.progressPosition||position))>70){
      s.best=distance;s.progressAt=now;s.progressPosition=position.slice();
    }
    if(s.waypoint){
      const remaining=norm(sub(s.waypoint,position));
      if(!Number.isFinite(s.legBest)||remaining<s.legBest-30){s.legBest=remaining;s.progressAt=now;}
    }
    let probes=0,cacheHits=0,deferred=false,contact=null,planning=false;const traceCache=new Map();
    const inspect=(a,b)=>{
      const key=a.join(',')+'>'+b.join(',');
      if(traceCache.has(key)){cacheHits++;return traceCache.get(key);}
      if(probes>=(planning?22:30)){deferred=true;return null;}probes++;
      const raw=trace(a,b,planning?'planning':'safety');if(raw===null){deferred=true;return null;}
      const hit=typeof raw==='number'?{distance:raw}:raw;
      if(hit&&hit.penetrating&&norm(sub(a,position))<1&&hit.component&&
         Array.isArray(hit.normal)&&hit.normal.length===3&&hit.normal.every(Number.isFinite)&&
         Math.abs(norm(hit.normal)-1)<.03&&Number.isFinite(hit.depth)&&hit.depth>0&&hit.depth<=75)contact=hit;
      traceCache.set(key,hit);return hit;
    };
    const sweep=(a,b)=>{const hit=inspect(a,b),length=norm(sub(b,a));return Number.isFinite(hit?.distance)&&hit.distance>=0?Math.min(length,hit.distance):0;};
    const clear=(a,b)=>sweep(a,b)>=norm(sub(b,a))-1;
    // Check actual momentum even when desired heading points away from a wall.
    // Once on a proven attack corridor, obstacle checks end at impact, not at
    // the end of a hypothetical braking distance behind the selected target.
    const impactEnd=(a,b)=>{
      if(!attacking)return b;
      const segment=sub(b,a),length=norm(segment),toward=sub(target,a),along=dot(toward,unit(segment));
      const miss=norm(sub(toward,mul(unit(segment),along)));
      const radius=Math.max(1,input.targetRadius||1);
      if(along>0&&along<length&&miss<radius)return add(a,mul(unit(segment),along));
      return b;
    };
    const momentumEnd=impactEnd(position,add(position,mul(unit(velocity),v*v/(2*braking)+v*.18+margin)));
    const momentumLength=v>10?norm(sub(momentumEnd,position)):margin;
    const momentum=v>10?sweep(position,add(position,mul(unit(velocity),momentumLength))):momentumLength;
    const lead=Math.min(.7,distance/speed*.3),toTarget=sub(target,position);
    let aim=attacking?intercept.aim:add(target,mul(targetVelocity,lead)),delta=sub(aim,position);
    const horizonEnd=offset=>add(position,mul(unit(offset),Math.min(norm(offset),lookahead)));
    let directEnd=horizonEnd(delta);
    const retreat=attacking&&s.waypoint&&dot(toTarget,sub(s.waypoint,position))<0;
    // Keep a necessary retreat out of a dead end, but don't back away for a
    // wall beyond both a full local route leg and the current stopping horizon.
    const forwardCheck=retreat?add(position,mul(unit(delta),Math.min(norm(delta),Math.max(lookahead,3500)))):aim;
    let directClear=clear(position,impactEnd(position,directEnd))&&(!s.waypoint||clear(position,forwardCheck));
    // A projected lead point can be behind a wall even while the target's
    // current position has an open corridor. Fly forward within the verified
    // braking horizon and sample the true intercept again on the next tick.
    if(!directClear&&attacking&&norm(sub(aim,target))>100){
      const currentEnd=horizonEnd(toTarget);
      if(clear(position,currentEnd)){
        interceptVelocity=[0,0,0];
        intercept=attack(position,velocity,target,interceptVelocity,attackSpeed);
        delta=toTarget;
        directEnd=currentEnd;
        directClear=true;
      }
    }
    let mode='direct',waypoint=null;
    if(directClear){s.waypoint=null;s.path=[];s.search=null;s.stalled=false;s.detourSince=null;s.routeCommitted=false;}
    else {
      mode='detour';
      if(s.detourSince==null)s.detourSince=now;
      if(s.waypoint&&norm(sub(s.waypoint,position))<60){
        s.waypoint=(s.path||[]).shift()||null;s.legBest=undefined;
      }
      if(s.waypoint&&!clear(position,s.waypoint)){s.waypoint=null;s.path=[];s.routeCommitted=false;s.legBest=undefined;}
      // Advance a proven route before spending the exploration budget. This
      // avoids braking all the way to an intermediate point while A* runs.
      if(attacking&&s.waypoint&&s.path?.length){
        for(let i=Math.min(4,s.path.length)-1;i>=0;i--){
          if(clear(position,s.path[i])){s.waypoint=s.path[i];s.path=s.path.slice(i+1);s.legBest=undefined;break;}
        }
      }
      planning=true;
      if(s.stalled&&now>=(s.retryAt||0)){s.stalled=false;s.progressAt=now;s.search=searchStart(position,target,now,s.refine?100:200);}
      if(!s.stalled&&!s.search&&(now-s.progressAt>1800||(!s.routeCommitted&&now-s.detourSince>2200))){
        if(!attacking||now-s.progressAt>1800){s.waypoint=null;s.path=[];}
        s.search=searchStart(position,target,now);s.retries++;
      }
      if(s.search){
        const found=searchStep(s.search,sweep,()=>deferred?0:30-probes,()=>deferred);
        if(found.path){
          s.path=found.path;s.waypoint=s.path.shift();s.search=null;s.progressAt=now;s.routeCommitted=true;s.legBest=undefined;
        }else if(found.failed||now-s.search.started>8000){
          s.search=null;s.stalled=true;s.retryAt=now+(attacking?150:1500);s.refine=!s.refine;
          if(!attacking||now-s.progressAt>1800){s.waypoint=null;s.path=[];}
        }
      }
      if(!s.waypoint&&!s.search&&!s.stalled){
        s.planned=now;s.plans++;
        const yaw=Math.atan2(delta[1],delta[0]);
        const directions=[0,.75,-.75,1.57,-1.57,2.35,-2.35,Math.PI].map(y=>[Math.cos(yaw+y),Math.sin(yaw+y),0]);
        directions.push([0,0,1],[0,0,-1],unit([delta[0],delta[1],Math.max(300,Math.hypot(delta[0],delta[1]))]),unit([delta[0],delta[1],-Math.max(300,Math.hypot(delta[0],delta[1]))]));
        let best=null;
        // At most 24 search sweeps. No unbounded graph search on the game thread.
        for(const dir of directions){
          const length=Math.min(3500,Math.max(900,distance*.6,lookahead));
          const available=sweep(position,add(position,mul(dir,length)))-margin;
          if(available<180)continue;
          const point=add(position,mul(dir,Math.min(length-margin,available))),remaining=norm(sub(target,point));
          const reaches=clear(point,target);
          const cost=norm(sub(point,position))+remaining+(reaches?0:6000);
          // Exploratory segments are allowed only with measured clearance and a
          // progress deadline. Closed/unreachable scenes settle into braking.
          if(!best||cost<best.cost)best={point,cost,reaches};
          if(reaches&&cost<=distance*1.15+300)break;
        }
        if(best){s.waypoint=best.point;s.legBest=undefined;
          if(!best.reaches){s.search=searchStart(position,target,now);s.retries++;}
        }
      }
      if(!s.waypoint&&!s.search&&!s.stalled){
        s.search=searchStart(position,target,now);s.retries++;
      }
      // Only shortcut a proven path after a fresh swept body test. No diagonals
      // through corners, and no cached route after a newly closed door.
      if(!attacking&&s.waypoint&&s.path?.length){
        for(let i=Math.min(4,s.path.length)-1;i>=0;i--){
          if(clear(position,s.path[i])){s.waypoint=s.path[i];s.path=s.path.slice(i+1);s.legBest=undefined;break;}
        }
      }
      waypoint=s.waypoint;
      if(!waypoint)mode=s.stalled?'unreachable':s.search?'planning':'blocked';
    }
    planning=false;
    let desired=[0,0,0],clearance=0,boost=false;
    if(mode==='direct'){
      clearance=norm(sub(directEnd,position));
      // Relative-position feedback and target velocity remove repeated full-speed
      // overshoots on the terminal leg. No minimum closing speed near the target.
      const terminal=Math.max(900,speed*.7,v*v/3200+v*.3+300);
      desired=distance<terminal?limit(add(velocity,mul(sub(mul(sub(target,position),9),mul(sub(velocity,targetVelocity),6)),1/2.8)),speed):mul(unit(delta),speed);
      if(distance<terminal)desired=limit(add(targetVelocity,limit(sub(desired,targetVelocity),Math.sqrt(2*braking*distance))),speed);
      if(attacking){
        desired=intercept.desired;
        const radial=unit(toTarget),closing=dot(velocity,radial);
        const crossingSpeed=norm(sub(targetVelocity,mul(radial,dot(targetVelocity,radial))));
        if(!s.capture&&!s.maneuvering&&crossingSpeed<750&&speed>=10000&&distance>3000&&closing>=v*.9&&v<attackSpeed*.92){
          // Sweep the stopping corridor at the speed reachable over the
          // reaction interval before authorizing extra forward thrust.
          const faster=attack(position,velocity,target,interceptVelocity,attackSpeed,approachThrust).desired;
          const predictedSpeed=Math.min(attackSpeed,v+approachThrust*.18);
          const stop=predictedSpeed**2/(2*braking)+predictedSpeed*.18+margin;
          const end=impactEnd(position,add(position,mul(unit(faster),stop)));
          if(clear(position,end)){desired=faster;boost=true;}
        }
      }
      if(!directClear)desired=[0,0,0];
    }else if(waypoint){
      const delta=sub(waypoint,position);clearance=sweep(position,waypoint);
      const allowed=Math.sqrt(2*braking*Math.max(0,clearance-margin));
      desired=mul(unit(delta),Math.min(speed,allowed,norm(delta)*2));
    }
    // A fresh sweep guards the actual desired vector every tick, including after
    // a moving target changes heading between expensive route searches.
    if(norm(desired)>1){
      const length=Math.max(100,norm(desired)**2/(2*braking)+v*.18+margin);
      const end=impactEnd(position,add(position,mul(unit(desired),length)));
      const testedLength=norm(sub(end,position)),free=sweep(position,end);
      const allowed=Math.sqrt(2*braking*Math.max(0,free-margin-v*.18));
      if(!attacking||free<testedLength-1)desired=limit(desired,allowed);
      clearance=Math.min(clearance,free);
    }
    let hazard=false, projectedStopClear=false;
    if(norm(desired)>1){
      let predicted=position.slice(),pv=velocity.slice();
      for(let i=0;i<3;i++){
        pv=add(pv,mul(feedback(pv,desired,attacking,boost),.12));
        const next=add(predicted,mul(pv,.12));
        const end=impactEnd(predicted,next);
        if(!clear(predicted,end)){hazard=true;break;}
        if(norm(sub(end,next))>1)break;
        predicted=next;
      }
      // The straight momentum ray is a conservative warning. Keep steering
      // only if the turn itself and the full stop from its end are swept clear.
      if(attacking&&mode==='detour'&&!hazard&&momentum<momentumLength-1){
        const predictedSpeed=norm(pv);
        const stopDistance=predictedSpeed**2/(2*braking)+predictedSpeed*.18+margin;
        projectedStopClear=clear(predicted,add(predicted,mul(unit(pv),stopDistance)));
      }
    }
    hazard=hazard||(momentum<momentumLength-1&&!projectedStopClear);
    // Re-evaluate next Tick. A completed fresh corridor must not inherit a
    // 150 ms stop from a previous obstacle or an interrupted trace.
    if(!attacking&&hazard)s.brakeUntil=now+150;
    if(hazard||(!attacking&&now<(s.brakeUntil||0))){desired=[0,0,0];mode='braking';boost=false;}
    // A shallow initial overlap makes every forward sweep read zero. Use the
    // engine's measured separation normal only when an independent endpoint and
    // reverse sweep confirm the same live contact and an otherwise free exit.
    if(contact&&30-probes>=2){
      const normal=unit(contact.normal),length=contact.depth+margin+30;
      const end=add(position,mul(normal,length));
      const free=inspect(end,add(end,mul(normal,10))),reverse=inspect(end,position);
      if(free&&free.distance>=9&&reverse&&!reverse.penetrating&&reverse.component===contact.component&&
         reverse.distance>=length-contact.depth-3&&reverse.distance<=length+1){
        desired=mul(normal,Math.min(150,speed,(contact.depth+10)*3));mode='escaping';
        s.waypoint=null;s.path=[];s.search=null;s.detourSince=null;s.routeCommitted=false;s.heading=normal;
      }
    }
    // Orientation follows the route heading. Terminal braking can reverse the
    // desired velocity before arrival; that must not command a 180-degree yaw.
    if(mode!=='escaping'&&(distance>120||!s.heading))s.heading=waypoint?unit(sub(waypoint,position)):unit(delta);
    return {state:s,desired,direction:s.heading,mode,boost:boost&&mode==='direct',distance,waypoint,clearance,momentum,lookahead,probes,cacheHits,interceptTime:intercept?.time||0,deferred,searchNodes:s.search?.nodes.size||0,retries:s.retries||0};
  }
  function angular(q,desiredForward,accel){
    if(q.length!==4||![...q,...desiredForward,...accel].every(Number.isFinite)||Math.abs(Math.hypot(...q)-1)>.03)throw Error('invalid_body_quaternion');
    const rotate=v=>{const t=mul(cross(q.slice(0,3),v),2);return add(v,add(mul(t,q[3]),cross(q.slice(0,3),t)));};
    const up=unit(accel),right=unit(cross(up,desiredForward));
    const forward=norm(right)>.1?unit(cross(right,up)):unit(desiredForward);
    const error=add(cross(rotate([0,0,1]),up),cross(rotate([1,0,0]),forward));
    // Deterministic turn when exactly facing away (cross products alone vanish).
    if(norm(error)<.01&&dot(rotate([1,0,0]),forward)<-.9)return [0,0,120];
    return limit(mul(error,180/Math.PI*2.5),180);
  }
  function attitude(q,heading,accel,previous,now){
    if(![...accel,now].every(Number.isFinite))throw Error('invalid_attitude_state');
    // World-space AddForce remains independent of visual/body heading. Keep
    // upright even when vertical braking acceleration points downwards.
    const vertical=Math.max(500,Math.abs(accel[2]));
    const lateral=limit([accel[0],accel[1],0],vertical*Math.tan(20*Math.PI/180));
    const up=[lateral[0],lateral[1],vertical];
    const target=limit(angular(q,heading,up),90);
    const validPrevious=previous&&Number.isFinite(previous.at)&&now>=previous.at&&now-previous.at<=250;
    const dt=validPrevious?Math.max(.001,Math.min(.05,(now-previous.at)/1000)):1/60;
    const before=validPrevious?previous.velocity:[0,0,0];
    const velocity=add(before,limit(sub(target,before),240*dt));
    return {velocity,target,up,state:{velocity,at:now}};
  }
  return {pursuit,attack,motion,acceleration,candidates,route,navigate,angular,attitude,limit,norm,dot,mul,add,sub,unit};
})();
if(typeof module!=='undefined')module.exports=DroneGuidance;
