// Specific to the current FBX after retargeting, in metres (+Y up, +Z forward).
// Keep these surface corrections out of the shared locomotion rig.
import { MathUtils, Vector3 } from 'three';

const ramp = (v, a, b) => MathUtils.smoothstep(v, a, b);
const bell = (v, centre, width) => Math.exp(-(((v-centre)/width)**2));

export function fitChimp3(bones, groups) {
  const rig = new Map(bones.map(b => [b.name, b]));
  const joint = name => rig.get(name).restPos;
  const hip = joint('hips');
  hip.y = .806;
  joint('lumbar').y += .042;
  joint('thorax').y += .014;
  for (const [side, sign] of [['L', -1], ['R', 1]]) {
    joint('thigh'+side).set(sign*.163, hip.y, -.36);
    joint('shank'+side).set(sign*.203, .418, -.154);
    joint('foot'+side).x = joint('toes'+side).x = sign*.220;
    joint('upper'+side).x = sign*.316;
    joint('fore'+side).set(sign*.31, .583, .16);
    // Half-rotation control at the femoral head. Only this skin uses it.
    bones.push({name:'hipBlend'+side, index:bones.length,
      parent:rig.get('hips'), restPos:joint('thigh'+side).clone()});
  }

  for (const g of groups.values()) {
    const {x,y,z} = g.p;
    const lateral = Math.abs(x);
    const source = new Map(g.copies[0].weights);
    const weight = name => source.get(name) || 0;
    const both = name => weight(name+'L') + weight(name+'R');
    const hind = weight('hips') + both('thigh') + both('shank') + both('foot') + both('toes');
    const trunk = weight('lumbar') + weight('thorax');
    const arm = both('upper') + both('fore') + both('clav');
    const pelvis = ramp(y,.34,.68) * (1-ramp(z,-.40,-.02));
    const rump = (1-ramp(z,-.70,-.32))*ramp(y,.34,.55);
    // Lift the pelvis relative to the rib cage and taper the haunches.
    // The centre of the buttock was almost 40 cm behind the hip socket.
    g.p.y += hind*(.023*ramp(y,.10,.42)+.043*ramp(y,.42,.74))
           + trunk*(.014+.034*(1-ramp(z,-.20,.18)))
           + .045*rump*bell(y,.55,.12)
           - .017*arm*bell(y,.60,.22);
    g.p.z += .145*rump - .016*rump*bell(y,.80,.135) + .016*hind*bell(y,.40,.115)
           + .005*arm*bell(y,.60,.18);
    g.p.x -= Math.sign(x)*ramp(lateral,0,.16)*hind*(.018+.011*ramp(y,.15,.54));
    g.p.x *= 1-.105*pelvis-.048*trunk;
    g.p.x -= Math.sign(x)*arm*(.010*ramp(y,.19,.60)+.009*ramp(y,.60,1.02));

    // Rear midline follows the pelvis. Lateral upper thigh follows the
    // ipsilateral femur. Avoid letting one leg pull the other at mid-stride.
    const pool = weight('hips') + both('thigh');
    if (pool > 0 && y > .38 && y < 1.01) {
      const leg = ramp(lateral,.025,.19);
      const fraction = MathUtils.lerp(1-ramp(y,.46,.80),1-ramp(y,.59,.91),leg);
      const influence = MathUtils.lerp(both('thigh')/pool,fraction,.38*ramp(y,.38,.52)) *
        (1-.96*ramp(-z,.36,.59)*ramp(y,.40,.54)*(1-.63*leg));
      const half = 1.9*Math.min(influence,1-influence)*ramp(lateral,.03,.14);
      const right = MathUtils.lerp(weight('thighR')/(both('thigh') || 1),
        ramp(x,-.12,.12),ramp(y,.39,.52));
      source.set('hips',pool*(1-influence-half*.5));
      source.set('hipBlend'+(x<0?'L':'R'),pool*half);
      source.set('thighR',pool*(influence-half*.5)*right);
      source.set('thighL',pool*(influence-half*.5)*(1-right));
    }
    g.skin = source;
  }
  // Diffuse weights along the connected surface, including across UV seams.
  // An adjacent leg in space must not donate any of its weights.
  for (let iteration=0;iteration<8;iteration++) {
    for (const g of groups.values()) {
      const {y,z} = g.p;
      const k = .46*ramp(y,.39,.54)*(1-ramp(y,.86,1.02))*(1-ramp(z,-.22,-.065));
      if (!k || !g.near.size) continue;
      const next = new Map();
      const mix = (skin,scale) => {
        for (const [id,w] of skin) {
          next.set(id,(next.get(id)||0)+scale*w);
        }
      };
      mix(g.skin,1-k);
      const proximity = n => 1 / Math.max(.005, g.p.distanceTo(n.p));
      let sum = 0;
      for (const n of g.near) sum += proximity(n);
      for (const n of g.near) mix(n.skin,k*proximity(n)/sum);
      g.nextSkin=next;
    }
    for (const g of groups.values()) if (g.nextSkin) g.skin=g.nextSkin;
  }
  for (const g of groups.values()) {
    const weights=[...g.skin].filter(([,w])=>w>.001).sort((a,b)=>b[1]-a[1]).slice(0,4);
    const total=weights.reduce((sum,[,w])=>sum+w,0);
    if (!(total>0) || !Number.isFinite(g.p.lengthSq())) throw Error('Invalid chimp3 fit');
    for (const pair of weights) pair[1]/=total;
    for (const v of g.copies) v.weights=weights;
  }
}

// Synthetic flexion tests for this mesh. Rotate each entire leg rigidly
// at the hip so differences here isolate skinning from foot placement.
export function checkHipSkin(bones, vertices, faces) {
  const edges = new Map();
  for (let i=0;i<faces.length;i+=3) {
    const tri = faces.slice(i,i+3);
    const centre = new Vector3();
    for (const j of tri) centre.add(vertices[j].pos);
    centre.divideScalar(3);
    if (centre.y<=.45 || centre.y>=.90 || centre.z>=-.18) continue;
    for (let j=0;j<3;j++) {
      const [a,b]=[tri[j],tri[(j+1)%3]].sort((a,b)=>a-b);
      const length=vertices[a].pos.distanceTo(vertices[b].pos);
      if (length>.005) edges.set(a+','+b,{a,b,length});
    }
  }
  const axis = new Vector3(1,0,0);
  for (const [left,right] of [[55,-35],[-35,55],[70,70],[-42,-42],[90,30]]) {
    const posed = vertices.map(v=>v.pos.clone());
    for (const [side,degrees] of [['L',left],['R',right]]) {
      const pivot = bones.find(b=>b.name==='thigh'+side).restPos;
      const leg = new Set(['thigh','shank','foot','toes','hipBlend'].map(n=>n+side));
      vertices.forEach(({pos,weights},i)=>{
        for (const [id,w] of weights) if (leg.has(id)) {
          // Positive flexion brings the knee forward (+Z).
          const angle=-MathUtils.degToRad(degrees)*(id==='hipBlend'+side ? .5 : 1);
          const delta=pos.clone().sub(pivot).applyAxisAngle(axis,angle).add(pivot).sub(pos);
          posed[i].addScaledVector(delta,w);
        }
      });
    }
    const errors = [...edges.values()].map(({a,b,length})=>
      Math.abs(posed[a].distanceTo(posed[b])/length-1)).sort((a,b)=>a-b);
    const p99 = errors[Math.floor(errors.length*.99)];
    const worst = errors.at(-1);
    // Regression limits for this topology, not biological strain limits.
    if (!(p99<.85 && worst<1.6)) throw Error('Hip skin regression at '+[left,right]);
    console.log('Hip angles',left,right,'absolute edge strain p99',p99.toFixed(3),'max',worst.toFixed(3));
  }
}
