window.clamp = (x, a, b) => Math.max(a, Math.min(b, x));
window.lerp = (a, b, t) => a + (b - a) * t;
window.clamp01 = (x) => Math.max(0, Math.min(1, x));
window.smooth = (x) => { x = window.clamp01(x); return x * x * (3 - 2 * x); };
window.easeOut = (x) => { x = window.clamp01(x); return 1 - Math.pow(1 - x, 3); };
window.ramp = (t, a, b) => window.clamp01((t - a) / Math.max(1e-6, b - a));
window.windowInOut = (t, a, b, d) => window.smooth(window.ramp(t, a, a + d)) *
  (1 - window.smooth(window.ramp(t, b - d, b)));
window.set = (id, style) => {
  const el = typeof id === 'string' ? document.getElementById(id) : id;
  if (!el) return null;
  Object.assign(el.style, style);
  return el;
};
window.setText = (id, text) => {
  const el = typeof id === 'string' ? document.getElementById(id) : id;
  if (el) el.textContent = text;
};
