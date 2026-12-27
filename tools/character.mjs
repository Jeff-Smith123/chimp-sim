// Offline FBX conversion for Unreal. Use the existing animation rig, retain UV seams.
import { createServer } from 'vite';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { FBXLoader } from 'three/examples/jsm/loaders/FBXLoader.js';
import { Vector3 } from 'three';
import { fitChimp3, checkHipSkin } from './chimp3Fit.mjs';

const vite = await createServer({ server: { middlewareMode: true, hmr: false, watch: null }, appType: 'custom', configFile: false });
const blocks = [];
function int(x) {
  const b = Buffer.alloc(4);
  b.writeUInt32LE(x);
  blocks.push(b);
}
function array(a) {
  int(a.byteLength);
  blocks.push(Buffer.from(a.buffer,a.byteOffset,a.byteLength));
}
const label = name => array(Buffer.from(name));
const floats = a => array(Float32Array.from(a));
try {
  const { retargetChimp } = await vite.ssrLoadModule('/src/chimp/importedChimp.ts');
  const { createSkeleton } = await vite.ssrLoadModule('/src/chimp/skeleton.ts');
  const fbx = readFileSync('assets/chimp3.fbx');
  const scene = new FBXLoader().parse(fbx.buffer.slice(fbx.byteOffset,fbx.byteOffset+fbx.byteLength),'');
  const {parts} = await retargetChimp({scene,animations:scene.animations},'chimp3.fbx');
  const {bones} = createSkeleton();
  if (parts.length!==1) throw Error('Expected one FBX surface');
  const {positions,indices,weights,uv} = parts[0];
  const vertices=[], faces=[], lookup=new Map(), normalByPoint=new Map();
  let skipped=0;
  for (let i=0;i<indices.length;i+=3) {
    const tri = [...indices.subarray(i,i+3)].map(k=>{
      const pos=new Vector3().fromArray(positions,3*k);
      const key=pos.toArray().join(',');
      const u=uv[k*2], v=1-uv[k*2+1];
      const seam=key+','+u+','+v;
      if (!lookup.has(seam)) {
        if (!normalByPoint.has(key)) normalByPoint.set(key,new Vector3());
        lookup.set(seam,vertices.length);
        vertices.push({pos,n:normalByPoint.get(key),uv:[u,v],weights:weights[k]});
      }
      return lookup.get(seam);
    });
    const [a,b,c]=tri.map(id=>vertices[id].pos);
    const cross=b.clone().sub(a).cross(c.clone().sub(a));
    if (cross.lengthSq()<1e-16) {skipped++; continue;}
    faces.push(...tri.reverse());
  }
  // Smooth the retargeted shoulder and hip creases across UV seams without
  // rounding off facial anatomy, knuckles, toes or the eyelids.
  const groups=new Map();
  for (const v of vertices) {
    if (!groups.has(v.n)) groups.set(v.n,{p:v.pos.clone(),near:new Set(),copies:[]});
    groups.get(v.n).copies.push(v);
  }
  for (let i=0;i<faces.length;i+=3) {
    const g=faces.slice(i,i+3).map(id=>groups.get(vertices[id].n));
    for (const a of g) for (const b of g) if(a!==b) a.near.add(b);
  }
  fitChimp3(bones,groups);
  for (const alpha of [.46,-.25,.42]) {
    for(const g of groups.values()) {
      const p=g.p;
      if (g.near.size<3 || p.y<.20 || (p.z>.33 && p.y>.90)) continue;
      const mean=new Vector3();
      for(const o of g.near) mean.add(o.p);
      g.next=p.clone().lerp(mean.multiplyScalar(1/g.near.size),alpha);
    }
    for(const g of groups.values()) if(g.next) g.p=g.next;
  }
  for (const g of groups.values()) {
    for (const v of g.copies) v.pos.copy(g.p);
  }
  if (process.argv.includes('--check-hips')) checkHipSkin(bones,vertices,faces);
  const ids = new Map(bones.map(b=>[b.name,b.index]));
  int(bones.length);
  for (const b of bones) {
    label(b.name);
    int((b.parent?.index ?? -1)+1);
    floats(b.restPos.toArray());
  }
  const coat=[], coatFaces=[];
  let seed=73539;
  const rand=()=> (seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296;
  const patches=[];
  for (let i=0;i<faces.length;i+=3) {
    const tri=faces.slice(i,i+3).reverse().map(id=>vertices[id]);
    const [a,b,c]=tri.map(v=>v.pos);
    const cross=b.clone().sub(a).cross(c.clone().sub(a));
    for (const v of tri) v.n.add(cross);
    patches.push({tri,area:cross.length()*.5});
  }
  for(const n of normalByPoint.values()) n.normalize();
  // Root each tapered strip directly on a surface triangle. Share its
  // interpolated bone weights across the strip so it follows the skin.
  for (const {tri,area} of patches) {
    const count=Math.floor(area*3900+rand());
    for(let i=0;i<count;i++) {
      const u=Math.sqrt(rand()), v=rand(), bary=[1-u,u*(1-v),u*v];
      const p=new Vector3(), n=new Vector3(), binding=new Map();
      tri.forEach((q,j)=>{
        p.addScaledVector(q.pos,bary[j]);
        n.addScaledVector(q.n,bary[j]);
        for(const [k,b] of q.weights) binding.set(k,(binding.get(k)||0)+b*bary[j]);
      });
      if (p.y<.17 || n.lengthSq()<.1) continue;
      const x=Math.abs(p.x);
      const skull=p.z>.36 && p.y>.93;
      if (skull && (p.z>.63 || (p.z>.51 && p.y<1.308 && (x<.137 || p.z<.57)))) continue;
      const limb=x>.235 && p.y<1.04;
      if (!limb && p.y<.50 && x<.13) continue;
      n.normalize();
      const flow=new Vector3(.27*p.x+rand()*.24-.12,limb?-1:-.55,limb?.12:-1);
      if(skull) flow.set(.18*p.x, p.y>1.24?.06:-.7,-1);
      flow.addScaledVector(n,-n.dot(flow)).normalize();
      const side=n.clone().cross(flow).normalize();
      flow.addScaledVector(side,(rand()-.5)*.45).normalize();
      const shoulder=p.y>1.0 && x>.19;
      const length=(skull ? .024 : shoulder ? .039 : limb ? .047 : .056)*(.60+.62*rand());
      const width=length*(.065+rand()*.045);
      const weights=[...binding].sort((a,b)=>b[1]-a[1]).slice(0,4);
      const total=weights.reduce((s,a)=>s+a[1],0);
      weights.forEach(a=>a[1]/=total);
      const base=coat.length;
      for(const [t,s] of [[0,-1],[0,1],[.58,-.68],[.58,.68],[1,0]]) {
        const pos=p.clone().addScaledVector(n,length*(.47*t-.16*t*t)-.002)
          .addScaledVector(flow,t*length).addScaledVector(side,s*width);
        coat.push({pos,n,uv:[.5+s*.5,t],weights});
      }
      coatFaces.push(base,base+1,base+2,base+2,base+1,base+3,base+2,base+3,base+4);
    }
  }
  function surface(name,points,triangles) {
    label(name);
    const p=[],n=[],tex=[],joints=[],values=[];
    for(const x of points){
      p.push(...x.pos.toArray());
      n.push(...x.n.toArray());
      tex.push(...x.uv);
      let sum=0;
      for(let k=0;k<4;k++){
        const [id,w]=x.weights[k]??['hips',0];
        if(!ids.has(id) || !Number.isFinite(w)) throw Error('Invalid binding '+id);
        joints.push(ids.get(id)); values.push(w); sum+=w;
      }
      if(Math.abs(sum-1)>1e-5) throw Error('Invalid weight total');
    }
    floats(p); floats(n); array(Int32Array.from(joints)); floats(values);
    array(Uint32Array.from(triangles)); floats(tex);
    console.log(name,points.length,'vertices',triangles.length/3,'triangles');
  }
  int(2);
  surface('Body',vertices,faces);
  surface('GuardHair',coat,coatFaces);
  console.log('Degenerate faces skipped:',skipped);
  const raw=Buffer.concat(blocks), header=Buffer.alloc(4);
  header.writeUInt32LE(raw.length);
  mkdirSync('unreal/Intermediate/Character',{recursive:true});
  writeFileSync('unreal/Intermediate/Character/actor.bin',Buffer.concat([header,deflateSync(raw)]));
} finally { await vite.close(); }
