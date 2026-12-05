// Compare the same collision scenes and old arrival contract in both engines.
const fs=require('fs'),vm=require('vm'),cp=require('child_process'),{performance}=require('perf_hooks');
const current=fs.readFileSync('agent/drone_guidance.js','utf8');
const baseline=cp.execFileSync('git',['show','e70e320:agent/drone_guidance.js'],{encoding:'utf8'});
const recovery=fs.readFileSync('tests/drone_recovery_checks.js','utf8');
function setup(source){const box={};vm.createContext(box);vm.runInContext(source+'\n'+recovery+`;function measure(){let probes=0;const wrapped={...DroneGuidance,navigate:(...args)=>{const r=DroneGuidance.navigate(...args);probes+=r.probes;return r;}};return {reports:droneRecoveryChecks(wrapped,(okay,why)=>{if(!okay)throw Error(why);}),probes};}`,box);return()=>vm.runInContext('measure()',box);}
const old=setup(baseline),updated=setup(current);old();updated();
const rows={baseline:[],current:[]};let before,after;
for(let i=0;i<5;i++)for(const key of (i%2?['current','baseline']:['baseline','current'])){const begin=performance.now(),r=(key==='baseline'?old:updated)();rows[key].push(performance.now()-begin);if(key==='baseline')before=r;else after=r;}
const median=a=>a.slice().sort((a,b)=>a-b)[2];
const report={scope:'Node collision model; no UE/gameplay or native trace timing claim',baseline_revision:'e70e320',samples:5,baseline:{median_ms:median(rows.baseline),...before},current:{median_ms:median(rows.current),...after}};
fs.writeFileSync('work/navigation-comparison.json',JSON.stringify(report,null,2));
console.log(JSON.stringify({baseline_ms:report.baseline.median_ms,current_ms:report.current.median_ms,baseline_probes:before.probes,current_probes:after.probes,scenes:after.reports.map((r,i)=>({scene:r.scene,before_seconds:before.reports[i].arrival_seconds,after_seconds:r.arrival_seconds}))},null,2));
