// Объёмная кисть. Каждый жест это лента из 9 кадров: от раскрытой ладони до готового знака. Ленты нарисованы заранее по модели WebXR generic-hand
const LAST = 8, TOUCH = { left: [[.48, .398]], right: [[.58, .419]], wheel: [[.672, .457]], both: [[.524, .396], [.568, .4]] };      // где сошлись пальцы, в долях картинки
const src = k => `url(kisti/${k}.webp)`;
for (const k of ['left', 'right', 'wheel', 'both', 'two', 'one', 'fist']) new Image().src = `kisti/${k}.webp`;
// strip: лента, at: 0 раскрыта, 1 готовый знак
export function show(el, strip, at) { const k = Math.round(at * LAST), done = at > .97, key = strip + k + done; if (el.dataset.k === key) return; el.dataset.k = key; el.style.backgroundImage = src(strip); el.style.backgroundPosition = `${100 * k / LAST}% 0`;
  el.innerHTML = done ? (TOUCH[strip] || []).map(([x, y]) => `<i style="left:${100 * x}%;top:${100 * y}%"></i>`).join('') : '' }
export const still = k => { const e = document.createElement('div'); e.className = 'kist'; show(e, k === 'open' ? 'left' : k, k === 'open' ? 0 : 1); return e.outerHTML };
