const assert = require('node:assert/strict');
global.THREE = require('./vendor/three.min.js');
const Survey = require('./simulation.js');
const sim = new Survey();
const step = (frames, ...input) => {
  for (let i=0;i<frames;i++) sim.step(1/60,...input);
};
for(const pole of [-1,1]){
  sim.position.set(0,0,pole*(sim.radius+1.75));
  sim.heading.set(0,1,0);
  sim.jump();
  step(1,1,0,0,false);
  assert(sim.altitude()>1.8);
  step(120,1,0,0,false);
  assert(Math.abs(sim.altitude()-1.75)<.001);
  assert(Math.abs(sim.position.clone().normalize().dot(sim.heading))<1e-8);
}
sim.position.set(sim.radius+1.75,0,0);
sim.heading.set(0,1,0);
sim.board();
assert(sim.flying);
step(90,0,0,1,false);
assert(sim.altitude()>60);
sim.board();
assert(sim.flying);
const cruiseAltitude=sim.altitude();
step(600,1,0,0,false);
assert(Math.abs(sim.altitude()-cruiseAltitude)<1e-6);
step(180,0,0,-1,false);
sim.board();
assert(!sim.flying && sim.position.y>150);
assert(sim.position.distanceTo(sim.ship)>5);
console.log('PASS: pole walking and jumping, boarding, climb, airborne exit guard, remote landing and disembarking.');
