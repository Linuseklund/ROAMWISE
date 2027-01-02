// How the face looks: a grey clay bust in soft studio light, on whatever background is chosen.
import * as THREE from './vendor/three.module.min.js';

const PAINT = { x: -8, y: -9, size: 16 };        // the cm square in front of the face that the paint covers

export class Look {
  constructor(canvas, face) {
    this.face = face;
    const r = this.renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: true });
    r.shadowMap.enabled = true; r.shadowMap.type = THREE.PCFSoftShadowMap;
    this.scene = new THREE.Scene();
    this.camera = new THREE.PerspectiveCamera(18, 1, 10, 400);

    const g = this.geometry = new THREE.BufferGeometry();
    const live = (a, n) => { const b = new THREE.BufferAttribute(a, n); b.setUsage(THREE.DynamicDrawUsage); return b; };
    g.setAttribute('position', live(face.position, 3));
    g.setAttribute('normal', live(face.normal, 3));
    g.setAttribute('ao', live(face.ao, 1));
    g.setAttribute('rest', new THREE.BufferAttribute(face.rest, 3));
    g.setIndex(new THREE.BufferAttribute(face.index, 1));
    let o = 0; face.groups.forEach((t, i) => { g.addGroup(o, t.length, i); o += t.length; });

    this.shared = {
      uPaint: { value: paint(face.landmarks) },
      uBack: { value: new THREE.Color('#fff') },
      uSpot: { value: Array.from({ length: 4 }, () => new THREE.Vector4(0, 0, 0, 0)) },
      uSpotColor: { value: new THREE.Color('#ff4b1f') },
    };
    const make = (color, rough, kind, back = 0) => {
      const m = new THREE.MeshPhysicalMaterial({ color, roughness: rough, metalness: 0, specularIntensity: kind === 'eye' ? 1 : .55 });
      m.defines = { ...m.defines, ['IS_' + kind.toUpperCase()]: 1 };
      m.onBeforeCompile = s => patch(s, this.shared);
      m.customProgramCacheKey = () => kind;
      if (back) { m.polygonOffset = true; m.polygonOffsetUnits = back; }
      return m;
    };
    // The lining sits so close behind the cheeks that it would show through them, so it is pushed back in depth.
    this.materials = [make('#a9a8a6', .58, 'skin'), make('#77706e', .45, 'mouth', 16000), make('#77706e', .45, 'mouth', 1500), make('#d2d0cb', .3, 'teeth'), make('#dcdbd8', .16, 'eye')];
    const mesh = this.mesh = new THREE.Mesh(g, this.materials);
    mesh.castShadow = mesh.receiveShadow = true; mesh.frustumCulled = false;
    this.scene.add(mesh);

    const key = new THREE.DirectionalLight('#fff', 2.7);
    key.position.set(-22, 32, 48); key.target.position.set(0, -1, 2);
    key.castShadow = true; key.shadow.mapSize.set(2048, 2048);
    Object.assign(key.shadow.camera, { left: -21, right: 21, top: 21, bottom: -21, near: 20, far: 100 });
    key.shadow.bias = -.0006; key.shadow.normalBias = .09; key.shadow.intensity = .72;
    const fill = new THREE.DirectionalLight('#fff', .55); fill.position.set(40, 6, 34);
    this.scene.add(key, key.target, fill, new THREE.HemisphereLight('#ffffff', '#8b8783', 1.35));
  }

  // The video frame is `frame` inside a canvas of w x h css pixels; the canvas may show more than the frame.
  aim({ w, h, frame, zoom = 1, ratio = 1 }) {
    const c = this.camera, aspect = frame.w / frame.h;
    const tall = Math.max(35.5, 27.5 / aspect) / zoom;
    c.aspect = aspect; this.tall = tall;
    c.setViewOffset(frame.w, frame.h, -frame.x, -frame.y, w, h);
    c.position.set(0, -1.3 + (1 - 1 / Math.max(1, zoom)) * 3.2, 7 + tall / 2 / Math.tan(c.fov * Math.PI / 360));
    c.updateProjectionMatrix(); c.updateMatrixWorld();
    this.renderer.setPixelRatio(ratio);
    this.renderer.setSize(w, h, false);
  }

  background(color, solid) {
    this.shared.uBack.value.set(color).convertLinearToSRGB();
    this.renderer.setClearColor(color, solid ? 1 : 0);
  }

  spots(list) {
    this.shared.uSpot.value.forEach((v, i) => list[i] ? v.set(...list[i]) : v.set(0, 0, 0, 0));
  }

  render() {
    for (const n of ['position', 'normal', 'ao']) this.geometry.attributes[n].needsUpdate = true;
    this.renderer.render(this.scene, this.camera);
  }
}

// Shading values are `centroid`: on very thin triangles they would otherwise overshoot and leave dark dots.
function patch(s, shared) {
  Object.assign(s.uniforms, shared);
  s.vertexShader = s.vertexShader
    .replace('#include <common>', '#include <common>\nattribute vec3 rest; attribute float ao; varying vec3 vRest; centroid varying float vAO;')
    .replace('#include <normal_pars_vertex>', 'centroid varying vec3 vNormal;')
    .replace('#include <begin_vertex>', '#include <begin_vertex>\nvRest = rest; vAO = ao;');
  s.fragmentShader = s.fragmentShader
    .replace('#include <common>', `#include <common>
varying vec3 vRest; centroid varying float vAO;
uniform sampler2D uPaint; uniform vec3 uBack, uSpotColor; uniform vec4 uSpot[4];`)
    .replace('#include <normal_pars_fragment>', 'centroid varying vec3 vNormal;')
    .replace('#include <color_fragment>', `
#ifdef IS_SKIN
  vec4 pt = texture2D(uPaint, (vRest.xy - vec2(${PAINT.x}., ${PAINT.y}.)) / ${PAINT.size}.);
  if (vRest.z > 4.) diffuseColor.rgb *= pt.r;
#endif
#ifdef IS_EYE
  float ir = length(vec2(abs(vRest.x) - 3.2, vRest.y - 3.62));
  if (vRest.z > 8.) {
    float e = fwidth(ir) + .012;
    float streak = .86 + .14 * sin(atan(vRest.y - 3.62, abs(vRest.x) - 3.2) * 34. + ir * 9.);
    vec3 iris = mix(vec3(.17), vec3(.07), smoothstep(.42, .62, ir)) * streak;
    diffuseColor.rgb = mix(iris, diffuseColor.rgb, smoothstep(.62 - e, .62 + e, ir));
    diffuseColor.rgb = mix(vec3(.006), diffuseColor.rgb, smoothstep(.25 - e, .25 + e, ir));
  }
#endif`)
    .replace('#include <aomap_fragment>', `
  float shade = vAO;
#ifdef IS_EYE
  shade = mix(.35, 1., smoothstep(.1, .75, vAO));
#endif
  reflectedLight.indirectDiffuse *= shade;
  reflectedLight.directDiffuse *= mix(1., shade, .55);
  reflectedLight.directSpecular *= smoothstep(.05, .5, vAO);
  reflectedLight.indirectSpecular *= shade;`)
    .replace('#include <dithering_fragment>', `
  for (int i = 0; i < 4; i++) if (uSpot[i].w > 0.) {
    float d = distance(vRest, uSpot[i].xyz);
    gl_FragColor.rgb = mix(gl_FragColor.rgb, uSpotColor, uSpot[i].w * .62 * exp(-d * d * 1.6));
  }
  gl_FragColor.rgb = mix(uBack, gl_FragColor.rgb, smoothstep(-17.2, -11.8, vRest.y + .3 * vRest.z));`);
}

// Brows and lips, painted from the model's own landmarks so they sit where the face expects them.
function paint(lm) {
  const S = 1024, c = document.createElement('canvas'); c.width = c.height = S;
  const g = c.getContext('2d'), X = x => (x - PAINT.x) / PAINT.size * S, Y = y => S - (y - PAINT.y) / PAINT.size * S;
  g.fillStyle = '#fff'; g.fillRect(0, 0, S, S);
  const shape = (pts, style, blur) => {
    // Drawn outside the picture so only its soft shadow lands inside (Safari has no canvas blur filter).
    g.save(); g.shadowColor = style; g.shadowBlur = blur * 2; g.shadowOffsetX = 3000; g.fillStyle = '#000'; g.beginPath();
    pts.forEach((p, i) => g[i ? 'lineTo' : 'moveTo'](X(p[0]) - 3000, Y(p[1]))); g.closePath(); g.fill(); g.restore();
  };
  shape(lm.slice(48, 60), 'rgba(0,0,0,.2)', 5);
  let seed = 7; const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647;
  for (const side of [-1, 1]) {
    const five = (side < 0 ? lm.slice(17, 22).reverse() : lm.slice(22, 27)).map(p => [Math.abs(p[0]), p[1]]);   // from the nose outwards
    const on = t => { const f = Math.min(3.999, t * 4), i = f | 0, k = f - i; return [0, 1].map(d => five[i][d] + (five[i + 1][d] - five[i][d]) * k); };
    const thick = t => .62 * Math.min(1, .55 + t * 2.2) * (1 - .72 * Math.max(0, (t - .45) / .55));
    const top = [], low = [];
    for (let t = 0; t <= 1.001; t += .05) { const [x, y] = on(t), h = thick(t); top.push([side * x, y + h * .45]); low.unshift([side * x, y - h * .55]); }
    shape([...top, ...low], 'rgba(0,0,0,.34)', 6);
    g.lineCap = 'round';
    for (let i = 0; i < 520; i++) {
      const t = rnd(), [x, y] = on(t), h = thick(t), v = rnd() - .55, a = 1.25 - 1.15 * t - v * .5, l = .3 + .28 * rnd();
      const px = x + (rnd() - .5) * .1, py = y + v * h;
      g.strokeStyle = `rgba(0,0,0,${.14 + .22 * rnd()})`; g.lineWidth = 1.1 + 1.1 * rnd();
      g.beginPath(); g.moveTo(X(side * px), Y(py));
      g.quadraticCurveTo(X(side * (px + Math.cos(a) * l * .5)), Y(py + Math.sin(a) * l * .55), X(side * (px + Math.cos(a - .5) * l)), Y(py + Math.sin(a - .5) * l * .8));
      g.stroke();
    }
  }
  const t = new THREE.CanvasTexture(c); t.anisotropy = 8; t.colorSpace = THREE.NoColorSpace;
  return t;
}
