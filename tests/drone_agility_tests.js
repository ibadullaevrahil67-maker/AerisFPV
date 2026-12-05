'use strict';
const G=require('../agent/drone_guidance'),run=require('./drone_agility_checks'),assert=require('assert');
let checks=0;
const reports=run(G,(ok,why)=>{checks++;assert(ok,why);});
console.log(JSON.stringify({scope:'numerical_guidance_not_gameplay',checks,reports},null,2));
