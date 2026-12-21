#!/usr/bin/env node
/**
 * mdl_to_ifp.js
 * Converts StudioMDL v48 biped animations to a native GTA San Andreas ANP3 .ifp
 * file (bin/Collapse_Animations.ifp) and category manifest (bin/Collapse_Animations.txt).
 *
 * Usage: node tools/mdl_to_ifp.js <input.mdl>
 */
'use strict';

const fs = require('fs');
const path = require('path');

const WORKSPACE = path.resolve(__dirname, '..');
const OUT_DIR = path.join(WORKSPACE, 'bin');
const OUT_IFP = path.join(OUT_DIR, 'Collapse_Animations.ifp');
const OUT_MANIFEST = path.join(OUT_DIR, 'Collapse_Animations.txt');

// ---------------------------------------------------------------------------
// Quaternion / Vector math
// ---------------------------------------------------------------------------
function qNorm(q) {
  const l = Math.hypot(q[0], q[1], q[2], q[3]);
  if (l < 1e-12) return [0, 0, 0, 1];
  return [q[0] / l, q[1] / l, q[2] / l, q[3] / l];
}
function qConj(q) { return [-q[0], -q[1], -q[2], q[3]]; }
function qMul(a, b) {
  return [
    a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
    a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
    a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
    a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2],
  ];
}
function qRot(q, v) {
  const uv = [
    q[1] * v[2] - q[2] * v[1],
    q[2] * v[0] - q[0] * v[2],
    q[0] * v[1] - q[1] * v[0],
  ];
  const uuv = [
    q[1] * uv[2] - q[2] * uv[1],
    q[2] * uv[0] - q[0] * uv[2],
    q[0] * uv[1] - q[1] * uv[0],
  ];
  return [
    v[0] + 2 * (q[3] * uv[0] + uuv[0]),
    v[1] + 2 * (q[3] * uv[1] + uuv[1]),
    v[2] + 2 * (q[3] * uv[2] + uuv[2]),
  ];
}
function qFromSourceEuler(rx, ry, rz) {
  const sx = Math.sin(rx * 0.5), cx = Math.cos(rx * 0.5);
  const sy = Math.sin(ry * 0.5), cy = Math.cos(ry * 0.5);
  const sz = Math.sin(rz * 0.5), cz = Math.cos(rz * 0.5);
  return qNorm([
    sx * cy * cz - cx * sy * sz,
    cx * sy * cz + sx * cy * sz,
    cx * cy * sz - sx * sy * cz,
    cx * cy * cz + sx * sy * sz,
  ]);
}
function qFromBasis(r, u, a) {
  const m00 = r[0], m01 = u[0], m02 = a[0];
  const m10 = r[1], m11 = u[1], m12 = a[1];
  const m20 = r[2], m21 = u[2], m22 = a[2];
  const tr = m00 + m11 + m22;
  let x, y, z, w;
  if (tr > 0) {
    const s = Math.sqrt(tr + 1.0) * 2;
    w = 0.25 * s; x = (m21 - m12) / s; y = (m02 - m20) / s; z = (m10 - m01) / s;
  } else if (m00 > m11 && m00 > m22) {
    const s = Math.sqrt(1.0 + m00 - m11 - m22) * 2;
    w = (m21 - m12) / s; x = 0.25 * s; y = (m01 + m10) / s; z = (m02 + m20) / s;
  } else if (m11 > m22) {
    const s = Math.sqrt(1.0 + m11 - m00 - m22) * 2;
    w = (m02 - m20) / s; x = (m01 + m10) / s; y = 0.25 * s; z = (m12 + m21) / s;
  } else {
    const s = Math.sqrt(1.0 + m22 - m00 - m11) * 2;
    w = (m10 - m01) / s; x = (m02 + m20) / s; y = (m12 + m21) / s; z = 0.25 * s;
  }
  return qNorm([x, y, z, w]);
}
function vSub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; }
function vNorm(v) { const l = Math.hypot(v[0], v[1], v[2]) || 1; return [v[0] / l, v[1] / l, v[2] / l]; }
function vDot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
function vCross(a, b) { return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]; }
function qFromTo(u, v) {
  const a = vNorm(u), b = vNorm(v);
  const d = vDot(a, b);
  if (d > 0.999999) return [0, 0, 0, 1];
  if (d < -0.999999) {
    let ax = vCross([1, 0, 0], a);
    if (Math.hypot(ax[0], ax[1], ax[2]) < 1e-4) ax = vCross([0, 1, 0], a);
    const l = Math.hypot(ax[0], ax[1], ax[2]) || 1;
    return [ax[0] / l, ax[1] / l, ax[2] / l, 0];
  }
  const c = vCross(a, b);
  return qNorm([c[0], c[1], c[2], 1 + d]);
}
function decodeFloat16(u16) {
  const s = (u16 & 0x8000) ? -1 : 1;
  const e = (u16 >> 10) & 0x1f;
  const m = u16 & 0x3ff;
  if (e === 0) return s * Math.pow(2, -14) * (m / 1024);
  if (e === 31) return m ? NaN : s * Infinity;
  return s * Math.pow(2, e - 15) * (1 + m / 1024);
}
function decodeQuat64(buf, off) {
  const lo = buf.readUInt32LE(off);
  const hi = buf.readUInt32LE(off + 4);
  const xBits = lo & 0x1fffff;
  const yBits = ((lo >>> 21) | ((hi & 0x3ff) << 11)) & 0x1fffff;
  const zBits = (hi >>> 10) & 0x1fffff;
  const wNeg = (hi >>> 31) & 1;
  const x = (xBits - 1048576) * (1.0 / 1048576.5);
  const y = (yBits - 1048576) * (1.0 / 1048576.5);
  const z = (zBits - 1048576) * (1.0 / 1048576.5);
  const wSq = Math.max(0, 1.0 - x * x - y * y - z * z);
  return qNorm([x, y, z, Math.sqrt(wSq) * (wNeg ? -1 : 1)]);
}

// ---------------------------------------------------------------------------
// 1. Classify animation name into a hit/event category
// ---------------------------------------------------------------------------
function classifyAnimName(name) {
  const n = name.toLowerCase();
  if (n.includes('crawl')) return 'crawl';
  if (n.includes('fire') || n.includes('burn')) return 'fire';
  if (n.includes('explosion')) return 'exp';
  if (n.includes('running')) return 'moving';
  if (n.includes('club') || n.includes('slash')) return 'club';
  if (n.includes('head')) return 'bd_head';
  if (n.includes('neck')) return 'bd_neck';
  if (n.includes('leftarm')) return 'bd_larm';
  if (n.includes('rightarm')) return 'bd_rarm';
  if (n.includes('leftleg')) return 'bd_lleg';
  if (n.includes('rightleg')) return 'bd_rleg';
  if (n.includes('torso') || n.includes('stomach')) return 'bd_torso';
  if (n.includes('death') || n.includes('dying')) return 'dying';
  return null;
}

// ---------------------------------------------------------------------------
// 3. GTA SA exact 32-node ped skeleton mapping (verified from real GTA SA ped)
//    Note: Bone id=4 (UpperTorso/Neck) is the parent of BOTH clavicles (21, 31) AND Head (5)!
// ---------------------------------------------------------------------------
const SA_BONES = [
  // idx, id, parentIdxInArray, valveIdx, ifpBoneName, bindBasis
  { id:  1, parent: -1, valve:  0, ifp: 'Pelvis',          r: [ 0.000,  0.000,  1.000], u: [ 0.000,  1.000,  0.000], a: [-1.000,  0.000,  0.000] },
  { id:  2, parent:  0, valve:  1, ifp: 'Spine',           r: [ 0.000,  0.000,  1.000], u: [ 0.000,  1.000,  0.000], a: [-1.000,  0.000,  0.000] },
  { id:  3, parent:  1, valve:  3, ifp: 'Spine1',          r: [ 0.000,  0.000,  1.000], u: [ 0.000,  1.000,  0.000], a: [-1.000,  0.000,  0.000] },
  { id:  4, parent:  2, valve:  4, ifp: 'Neck',            r: [ 0.000,  0.285,  0.959], u: [ 0.000,  0.959, -0.285], a: [-1.000,  0.000,  0.000] },
  { id:  5, parent:  3, valve:  6, ifp: 'Head',            r: [ 0.000,  0.048,  0.999], u: [ 0.000,  0.999, -0.048], a: [-1.000,  0.000,  0.000] },

  { id: 31, parent:  3, valve: 13, ifp: 'Bip01 L Clavicle',r: [-0.990, -0.017, -0.138], u: [ 0.017, -1.000,  0.000], a: [-0.138, -0.002,  0.990] },
  { id: 32, parent:  5, valve: 14, ifp: 'L UpperArm',      r: [-0.346, -0.007, -0.938], u: [ 0.003, -1.000,  0.006], a: [-0.938, -0.001,  0.346] },
  { id: 33, parent:  6, valve: 15, ifp: 'L Forearm',       r: [-0.346,  0.007, -0.938], u: [-0.002, -1.000, -0.007], a: [-0.938, -0.001,  0.346] },
  { id: 34, parent:  7, valve: 16, ifp: 'L Hand',          r: [-0.417, -0.075, -0.906], u: [ 0.908, -0.004, -0.418], a: [ 0.028, -0.997,  0.070] },

  { id: 21, parent:  3, valve:  8, ifp: 'Bip01 R Clavicle',r: [ 0.990, -0.017, -0.138], u: [-0.017, -1.000,  0.000], a: [-0.138,  0.002, -0.990] },
  { id: 22, parent:  9, valve:  9, ifp: 'R UpperArm',      r: [ 0.361, -0.007, -0.932], u: [-0.003, -1.000,  0.006], a: [-0.933,  0.001, -0.361] },
  { id: 23, parent: 10, valve: 10, ifp: 'R Forearm',       r: [ 0.361,  0.007, -0.932], u: [ 0.002, -1.000, -0.007], a: [-0.933,  0.001, -0.361] },
  { id: 24, parent: 11, valve: 11, ifp: 'R Hand',          r: [ 0.431, -0.075, -0.899], u: [-0.902, -0.004, -0.432], a: [ 0.029,  0.997, -0.070] },

  { id: 41, parent:  0, valve: 22, ifp: 'L Thigh',         r: [-0.071, -0.105, -0.992], u: [-0.004,  0.994, -0.105], a: [ 0.997, -0.004, -0.071] },
  { id: 42, parent: 13, valve: 23, ifp: 'L Calf',          r: [-0.071, -0.116, -0.991], u: [-0.005,  0.993, -0.116], a: [ 0.997, -0.004, -0.071] },
  { id: 43, parent: 14, valve: 24, ifp: 'L Foot',          r: [ 0.000,  0.000, -1.000], u: [ 0.000,  1.000,  0.000], a: [ 1.000,  0.000,  0.000] },

  { id: 51, parent:  0, valve: 18, ifp: 'R Thigh',         r: [ 0.071, -0.101, -0.992], u: [ 0.004,  0.995, -0.101], a: [ 0.997,  0.004,  0.071] },
  { id: 52, parent: 16, valve: 19, ifp: 'R Calf',          r: [ 0.071, -0.113, -0.991], u: [ 0.004,  0.994, -0.113], a: [ 0.997,  0.004,  0.071] },
  { id: 53, parent: 17, valve: 20, ifp: 'R Foot',          r: [ 0.000,  0.000, -1.000], u: [ 0.000,  1.000,  0.000], a: [ 1.000,  0.000,  0.000] },
];

// Constant GTA SA local rotation of Pelvis (id=1) relative to Root (id=0), verified from ped.ifp
const Q_PELVIS_LOCAL = [-0.5, -0.5, -0.5, 0.5];
const Q_PELVIS_LOCAL_INV = qConj(Q_PELVIS_LOCAL);

const INCH_TO_METER = 0.0254;
const Q_BIND_TO_SA = [0, 0, 1, 0];
const Q_ANIM_TO_SA = [0, 0, Math.SQRT1_2, Math.SQRT1_2];

function readCStr(buf, off) {
  let e = off;
  while (e < buf.length && buf[e] !== 0) e++;
  return buf.toString('ascii', off, e);
}

function extractAnimValue(buf, ptr, frame, scale) {
  let k = frame;
  let p = ptr;
  while (true) {
    const valid = buf.readUInt8(p);
    const total = buf.readUInt8(p + 1);
    if (total === 0) return 0;
    if (k < total) {
      const idx = (valid > k) ? (k + 1) : valid;
      return buf.readInt16LE(p + idx * 2) * scale;
    }
    k -= total;
    p += (valid + 1) * 2;
  }
}

function decodeAndConvert(mdlBuf) {
  const numbones = mdlBuf.readInt32LE(156);
  const boneindex = mdlBuf.readInt32LE(160);
  const numlocalanim = mdlBuf.readInt32LE(180);
  const localanimindex = mdlBuf.readInt32LE(184);

  const bones = [];
  for (let i = 0; i < numbones; i++) {
    const b = boneindex + i * 216;
    bones.push({
      name: readCStr(mdlBuf, b + mdlBuf.readInt32LE(b)),
      parent: mdlBuf.readInt32LE(b + 4),
      pos: [mdlBuf.readFloatLE(b + 32), mdlBuf.readFloatLE(b + 36), mdlBuf.readFloatLE(b + 40)],
      quat: qNorm([mdlBuf.readFloatLE(b + 44), mdlBuf.readFloatLE(b + 48), mdlBuf.readFloatLE(b + 52), mdlBuf.readFloatLE(b + 56)]),
      rot: [mdlBuf.readFloatLE(b + 60), mdlBuf.readFloatLE(b + 64), mdlBuf.readFloatLE(b + 68)],
      posscale: [mdlBuf.readFloatLE(b + 72), mdlBuf.readFloatLE(b + 76), mdlBuf.readFloatLE(b + 80)],
      rotscale: [mdlBuf.readFloatLE(b + 84), mdlBuf.readFloatLE(b + 88), mdlBuf.readFloatLE(b + 92)],
    });
  }

  // Source biped rest world poses in GTA SA axes
  const valveRestWPos = new Array(numbones);
  const valveRestWQuat = new Array(numbones);
  for (let i = 0; i < numbones; i++) {
    const b = bones[i];
    if (b.parent < 0) {
      valveRestWPos[i] = qRot(Q_BIND_TO_SA, b.pos);
      valveRestWQuat[i] = qMul(Q_BIND_TO_SA, b.quat);
    } else {
      const rp = qRot(valveRestWQuat[b.parent], b.pos);
      valveRestWPos[i] = [valveRestWPos[b.parent][0]+rp[0], valveRestWPos[b.parent][1]+rp[1], valveRestWPos[b.parent][2]+rp[2]];
      valveRestWQuat[i] = qMul(valveRestWQuat[b.parent], b.quat);
    }
  }
  const restPelvisZ = valveRestWPos[0][2] * INCH_TO_METER;

  const qOffsets = SA_BONES.map((sb) => {
    const qSaBind = qFromBasis(sb.r, sb.u, sb.a);
    let qValveRef = valveRestWQuat[sb.valve];
    if (sb.id === 22 || sb.id === 23 || sb.id === 24) {
      const vDir = vNorm(vSub(valveRestWPos[10], valveRestWPos[9]));
      const saDir = vNorm(SA_BONES[10].r); // RUpperArm
      qValveRef = qMul(qFromTo(vDir, saDir), qValveRef);
    } else if (sb.id === 32 || sb.id === 33 || sb.id === 34) {
      const vDir = vNorm(vSub(valveRestWPos[15], valveRestWPos[14]));
      const saDir = vNorm(SA_BONES[6].r); // LUpperArm
      qValveRef = qMul(qFromTo(vDir, saDir), qValveRef);
    }
    return qNorm(qMul(qConj(qValveRef), qSaBind));
  });

  function parseTrackList(listStart) {
    const tracks = new Array(26).fill(null);
    let ptr = listStart;
    for (let safety = 0; safety < 128; safety++) {
      const boneIdx = mdlBuf.readUInt8(ptr);
      const bFlags = mdlBuf.readUInt8(ptr + 1);
      const nextOff = mdlBuf.readInt16LE(ptr + 2);
      if (boneIdx === 255) break;
      if (boneIdx < 26) {
        let p = ptr + 4;
        const tr = { rawRot: null, rawPos: null, animRotPtr: 0, animPosPtr: 0 };
        if (bFlags & 0x20) { tr.rawRot = decodeQuat64(mdlBuf, p); p += 8; }
        else if (bFlags & 0x02) { p += 6; }
        if (bFlags & 0x01) {
          tr.rawPos = [decodeFloat16(mdlBuf.readUInt16LE(p)), decodeFloat16(mdlBuf.readUInt16LE(p+2)), decodeFloat16(mdlBuf.readUInt16LE(p+4))];
          p += 6;
        }
        if (bFlags & 0x08) { tr.animRotPtr = p; p += 6; }
        if (bFlags & 0x04) { tr.animPosPtr = p; p += 6; }
        tracks[boneIdx] = tr;
      }
      if (nextOff === 0) break;
      ptr += nextOff;
    }
    return tracks;
  }

  const exported = [];
  const catCounters = {};
  const wPos = new Array(26);
  const wQuat = new Array(26);
  const saWQuat = new Array(SA_BONES.length);

  for (let ai = 0; ai < numlocalanim; ai++) {
    const base = localanimindex + ai * 100;
    const rawName = readCStr(mdlBuf, base + mdlBuf.readInt32LE(base + 4));
    const cleanName = rawName.startsWith('@') ? rawName.slice(1) : rawName;
    const cat = classifyAnimName(cleanName);
    if (!cat) continue;

    const fps = mdlBuf.readFloatLE(base + 8) || 30.0;
    const numFrames = mdlBuf.readInt32LE(base + 16);
    const animindex = mdlBuf.readInt32LE(base + 56);
    const sectionindex = mdlBuf.readInt32LE(base + 80);
    const sectionframes = mdlBuf.readInt32LE(base + 84);
    if (numFrames < 4) continue;

    let sectionTracks;
    if (sectionframes > 0 && sectionindex !== 0) {
      const numSections = Math.floor(numFrames / sectionframes) + 2;
      sectionTracks = new Array(numSections);
      for (let s = 0; s < numSections; s++) {
        const sOff = base + sectionindex + s * 8;
        const sBlock = mdlBuf.readInt32LE(sOff);
        const sIdx = mdlBuf.readInt32LE(sOff + 4);
        if (sBlock === 0 && sIdx !== 0) sectionTracks[s] = parseTrackList(base + sIdx);
      }
    } else {
      sectionTracks = [parseTrackList(base + animindex)];
    }

    // Downsample to ~15 FPS (every 2nd frame) for compact, crisp GTA SA IFP keyframes (native SLERP interpolates smoothly!)
    const step = (fps >= 25 && numFrames > 20) ? 2 : 1;
    const frameIndices = [];
    for (let f = 0; f < numFrames - 1; f += step) frameIndices.push(f);
    frameIndices.push(numFrames - 1);

    const rootFrames = []; // { q, t, pos }
    const boneFrames = SA_BONES.map(() => []); // { q, t }

    let endPelvisH = 1.0, endHeadH = 1.8;
    let f0RootX = 0, f0RootY = 0;

    for (let fi = 0; fi < frameIndices.length; fi++) {
      const f = frameIndices[fi];
      let secIdx = 0, localF = f;
      if (sectionframes > 0 && sectionindex !== 0) {
        secIdx = Math.floor(f / sectionframes);
        localF = f - secIdx * sectionframes;
        if (!sectionTracks[secIdx]) { secIdx = Math.max(0, secIdx - 1); localF = f - secIdx * sectionframes; }
      }
      const tracks = sectionTracks[secIdx] || sectionTracks[0];

      for (let bi = 0; bi < 26; bi++) {
        const b = bones[bi];
        const tr = tracks[bi];
        let lPos = b.pos, lQuat = b.quat;
        if (tr) {
          if (tr.rawPos) lPos = tr.rawPos;
          else if (tr.animPosPtr) {
            const p0 = mdlBuf.readInt16LE(tr.animPosPtr), p1 = mdlBuf.readInt16LE(tr.animPosPtr+2), p2 = mdlBuf.readInt16LE(tr.animPosPtr+4);
            lPos = [
              b.pos[0] + (p0 ? extractAnimValue(mdlBuf, tr.animPosPtr + p0, localF, b.posscale[0]) : 0),
              b.pos[1] + (p1 ? extractAnimValue(mdlBuf, tr.animPosPtr + p1, localF, b.posscale[1]) : 0),
              b.pos[2] + (p2 ? extractAnimValue(mdlBuf, tr.animPosPtr + p2, localF, b.posscale[2]) : 0),
            ];
          }
          if (tr.rawRot) lQuat = tr.rawRot;
          else if (tr.animRotPtr) {
            const r0 = mdlBuf.readInt16LE(tr.animRotPtr), r1 = mdlBuf.readInt16LE(tr.animRotPtr+2), r2 = mdlBuf.readInt16LE(tr.animRotPtr+4);
            lQuat = qFromSourceEuler(
              b.rot[0] + (r0 ? extractAnimValue(mdlBuf, tr.animRotPtr + r0, localF, b.rotscale[0]) : 0),
              b.rot[1] + (r1 ? extractAnimValue(mdlBuf, tr.animRotPtr + r1, localF, b.rotscale[1]) : 0),
              b.rot[2] + (r2 ? extractAnimValue(mdlBuf, tr.animRotPtr + r2, localF, b.rotscale[2]) : 0)
            );
          }
        }
        if (b.parent < 0) {
          wPos[bi] = qRot(Q_ANIM_TO_SA, lPos);
          wQuat[bi] = qMul(Q_ANIM_TO_SA, lQuat);
        } else {
          const rp = qRot(wQuat[b.parent], lPos);
          wPos[bi] = [wPos[b.parent][0]+rp[0], wPos[b.parent][1]+rp[1], wPos[b.parent][2]+rp[2]];
          wQuat[bi] = qMul(wQuat[b.parent], lQuat);
        }
      }

      const rx = wPos[0][0] * INCH_TO_METER;
      const ry = wPos[0][1] * INCH_TO_METER;
      const rz = wPos[0][2] * INCH_TO_METER - restPelvisZ;
      if (fi === 0) { f0RootX = rx; f0RootY = ry; }
      if (fi === frameIndices.length - 1) {
        endPelvisH = wPos[0][2] * INCH_TO_METER;
        endHeadH   = wPos[6][2] * INCH_TO_METER;
      }

      for (let si = 0; si < SA_BONES.length; si++) {
        saWQuat[si] = qNorm(qMul(wQuat[SA_BONES[si].valve], qOffsets[si]));
      }

      const tSec = f / fps;
      // Root (id=0) carries world root orientation + KRT0 translation relative to frame 0 XY
      const qRoot = qNorm(qMul(saWQuat[0], Q_PELVIS_LOCAL_INV));
      rootFrames.push({ q: qRoot, t: tSec, pos: [rx - f0RootX, ry - f0RootY, rz] });

      // Pelvis (id=1) stays at constant Q_PELVIS_LOCAL; all other bones are parent-local!
      boneFrames[0].push({ q: Q_PELVIS_LOCAL, t: tSec });
      for (let si = 1; si < SA_BONES.length; si++) {
        const pIdx = SA_BONES[si].parent;
        const qLoc = qNorm(qMul(qConj(saWQuat[pIdx]), saWQuat[si]));
        boneFrames[si].push({ q: qLoc, t: tSec });
      }
    }

    // Filter out mid-air/kneeling stubs and long built-in crawling animations
    const totalDur = rootFrames[rootFrames.length - 1].t;
    if (cat !== 'crawl' && (endPelvisH > 0.34 || endHeadH > 0.42 || totalDur > 5.5)) {
      continue;
    }

    // Ensure crawl rests flat on the ground
    if (cat === 'crawl') {
      let minZ = Infinity;
      for (const rf of rootFrames) if (rf.pos[2] < minZ) minZ = rf.pos[2];
      const targetMinZ = -0.84;
      if (minZ > targetMinZ) {
        const shift = targetMinZ - minZ;
        for (const rf of rootFrames) rf.pos[2] += shift;
      }
    }

    // Keep quaternion hemisphere continuous across frames for smooth native GTA SA SLERP!
    function fixHemisphere(frames) {
      for (let k = 1; k < frames.length; k++) {
        const a = frames[k - 1].q, b = frames[k].q;
        if (a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3] < 0) {
          frames[k].q = [-b[0], -b[1], -b[2], -b[3]];
        }
      }
    }
    fixHemisphere(rootFrames);
    for (const bf of boneFrames) fixHemisphere(bf);

    // Clamp any sudden frame-to-frame XY spike on the first frames (prevents NPC "hopping" forward on death start)
    for (let k = 1; k < rootFrames.length; k++) {
      const prev = rootFrames[k - 1].pos;
      const cur  = rootFrames[k].pos;
      const dtF  = Math.max(0.016, rootFrames[k].t - rootFrames[k - 1].t);
      const dx   = cur[0] - prev[0];
      const dy   = cur[1] - prev[1];
      const dist = Math.hypot(dx, dy);
      const maxStep = 2.8 * dtF; // max 2.8 m/s root motion
      if (dist > maxStep && k <= 4) {
        const s = maxStep / dist;
        const shiftX = (prev[0] + dx * s) - cur[0];
        const shiftY = (prev[1] + dy * s) - cur[1];
        for (let m = k; m < rootFrames.length; m++) {
          rootFrames[m].pos[0] += shiftX;
          rootFrames[m].pos[1] += shiftY;
        }
      }
    }

    // Classify horizontal fall direction using BOTH initial reaction (35%) and final fall (100%)
    // so backshots and side shots only pick animations that genuinely react & fall in that direction!
    const lastPos = rootFrames[rootFrames.length - 1].pos;
    const midPos  = rootFrames[Math.min(rootFrames.length - 1, Math.max(1, Math.floor(rootFrames.length * 0.35)))].pos;
    const fallDx  = lastPos[0] - rootFrames[0].pos[0];
    const fallDy  = lastPos[1] - rootFrames[0].pos[1];
    const midDx   = midPos[0]  - rootFrames[0].pos[0];
    const midDy   = midPos[1]  - rootFrames[0].pos[1];
    let fallDir = 'back';
    if (Math.hypot(fallDx, fallDy) >= 0.25) {
      if (Math.abs(fallDy) >= Math.abs(fallDx)) {
        fallDir = (fallDy > 0.25 && midDy > -0.05) ? 'fwd' : 'back';
      } else {
        if (fallDx > 0.25 && midDx > -0.05) fallDir = 'right';
        else if (fallDx < -0.25 && midDx < 0.05) fallDir = 'left';
        else fallDir = (fallDy > 0.25 && midDy > -0.05) ? 'fwd' : 'back';
      }
    }

    catCounters[cat] = (catCounters[cat] || 0) + 1;
    const ifpName = `cd_${cat.replace('bd_', '')}_${String(catCounters[cat]).padStart(2, '0')}`;

    exported.push({
      ifpName,
      srcName: cleanName,
      cat,
      fallDir,
      rootFrames,
      boneFrames,
    });
  }

  return { exported, catCounters };
}

// ---------------------------------------------------------------------------
// 4. Write native GTA SA ANP3 .ifp file
// ---------------------------------------------------------------------------
function clampI16(v) { return Math.max(-32767, Math.min(32767, Math.round(v))); }

// Neutral rest-pose quaternions (int16 * 4096) from GTA SA ped.ifp IDLE_stance
// Including these 12 bones with 2 keyframes prevents GTA SA from resetting Jaw/Brows/Fingers/Toes to identity!
const NEUTRAL_STATIC_BONES = [
  { id:   8, ifp: 'Jaw',         q: [   0,    0, 3371, 2326] },
  { id:   6, ifp: 'L Brow',      q: [ 186, -262, 2363, 3329] },
  { id:   7, ifp: 'R Brow',      q: [-144,  203, 2366, 3333] },
  { id:  35, ifp: ' L Finger',   q: [  -1,    0, 1240, 3903] },
  { id:  36, ifp: 'L Finger01',  q: [   0,    0, 1620, 3761] },
  { id:  25, ifp: ' R Finger',   q: [  55,  -53, 2320, 3374] },
  { id:  26, ifp: 'R Finger01',  q: [   0,    0, 1632, 3756] },
  { id: 302, ifp: 'L breast',    q: [ 453,  299, 2643, 3081] },
  { id: 301, ifp: 'R breast',    q: [-209,  -91, 2746, 3030] },
  { id: 201, ifp: 'Belly',       q: [   0,    0, 2848, 2943] },
  { id:  44, ifp: ' L Toe0',     q: [   0,    1, 2957, 2834] },
  { id:  54, ifp: ' R Toe0',     q: [   0,    0, 2896, 2895] },
];

function writeIfp(outPath, blockName, anims) {
  fs.mkdirSync(path.dirname(outPath), { recursive: true });
  const chunks = [];

  for (const anim of anims) {
    const numObjs = 1 + SA_BONES.length + NEUTRAL_STATIC_BONES.length; // 32 bones (exact match with GTA SA ped!)
    const nf = anim.rootFrames.length;
    const tEnd = clampI16(anim.rootFrames[nf - 1].t * 60);
    const frameDataSize = nf * 16 + SA_BONES.length * nf * 10 + NEUTRAL_STATIC_BONES.length * 2 * 10;
    const objHeadersSize = numObjs * 36;
    const animBuf = Buffer.alloc(36 + objHeadersSize + frameDataSize);
    let off = 0;

    animBuf.write(anim.ifpName.slice(0, 23), off, 'ascii'); off += 24;
    animBuf.writeUInt32LE(numObjs, off); off += 4;
    animBuf.writeUInt32LE(frameDataSize, off); off += 4;
    animBuf.writeUInt32LE(1, off); off += 4; // unk = 1

    // Bone 0: Root (type=4 KRT0, boneId=0)
    animBuf.write('Root', off, 'ascii'); off += 24;
    animBuf.writeUInt32LE(4, off); off += 4;
    animBuf.writeUInt32LE(nf, off); off += 4;
    animBuf.writeInt32LE(0, off); off += 4;
    for (const rf of anim.rootFrames) {
      animBuf.writeInt16LE(clampI16(rf.q[0] * 4096), off); off += 2;
      animBuf.writeInt16LE(clampI16(rf.q[1] * 4096), off); off += 2;
      animBuf.writeInt16LE(clampI16(rf.q[2] * 4096), off); off += 2;
      animBuf.writeInt16LE(clampI16(rf.q[3] * 4096), off); off += 2;
      animBuf.writeInt16LE(clampI16(rf.t * 60), off); off += 2;
      animBuf.writeInt16LE(clampI16(rf.pos[0] * 1024), off); off += 2;
      animBuf.writeInt16LE(clampI16(rf.pos[1] * 1024), off); off += 2;
      animBuf.writeInt16LE(clampI16(rf.pos[2] * 1024), off); off += 2;
    }

    // Bones 1..19 (type=3 KR00)
    for (let si = 0; si < SA_BONES.length; si++) {
      const sb = SA_BONES[si];
      const frames = anim.boneFrames[si];
      animBuf.write(sb.ifp.slice(0, 23), off, 'ascii'); off += 24;
      animBuf.writeUInt32LE(3, off); off += 4;
      animBuf.writeUInt32LE(frames.length, off); off += 4;
      animBuf.writeInt32LE(sb.id, off); off += 4;
      for (const bf of frames) {
        animBuf.writeInt16LE(clampI16(bf.q[0] * 4096), off); off += 2;
        animBuf.writeInt16LE(clampI16(bf.q[1] * 4096), off); off += 2;
        animBuf.writeInt16LE(clampI16(bf.q[2] * 4096), off); off += 2;
        animBuf.writeInt16LE(clampI16(bf.q[3] * 4096), off); off += 2;
        animBuf.writeInt16LE(clampI16(bf.t * 60), off); off += 2;
      }
    }

    // 12 Neutral static bones (Jaw, Brows, Fingers, Breasts, Belly, Toes)
    for (const nb of NEUTRAL_STATIC_BONES) {
      animBuf.write(nb.ifp.slice(0, 23), off, 'ascii'); off += 24;
      animBuf.writeUInt32LE(3, off); off += 4;
      animBuf.writeUInt32LE(2, off); off += 4;
      animBuf.writeInt32LE(nb.id, off); off += 4;
      // Frame 0 (t=0) and Frame 1 (t=tEnd)
      for (const tVal of [0, tEnd]) {
        animBuf.writeInt16LE(nb.q[0], off); off += 2;
        animBuf.writeInt16LE(nb.q[1], off); off += 2;
        animBuf.writeInt16LE(nb.q[2], off); off += 2;
        animBuf.writeInt16LE(nb.q[3], off); off += 2;
        animBuf.writeInt16LE(tVal, off); off += 2;
      }
    }

    chunks.push(animBuf);
  }

  const body = Buffer.concat(chunks);
  const header = Buffer.alloc(36);
  header.write('ANP3', 0, 4, 'ascii');
  header.writeUInt32LE(28 + body.length, 4); // size after 8-byte tag+size
  header.write(blockName.slice(0, 23), 8, 'ascii');
  header.writeUInt32LE(anims.length, 32);

  const full = Buffer.concat([header, body]);
  fs.writeFileSync(outPath, full);
  console.log(`[IFP] Wrote ${outPath} (${(full.length / 1024 / 1024).toFixed(2)} MB, ${anims.length} native GTA SA animations)`);
}

function main() {
  const mdlPath = process.argv[2];
  if (!mdlPath || !fs.existsSync(mdlPath)) {
    console.error('Usage: node tools/mdl_to_ifp.js <input.mdl>');
    process.exit(1);
  }
  const mdlBuf = fs.readFileSync(mdlPath);
  const { exported, catCounters } = decodeAndConvert(mdlBuf);
  writeIfp(OUT_IFP, 'cdeaths', exported);
  console.log('[IFP] Exported per category:', catCounters);

  const lines = exported.map(a => `${a.cat}=${a.ifpName}=${a.fallDir}`);
  fs.writeFileSync(OUT_MANIFEST, lines.join('\n') + '\n', 'ascii');
  console.log(`[IFP] Wrote manifest ${OUT_MANIFEST}`);
}

main();
