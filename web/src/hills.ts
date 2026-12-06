// Three layers of rolling hills drawn as an SVG over the canvas, same shapes as the
// native viewer: far hills in hazy mauve, near hills almost black (aerial perspective).
const LAYERS = [
  { base: 0.885, amp: 22, freq: 0.0022, phase: 0.7, color: 'rgb(96 62 78)' },
  { base: 0.905, amp: 16, freq: 0.0031, phase: 2.1, color: 'rgb(48 30 42)' },
  { base: 0.935, amp: 12, freq: 0.0045, phase: 4.2, color: 'rgb(12 10 14)' },
];

export function createHills(): SVGSVGElement {
  const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  svg.id = 'hills';
  const draw = () => {
    const w = window.innerWidth, h = window.innerHeight, s = h / 720;
    svg.setAttribute('viewBox', `0 0 ${w} ${h}`);
    svg.innerHTML = LAYERS.map(({ base, amp, freq, phase, color }) => {
      let d = `M0 ${h}`;
      for (let x = 0; x <= w; x += 4) {
        // Sum of two sines gives a soft, natural skyline.
        const f = freq / s;
        const y = h * base - amp * s * (Math.sin(x * f + phase) + 0.45 * Math.sin(x * f * 3.1 + phase * 2));
        d += ` L${x} ${y.toFixed(1)}`;
      }
      return `<path d="${d} L${w} ${h} Z" fill="${color}"/>`;
    }).join('');
  };
  draw();
  window.addEventListener('resize', draw);
  return svg;
}
