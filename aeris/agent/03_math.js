'use strict';

Echo.math = {
  projectFn: null,
  projectCamera: null,
  projectPoints: null,
  projectOutput: null,
  vec3(base, offset) {
    return [base.add(offset).readFloat(), base.add(offset + 4).readFloat(), base.add(offset + 8).readFloat()];
  },
  add(a, b) { return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]; },
  sub(a, b) { return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]; },
  scale(a, s) { return [a[0] * s, a[1] * s, a[2] * s]; },
  dot(a, b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; },
  length(a) { return Math.hypot(a[0], a[1], a[2]); },
  finite(a) { return Array.isArray(a) && a.length === 3 && a.every(Number.isFinite); },
  normalize(a) {
    const length = this.length(a);
    return length > 1e-6 && Number.isFinite(length) ? this.scale(a, 1 / length) : null;
  },
  angleDegrees(a, b) {
    const na = this.normalize(a);
    const nb = this.normalize(b);
    if (na === null || nb === null) return Infinity;
    const cosine = Math.max(-1, Math.min(1, this.dot(na, nb)));
    return Math.acos(cosine) * 180 / Math.PI;
  },
  expAlpha(lambda, deltaTime) {
    if (!Number.isFinite(lambda) || !Number.isFinite(deltaTime) || lambda <= 0 || deltaTime <= 0) return 0;
    return 1 - Math.exp(-lambda * deltaTime);
  },
  smoothDirection(current, desired, lambda, deltaTime) {
    const alpha = this.expAlpha(lambda, deltaTime);
    const blended = this.add(this.scale(current, 1 - alpha), this.scale(desired, alpha));
    return this.normalize(blended);
  },
  worldToScreen(camera, point) {
    const delta = this.sub(point, camera.position);
    const x = this.dot(delta, camera.right);
    const y = this.dot(delta, camera.up);
    const z = this.dot(delta, camera.forward);
    if (!Number.isFinite(z) || z <= 0.01) return null;
    const sx = camera.center[0] * (1 + x / (z * camera.tanHalfFovX));
    const sy = camera.center[1] * (1 - y / (z * camera.tanHalfFovY));
    if (![sx, sy].every(Number.isFinite)) return null;
    return { x: sx, y: sy, depth: z, inside: sx >= 0 && sy >= 0 && sx <= camera.center[0] * 2 && sy <= camera.center[1] * 2 };
  },
  projectBatch(camera, points) {
    const runtime = Echo.state.render?.nativeRuntimeModule;
    if (Echo.state.render?.nativeBackend !== 'cpp' || !runtime ||
        points.length > 1024) return null;
    this.projectFn ??= new NativeFunction(
      runtime.getExportByName('echo_runtime_project_points'), 'int',
      ['pointer', 'pointer', 'uint32', 'pointer'], 'win64');
    this.projectCamera ??= Memory.alloc(16 * 8);
    this.projectPoints ??= Memory.alloc(1024 * 3 * 8);
    this.projectOutput ??= Memory.alloc(1024 * 5 * 8);
    const values = [...camera.position, ...camera.right, ...camera.up,
      ...camera.forward, ...camera.center, camera.tanHalfFovX,
      camera.tanHalfFovY];
    for (let index = 0; index < values.length; index++)
      this.projectCamera.add(index * 8).writeDouble(values[index]);
    for (let index = 0; index < points.length; index++)
      for (let axis = 0; axis < 3; axis++)
        this.projectPoints.add((index * 3 + axis) * 8)
          .writeDouble(points[index][axis]);
    if (this.projectFn(this.projectCamera, this.projectPoints,
        points.length, this.projectOutput) !== 1) return null;
    const screens = [];
    for (let index = 0; index < points.length; index++) {
      const row = this.projectOutput.add(index * 5 * 8);
      screens.push(row.add(32).readDouble() === 1 ? {
        x: row.readDouble(), y: row.add(8).readDouble(),
        depth: row.add(16).readDouble(),
        inside: row.add(24).readDouble() === 1
      } : null);
    }
    return screens;
  }
};

