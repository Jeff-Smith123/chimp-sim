/**
 * Load an outside chimpanzee model and re-pose it onto THIS project's skeleton.
 *
 * WHY THIS EXISTS
 *
 * Every surface the chimp has had was generated from tables of numbers --
 * swept tubes, then subdivision cages. That approach has a ceiling and we hit
 * it: the shapes an animal needs (an orbit socket, a nostril wing, a scapula
 * standing proud of the ribs) take a sculptor an afternoon and take arithmetic
 * a very long time to approximate badly. So the surface now comes from a real
 * model and the code's job is to make it fit the rig we already have.
 *
 * WHAT HAS TO SURVIVE THE SWAP
 *
 * Everything except the surface. The locomotion, the IK, the foot lock, the
 * gait invariants in CLAUDE.md and the whole NPR pipeline are tied to THIS
 * skeleton -- 27 bones, in a rest pose that IS the knuckle-walk stance. Adopting
 * the model's own 66-joint Mixamo rig would mean re-tuning all of it. So the
 * model's skeleton is used once, at load, and then thrown away.
 *
 * THE RETARGET
 *
 * Source and game joint axes are incompatible. Segment endpoints and bend
 * planes define the alignment; palms/soles also match their width direction.
 * Dual quaternions blend the rigid transforms. A separate weighted axial
 * correction fits segment lengths without shrinking their cross-sections.
 * Extra spine and distal finger joints inherit their ancestor's transform,
 * preserving their offsets. The skull keeps its original proportions.
 * Runtime skinning and locomotion continue to use the existing game rig.
 */

import * as THREE from 'three';
import { GLTFLoader } from 'three/examples/jsm/loaders/GLTFLoader.js';
import { FBXLoader } from 'three/examples/jsm/loaders/FBXLoader.js';
import { createSkeleton, lm } from './skeleton';
type Weight = [string, number];

/**
 * Our bone <- the model's joint.
 *
 * The model is Mixamo-rigged, so the names are the standard ones and this is a
 * table rather than a guess. Source joints that are NOT named here (Spine1, the
 * ring and pinky fingers, the second and third phalanges, the *_End tips) are
 * resolved by walking UP the source hierarchy to the nearest joint that is --
 * so a pinky ends up on `hand`, which is exactly where it belongs on a rig that
 * has no pinky.
 *
 * Left maps to L. The MODEL is mirrored to suit, not the mapping -- see
 * MIRROR_X below for why swapping the names instead does not work.
 */
const BONE_MAP: Record<string, string> = {
  Hips: 'hips',
  Spine: 'lumbar',
  Spine2: 'thorax',
  Neck: 'neck',
  Head: 'head',
};
for (const [srcSide, k] of [
  ['Left', 'L'],
  ['Right', 'R'],
] as const) {
  BONE_MAP[`${srcSide}Shoulder`] = `clav${k}`;
  BONE_MAP[`${srcSide}Arm`] = `upper${k}`;
  BONE_MAP[`${srcSide}ForeArm`] = `fore${k}`;
  BONE_MAP[`${srcSide}Hand`] = `hand${k}`;
  BONE_MAP[`${srcSide}HandIndex1`] = `fingA${k}`;
  BONE_MAP[`${srcSide}HandIndex2`] = `fingA2${k}`;
  BONE_MAP[`${srcSide}HandMiddle1`] = `fingB${k}`;
  BONE_MAP[`${srcSide}HandMiddle2`] = `fingB2${k}`;
  BONE_MAP[`${srcSide}HandThumb1`] = `thumb${k}`;
  BONE_MAP[`${srcSide}UpLeg`] = `thigh${k}`;
  BONE_MAP[`${srcSide}Leg`] = `shank${k}`;
  BONE_MAP[`${srcSide}Foot`] = `foot${k}`;
  BONE_MAP[`${srcSide}ToeBase`] = `toes${k}`;
}

/** `mixamorig:LeftHandIndex1_016` -> `LeftHandIndex1`. */
function cleanJointName(raw: string): string {
  return raw.replace(/^mixamorig:?/i, '').replace(/_\d+$/, '');
}

/**
 * Which of OUR bones a source joint drives, walking up until one is mapped.
 * Returns null only for joints above the hips (the Sketchfab wrapper's
 * `_rootJoint`), which carry no vertices worth keeping.
 */
function resolveBone(node: THREE.Object3D): string | null {
  let n: THREE.Object3D | null = node;
  while (n) {
    const mapped = BONE_MAP[cleanJointName(n.name)];
    if (mapped) return mapped;
    n = n.parent;
  }
  // Above the hips there is only Sketchfab's `_rootJoint` wrapper. Anything
  // weighted to it belongs on the hips; returning null instead sent those
  // vertices to the fallback, which parks them AT the hip joint and drags every
  // triangle touching them clear across the animal.
  return 'hips';
}

export interface ImportedPart {
  /** Source material name, e.g. 'Body' or 'Eyes'. */
  material: string;
  /** Rest-pose positions in OUR model space, 3 per vertex. */
  positions: Float32Array;
  /** Per-vertex bone weights, already mapped onto our bone names. */
  weights: Weight[][];
  /** Triangle indices into this part's own vertices. */
  indices: Uint32Array;
  /** Per-vertex NPR bucket, derived from the binding + albedo. See VertexBucket. */
  buckets: VertexBucket[];
  /** Per-vertex UVs from the source geometry, null when the model has none. */
  uv: Float32Array | null;
  /**
   * Albedo colour sampled per vertex, as [r, g, b] bytes, null when the model
   * was loaded without an albedo map or has no UVs.
   */
  albedo: Float32Array | null;
}

/**
 * Which NPR bucket each vertex belongs in.
 *
 * WITH AN ALBEDO MAP the model's own paint decides: the chimp3 map is a real
 * chimpanzee colour sheet -- dark coat, darker-brown bare face, pure-black
 * eyes and mouth -- so a vertex is bucketed by what its texel says (see
 * classify()). That is the only exact record of where the eyes are; the old
 * generated head had to place them by hand.
 *
 * WITHOUT one, the BINDING is the fallback. A vertex dominated by a hand,
 * finger, thumb, foot or toe bone is on a hand or a foot, which on a chimp is
 * bare leather. A vertex dominated by the head bone is on the skull, and the
 * bare part of a skull is its front and lower portion -- the face -- with the
 * crown and nape furred. The face cut is expressed as FRACTIONS of the head's
 * own bounding box rather than as model-space planes, so it does not have to
 * be re-tuned if the model is swapped for a differently proportioned one.
 * That is the mistake the old generated head made: FACE_MASK held a dozen
 * absolute coordinates, every one of which was only correct for one skull.
 */
export type VertexBucket = 'fur' | 'skin' | 'hide' | 'flatDark';

/** Bones whose vertices are bare leather rather than coat. */
const HIDE_BONES = /^(hand|fing[AB]2?|thumb|foot|toes)[LR]$/;

/**
 * How far forward, as a fraction of the head's depth, bare skin begins.
 *
 * At 0.55 the bare patch reached back past the ear and the animal looked like
 * it was wearing a mask. The ear itself is bare on a chimp, but it is a small
 * shape a long way back, and including it means including the whole cheek.
 */
export const FACE_FRONT = 0.62;
/**
 * How far up the head, as a fraction of its height, bare skin stops.
 *
 * A chimp's face is bare only up to the BROW RIDGE; the forehead and crown
 * above it are haired. At 0.72 the bare patch ran over the top of the skull and
 * the head read as bald.
 */
export const FACE_TOP = 0.5;

/**
 * The albedo path's brow line, as a fraction of the head's height.
 *
 * chimp3's albedo paints the whole upper face -- brow ridge AND forehead --
 * the same bare-skin colour, so trusting it blindly extends the pale face
 * over the top of the skull and the head reads as bald (the old generated
 * head measured exactly this failure at FACE_TOP 0.72). A chimp's bare face
 * stops at the brow ridge. This skull's eyes sit at ~0.6 of its height, so
 * the cut at 0.63 keeps the brow ridge bare and puts the forehead back into
 * fur. It is a fraction of the model's own bounds, not an absolute
 * coordinate, so it survives a differently proportioned model.
 */
export const FACE_TOP_ALBEDO = 0.63;

export interface ImportedChimp {
  parts: ImportedPart[];
  /** Original paint sampled per fragment; owned by the rig when rendered. */
  albedoMap?: THREE.Texture;
  /** Uniform scale applied to the source, for diagnostics. */
  scale: number;
  /** Source joints that carried weight but resolved to no bone of ours. */
  unmappedJoints: string[];
  /**
   * How much each triangle's AREA changed between the model's own pose and
   * ours, as percentiles of the ratio.
   *
   * This is the tearing, measured. A retarget that rotates a shoulder 90
   * degrees drags the vertices on the outboard side of the joint a long way
   * while their neighbours on the torso stay put, and the triangles bridging
   * them stretch into spikes. A picture shows it; this number can fail. 1.0 is
   * a triangle that did not change size at all.
   */
  stretch: { p50: number; p90: number; p99: number; max: number; byRegion: Record<string, { n: number; p90: number; p99: number; max: number }> };
  /** Source pose and mean anatomical segment swing to our rest stance. */
  sourcePose: string;
  sourcePoseDeg: number;
}

/**
 * Distance hips -> head, which is the one measurement both skeletons agree on
 * the meaning of. Limb lengths deliberately differ (our forelimbs are longer
 * than our hind limbs by design), so scaling off a limb would bake our
 * proportion choices into the wrong place.
 */
function axialLength(hips: THREE.Vector3, head: THREE.Vector3): number {
  return hips.distanceTo(head);
}

/**
 * A single pixel of the model's albedo map, decoded in the browser.
 */
interface Albedo {
  /** RGBA bytes, width*height*4. */
  data: Uint8ClampedArray;
  width: number;
  height: number;
}

/**
 * Decode an albedo image. Uses the DOM (Image + canvas) because the loader
 * runs in the browser anyway and every decode path three.js has is built on
 * the same thing. Returns null when the image cannot be decoded, so a missing
 * or broken map degrades to the binding-based classification rather than
 * failing the whole chimp.
 */
async function loadAlbedo(url: string): Promise<Albedo | null> {
  try {
    const img = new Image();
    img.src = url;
    await img.decode();
    const c = document.createElement('canvas');
    c.width = img.width;
    c.height = img.height;
    const ctx = c.getContext('2d');
    if (!ctx) return null;
    ctx.drawImage(img, 0, 0);
    const { data } = ctx.getImageData(0, 0, img.width, img.height);
    return { data, width: img.width, height: img.height };
  } catch {
    return null;
  }
}

/**
 * Sample the albedo at a UV, nearest-neighbour. UV v=0 is the BOTTOM of the
 * image as authored, so the canvas row is (1 - v) * height.
 */
function sampleAlbedo(a: Albedo, u: number, v: number, out: [number, number, number]): void {
  const x = Math.max(0, Math.min(a.width - 1, Math.floor(u * a.width)));
  const y = Math.max(0, Math.min(a.height - 1, Math.floor((1 - v) * a.height)));
  const o = (y * a.width + x) * 4;
  out[0] = a.data[o]!;
  out[1] = a.data[o + 1]!;
  out[2] = a.data[o + 2]!;
}

/**
 * How much a sampled colour looks like bare skin rather than coat, in [0, 1].
 * A chimp's face is WARM -- red ahead of green ahead of blue -- at mid value.
 * Its coat is near-black and its hands/feet are dark leather, so a colour
 * with any real warmth at mid value is unambiguously face. The exact
 * thresholds were measured off chimp3's own albedo: its face island sits at
 * luminance 0.14-0.25 (an adult chimp's face is dark, not pink) with R - G
 * around 15-40, the coat below 0.12 luminance with R - G around 5-10. The
 * 0.14 gate is what keeps the forehead fur out of the face once the brow
 * line is applied.
 */
function skinness(r: number, g: number, b: number): number {
  const lum = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255;
  if (lum < 0.14 || lum > 0.62) return 0;
  const warm = Math.max(0, r - g) / 255;
  const chroma = (Math.max(r, g, b) - Math.min(r, g, b)) / 255;
  return Math.min(1, (warm * 6 + chroma * 2) * (1 - Math.abs(lum - 0.34) * 2.2));
}

/**
 * A face mark (eye, nostril, mouth line) is a pixel that is DARK on the face.
 * The coat is dark too, so darkness alone cannot separate them -- the mark
 * rule is only ever consulted for vertices inside the face box. On the coat
 * the same pixel value means fur; on the face it means an eye.
 *
 * Measured off chimp3's own albedo: the painted eyes sit at luminance 0.005
 * (pure black), the mouth and nostril lines around 0.05-0.08, and the face's
 * own darkest shading around 0.10-0.13. 0.08 sits between them. Raising it
 * to 0.14 (an earlier guess) swallowed the whole dark face and rendered it
 * as an unlit black mask.
 */
function isFaceMark(r: number, g: number, b: number): boolean {
  const lum = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255;
  return lum < 0.08;
}

/**
 * Per-vertex buckets.
 *
 * With an albedo map the bucket is decided by what the model's own painter
 * put there: pink is face, near-black inside the face box is a feature
 * (eyes, nostrils, mouth), near-black elsewhere is coat. The albedo knows
 * where the face actually is -- including the pale muzzle and the ears --
 * which the old FACE_FRONT/FACE_TOP position cuts never did; those were
 * tuned against one particular skull and silently wrong for any other.
 *
 * Without an albedo the binding + position cut is the fallback (and is what
 * the diagnostic probes run, which do not pass a texture).
 */
function classify(
  material: string,
  positions: Float32Array,
  weights: Weight[][],
  albedo?: Albedo | null,
  uv?: Float32Array | null
): VertexBucket[] {
  const n = positions.length / 3;
  if (/eye/i.test(material)) return new Array<VertexBucket>(n).fill('flatDark');

  const dominant: string[] = weights.map((ws) => {
    let best = '';
    let bw = -1;
    for (const [name, w] of ws) {
      if (w > bw) {
        bw = w;
        best = name;
      }
    }
    return best;
  });

  // The head's own bounds, so any face cut is relative to the skull we
  // actually got rather than to one particular set of model-space coordinates.
  let minY = Infinity, maxY = -Infinity, minZ = Infinity, maxZ = -Infinity;
  for (let i = 0; i < n; i++) {
    if (dominant[i] !== 'head') continue;
    minY = Math.min(minY, positions[i * 3 + 1]!);
    maxY = Math.max(maxY, positions[i * 3 + 1]!);
    minZ = Math.min(minZ, positions[i * 3 + 2]!);
    maxZ = Math.max(maxZ, positions[i * 3 + 2]!);
  }

  if (albedo && uv) {
    const px = new Float32Array(n * 3);
    // sampleAlbedo writes into the tuple it is given, so it must be a reusable
    // temp -- passing a fresh [..] literal each iteration writes into a
    // discarded array and every sample comes back black.
    const s: [number, number, number] = [0, 0, 0];
    for (let i = 0; i < n; i++) {
      sampleAlbedo(albedo, uv[i * 2]!, uv[i * 2 + 1]!, s);
      px[i * 3] = s[0];
      px[i * 3 + 1] = s[1];
      px[i * 3 + 2] = s[2];
    }
    // The brow line: chimp3's albedo paints the forehead as bare skin, and
    // trusting it would run the pale face over the skull (FACE_TOP_ALBEDO).
    const yCut = minY + (maxY - minY) * FACE_TOP_ALBEDO;
    // The face box: bounding box of the head-bone vertices whose albedo reads
    // as skin, expanded so the marks around its edge (the eyes sit at the top
    // of the face, just under the brow) are inside it.
    let bx0 = Infinity, by0 = Infinity, bz0 = Infinity, bx1 = -Infinity, by1 = -Infinity, bz1 = -Infinity;
    for (let i = 0; i < n; i++) {
      if (dominant[i] !== 'head') continue;
      if (positions[i * 3 + 1]! >= yCut) continue;
      if (skinness(px[i * 3]!, px[i * 3 + 1]!, px[i * 3 + 2]!) < 0.5) continue;
      bx0 = Math.min(bx0, positions[i * 3]!);
      by0 = Math.min(by0, positions[i * 3 + 1]!);
      bz0 = Math.min(bz0, positions[i * 3 + 2]!);
      bx1 = Math.max(bx1, positions[i * 3]!);
      by1 = Math.max(by1, positions[i * 3 + 1]!);
      bz1 = Math.max(bz1, positions[i * 3 + 2]!);
    }
    // Margin as a fraction of the head's own span: the eyes sit just above
    // the pink cheeks, and without the margin they fall outside the box and
    // stay coat. 18% was too much -- it reached the ring of dark coat around
    // the face and every coat vertex in it became a mark, so the whole face
    // rendered unlit. 6% keeps the eyes (which sit at the top edge of the
    // pink region, under the brow) while leaving the coat ring outside.
    const m = 0.06 * Math.max(1e-6, Math.max(maxY - minY, maxZ - minZ));
    const faceBox: readonly [number, number, number, number, number, number] | null =
      bx0 < Infinity ? [bx0 - m, by0 - m, bz0 - m, bx1 + m, by1 + m, bz1 + m] : null;

    return dominant.map((bone, i) => {
      if (HIDE_BONES.test(bone)) return 'hide';
      if (bone !== 'head' || !faceBox) return 'fur';
      const x = positions[i * 3]!, y = positions[i * 3 + 1]!, z = positions[i * 3 + 2]!;
      if (y >= yCut || x < faceBox[0] || x > faceBox[3] || y < faceBox[1] || y > faceBox[4] || z < faceBox[2] || z > faceBox[5]) {
        return 'fur';
      }
      const r = px[i * 3]!, g = px[i * 3 + 1]!, b = px[i * 3 + 2]!;
      if (isFaceMark(r, g, b)) return 'flatDark';
      return 'skin';
    });
  }

  const zCut = minZ + (maxZ - minZ) * FACE_FRONT;
  const yCut = minY + (maxY - minY) * FACE_TOP;

  return dominant.map((bone, i) => {
    if (HIDE_BONES.test(bone)) return 'hide';
    if (bone === 'head' && positions[i * 3 + 2]! > zCut && positions[i * 3 + 1]! < yCut) {
      return 'skin';
    }
    return 'fur';
  });
}

/**
 * Dual-quaternion blend of rigid transforms.
 *
 * WHY NOT JUST AVERAGE THE MATRICES. Linear blend skinning averages the
 * transforms componentwise, and the componentwise average of two rotations is
 * not a rotation -- it is a shrunken one. The error grows with the angle
 * between them and it is zero only when they agree. Retargeting rotates a
 * shoulder about 90 degrees to get from the model's T-pose to our knuckle-walk
 * stance, which is the worst case, so every vertex blended between `clav` and
 * `upper` was pulled toward the bone axis and the arm root sank inside the
 * chest. Same at the hip, where the leg swings forward into its flexed stance.
 *
 * A dual quaternion represents a rigid transform as a rotation plus a
 * translation carried in its dual part, and blending them interpolates the
 * ROTATION rather than the matrix entries. Volume is preserved. This is the
 * standard fix and it is the reason DQS exists.
 *
 * Both load-time retargeting and imported runtime skinning use it. Runtime
 * caches each bone's rigid transform once per frame; generated geometry
 * retains its existing linear skinner.
 */
export class DualQuat {
  readonly real = new THREE.Quaternion(0, 0, 0, 0);
  readonly dual = new THREE.Quaternion(0, 0, 0, 0);

  reset(): void {
    this.real.set(0, 0, 0, 0);
    this.dual.set(0, 0, 0, 0);
  }

  /** Accumulate `m` (rigid) with weight `w`. */
  addMatrix(m: THREE.Matrix4, w: number, pos: THREE.Vector3, quat: THREE.Quaternion, sc: THREE.Vector3): void {
    m.decompose(pos, quat, sc);
    this.addRigid(pos, quat, w);
  }

  /** Blend a pre-decomposed rigid transform; runtime skinning caches these. */
  addRigid(pos: THREE.Vector3, quat: THREE.Quaternion, w: number): void {
    // Antipodality: q and -q are the same rotation but blend to zero. Flip any
    // that oppose the first one accumulated.
    const dot =
      this.real.x * quat.x + this.real.y * quat.y + this.real.z * quat.z + this.real.w * quat.w;
    const sgn = dot < 0 ? -1 : 1;
    const k = w * sgn;
    this.real.x += quat.x * k;
    this.real.y += quat.y * k;
    this.real.z += quat.z * k;
    this.real.w += quat.w * k;
    // dual = 0.5 * (0, t) * q
    const dx = 0.5 * (pos.x * quat.w + pos.y * quat.z - pos.z * quat.y);
    const dy = 0.5 * (-pos.x * quat.z + pos.y * quat.w + pos.z * quat.x);
    const dz = 0.5 * (pos.x * quat.y - pos.y * quat.x + pos.z * quat.w);
    const dw = 0.5 * (-pos.x * quat.x - pos.y * quat.y - pos.z * quat.z);
    this.dual.x += dx * k;
    this.dual.y += dy * k;
    this.dual.z += dz * k;
    this.dual.w += dw * k;
  }

  /** Apply the accumulated blend to `p`, in place. Returns false if degenerate. */
  applyTo(p: THREE.Vector3): boolean {
    const r = this.real;
    const len = Math.sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
    if (len < 1e-9) return false;
    const inv = 1 / len;
    const rx = r.x * inv, ry = r.y * inv, rz = r.z * inv, rw = r.w * inv;
    const dx = this.dual.x * inv, dy = this.dual.y * inv, dz = this.dual.z * inv, dw = this.dual.w * inv;

    // Rotate p by the real part.
    const ix = rw * p.x + ry * p.z - rz * p.y;
    const iy = rw * p.y + rz * p.x - rx * p.z;
    const iz = rw * p.z + rx * p.y - ry * p.x;
    const iw = -rx * p.x - ry * p.y - rz * p.z;
    const px = ix * rw + iw * -rx + iy * -rz - iz * -ry;
    const py = iy * rw + iw * -ry + iz * -rx - ix * -rz;
    const pz = iz * rw + iw * -rz + ix * -ry - iy * -rx;

    // Translation = 2 * (dual * conjugate(real)), vector part.
    const tx = 2 * (dw * -rx + dx * rw + dy * -rz - dz * -ry);
    const ty = 2 * (dw * -ry + dy * rw + dz * -rx - dx * -rz);
    const tz = 2 * (dw * -rz + dz * rw + dx * -ry - dy * -rx);

    p.set(px + tx, py + ty, pz + tz);
    return true;
  }
}

/**
 * Diagnostic: where each mapped source joint sits once scaled into our units,
 * against where our corresponding bone rests. Used by capture/probeImport.mjs.
 *
 * This is the measurement that says whether the two skeletons are the same
 * SHAPE, as opposed to whether the blending is any good. They are separate
 * failures with the same symptom.
 */
export async function jointComparison(
  url: string
): Promise<{ bone: string; ours: number[]; theirs: number[]; delta: number }[]> {
  const gltf = await new GLTFLoader().loadAsync(url);
  gltf.scene.updateMatrixWorld(true);
  let src: THREE.SkinnedMesh | null = null;
  gltf.scene.traverse((o) => {
    if (!src && (o as THREE.SkinnedMesh).isSkinnedMesh) src = o as THREE.SkinnedMesh;
  });
  if (!src) throw new Error('importedChimp: no skinned mesh');
  const mesh: THREE.SkinnedMesh = src;

  const skeleton = createSkeleton();
  const ourPos = new Map<string, THREE.Vector3>();
  for (const b of skeleton.bones) ourPos.set(b.name, b.restPos.clone());

  const world = mesh.skeleton.boneInverses.map((m) => new THREE.Vector3().setFromMatrixPosition(m.clone().invert()));
  const names = mesh.skeleton.bones.map((b) => cleanJointName(b.name));
  const hips = names.indexOf('Hips');
  const head = names.indexOf('Head');
  const scale = ourPos.get('hips')!.distanceTo(ourPos.get('head')!) / world[hips]!.distanceTo(world[head]!);

  // Both skeletons are compared RELATIVE TO THE HIPS: absolute positions differ
  // by wherever each rig put its origin, which is not a shape difference.
  const srcHips = world[hips]!.clone().multiplyScalar(scale);
  const ourHips = ourPos.get('hips')!;
  const out: { bone: string; ours: number[]; theirs: number[]; delta: number }[] = [];
  const r = (v: THREE.Vector3) => [+v.x.toFixed(3), +v.y.toFixed(3), +v.z.toFixed(3)];
  for (let i = 0; i < names.length; i++) {
    const ourName = BONE_MAP[names[i]!];
    if (!ourName) continue;
    const o = ourPos.get(ourName);
    if (!o) continue;
    const theirs = world[i]!.clone().multiplyScalar(scale).sub(srcHips).add(ourHips);
    out.push({ bone: ourName, ours: r(o), theirs: r(theirs), delta: +o.distanceTo(theirs).toFixed(3) });
  }
  return out.sort((a, b) => b.delta - a.delta);
}

export async function retargetReport(url: string): Promise<{
  derivedLandmarks: Record<string, number[]>;
  boneLengths: { bone: string; ours: number; theirs: number; ratio: number }[];
  bindRotation: { bone: string; deg: number }[];
  bestPose: { source: string; meanDeg: number; maxDeg: number }[];
}> {
  const gltf = await loadScene(url);
  gltf.scene.updateMatrixWorld(true);
  let found: THREE.SkinnedMesh | null = null;
  gltf.scene.traverse((o) => {
    if (!found && (o as THREE.SkinnedMesh).isSkinnedMesh) found = o as THREE.SkinnedMesh;
  });
  if (!found) throw new Error('importedChimp: no skinned mesh');
  const mesh: THREE.SkinnedMesh = found;

  const skeleton = createSkeleton();
  const ourBone = new Map<string, (typeof skeleton.bones)[number]>();
  for (const b of skeleton.bones) ourBone.set(b.name, b);

  const names = mesh.skeleton.bones.map((b) => cleanJointName(b.name));
  const bindMats = mesh.skeleton.boneInverses.map((m) => m.clone().invert());
  const bindPos = bindMats.map((m) => new THREE.Vector3().setFromMatrixPosition(m));
  const bindQuat = bindMats.map((m) => {
    const p = new THREE.Vector3(), q = new THREE.Quaternion(), sc = new THREE.Vector3();
    m.decompose(p, q, sc);
    return q;
  });

  const hips = names.indexOf('Hips');
  const head = names.indexOf('Head');
  const scale =
    ourBone.get('hips')!.restPos.distanceTo(ourBone.get('head')!.restPos) /
    bindPos[hips]!.distanceTo(bindPos[head]!);

  // --- derived landmarks: parent-relative offset, rotated into our frame ---
  const parentOf = new Map<number, number>();
  mesh.skeleton.bones.forEach((b, i) => {
    const pi = mesh.skeleton.bones.indexOf(b.parent as THREE.Bone);
    if (pi >= 0) parentOf.set(i, pi);
  });
  const derived: Record<string, number[]> = {};
  for (let i = 0; i < names.length; i++) {
    const ourName = BONE_MAP[names[i]!];
    if (!ourName) continue;
    // Walk up to the nearest source joint that maps to one of OUR bones.
    let pi = parentOf.get(i);
    while (pi !== undefined && !BONE_MAP[names[pi]!]) pi = parentOf.get(pi);
    if (pi === undefined) continue;
    const ourParent = ourBone.get(BONE_MAP[names[pi]!]!);
    const ourSelf = ourBone.get(ourName);
    if (!ourParent || !ourSelf) continue;
    // Offset in the SOURCE parent's frame, scaled, then re-expressed in ours.
    const off = bindPos[i]!.clone().sub(bindPos[pi]!).multiplyScalar(scale);
    off.applyQuaternion(bindQuat[pi]!.clone().invert());
    off.applyQuaternion(ourParent.restQuat);
    const p = ourParent.restPos.clone().add(off);
    derived[ourName] = [+p.x.toFixed(3), +p.y.toFixed(3), +p.z.toFixed(3)];
  }

  // --- bone LENGTHS: ours against the model's, scaled ---
  // If our bone is longer than the model's, the retarget pins the model's
  // flesh at both ends of a longer span and stretches everything between. That
  // is a tear no blending scheme can avoid.
  const lengths: { bone: string; ours: number; theirs: number; ratio: number }[] = [];
  for (let i = 0; i < names.length; i++) {
    const ourName = BONE_MAP[names[i]!];
    const ours = ourName ? ourBone.get(ourName) : undefined;
    if (!ours) continue;
    const kids = mesh.skeleton.bones
      .map((b, k) => (b.parent === mesh.skeleton.bones[i] ? k : -1))
      .filter((k) => k >= 0);
    if (kids.length === 0) continue;
    const theirLen = bindPos[i]!.distanceTo(bindPos[kids[0]!]!) * scale;
    // Our bone's length is the distance to its own child in the rest pose.
    const child = skeleton.bones.find((b) => b.parent === ours);
    if (!child) continue;
    const ourLen = ours.restPos.distanceTo(child.restPos);
    if (ourLen < 1e-6 || theirLen < 1e-6) continue;
    lengths.push({
      bone: ourName!,
      ours: +ourLen.toFixed(3),
      theirs: +theirLen.toFixed(3),
      ratio: +(ourLen / theirLen).toFixed(2),
    });
  }
  lengths.sort((a, b) => Math.abs(b.ratio - 1) - Math.abs(a.ratio - 1));

  // --- rotation each joint must undergo, bind pose vs our rest ---
  const angleAt = (quats: THREE.Quaternion[]): { bone: string; deg: number }[] => {
    const out: { bone: string; deg: number }[] = [];
    for (let i = 0; i < names.length; i++) {
      const ourName = BONE_MAP[names[i]!];
      const ours = ourName ? ourBone.get(ourName) : undefined;
      if (!ours) continue;
      const rel = ours.restQuat.clone().multiply(quats[i]!.clone().invert());
      out.push({ bone: ourName!, deg: +((2 * Math.acos(Math.min(1, Math.abs(rel.w))) * 180) / Math.PI).toFixed(1) });
    }
    return out.sort((a, b) => b.deg - a.deg);
  };
  const bindRotation = angleAt(bindQuat);

  // --- is any frame of the idle animation closer to our stance? ---
  const bestPose: { source: string; meanDeg: number; maxDeg: number }[] = [];
  const summarise = (label: string, list: { bone: string; deg: number }[]) => {
    const mean = list.reduce((n, x) => n + x.deg, 0) / Math.max(1, list.length);
    bestPose.push({ source: label, meanDeg: +mean.toFixed(1), maxDeg: list[0]?.deg ?? 0 });
  };
  summarise('bind', bindRotation);

  if (gltf.animations.length > 0) {
    const clip = gltf.animations[0]!;
    const mixer = new THREE.AnimationMixer(gltf.scene);
    const action = mixer.clipAction(clip);
    action.play();
    const STEPS = 12;
    for (let k = 0; k < STEPS; k++) {
      const t = (k / STEPS) * clip.duration;
      mixer.setTime(t);
      gltf.scene.updateMatrixWorld(true);
      const posed = mesh.skeleton.bones.map((b) => {
        const p = new THREE.Vector3(), q = new THREE.Quaternion(), sc = new THREE.Vector3();
        b.matrixWorld.decompose(p, q, sc);
        return q;
      });
      summarise(`${clip.name}@${t.toFixed(2)}s`, angleAt(posed));
    }
  }
  bestPose.sort((a, b) => a.meanDeg - b.meanDeg);
  return { derivedLandmarks: derived, boneLengths: lengths, bindRotation, bestPose };
}

/**
 * Triangle-area ratio, retargeted against source. See ImportedChimp.stretch.
 *
 * Also splits the ratios by REGION so the limbs can be judged separately: a
 * triangle is assigned to the joint whose two bones appear among its corners'
 * dominant bones (the blend zone where the big rotation lives), or to the
 * single bone's shaft when all three corners agree. This is what says whether
 * a change helped the shoulder or just moved the tearing to the elbow.
 */
function stretchStats(
  parts: readonly ImportedPart[],
  srcPos: readonly Float32Array[]
): { p50: number; p90: number; p99: number; max: number; byRegion: Record<string, { n: number; p90: number; p99: number; max: number }> } {
  const area = (P: Float32Array | ArrayLike<number>, a: number, b: number, c: number): number => {
    const ax = P[a * 3]!, ay = P[a * 3 + 1]!, az = P[a * 3 + 2]!;
    const ux = P[b * 3]! - ax, uy = P[b * 3 + 1]! - ay, uz = P[b * 3 + 2]! - az;
    const vx = P[c * 3]! - ax, vy = P[c * 3 + 1]! - ay, vz = P[c * 3 + 2]! - az;
    return 0.5 * Math.hypot(uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx);
  };
  /** Dominant bone name of a vertex, from its weights. */
  const dominant = (part: ImportedPart, v: number): string => {
    let best = '';
    let bw = -1;
    for (const [name, w] of part.weights[v]!) {
      if (w > bw) {
        bw = w;
        best = name;
      }
    }
    return best;
  };
  const ratios: number[] = [];
  const regions: Record<string, number[]> = {};
  parts.forEach((part, pi) => {
    const before = srcPos[pi];
    if (!before) return;
    for (let t = 0; t + 2 < part.indices.length; t += 3) {
      const a = part.indices[t]!, b = part.indices[t + 1]!, c = part.indices[t + 2]!;
      const s0 = area(before, a, b, c);
      if (s0 < 1e-12) continue;
      const ratio = area(part.positions, a, b, c) / s0;
      ratios.push(ratio);
      // Region from the corners' dominant bones.
      const bones = [...new Set([dominant(part, a), dominant(part, b), dominant(part, c)])];
      const JOINTS: [string, string, string][] = [
        ['shoulder', 'clav', 'upper'],
        ['elbow', 'upper', 'fore'],
        ['wrist', 'fore', 'hand'],
        ['hip', 'hips', 'thigh'],
        ['knee', 'thigh', 'shank'],
        ['ankle', 'shank', 'foot'],
      ];
      let region = 'shaft';
      for (const [name, b1, b2] of JOINTS) {
        if (bones.some((bn) => bn.startsWith(b1)) && bones.some((bn) => bn.startsWith(b2))) {
          region = name;
          break;
        }
      }
      (regions[region] ??= []).push(ratio);
      if (region === 'shaft') (regions[`shaft:${bones.join('+')}`] ??= []).push(ratio);
    }
  });
  const q = (arr: number[], f: number) => {
    const s = [...arr].sort((x, y) => x - y);
    return s.length ? +s[Math.min(s.length - 1, Math.floor(s.length * f))]!.toFixed(3) : 0;
  };
  const byRegion: Record<string, { n: number; p90: number; p99: number; max: number }> = {};
  for (const [name, arr] of Object.entries(regions)) {
    byRegion[name] = { n: arr.length, p90: q(arr, 0.9), p99: q(arr, 0.99), max: +arr.reduce((m, x) => Math.max(m, x), 0).toFixed(3) };
  }
  if (ratios.length === 0) return { p50: 1, p90: 1, p99: 1, max: 1, byRegion };
  return { p50: q(ratios, 0.5), p90: q(ratios, 0.9), p99: q(ratios, 0.99), max: q(ratios, 1), byRegion };
}

/**
 * Load a rigged model, whatever container it arrived in.
 *
 * glTF and FBX carry the same three things this file needs -- a skinned mesh, a
 * skeleton with inverse bind matrices, and animation clips -- so everything
 * downstream is identical and only the loader differs. FBX matters because it
 * is what Mixamo hands back: both its auto-rigger and its animation library
 * export FBX and nothing else, and the auto-rigger is the only practical way to
 * put a skeleton on an unrigged mesh like assets/chimp3.obj.
 *
 * OBJ is deliberately NOT accepted. It cannot carry a skeleton or weights, and
 * binding one by proximity needs the mesh and the skeleton to be in the same
 * pose -- an OBJ arrives T-posed and our rest pose is a knuckle-walk stance, so
 * the horizontal arms would bind to whichever bone is nearest, which is the
 * torso. Posing it first requires a rig. Rig it, then bring it here.
 */
async function loadScene(
  url: string
): Promise<{ scene: THREE.Object3D; animations: THREE.AnimationClip[] }> {
  if (/\.fbx$/i.test(url)) {
    const group = await new FBXLoader().loadAsync(url);
    return { scene: group, animations: group.animations ?? [] };
  }
  if (/\.(glb|gltf)$/i.test(url)) {
    const gltf = await new GLTFLoader().loadAsync(url);
    return { scene: gltf.scene, animations: gltf.animations ?? [] };
  }
  throw new Error(`importedChimp: ${url} is not a rigged model container (.glb, .gltf or .fbx)`);
}

/**
 * Per-vertex albedo samples, kept on the part for diagnostics (probeImport
 * reports the colour ranges per bucket so a classification change can be
 * checked against the texture without rendering). Null when the model has no
 * UVs or no albedo was given.
 */
function samplePartAlbedo(
  albedo: Albedo | null,
  uv: Float32Array,
  n: number
): Float32Array | null {
  if (!albedo) return null;
  const out = new Float32Array(n * 3);
  const c: [number, number, number] = [0, 0, 0];
  for (let i = 0; i < n; i++) {
    sampleAlbedo(albedo, uv[i * 2]!, uv[i * 2 + 1]!, c);
    out[i * 3] = c[0];
    out[i * 3 + 1] = c[1];
    out[i * 3 + 2] = c[2];
  }
  return out;
}

export async function loadImportedChimp(url: string, albedoUrl?: string): Promise<ImportedChimp> {
  const gltf = await loadScene(url);
  return retargetChimp(gltf, url, albedoUrl);
}

// Offline Unreal authoring uses the identical mapping with a local FBX buffer.
export async function retargetChimp(
  gltf: { scene: THREE.Object3D; animations: THREE.AnimationClip[] },
  url: string,
  albedoUrl?: string
): Promise<ImportedChimp> {
  gltf.scene.updateMatrixWorld(true);

  const skinned: THREE.SkinnedMesh[] = [];
  gltf.scene.traverse((o) => {
    if ((o as THREE.SkinnedMesh).isSkinnedMesh) skinned.push(o as THREE.SkinnedMesh);
  });
  if (skinned.length === 0) throw new Error(`importedChimp: no skinned mesh in ${url}`);

  // Our rest pose, as world matrices per bone.
  const skeleton = createSkeleton();
  const ourRestQuat = new Map<string, THREE.Quaternion>();
  const ourPos = new Map<string, THREE.Vector3>();
  for (const b of skeleton.bones) {
    ourRestQuat.set(b.name, b.restQuat.clone());
    ourPos.set(b.name, b.restPos.clone());
  }

  // Source bind pose, as world matrices per joint. boneInverses is the glTF
  // inverseBindMatrix, so its inverse IS the joint's world matrix at bind --
  // no need to trust the scene graph's current pose, which may be sitting on
  // frame 0 of an idle animation rather than on the bind pose.
  //
  // THE SCALE HAS TO COME OUT OF THEM. Sketchfab wraps its exports in a node
  // carrying a large uniform scale, so every joint's world matrix carries it
  // too and every inverse bind carries its reciprocal. In normal skinning those
  // two cancel (boneMatrix = boneWorld * inverseBind) and nobody notices. Here
  // only the inverse bind is used, so the scale does not cancel and the model
  // arrives 9000 units across. Stripping scale leaves a rigid frame, which is
  // all a retarget wants: a position and an orientation to hang our bone on.
  const src = skinned[0]!;

  // THE SOURCE POSE IS NOT THE BIND POSE.
  //
  // Retargeting rotates each joint from wherever the source has it to wherever
  // our bone rests, and the surface tears in proportion to that angle: the
  // vertices bridging a joint get blended between one transform that moves a
  // long way and another that barely moves, and no blend of rigid transforms
  // keeps a triangle's shape through 90 degrees. The bind pose is a T-pose --
  // arms horizontal, legs straight -- and ours is a knuckle-walk stance, so the
  // shoulders and hips were being asked for close to the worst case. That is
  // the armpit tear and the notch behind the rump.
  //
  // The model ships an idle animation, and an idle chimp stands much closer to
  // our stance than a T-pose does. Every frame of it is a legitimate pose of
  // the source rig, produced by the artist's own weights, so any of them can
  // serve as the reference. This picks whichever frame needs the least rotation
  // to reach our rest pose, measured as the mean over all mapped joints, and
  // retargets from there instead. Nothing else in the pipeline changes.
  const restQuatOf = new Map<string, THREE.Quaternion>();
  for (const b of skeleton.bones) restQuatOf.set(b.name, b.restQuat);
  const jointNames = src.skeleton.bones.map((b) => cleanJointName(b.name));
  const nextJoint: Record<string, string> = {
    Hips: 'Spine', Spine: 'Spine2', Spine2: 'Neck', Neck: 'Head', Head: 'HeadTop_End',
  };
  for (const side of ['Left', 'Right']) {
    for (const [a, b] of [
      ['Shoulder', 'Arm'], ['Arm', 'ForeArm'], ['ForeArm', 'Hand'],
      ['Hand', 'HandMiddle1'], ['HandIndex1', 'HandIndex2'],
      ['HandIndex2', 'HandIndex4'], ['HandMiddle1', 'HandMiddle2'],
      ['HandMiddle2', 'HandMiddle4'], ['HandThumb1', 'HandThumb4'],
      ['UpLeg', 'Leg'], ['Leg', 'Foot'], ['Foot', 'ToeBase'], ['ToeBase', 'Toe_End'],
    ]) nextJoint[side + a] = side + b;
  }

  // `world` keeps the FULL matrix, scale included; `pos`/`quat` are its rigid
  // part. Both are needed and for different reasons: the skinning matrix that
  // moves a vertex into the pose must carry the Sketchfab wrapper's scale so it
  // cancels against boneInverses, while the retarget frames must NOT, because a
  // frame with scale in it is not a rigid transform and cannot be blended as a
  // dual quaternion. Recomposing the skinning matrix without the scale is what
  // produced a chimpanzee 29,000 units across.
  const frameOf = (): { world: THREE.Matrix4[]; pos: THREE.Vector3[]; quat: THREE.Quaternion[] } => {
    const world: THREE.Matrix4[] = [];
    const pos: THREE.Vector3[] = [];
    const quat: THREE.Quaternion[] = [];
    const sc = new THREE.Vector3();
    for (const b of src.skeleton.bones) {
      const p = new THREE.Vector3();
      const q = new THREE.Quaternion();
      b.matrixWorld.decompose(p, q, sc);
      world.push(b.matrixWorld.clone());
      pos.push(p);
      quat.push(q);
    }
    return { world, pos, quat };
  };
  /** Mean segment swing, excluding the incompatible joint-axis conventions. */
  const poseCost = (positions: readonly THREE.Vector3[]): number => {
    let total = 0;
    let n = 0;
    for (let i = 0; i < jointNames.length; i++) {
      const ours = restQuatOf.get(BONE_MAP[jointNames[i]!] ?? '');
      const child = jointNames.indexOf(nextJoint[jointNames[i]!] ?? '');
      if (!ours || child < 0) continue;
      const aim = positions[child]!.clone().sub(positions[i]!);
      aim.x = -aim.x;
      aim.normalize();
      const target = new THREE.Vector3(0, 1, 0).applyQuaternion(ours);
      total += Math.acos(THREE.MathUtils.clamp(aim.dot(target), -1, 1));
      n++;
    }
    return n > 0 ? total / n : Infinity;
  };

  // The bind pose, as the baseline to beat.
  const bindFrames = {
    world: src.skeleton.boneInverses.map((m) => m.clone().invert()),
    pos: src.skeleton.boneInverses.map((m) => new THREE.Vector3().setFromMatrixPosition(m.clone().invert())),
    quat: src.skeleton.boneInverses.map((m) => {
      const p = new THREE.Vector3(), q = new THREE.Quaternion(), sc = new THREE.Vector3();
      m.clone().invert().decompose(p, q, sc);
      return q;
    }),
  };
  let bestCost = poseCost(bindFrames.pos);
  let bestLabel = 'bind';
  const POSE_SAMPLES = 24;
  if (gltf.animations.length > 0) {
    const clip = gltf.animations[0]!;
    const mixer = new THREE.AnimationMixer(gltf.scene);
    mixer.clipAction(clip).play();
    for (let k = 0; k < POSE_SAMPLES; k++) {
      const t = (k / POSE_SAMPLES) * clip.duration;
      mixer.setTime(t);
      gltf.scene.updateMatrixWorld(true);
      const f = frameOf();
      const cost = poseCost(f.pos);
      if (cost < bestCost) {
        bestCost = cost;
        bestLabel = `${clip.name}@${t.toFixed(2)}s`;
      }
    }
    // Leave the skeleton standing in the chosen pose: the vertices are read
    // from it below.
    if (bestLabel !== 'bind') {
      const t = parseFloat(bestLabel.slice(bestLabel.indexOf('@') + 1));
      mixer.setTime(t);
      gltf.scene.updateMatrixWorld(true);
    }
  }
  const sourcePose = bestLabel;
  const sourcePoseCostDeg = +((bestCost * 180) / Math.PI).toFixed(1);

  // Restore the bind pose if it won selection; the mixer otherwise remains
  // on the last sampled frame. Wrapper transforms are included in the inverse.
  if (bestLabel === 'bind') {
    const bindWorlds = src.skeleton.boneInverses.map((m) => m.clone().invert());
    const _bp = new THREE.Vector3();
    const _bq = new THREE.Quaternion();
    const _bs = new THREE.Vector3();
    const _pp = new THREE.Vector3();
    const _pq = new THREE.Quaternion();
    const _ps = new THREE.Vector3();
    for (let i = 0; i < src.skeleton.bones.length; i++) {
      bindWorlds[i]!.decompose(_bp, _bq, _bs);
      const parent = src.skeleton.bones[i]!.parent;
      if (parent) {
        const pi = src.skeleton.bones.indexOf(parent as THREE.Bone);
        const parentWorld = pi >= 0 ? bindWorlds[pi]! : parent.matrixWorld;
        parentWorld.decompose(_pp, _pq, _ps);
        src.skeleton.bones[i]!.position.copy(_bp.clone().applyMatrix4(parentWorld.clone().invert()));
        src.skeleton.bones[i]!.quaternion.copy(_pq.clone().invert().multiply(_bq));
      } else {
        src.skeleton.bones[i]!.position.copy(_bp);
        src.skeleton.bones[i]!.quaternion.copy(_bq);
      }
    }
    gltf.scene.updateMatrixWorld(true);
  }

  // The artist's source pose is also the reference for deformation metrics.
  const chosenFrames = frameOf();

  // Bone depth, so the step below always processes parents before children
  // (the loaders do not guarantee the bones array order).
  const depthOf = new Int32Array(src.skeleton.bones.length);
  const order: number[] = [];
  for (let i = 0; i < src.skeleton.bones.length; i++) {
    let parent = src.skeleton.bones[i]!.parent;
    while (parent) {
      depthOf[i] = depthOf[i]! + 1;
      parent = parent.parent;
    }
    order.push(i);
  }
  order.sort((a, b) => depthOf[a]! - depthOf[b]!);

  // Source skinning matrices, including the wrapper scale that cancels the
  // inverse bind's scale. Anatomical retarget frames below are rigid.
  const toPose: THREE.Matrix4[] = src.skeleton.bones.map((_, i) =>
    chosenFrames.world[i]!.clone().multiply(src.skeleton.boneInverses[i]!)
  );

  const bindPos: THREE.Vector3[] = chosenFrames.pos.map((p) => new THREE.Vector3(-p.x, p.y, p.z));
  // FBX skin clusters can omit unweighted tip bones from skeleton.bones.
  // They still define the full finger/thumb length in the scene graph.
  const sourcePoints = new Map<string, THREE.Vector3>();
  gltf.scene.traverse(b => {
    if (!(b as THREE.Bone).isBone) return;
    const p = new THREE.Vector3().setFromMatrixPosition(b.matrixWorld);
    p.x = -p.x;
    sourcePoints.set(cleanJointName(b.name), p);
  });
  const jointName = jointNames;

  const findJoint = (name: string): number => jointName.indexOf(name);
  const srcHips = findJoint('Hips');
  const srcHead = findJoint('Head');
  if (srcHips < 0 || srcHead < 0) throw new Error('importedChimp: model has no Hips/Head joint');

  const srcAxial = axialLength(bindPos[srcHips]!, bindPos[srcHead]!);
  const ourAxial = axialLength(ourPos.get('hips')!, ourPos.get('head')!);
  const scale = ourAxial / srcAxial;

  // MIRROR_X. The model is reflected across the YZ plane on the way in.
  //
  // glTF is right-handed with +Y up and characters facing +Z, so a character's
  // own LEFT is at +X. This project's skeleton declares the opposite -- "+X is
  // the chimp's RIGHT ... at heading 0, facing +Z" (skeleton.ts) -- and the
  // controller's `right = (cos h, -sin h)` is built on it. Both conventions are
  // self-consistent; they disagree, and something has to reconcile them.
  //
  // Swapping the NAMES instead (Mixamo Left -> our R) puts the limbs on the
  // correct sides and is still wrong, because it maps a LEFT bone's frame onto
  // a RIGHT bone's frame, and that mapping contains a reflection. A reflection
  // cannot be expressed as a rotation, so it comes out as a half-turn ROLL
  // about the limb: retargetReport() measured 179.8 degrees at the shank and
  // 179.1 at the thigh. The flesh is installed back to front -- the knee bulges
  // the wrong way, the arm looks broken at the elbow, and the surface shears
  // against its neighbours where the roll changes. That is the tearing.
  //
  // Reflecting the model itself makes the two rigs agree, and then a bone maps
  // to a bone of the same side with no reflection left over. Positions negate
  // in x; a rotation (x, y, z, w) conjugated by that reflection becomes
  // (x, -y, -z, w); and triangle winding has to be reversed, because a
  // reflection flips orientation and every face would otherwise be inside out.
  const unmapped = new Set<string>();
  // Joint frames are rig-specific. Align anatomical segments instead of
  // copying their axes (which introduced half-turns at the hips and knees).
  const retarget: (THREE.Matrix4 | null)[] = src.skeleton.bones.map(() => null);
  const axialFit: ({ origin: THREE.Vector3; aim: THREE.Vector3; delta: THREE.Vector3 } | null)[] =
    src.skeleton.bones.map(() => null);
  const alignFrame = (aim: THREE.Vector3, side: THREE.Vector3): THREE.Quaternion => {
    const y = aim.clone().normalize();
    const x = side.clone().addScaledVector(y, -side.dot(y)).normalize();
    const z = new THREE.Vector3().crossVectors(x, y).normalize();
    return new THREE.Quaternion().setFromRotationMatrix(new THREE.Matrix4().makeBasis(x, y, z));
  };
  const sourceVector = (a: string, b: string): THREE.Vector3 | null => {
    const ia = findJoint(a), ib = findJoint(b);
    return ia >= 0 && ib >= 0 ? bindPos[ib]!.clone().sub(bindPos[ia]!) : null;
  };
  for (const i of order) {
    const bone = src.skeleton.bones[i]!;
    const ourName = BONE_MAP[jointName[i]!];
    const ourQ = ourName ? ourRestQuat.get(ourName) : undefined;
    const ourP = ourName ? ourPos.get(ourName) : undefined;
    if (!ourName || !ourQ || !ourP) {
      // Extra spine/finger joints retain their parent's complete transform.
      // Giving each the parent's target POSITION collapses their offsets.
      const pi = src.skeleton.bones.indexOf(bone.parent as THREE.Bone);
      retarget[i] = pi >= 0 ? retarget[pi] : null;
      axialFit[i] = pi >= 0 ? axialFit[pi] : null;
      continue;
    }
    const child = sourcePoints.get(nextJoint[jointName[i]!] ?? '');
    const q = new THREE.Quaternion();
    if (child) {
      const sourceSegment = child.clone().sub(bindPos[i]!).multiplyScalar(scale);
      const sourceAim = sourceSegment.clone().normalize();
      const targetAim = new THREE.Vector3(0, 1, 0).applyQuaternion(ourQ);
      q.setFromUnitVectors(sourceAim, targetAim);
      // A direction alone leaves roll unconstrained. Match the limb's bend
      // plane, and the palm/sole's width, to keep skin facing outwards.
      const sourceSide = jointName[i]!.startsWith('Left') ? 'Left' : 'Right';
      const side = ourName.endsWith('L') ? -1 : 1;
      let fromSide: THREE.Vector3 | null = null;
      let toSide: THREE.Vector3 | null = null;
      if (/^(upper|fore|thigh|shank)[LR]$/.test(ourName)) {
        const forelimb = /^(upper|fore)/.test(ourName);
        const a = sourceVector(sourceSide + (forelimb ? 'Arm' : 'UpLeg'), sourceSide + (forelimb ? 'ForeArm' : 'Leg'));
        const b = sourceVector(sourceSide + (forelimb ? 'ForeArm' : 'Leg'), sourceSide + (forelimb ? 'Hand' : 'Foot'));
        if (a && b) fromSide = a.cross(b);
        const upper = lm(forelimb ? 'elbow' : 'knee', side).sub(lm(forelimb ? 'shoulder' : 'hip', side));
        const lower = lm(forelimb ? 'wrist' : 'ankle', side).sub(lm(forelimb ? 'elbow' : 'knee', side));
        toSide = upper.cross(lower);
      } else if (/^(hand|fing|thumb)/.test(ourName)) {
        fromSide = sourceVector(sourceSide + 'HandPinky1', sourceSide + 'HandIndex1');
        toSide = lm('fingA', side).sub(lm('fingB', side));
      } else if (/^(foot|toes)/.test(ourName)) {
        fromSide = sourceVector('LeftFoot', 'RightFoot');
        toSide = new THREE.Vector3(1, 0, 0);
      }
      if (fromSide && toSide && fromSide.lengthSq() > 1e-8 && toSide.lengthSq() > 1e-8) {
        q.copy(alignFrame(targetAim, toSide).multiply(alignFrame(sourceAim, fromSide).invert()));
      }
      const targetBone = skeleton.byName[ourName]!;
      const childBone = skeleton.bones.find(b => b.parent === targetBone);
      let targetLength = childBone ? childBone.restPos.distanceTo(ourP) : sourceSegment.length();
      // HeadTop is a rig control, not the sculpt's skull extent. Preserve
      // the skull's proportions while aligning its direction.
      if (ourName === 'head') targetLength = sourceSegment.length();
      if (/^hand[LR]$/.test(ourName)) targetLength = lm('knuckle', side).distanceTo(ourP);
      if (/^fing[AB]2[LR]$/.test(ourName)) targetLength = lm(ourName.startsWith('fingA') ? 'fingATip' : 'fingBTip', side).distanceTo(ourP);
      if (/^thumb[LR]$/.test(ourName)) targetLength = lm('thumbTip', side).distanceTo(ourP);
      if (/^toes[LR]$/.test(ourName)) targetLength = lm('toeTip', side).distanceTo(ourP);
      axialFit[i] = {
        origin: bindPos[i]!.clone().multiplyScalar(scale), aim: sourceAim,
        delta: targetAim.clone().multiplyScalar(targetLength / sourceSegment.length() - 1),
      };
    }
    const p = bindPos[i]!.clone().multiplyScalar(scale);
    const t = ourP.clone().sub(p.applyQuaternion(q));
    retarget[i] = new THREE.Matrix4().compose(t, q, new THREE.Vector3(1, 1, 1));
  }
  // Ring/pinky chains share the middle finger's curl and runtime binding,
  // but fit each chain about its OWN joints. Copying the middle transform
  // stretches the webbing when the two phalanges rotate about different roots.
  for (const side of ['Left', 'Right']) {
    for (const finger of ['Ring', 'Pinky']) {
      let previous = findJoint(`${side}Hand`);
      for (let segment = 1; segment <= 4; segment++) {
        const i = findJoint(`${side}Hand${finger}${segment}`);
        const ref = findJoint(`${side}HandMiddle${Math.min(segment, 2)}`);
        if (i < 0 || ref < 0) continue;
        if (segment > 2) {
          retarget[i] = retarget[previous];
          axialFit[i] = axialFit[previous];
          previous = i;
          continue;
        }
        const child = findJoint(`${side}Hand${finger}${segment + 1}`);
        const fit = axialFit[ref]!;
        const origin = bindPos[i]!.clone().multiplyScalar(scale);
        const target = origin.clone().applyMatrix4(retarget[previous]!);
        const parentFit = axialFit[previous];
        if (parentFit) target.addScaledVector(parentFit.delta,
          origin.clone().sub(parentFit.origin).dot(parentFit.aim));
        const aim = bindPos[child]!.clone().sub(bindPos[i]!).normalize();
        const refQ = new THREE.Quaternion().setFromRotationMatrix(retarget[ref]!);
        const targetAim = fit.aim.clone().applyQuaternion(refQ);
        const q = new THREE.Quaternion().setFromUnitVectors(aim, targetAim);
        retarget[i] = new THREE.Matrix4().compose(
          target.sub(origin.clone().applyQuaternion(q)), q, new THREE.Vector3(1, 1, 1));
        axialFit[i] = { origin, aim, delta: fit.delta.clone() };
        previous = i;
      }
    }
  }
  const boneOf: (string | null)[] = src.skeleton.bones.map((b) => resolveBone(b));
  for (let i = 0; i < jointName.length; i++) {
    const match = /^(Left|Right)Hand(Ring|Pinky)(\d)$/.exec(jointName[i]!);
    if (match) boneOf[i] = `fingB${Number(match[3]) >= 2 ? '2' : ''}${match[1] === 'Left' ? 'L' : 'R'}`;
  }

  const _tmpPose = new THREE.Vector3();
  const parts: ImportedPart[] = [];
  const srcPos: Float32Array[] = [];

  // The albedo is decoded once and sampled per vertex. It is the model's own
  // paint: dark coat, pink face, dark eyes -- see the classify() comment for
  // why that is a better face/eye source than any position cut.
  const albedo = albedoUrl ? await loadAlbedo(albedoUrl) : null;
  let albedoMap: THREE.DataTexture | undefined;
  if (albedo) {
    albedoMap = new THREE.DataTexture(new Uint8Array(albedo.data), albedo.width, albedo.height);
    albedoMap.flipY = true;
    albedoMap.magFilter = THREE.LinearFilter;
    albedoMap.minFilter = THREE.LinearMipmapLinearFilter;
    albedoMap.generateMipmaps = true;
    albedoMap.needsUpdate = true;
  }

  for (const mesh of skinned) {
    const geo = mesh.geometry;
    const pos = geo.getAttribute('position');
    const skinIndex = geo.getAttribute('skinIndex');
    const skinWeight = geo.getAttribute('skinWeight');
    const index = geo.getIndex();
    if (!skinIndex || !skinWeight) throw new Error('importedChimp: skinned mesh without skin attributes');

    // bindMatrix takes the mesh's own vertices into skeleton space, which is
    // what boneInverses expects. Skipping it drops the Sketchfab wrapper's
    // rotation and scale and the model arrives lying on its side.
    const bind = mesh.bindMatrix.clone();

    /**
     * A source vertex, skinned into the chosen source pose, then scaled and
     * mirrored into our units. At the bind pose `toPose` is the identity and
     * this is just the bind position, so the bind case costs nothing extra.
     */
    const _pv = new THREE.Vector3();
    const _pvAcc = new THREE.Vector3();
    /** Skin a bind-pose vertex into one of the pose sets, scaled and mirrored. */
    const poseVertex = (
      attr: THREE.BufferAttribute,
      i: number,
      skin: readonly (THREE.Matrix4 | null)[],
      out: THREE.Vector3
    ): void => {
      _pv.fromBufferAttribute(attr, i).applyMatrix4(bind);
      _pvAcc.set(0, 0, 0);
      let wsum = 0;
      for (let k = 0; k < 4; k++) {
        const w = skinWeight.getComponent(i, k);
        if (w <= 0) continue;
        const j = skinIndex.getComponent(i, k);
        const M = skin[j];
        if (!M) continue;
        _pvAcc.addScaledVector(_tmpPose.copy(_pv).applyMatrix4(M), w);
        wsum += w;
      }
      if (wsum > 1e-6) _pvAcc.multiplyScalar(1 / wsum);
      else _pvAcc.copy(_pv);
      out.set(-_pvAcc.x * scale, _pvAcc.y * scale, _pvAcc.z * scale); // MIRROR_X
    };

    const n = pos.count;
    // UVs, when the model has them. Mixamo's export keeps the source OBJ's
    // per-vertex UVs, so a vertex here samples the same texel the painter
    // put its colour on. There is no guarantee a rigged export keeps UVs, so
    // null is a real branch, not a defensive one.
    const uvAttr = geo.getAttribute('uv');
    const uv: Float32Array | null =
      uvAttr && uvAttr.count === n ? new Float32Array(uvAttr.array as ArrayLike<number>) : null;
    const outPos = new Float32Array(n * 3);
    const outW: Weight[][] = new Array(n);
    const v = new THREE.Vector3();
    const dq = new DualQuat();
    const dqPos = new THREE.Vector3();
    const dqQuat = new THREE.Quaternion();
    const dqScale = new THREE.Vector3();
    const axialDelta = new THREE.Vector3();
    const offset = new THREE.Vector3();

    for (let i = 0; i < n; i++) {
      poseVertex(pos as THREE.BufferAttribute, i, toPose, v);

      dq.reset();
      axialDelta.set(0, 0, 0);
      const bag = new Map<string, number>();
      let total = 0;
      for (let k = 0; k < 4; k++) {
        const w = skinWeight.getComponent(i, k);
        if (w <= 0) continue;
        const j = skinIndex.getComponent(i, k);
        const M = retarget[j];
        const name = boneOf[j];
        if (!M || !name) continue;
        dq.addMatrix(M, w, dqPos, dqQuat, dqScale);
        const fit = axialFit[j];
        if (fit) axialDelta.addScaledVector(fit.delta, w * offset.copy(v).sub(fit.origin).dot(fit.aim));
        bag.set(name, (bag.get(name) ?? 0) + w);
        total += w;
      }
      if (total <= 1e-6 || !dq.applyTo(v)) {
        // Nothing mapped: leave it at the hips rather than at the origin, where
        // it would draw a spike from the animal to the ground.
        outPos[i * 3] = ourPos.get('hips')!.x;
        outPos[i * 3 + 1] = ourPos.get('hips')!.y;
        outPos[i * 3 + 2] = ourPos.get('hips')!.z;
        outW[i] = [['hips', 1]];
        continue;
      }
      v.addScaledVector(axialDelta, 1 / total);
      outPos[i * 3] = v.x;
      outPos[i * 3 + 1] = v.y;
      outPos[i * 3 + 2] = v.z;
      // Several source joints collapse onto one of ours (five fingers onto a
      // hand), so re-normalise and keep the best four.
      const kept = [...bag.entries()].sort((a, b) => b[1] - a[1]).slice(0, 4);
      const sum = kept.reduce((t, [, w]) => t + w, 0);
      outW[i] = kept.map(([name, w]) => [name, w / sum] as Weight);
    }

    // Winding reversed: the mirror flips orientation, so every triangle would
    // otherwise face inward and the whole animal would render as its own
    // backfaces. See MIRROR_X.
    const rawIdx = index
      ? Array.from(index.array as ArrayLike<number>)
      : Array.from({ length: n }, (_, i) => i);
    const idx = new Uint32Array(rawIdx.length);
    for (let t = 0; t + 2 < rawIdx.length; t += 3) {
      idx[t] = rawIdx[t]!;
      idx[t + 1] = rawIdx[t + 2]!;
      idx[t + 2] = rawIdx[t + 1]!;
    }

    // The chosen source pose, scaled and mirrored, before retargeting.
    const preRetarget = new Float32Array(n * 3);
    {
      const q = new THREE.Vector3();
      for (let i = 0; i < n; i++) {
        poseVertex(pos as THREE.BufferAttribute, i, toPose, q);
        preRetarget[i * 3] = q.x;
        preRetarget[i * 3 + 1] = q.y;
        preRetarget[i * 3 + 2] = q.z;
      }
      srcPos.push(preRetarget);
    }

    const mat = Array.isArray(mesh.material) ? mesh.material[0] : mesh.material;
    const material = mat?.name ?? 'unnamed';
    parts.push({
      material,
      positions: outPos,
      weights: outW,
      indices: idx,
      buckets: classify(material, outPos, outW, albedo, uv),
      uv,
      albedo: uv ? samplePartAlbedo(albedo, uv, n) : null,
    });
  }

  return {
    parts,
    albedoMap,
    scale,
    unmappedJoints: [...unmapped],
    stretch: stretchStats(parts, srcPos),
    sourcePose,
    sourcePoseDeg: sourcePoseCostDeg,
  };
}
