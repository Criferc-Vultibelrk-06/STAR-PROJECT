const sim = new Survey();
const scene = new THREE.Scene();
scene.background = new THREE.Color(0x060d1b);
const camera = new THREE.PerspectiveCamera(72,1,.06,100000);
const renderer = new THREE.WebGLRenderer({antialias:true});
renderer.setPixelRatio(Math.min(devicePixelRatio,2));
document.body.prepend(renderer.domElement);
function resize(){
  camera.aspect = innerWidth/innerHeight;
  camera.updateProjectionMatrix();
  renderer.setSize(innerWidth,innerHeight);
}
resize(); addEventListener('resize',resize);
const sunDirection = new THREE.Vector3(.35,.48,.8).normalize();
const sun = new THREE.DirectionalLight(0xffe2b7,2.4);
sun.position.copy(sunDirection);
scene.add(sun,new THREE.AmbientLight(0x9faec7,1.1));
function mesh(geometry,material,parent=scene){
  const obj = new THREE.Mesh(geometry,material);
  parent.add(obj);
  return obj;
}
const sunDisc=mesh(new THREE.SphereGeometry(480,48,24),new THREE.MeshBasicMaterial({color:0xffe2ad}));
let seed = 167;
function random(){seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed/4294967296;}
const stars=[];
for(let i=0;i<5500;i++){
  const z=random()*2-1,a=random()*Math.PI*2,r=Math.sqrt(1-z*z);
  stars.push(36000*r*Math.cos(a),36000*r*Math.sin(a),36000*z);
}
const starGeo=new THREE.BufferGeometry();
starGeo.setAttribute('position',new THREE.Float32BufferAttribute(stars,3));
const sky = new THREE.Points(starGeo,new THREE.PointsMaterial({color:0xc7d9eb,size:1.25,sizeAttenuation:false,depthWrite:false}));
sky.renderOrder = -10;
scene.add(sky);
const ground=new THREE.MeshStandardMaterial({roughness:1});
ground.onBeforeCompile = shader=>{
  shader.vertexShader='varying vec3 landPos;\n'+shader.vertexShader.replace('#include <begin_vertex>','#include <begin_vertex>\nlandPos=position;');
  shader.fragmentShader='varying vec3 landPos;\n'+shader.fragmentShader.replace('#include <color_fragment>',`
    #include <color_fragment>
    float layers=sin(landPos.y*.095+sin(landPos.z*.12)+landPos.x*.07);
    float grain=sin(landPos.y*6.+landPos.x*2.7)*cos(landPos.z*5.+landPos.x*3.1);
    diffuseColor.rgb=mix(vec3(.12,.14,.155),vec3(.42,.36,.30),.5+.32*layers+.08*grain);
    if (landPos.x>240.) {
      vec2 pad=landPos.yz-vec2(7.75,0.);
      float r=length(pad);
      float edge=1.-smoothstep(.04,.13,abs(r-5.4));
      diffuseColor.rgb=mix(diffuseColor.rgb,vec3(.095,.11,.125),.75*(1.-smoothstep(5.75,5.8,r)));
      diffuseColor.rgb=mix(diffuseColor.rgb,vec3(.65,.47,.18),edge);
    }
  `);
};
mesh(new THREE.SphereGeometry(sim.radius,256,128),ground);
const ship=new THREE.Group(); scene.add(ship);
function box(size,pos,color){
  const obj=mesh(new THREE.BoxGeometry(...size),new THREE.MeshStandardMaterial({color,metalness:.3,roughness:.52}),ship);
  obj.position.set(...pos);
}
// Three tapered cross sections give the lander a distinct bow and stern.
function hull(sections,color){
  const vertices=[],indices=[];
  for(const [z,w,bottom,top] of sections){
    vertices.push(-w,bottom,z,w,bottom,z,w*.74,top,z,-w*.74,top,z);
  }
  for(let s=0;s<sections.length-1;s++)for(let i=0;i<4;i++){
    const a=s*4+i,b=s*4+(i+1)%4;
    indices.push(a,b,b+4,a,b+4,a+4);
  }
  const k=vertices.length/3-4;
  indices.push(0,2,1,0,3,2,k,k+1,k+2,k,k+2,k+3);
  const geometry=new THREE.BufferGeometry();
  geometry.setAttribute('position',new THREE.Float32BufferAttribute(vertices,3));
  geometry.setIndex(indices);
  geometry.computeVertexNormals();
  mesh(geometry,new THREE.MeshStandardMaterial({color,flatShading:true}),ship);
}
hull([[-3.4,.42,-.29,.02],[-1.05,1.25,-.55,.53],[1.65,1.3,-.55,.52],[3.05,.9,-.4,.32]],0xc3c9c7);
box([5.5,.28,2.1],[0,-.2,.5],0x5a7383);
hull([[-2.55,.45,.02,.08],[-.95,.88,.44,1.14],[.28,.9,.48,1.08]],0x265869);
for(const x of [-1,1]){
  box([.55,.64,3.4],[x*2.1,-.1,.7],0xd3a45c);
  for(const z of [-1.45,1.65]){
    box([.19,1.65,.23],[x*.86,-1.25,z],0x596774);
    box([.54,.14,.72],[x*.86,-2.13,z],0x353c42);
  }
  const lamp=mesh(new THREE.SphereGeometry(.1,8,6),new THREE.MeshBasicMaterial({color:x<0?0xff6146:0x70e5d9}),ship);
  lamp.position.set(x*2.39,-.04,.03);
}
ship.position.copy(sim.ship);
ship.up.copy(ship.position).normalize();
ship.lookAt(ship.position.clone().sub(sim.heading));
ship.rotateY(1.05);
const info=document.querySelector('#info'),stats=document.querySelector('#stats'),start=document.querySelector('#start');
const keys=new Set();
let active=false;
start.onclick=()=>renderer.domElement.requestPointerLock();
document.addEventListener('pointerlockchange',()=>{
  active=document.pointerLockElement===renderer.domElement;
  keys.clear(); start.hidden=active; start.textContent='继续探索';
});
addEventListener('blur',()=>{keys.clear();if(active)document.exitPointerLock();});
addEventListener('mousemove',e=>{if(active)sim.look(e.movementX,e.movementY);});
addEventListener('keydown',e=>{
  if(!active)return;
  e.preventDefault();keys.add(e.code);
  if(e.repeat)return;
  if(e.code==='KeyE')sim.board();
  if(e.code==='Space')sim.jump();
});
addEventListener('keyup',e=>keys.delete(e.code));
const axis=(a,b)=>Number(keys.has(a))-Number(keys.has(b));
let last=performance.now();
function draw(now){
  const dt=Math.min(.05,(now-last)/1000);last=now;
  if(active)sim.step(dt,axis('KeyW','KeyS'),axis('KeyD','KeyA'),axis('Space','ControlLeft'),keys.has('ShiftLeft'));
  camera.position.copy(sim.position);camera.up.copy(sim.position).normalize();
  sky.position.copy(camera.position);
  sunDisc.position.copy(camera.position).addScaledVector(sunDirection,48000);
  camera.lookAt(sim.position.clone().add(sim.view()));
  ship.visible=!sim.flying;
  if(sim.flying){
    ship.position.copy(sim.ship);ship.up.copy(camera.up);
    ship.lookAt(ship.position.clone().sub(sim.heading));
  }
  const lat=THREE.MathUtils.radToDeg(Math.asin(camera.up.z));
  const lon=THREE.MathUtils.radToDeg(Math.atan2(camera.up.y,camera.up.x));
  stats.innerText=(sim.flying?'驾驶舱':'舱外步行')+'  /  '+sim.altitude().toFixed(1)+' m\n'+lat.toFixed(1)+'° LAT   '+lon.toFixed(1)+'° LON';
  const dist=sim.position.distanceTo(sim.ship);
  info.innerText=sim.flying?(sim.altitude()<2.55?'已接地 · E 离船，空格起飞':'自由飞行 · Ctrl 向地心下降'):('勘测船  '+dist.toFixed(1)+' m'+(dist<8.5?'   /   E 登船':''));
  renderer.render(scene,camera);requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
