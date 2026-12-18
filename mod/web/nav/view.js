// What the navigation mesh editor draws (WebGL): the map with its own light, the areas over it, and lines on top; the
// camera; and what's under the mouse. The map's axes as they are: x, y on the floor, z up.
"use strict";
(function () {
  const WORLD_VS = "attribute vec3 p;attribute vec2 t;attribute vec3 c;uniform mat4 m;varying vec2 vt;varying vec3 vc;varying float vz;" +
    "void main(){vt=t;vc=c;vz=p.z;gl_Position=m*vec4(p,1.);}";
  const WORLD_FS = "precision mediump float;uniform sampler2D s;uniform float light;uniform highp float cut;varying vec2 vt;varying vec3 vc;varying highp float vz;" +
    "void main(){if(vz>cut)discard;vec3 l=mix(vec3(.62),texture2D(s,vt).rgb*1.7+.10,light);gl_FragColor=vec4(l*vc*vec3(.80,.82,.86),1.);}";
  const FLAT_VS = "attribute vec3 p;attribute vec4 c;uniform mat4 m;uniform float lift;varying vec4 vc;varying float vz;" +
    "void main(){vc=c;vz=p.z;gl_Position=m*vec4(p.xy,p.z+lift,1.);}";
  const FLAT_FS = "precision mediump float;uniform highp float cut;uniform float fade;varying vec4 vc;varying highp float vz;void main(){if(vz>cut+4.)discard;gl_FragColor=vec4(vc.rgb,vc.a*fade);}";
  // a line as wide as asked, in pixels: each end knows the other
  const LINE_VS = "attribute vec3 p;attribute vec3 q;attribute vec4 c;attribute vec2 k;uniform mat4 m;uniform vec2 size;varying vec4 vc;" +
    "void main(){vc=c;vec4 a=m*vec4(p,1.),b=m*vec4(q,1.);float n=.05;if(a.w<n&&b.w>n)a=mix(a,b,(n-a.w)/(b.w-a.w));else if(b.w<n&&a.w>n)b=mix(b,a,(n-b.w)/(a.w-b.w));" +
    "vec2 d=(b.xy/max(b.w,n)-a.xy/max(a.w,n))*size;d=length(d)>.001?normalize(d):vec2(1.,0.);a.xy+=vec2(-d.y,d.x)*k.x*k.y/size*a.w;gl_Position=a;}";
  const LINE_FS = "precision mediump float;varying vec4 vc;void main(){gl_FragColor=vc;}";
  const RAD = Math.PI / 180;

  class View {
    constructor(canvas) {
      this.canvas = canvas;
      const gl = this.gl = canvas.getContext("webgl", { antialias: true, alpha: false });
      if (!gl) throw new Error("Your browser can't draw in 3D here (WebGL is off).");
      this.world = this.program(WORLD_VS, WORLD_FS);
      this.flat = this.program(FLAT_VS, FLAT_FS);
      this.line = this.program(LINE_VS, LINE_FS);
      this.buf = {};
      this.count = {};
      this.cam = { x: 0, y: 0, z: 200, yaw: 90, pitch: 35 };
      this.cut = 1e6;
      this.light = 1;
      this.through = false;
      this.tris = null;
    }
    program(vs, fs) {
      const gl = this.gl, p = gl.createProgram();
      for (const [type, src] of [[gl.VERTEX_SHADER, vs], [gl.FRAGMENT_SHADER, fs]]) {
        const s = gl.createShader(type);
        gl.shaderSource(s, src);
        gl.compileShader(s);
        if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
        gl.attachShader(p, s);
      }
      gl.linkProgram(p);
      const o = { p, a: {}, u: {} };
      for (let i = 0; i < gl.getProgramParameter(p, gl.ACTIVE_ATTRIBUTES); i++) { const n = gl.getActiveAttrib(p, i).name; o.a[n] = gl.getAttribLocation(p, n); }
      for (let i = 0; i < gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS); i++) { const n = gl.getActiveUniform(p, i).name; o.u[n] = gl.getUniformLocation(p, n); }
      return o;
    }
    put(name, data, stride) {
      const gl = this.gl;
      if (!this.buf[name]) this.buf[name] = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, this.buf[name]);
      gl.bufferData(gl.ARRAY_BUFFER, data, gl.DYNAMIC_DRAW);
      this.count[name] = data.length / stride;
    }
    use(prog, name, layout, stride) {
      const gl = this.gl;
      gl.useProgram(prog.p);
      gl.bindBuffer(gl.ARRAY_BUFFER, this.buf[name]);
      for (const l of Object.values(this.on || {})) gl.disableVertexAttribArray(l);
      this.on = prog.a;
      let o = 0;
      for (const [attr, n] of layout) {
        gl.enableVertexAttribArray(prog.a[attr]);
        gl.vertexAttribPointer(prog.a[attr], n, gl.FLOAT, false, stride * 4, o * 4);
        o += n;
      }
    }

    setMap(g) {
      const gl = this.gl, data = new Float32Array(g.count * 8);
      for (let i = 0; i < g.count; i++) {
        data.set(g.pos.subarray(i * 3, i * 3 + 3), i * 8);
        data.set(g.uv.subarray(i * 2, i * 2 + 2), i * 8 + 3);
        data.set(g.tint.subarray(i * 3, i * 3 + 3), i * 8 + 5);
      }
      this.put("world", data, 8);
      this.tris = g.pos;
      if (this.tex) gl.deleteTexture(this.tex);
      this.tex = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, this.tex);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, g.width, g.height, 0, gl.RGBA, gl.UNSIGNED_BYTE, g.atlas);
      for (const [k, v] of [[gl.TEXTURE_MIN_FILTER, gl.LINEAR], [gl.TEXTURE_MAG_FILTER, gl.LINEAR], [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE], [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE]]) gl.texParameteri(gl.TEXTURE_2D, k, v);
    }
    // colour(area) -> [r, g, b, a]
    setAreas(areas, colour) {
      const list = [...areas.values()], fill = new Float32Array(list.length * 42), edge = new Float32Array(list.length * 56);
      let f = 0, e = 0;
      for (const a of list) {
        const c = colour(a), nw = [a.x0, a.y0, a.nw], ne = [a.x1, a.y0, a.ne], se = [a.x1, a.y1, a.se], sw = [a.x0, a.y1, a.sw];
        for (const v of [nw, ne, sw, ne, se, sw]) { fill.set(v, f); fill.set(c, f + 3); f += 7; }
        for (const v of [nw, ne, ne, se, se, sw, sw, nw]) { edge.set(v, e); edge[e + 3] = c[0]; edge[e + 4] = c[1]; edge[e + 5] = c[2]; edge[e + 6] = 0.95; e += 7; }
      }
      this.put("fill", fill, 7);
      this.put("edge", edge, 7);
    }
    // overlay shapes: lines [{ a, b, c: [r,g,b,a], w }] and triangles [{ v: [p, p, p], c }]
    setOverlay(lines, tris) {
      const d = new Float32Array(lines.length * 72);
      let o = 0;
      for (const l of lines)
        for (const [p, q, s] of [[l.a, l.b, 1], [l.a, l.b, -1], [l.b, l.a, 1], [l.b, l.a, 1], [l.b, l.a, -1], [l.a, l.b, 1]]) {
          d.set(p, o); d.set(q, o + 3); d.set(l.c, o + 6); d[o + 10] = s; d[o + 11] = l.w || 2;
          o += 12;
        }
      this.put("lines", d, 12);
      const t = new Float32Array(tris.length * 21);
      o = 0;
      for (const k of tris) for (const v of k.v) { t.set(v, o); t.set(k.c, o + 3); o += 7; }
      this.put("shapes", t, 7);
    }

    // ---- the camera
    axes() {
      const { yaw, pitch } = this.cam, cy = Math.cos(yaw * RAD), sy = Math.sin(yaw * RAD), cp = Math.cos(pitch * RAD), sp = Math.sin(pitch * RAD);
      return { f: [cy * cp, sy * cp, -sp], r: [sy, -cy, 0], u: [cy * sp, sy * sp, cp] };
    }
    matrix() {
      const c = this.cam, { f, r, u } = this.axes(), w = this.canvas.width, h = this.canvas.height, t = 1 / Math.tan(70 * RAD / 2), near = 4, far = 40000;
      const dot = (a) => -(a[0] * c.x + a[1] * c.y + a[2] * c.z), s = t * h / w, A = (far + near) / (far - near), B = -2 * far * near / (far - near);
      const tf = dot(f);
      return new Float32Array([s * r[0], t * u[0], A * f[0], f[0], s * r[1], t * u[1], A * f[1], f[1], s * r[2], t * u[2], A * f[2], f[2], s * dot(r), t * dot(u), A * tf + B, tf]);
    }
    project(p) {
      const m = this.m || (this.m = this.matrix()), w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
      if (w < 4) return null;
      const x = (m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12]) / w, y = (m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13]) / w;
      return [(x + 1) / 2 * this.canvas.clientWidth, (1 - y) / 2 * this.canvas.clientHeight, w];
    }
    ray(px, py) {
      const { f, r, u } = this.axes(), w = this.canvas.clientWidth, h = this.canvas.clientHeight, k = Math.tan(70 * RAD / 2);
      const x = (px / w * 2 - 1) * k * w / h, y = (1 - py / h * 2) * k, d = [0, 1, 2].map((i) => f[i] + r[i] * x + u[i] * y), n = Math.hypot(...d);
      return { o: [this.cam.x, this.cam.y, this.cam.z], d: d.map((v) => v / n) };
    }
    lookAt(p, distance) {
      const { f } = this.axes();
      [this.cam.x, this.cam.y, this.cam.z] = [0, 1, 2].map((i) => p[i] - f[i] * distance);
    }

    // the nearest of the map's drawn faces along a ray (only their front, as they're drawn): { t, at, n } or null
    hitMap(ray) {
      const T = this.tris;
      if (!T) return null;
      const [ox, oy, oz] = ray.o, [dx, dy, dz] = ray.d;
      let best = 1e9, hit = -1;
      for (let i = 0; i < T.length; i += 9) {
        const ax = T[i], ay = T[i + 1], az = T[i + 2], e1x = T[i + 3] - ax, e1y = T[i + 4] - ay, e1z = T[i + 5] - az, e2x = T[i + 6] - ax, e2y = T[i + 7] - ay, e2z = T[i + 8] - az;
        const px = dy * e2z - dz * e2y, py = dz * e2x - dx * e2z, pz = dx * e2y - dy * e2x, det = e1x * px + e1y * py + e1z * pz;
        if (det > -1e-6) continue; // faces are clockwise seen from their front
        const tx = ox - ax, ty = oy - ay, tz = oz - az, u = (tx * px + ty * py + tz * pz) / det;
        if (u < 0 || u > 1) continue;
        const qx = ty * e1z - tz * e1y, qy = tz * e1x - tx * e1z, qz = tx * e1y - ty * e1x, v = (dx * qx + dy * qy + dz * qz) / det;
        if (v < 0 || u + v > 1) continue;
        const t = (e2x * qx + e2y * qy + e2z * qz) / det;
        if (t > 0 && t < best && oz + dz * t <= this.cut) { best = t; hit = i; }
      }
      if (hit < 0) return null;
      const a = [0, 1, 2].map((k) => T[hit + 3 + k] - T[hit + k]), b = [0, 1, 2].map((k) => T[hit + 6 + k] - T[hit + k]);
      const n = [b[1] * a[2] - b[2] * a[1], b[2] * a[0] - b[0] * a[2], b[0] * a[1] - b[1] * a[0]], l = Math.hypot(...n) || 1;
      return { t: best, at: ray.o.map((o, k) => o + ray.d[k] * best), n: n.map((x) => x / l) };
    }
    // the nearest area along a ray: { t, at, area } or null
    hitArea(ray, areas) {
      const [ox, oy, oz] = ray.o, [dx, dy, dz] = ray.d;
      let best = null, bt = 1e9;
      for (const a of areas.values()) {
        if (Math.min(a.nw, a.ne, a.se, a.sw) > this.cut) continue;
        // on its slope: meet the middle's height, then the height there
        let z = (a.nw + a.ne + a.se + a.sw) / 4, t = 0;
        if (Math.abs(dz) < 1e-4) continue;
        for (let k = 0; k < 4; k++) {
          t = (z - oz) / dz;
          const x = ox + dx * t, y = oy + dy * t;
          if (x < a.x0 - 64 || x > a.x1 + 64 || y < a.y0 - 64 || y > a.y1 + 64) { t = -1; break; }
          const nz = NavGen.zAt(a, x, y);
          if (Math.abs(nz - z) < 0.2) break;
          z = nz;
        }
        if (t <= 0 || t >= bt) continue;
        const x = ox + dx * t, y = oy + dy * t;
        if (x < a.x0 || x > a.x1 || y < a.y0 || y > a.y1) continue;
        bt = t;
        best = { t, at: [x, y, oz + dz * t], area: a };
      }
      return best;
    }

    draw() {
      const gl = this.gl, c = this.canvas, dpr = Math.min(window.devicePixelRatio || 1, 2), w = Math.round(c.clientWidth * dpr), h = Math.round(c.clientHeight * dpr);
      if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
      gl.viewport(0, 0, w, h);
      gl.clearColor(0.035, 0.043, 0.055, 1);
      gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
      const m = this.m = this.matrix();
      gl.enable(gl.DEPTH_TEST);
      gl.disable(gl.BLEND);
      if (this.count.world) {
        gl.enable(gl.CULL_FACE);
        gl.frontFace(gl.CW);
        this.use(this.world, "world", [["p", 3], ["t", 2], ["c", 3]], 8);
        gl.uniformMatrix4fv(this.world.u.m, false, m);
        gl.uniform1f(this.world.u.cut, this.cut);
        gl.uniform1f(this.world.u.light, this.light);
        gl.bindTexture(gl.TEXTURE_2D, this.tex);
        gl.drawArrays(gl.TRIANGLES, 0, this.count.world);
        gl.disable(gl.CULL_FACE);
      }
      gl.enable(gl.BLEND);
      gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
      gl.depthMask(false);
      const flat = (name, mode, fade, lift) => {
        if (!this.count[name]) return;
        this.use(this.flat, name, [["p", 3], ["c", 4]], 7);
        gl.uniformMatrix4fv(this.flat.u.m, false, m);
        gl.uniform1f(this.flat.u.cut, this.cut);
        gl.uniform1f(this.flat.u.fade, fade);
        gl.uniform1f(this.flat.u.lift, lift);
        gl.drawArrays(mode, 0, this.count[name]);
      };
      if (this.through) {
        gl.disable(gl.DEPTH_TEST);
        flat("fill", gl.TRIANGLES, 0.25, 2);
        flat("edge", gl.LINES, 0.35, 3);
        gl.enable(gl.DEPTH_TEST);
      }
      flat("fill", gl.TRIANGLES, 1, 2);
      flat("edge", gl.LINES, 1, 3);
      gl.disable(gl.DEPTH_TEST);
      flat("shapes", gl.TRIANGLES, 1, 3);
      if (this.count.lines) {
        this.use(this.line, "lines", [["p", 3], ["q", 3], ["c", 4], ["k", 2]], 12);
        gl.uniformMatrix4fv(this.line.u.m, false, m);
        gl.uniform2f(this.line.u.size, w / dpr, h / dpr);
        gl.drawArrays(gl.TRIANGLES, 0, this.count.lines);
      }
      gl.depthMask(true);
    }
  }
  self.NavView = { View };
})();
