// The chimpanzee skeleton: bone graph, rest ("bind") pose, and the bind-inverse
// matrices the skinner needs. Everything here is authored in code — there is no
// imported model and no baked pose data anywhere in this subsystem.
//
// Space: model space, +Z forward, +Y up, origin on the ground plane between the
// four limbs. +X is the chimp's RIGHT, matching the controller's
// `right = (cos h, -sin h)` convention (so at heading 0, facing +Z, right is +X).
//
// Proportions are chimpanzee, not generic quadruped:
//   - forelimbs LONGER than hind limbs (humerus+radius 0.862 vs femur+tibia 0.736)
//   - shoulder joint at y 1.02, withers ~1.15; hips at y 0.74 -> a raked back
//   - markedly flexed hind limbs (≈59 deg of knee flexion at rest) and a nearly
//     columnar, mildly flexed forelimb — the knuckle-walking stance
//   - short thick neck, prognathic muzzle, no tail
//   - the rest pose IS the knuckle-walk stance (fingers already folded under),
//     because that is the pose the mesh spends most of its life in, so skinning
//     error is smallest exactly where it is seen most.
//
// Bone frame convention (used by BOTH the bind computation and the runtime IK,
// so a limb solved back to its rest configuration returns to bind exactly):
//   local +Y  = along the bone, toward its child
//   local +Z  = the side the joint bulges toward (the bend/pole direction)
//   local +X  = cross(Y, Z) = the hinge axis, forced to point to the chimp's +X
//               side so "flex about local X" has one consistent sign everywhere.

import * as THREE from 'three';

/** -1 = the chimp's left (-X), +1 = the chimp's right (+X). */
export type Side = -1 | 1;

export const SIDES: readonly Side[] = [-1, 1];

export function sideSuffix(side: Side): string {
  return side > 0 ? 'R' : 'L';
}

type V3 = readonly [number, number, number];

/**
 * Rest landmarks in model space. X is given for the +X (right) side; the left
 * side mirrors X. These are the numbers that decide whether the silhouette
 * reads as a chimpanzee, so they are all in one table.
 *
 * THE LATERAL (X) VALUES ARE THE IMPORTED MODEL'S, NOT GUESSES. The retarget
 * hangs the model's flesh on these bones, so a bone that sits inboard of where
 * the model's own joint sits drags its whole limb inboard with it -- and the
 * torso does not follow, because torso vertices are bound to the spine. The
 * arms were 0.105 too narrow and disappeared into the chest. The widths here
 * are read off the model, scaled to our size, by capture/probeImport.mjs.
 *
 * Only X changed. Y and Z still define this project's own stance, and limb
 * LENGTHS are unchanged to four decimal places (0.4308 -> 0.4307 upper arm,
 * 0.3949 -> 0.3950 thigh), because length is dominated by Y and the lateral
 * shift is small against it. That is what keeps REST_MEASURE, the IK reach
 * clamps and the gait invariants valid.
 */
export const LM: Record<string, V3> = {
  // --- axial ---
  hips: [0.0, 0.74, -0.34],
  lumbar: [0.0, 0.812, -0.128],
  thorax: [0.0, 0.905, 0.118],
  neck: [0.0, 1.012, 0.33],
  head: [0.0, 1.062, 0.428],
  headTop: [0.0, 1.205, 0.52],

  // --- forelimb (long: knuckles reach the floor with the elbow barely bent) ---
  clav: [0.112, 0.988, 0.188],
  shoulder: [0.335, 1.02, 0.25],
  elbow: [0.32, 0.6, 0.155],
  wrist: [0.31, 0.19, 0.29],
  knuckle: [0.31, 0.052, 0.352],
  fingA: [0.284, 0.055, 0.35],
  fingA2: [0.283, 0.006, 0.302],
  fingATip: [0.283, 0.032, 0.244],
  fingB: [0.338, 0.05, 0.343],
  fingB2: [0.337, 0.006, 0.298],
  fingBTip: [0.337, 0.03, 0.246],
  thumb: [0.268, 0.12, 0.318],
  thumbTip: [0.252, 0.054, 0.366],

  // --- hind limb (short, strongly flexed) ---
  hip: [0.191, 0.74, -0.36],
  knee: [0.226, 0.395, -0.17],
  ankle: [0.238, 0.1, -0.34],
  ball: [0.238, 0.024, -0.222],
  toeTip: [0.238, 0.016, -0.15],

  // --- ground contact references (NOT bones): where the limb actually meets
  //     the world. The hand contact is the folded middle-phalanx pad of a
  //     knuckle-walking hand; the foot contact is mid-sole (chimps are
  //     plantigrade). ---
  handContact: [0.31, 0.01, 0.302],
  footContact: [0.238, 0.012, -0.278],
};

/** Landmark, mirrored for `side`, as a fresh Vector3. */
export function lm(name: string, side: Side = 1): THREE.Vector3 {
  const p = LM[name]!;
  return new THREE.Vector3(p[0] * side, p[1], p[2]);
}

interface BoneSpec {
  name: string;
  parent: string | null;
  /** Rest position (model space). */
  pos: THREE.Vector3;
  /** Model-space direction of local +Y at rest (toward the child). */
  aim: THREE.Vector3;
  /** Model-space hint for local +Z at rest (the side the joint bends toward). */
  bend: THREE.Vector3;
}

export interface RigBone {
  name: string;
  index: number;
  obj: THREE.Object3D;
  parent: RigBone | null;
  /** Local transform at rest — every animated pose is authored as a delta on this. */
  restLocalPos: THREE.Vector3;
  restLocalQuat: THREE.Quaternion;
  /** Model-space rest transform. */
  restPos: THREE.Vector3;
  restQuat: THREE.Quaternion;
  /** inverse(restModelMatrix) — the bind inverse consumed by the skinner. */
  bindInverse: THREE.Matrix4;
  /** True when the hinge-sign rule flipped (X,Z); the IK must flip identically. */
  hingeFlip: boolean;
}

export interface Skeleton {
  /** Detached root: its matrixWorld chain IS model space, independent of where
   *  the controller puts the visible object. */
  root: THREE.Object3D;
  bones: RigBone[];
  byName: Record<string, RigBone>;
  /** Scratch array of `boneWorld * bindInverse`, flattened for the skinner. */
  skinMatrices: Float32Array;
  updateWorld(): void;
  writeSkinMatrices(): void;
}

const PREFER_HINGE = new THREE.Vector3(1, 0, 0);

/** Orthonormal basis with +Y along `aim` and +Z on the `bend` side. */
function basisQuat(
  aim: THREE.Vector3,
  bend: THREE.Vector3,
  out: THREE.Quaternion
): boolean {
  const y = aim.clone().normalize();
  const z = bend.clone().addScaledVector(y, -bend.dot(y));
  if (z.lengthSq() < 1e-8) {
    // Degenerate hint: pick any perpendicular.
    z.set(0, 0, 1).addScaledVector(y, -y.z);
    if (z.lengthSq() < 1e-8) z.set(1, 0, 0).addScaledVector(y, -y.x);
  }
  z.normalize();
  const x = new THREE.Vector3().crossVectors(y, z);
  let flipped = false;
  if (x.dot(PREFER_HINGE) < 0) {
    x.negate();
    z.negate();
    flipped = true;
  }
  out.setFromRotationMatrix(new THREE.Matrix4().makeBasis(x, y, z));
  return flipped;
}

/** Same construction as `basisQuat` but for runtime use (no allocation, no flip decision). */
const _bx = new THREE.Vector3();
const _by = new THREE.Vector3();
const _bz = new THREE.Vector3();
const _bm = new THREE.Matrix4();
export function aimQuat(
  aim: THREE.Vector3,
  bend: THREE.Vector3,
  flip: boolean,
  out: THREE.Quaternion
): THREE.Quaternion {
  _by.copy(aim).normalize();
  _bz.copy(bend).addScaledVector(_by, -bend.dot(_by));
  if (_bz.lengthSq() < 1e-8) {
    _bz.set(0, 0, 1).addScaledVector(_by, -_by.z);
    if (_bz.lengthSq() < 1e-8) _bz.set(1, 0, 0).addScaledVector(_by, -_by.x);
  }
  _bz.normalize();
  _bx.crossVectors(_by, _bz);
  if (flip) {
    _bx.negate();
    _bz.negate();
  }
  _bm.makeBasis(_bx, _by, _bz);
  return out.setFromRotationMatrix(_bm);
}

function spec(
  name: string,
  parent: string | null,
  pos: THREE.Vector3,
  aimTo: THREE.Vector3,
  bend: V3
): BoneSpec {
  return {
    name,
    parent,
    pos,
    aim: aimTo.clone().sub(pos),
    bend: new THREE.Vector3(bend[0], bend[1], bend[2]),
  };
}

function buildSpecs(): BoneSpec[] {
  const out: BoneSpec[] = [
    spec('hips', null, lm('hips'), lm('lumbar'), [0, 0, 1]),
    spec('lumbar', 'hips', lm('lumbar'), lm('thorax'), [0, 0, 1]),
    spec('thorax', 'lumbar', lm('thorax'), lm('neck'), [0, 0, 1]),
    spec('neck', 'thorax', lm('neck'), lm('head'), [0, 0, 1]),
    spec('head', 'neck', lm('head'), lm('headTop'), [0, 0, 1]),
  ];

  for (const s of SIDES) {
    const k = sideSuffix(s);
    // Forelimb. The elbow bulges caudally (-Z), the knee cranially (+Z) — that
    // opposition is most of what makes a quadruped read as an animal.
    out.push(spec(`clav${k}`, 'thorax', lm('clav', s), lm('shoulder', s), [0, 0, 1]));
    out.push(spec(`upper${k}`, `clav${k}`, lm('shoulder', s), lm('elbow', s), [0, 0, -1]));
    out.push(spec(`fore${k}`, `upper${k}`, lm('elbow', s), lm('wrist', s), [0, 0, -1]));
    out.push(spec(`hand${k}`, `fore${k}`, lm('wrist', s), lm('knuckle', s), [0, 0, 1]));
    out.push(spec(`fingA${k}`, `hand${k}`, lm('fingA', s), lm('fingA2', s), [0, 0, 1]));
    out.push(spec(`fingA2${k}`, `fingA${k}`, lm('fingA2', s), lm('fingATip', s), [0, 0, 1]));
    out.push(spec(`fingB${k}`, `hand${k}`, lm('fingB', s), lm('fingB2', s), [0, 0, 1]));
    out.push(spec(`fingB2${k}`, `fingB${k}`, lm('fingB2', s), lm('fingBTip', s), [0, 0, 1]));
    out.push(spec(`thumb${k}`, `hand${k}`, lm('thumb', s), lm('thumbTip', s), [0, 1, 0]));

    // Hind limb.
    out.push(spec(`thigh${k}`, 'hips', lm('hip', s), lm('knee', s), [0, 0, 1]));
    out.push(spec(`shank${k}`, `thigh${k}`, lm('knee', s), lm('ankle', s), [0, 0, 1]));
    out.push(spec(`foot${k}`, `shank${k}`, lm('ankle', s), lm('ball', s), [0, 1, 0]));
    out.push(spec(`toes${k}`, `foot${k}`, lm('ball', s), lm('toeTip', s), [0, 1, 0]));
  }
  return out;
}

export function createSkeleton(): Skeleton {
  const specs = buildSpecs();
  const root = new THREE.Object3D();
  root.name = 'chimp-skeleton';
  root.matrixAutoUpdate = false; // stays at identity: matrixWorld == model space

  const bones: RigBone[] = [];
  const byName: Record<string, RigBone> = {};

  for (let i = 0; i < specs.length; i++) {
    const s = specs[i]!;
    const restQuat = new THREE.Quaternion();
    const hingeFlip = basisQuat(s.aim, s.bend, restQuat);

    const parent = s.parent ? byName[s.parent]! : null;
    const obj = new THREE.Object3D();
    obj.name = s.name;

    const restLocalPos = s.pos.clone();
    const restLocalQuat = restQuat.clone();
    if (parent) {
      restLocalPos.sub(parent.restPos).applyQuaternion(
        parent.restQuat.clone().invert()
      );
      restLocalQuat.premultiply(parent.restQuat.clone().invert());
      parent.obj.add(obj);
    } else {
      root.add(obj);
    }
    obj.position.copy(restLocalPos);
    obj.quaternion.copy(restLocalQuat);

    const bindInverse = new THREE.Matrix4()
      .compose(s.pos, restQuat, new THREE.Vector3(1, 1, 1))
      .invert();

    const bone: RigBone = {
      name: s.name,
      index: i,
      obj,
      parent,
      restLocalPos,
      restLocalQuat,
      restPos: s.pos.clone(),
      restQuat: restQuat.clone(),
      bindInverse,
      hingeFlip,
    };
    bones.push(bone);
    byName[s.name] = bone;
  }

  const skinMatrices = new Float32Array(bones.length * 16);
  const scratch = new THREE.Matrix4();

  function updateWorld(): void {
    root.updateMatrixWorld(true);
  }

  function writeSkinMatrices(): void {
    for (let i = 0; i < bones.length; i++) {
      const b = bones[i]!;
      scratch.multiplyMatrices(b.obj.matrixWorld, b.bindInverse);
      skinMatrices.set(scratch.elements, i * 16);
    }
  }

  updateWorld();
  writeSkinMatrices();

  return { root, bones, byName, skinMatrices, updateWorld, writeSkinMatrices };
}

/** Distance between two rest landmarks (a bone's rest length). */
export function restLength(a: string, b: string, side: Side = 1): number {
  return lm(a, side).distanceTo(lm(b, side));
}
