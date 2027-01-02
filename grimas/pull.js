// Turns "I grabbed this spot and dragged it there" into expression values.

// For each part: which expressions may answer, and how stiff each one is (higher = used later).
// gain is how closely that part follows the hand. Small parts move only a centimetre, so they get a longer pull.
const PARTS = {
  brow: { label: 'Eyebrow', gain: .34, use: { browInnerUp: 1, browOuterUp: 1, browDown: 1 } },
  lidUpper: { label: 'Upper eyelid', gain: .4, use: { eyeBlink: 1, eyeWide: 1 } },
  lidLower: { label: 'Lower eyelid', gain: .25, use: { eyeSquint: 1, cheekSquint: 2.5 } },
  nose: { label: 'Nose', gain: .34, use: { noseSneer: 1 } },
  cheek: { label: 'Cheek', gain: .36, use: { cheekSquint: 1, cheekPuff: 1 } },
  corner: { label: 'Corner of the mouth', gain: .42, use: { mouthSmile: .8, mouthFrown: 1, mouthStretch: 1.6, mouthPucker: 1.2, mouthLeft: 2, mouthRight: 2 } },
  lipUpper: { label: 'Upper lip', gain: .38, use: { mouthUpperUp: 1, mouthShrugUpper: 2, mouthRollUpper: 1, mouthLeft: 1, mouthRight: 1 } },
  lipLower: { label: 'Lower lip', gain: .5, use: { mouthLowerDown: .7, jawOpen: 1.6, mouthRollLower: 1, mouthShrugLower: 1.6, mouthLeft: 1, mouthRight: 1 } },
  jaw: { label: 'Chin', gain: .7, use: { jawOpen: .6, jawLeft: 1, jawRight: 1, mouthShrugLower: 1, jawForward: 1.4 } },
  eye: { label: 'Gaze', gain: .36 },
};
PARTS.mouth = PARTS.jaw;
export const partLabel = r => PARTS[r]?.label;

// Some expressions mostly move towards the camera, so a flat drag needs its own direction (cm, per side).
const DIRECTION = {
  cheekPuff: side => [side * 1, 0, 0],
  mouthRollUpper: () => [0, -.55, 0],
  mouthRollLower: () => [0, .5, 0],
};

export class Pull {
  constructor(face, hit, values, mirror) {
    Object.assign(this, { face, hit, mirror, region: hit.region });
    const side = Math.sign(face.at(face.rest, hit)[0]) || 1;
    this.changed = new Map();
    if (hit.region === 'eye') {
      const v = n => values[face.ch[n]];
      this.gaze = [(v('eyeLookOut_L') + v('eyeLookIn_R') - v('eyeLookIn_L') - v('eyeLookOut_R')) / 2,
        (v('eyeLookUp_L') + v('eyeLookUp_R') - v('eyeLookDown_L') - v('eyeLookDown_R')) / 2];
      return;
    }
    this.vars = [];
    const add = (names, stiff) => {
      const ch = names.map(n => face.ch[n]), base = names[0].replace(/_[LR]$/, '');
      const J = [0, 0, 0];
      for (const k of ch) face.pull(k, hit).forEach((v, c) => J[c] += v);
      const own = DIRECTION[base];
      if (own && !(names.length === 1 && /_[LR]$/.test(names[0]) && names[0].endsWith('L') !== side > 0)) own(side).forEach((v, c) => J[c] = v);
      const flat = J[0] ** 2 + J[1] ** 2, all = flat + J[2] ** 2;
      if (all < 4e-4) return;                     // does not reach this spot
      // An expression that mostly moves towards or away from the viewer is stiffer: a flat drag says little about it.
      this.vars.push({ ch, x: J[0], y: J[1], flat, hold: stiff * all * .35 * Math.min(30, all / (flat + 1e-6)) + 1e-4, from: Math.max(...ch.map(k => values[k])) });
    };
    for (const [n, stiff] of Object.entries(PARTS[hit.region].use)) {
      if (mirror && hit.region === 'corner' && /Left$|Right$/.test(n)) continue;   // both corners sideways is a stretch, not a slide
      if (face.ch[n] !== undefined) add([n], stiff);
      else if (mirror) add([n + '_L', n + '_R'], stiff);
      else for (const s of ['_L', '_R']) add([n + s], stiff);
    }
  }

  // dx, dy: how far the hand has moved since the grab, in cm at the depth of the face, y up.
  move(dx, dy) {
    dx *= PARTS[this.region].gain; dy *= PARTS[this.region].gain;
    const { face, changed } = this, set = (n, v) => changed.set(face.ch[n], v);
    if (this.gaze) {
      const x = Math.max(-1, Math.min(1, this.gaze[0] + dx * 1.15)), y = Math.max(-1, Math.min(1, this.gaze[1] + dy * 1.15));
      set('eyeLookOut_L', Math.max(0, x)); set('eyeLookIn_R', Math.max(0, x));
      set('eyeLookIn_L', Math.max(0, -x)); set('eyeLookOut_R', Math.max(0, -x));
      for (const s of ['_L', '_R']) { set('eyeLookUp' + s, Math.max(0, y)); set('eyeLookDown' + s, Math.max(0, -y)); }
      return changed;
    }
    // Least squares with limits: reach the hand, move every expression as little as possible,
    // and let go of an expression that is already on before starting its opposite.
    const V = this.vars, is = (v, n) => v.ch.some(k => face.channels[k].startsWith(n));
    const solve = without => {
      for (const v of V) v.now = without && is(v, without) ? 0 : v.from;
      for (let pass = 0; pass < 40; pass++) for (const v of V) {
        if (without && is(v, without)) continue;
        let rx = dx, ry = dy;
        for (const o of V) if (o !== v) { rx -= o.x * (o.now - o.from); ry -= o.y * (o.now - o.from); }
        const want = v.x * rx + v.y * ry;
        const d = want >= 0 ? want / (v.flat + v.hold) : want / (v.flat + v.hold * .08);
        v.now = Math.max(0, Math.min(1, v.from + d));
      }
      let rx = dx, ry = dy, cost = 0;
      for (const v of V) { const d = v.now - v.from; rx -= v.x * d; ry -= v.y * d; cost += v.hold * (d > 0 ? 1 : .08) * d * d; }
      return cost + rx * rx + ry * ry;
    };
    // A corner of the mouth smiles or frowns, never both, so try each and keep the better one.
    if (V.some(v => is(v, 'mouthFrown')) && solve('mouthFrown') > solve('mouthSmile')) { /* the frown stays */ }
    else solve('mouthFrown');
    for (const v of V) if (Math.abs(v.now - v.from) > .002 || changed.has(v.ch[0])) for (const k of v.ch) changed.set(k, v.now);
    return changed;
  }
}

const both = o => Object.fromEntries(Object.entries(o).flatMap(([k, v]) => PAIRED.has(k) ? [[k + '_L', v], [k + '_R', v]] : [[k, v]]));
const PAIRED = new Set('browDown browInnerUp browOuterUp cheekPuff cheekSquint eyeBlink eyeLookDown eyeLookIn eyeLookOut eyeLookUp eyeSquint eyeWide mouthDimple mouthFrown mouthLowerDown mouthPress mouthSmile mouthStretch mouthUpperUp noseSneer'.split(' '));
export const EXPRESSIONS = Object.entries({
  Neutral: {},
  Smile: { mouthSmile: .78, cheekSquint: .45, mouthDimple: .15, eyeSquint: .18 },
  Laugh: { jawOpen: .42, mouthSmile: .9, cheekSquint: .7, eyeSquint: .35, mouthUpperUp: .35, browInnerUp: .2 },
  Surprise: { browInnerUp: .9, browOuterUp: .9, eyeWide: .9, jawOpen: .38, mouthFunnel: .15 },
  Fear: { browInnerUp: .95, browDown: .3, eyeWide: 1, mouthStretch: .8, jawOpen: .14, mouthLowerDown: .3 },
  Sad: { browInnerUp: .95, browDown: .25, mouthFrown: .85, mouthShrugLower: .45, eyeSquint: .2, eyeLookDown: .3 },
  Angry: { browDown: 1, noseSneer: .5, eyeSquint: .45, mouthPress: .6, mouthFrown: .35, mouthShrugLower: .25, jawForward: .2 },
  Disgust: { noseSneer: 1, browDown: .55, mouthUpperUp: .65, mouthFrown: .4, cheekSquint: .5, eyeSquint: .5 },
  Kiss: { mouthPucker: .95, mouthFunnel: .2, browInnerUp: .25, eyeBlink: .15 },
  Wink: { eyeBlink_L: 1, cheekSquint_L: .7, mouthSmile_L: .75, mouthSmile_R: .35, browDown_L: .3, browOuterUp_R: .35 },
  Doubt: { browOuterUp_L: 1, browInnerUp_L: .55, browDown_R: .7, mouthLeft: .35, mouthPress: .4, eyeSquint_R: .4 },
  Sleepy: { eyeBlink: .55, browInnerUp: .35, jawOpen: .05, eyeLookDown: .2, mouthFrown: .15 },
}).map(([name, o]) => ({ name, values: both(o) }));
