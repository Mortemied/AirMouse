// Где стоит камера и хорошо ли видно руку. Числа в долях высоты кадра, поэтому подходят любой камере.
// Граница «далеко» замерена: мельче 0,13 распознавание теряет вялую руку, а пальцы начинают дрожать в несколько раз сильнее.
export const FAR = .13, NEAR = .5, BEST = [.17, .42];
export const PLACES = { top: 'Сверху', low: 'Снизу', left: 'Слева', right: 'Справа' };
// размер ладони: не уменьшается, когда рука немного повёрнута
export const palm = (l, as) => { const d = (i, j) => Math.hypot((l[i][0] - l[j][0]) * as, l[i][1] - l[j][1]); return Math.max(d(0, 5), d(0, 9), d(0, 17), 1.6 * d(5, 17)) };

export const SAY = {
  ok: ['Рука видна хорошо'],
  none: ['Руку не видно. Подними её'],
  far: ['Слишком далеко. Сядь ближе или подвинь камеру'],
  near: ['Слишком близко. Отодвинься'],
  edge: ['Рука выходит за край. Подвинь её к середине'],
  dark: ['Темно. Включи свет перед собой'],
  wait: ['Жду твою руку. Чтобы сменить руку, убери обе из кадра'],
  turn: ['Поверни ладонь к камере, пальцы вверх'],
};
// m: сообщение с точками руки. pose: проверять ли, что ладонь повёрнута к камере
export function verdict(m, pose) {
  if (!m || m.err) return { code: 'none', size: 0 }; const H = m.mine, dark = m.lum < 45 || H && H.b < 38; if (m.wait && !H) return { code: 'wait', size: 0 }; if (!H) return { code: m.lum < 55 ? 'dark' : 'none', size: 0 };
  const as = m.w / m.h, l = []; for (let i = 0; i < 21; i++) l.push([H.l[2 * i] / 1e4, H.l[2 * i + 1] / 1e4]); const size = palm(l, as), d = (i, j) => Math.hypot((l[i][0] - l[j][0]) * as, l[i][1] - l[j][1]);
  const xs = l.map(p => p[0]), ys = l.map(p => p[1]), edge = Math.min(...xs) < .02 || Math.max(...xs) > .98 || Math.min(...ys) < .02 || Math.max(...ys) > .98;
  const cr = (l[5][0] - l[0][0]) * (l[17][1] - l[0][1]) - (l[5][1] - l[0][1]) * (l[17][0] - l[0][0]), front = cr > 0 !== !!H.r, up = l[0][1] - l[9][1] > .5 * d(0, 9), wide = d(5, 17) > .36 * d(0, 9);
  return { size, code: size > NEAR ? 'near' : edge ? 'edge' : size < FAR ? 'far' : dark ? 'dark' : pose && !(front && up && wide) ? 'turn' : 'ok' } }
// Чтобы надпись не мигала: новый ответ показываем, когда он продержался
export class Judge { constructor(pose) { this.pose = pose; this.code = ''; this.next = ''; this.since = 0; this.from = 0; this.size = 0 }
  see(m, t) { const v = verdict(m, this.pose); this.size = v.size ? this.size ? this.size + (v.size - this.size) * .25 : v.size : 0; if (v.code !== this.next) { this.next = v.code; this.since = t } if (v.code !== this.code && (!this.code || t - this.since > (v.code === 'none' || v.code === 'wait' ? 700 : 400))) { this.code = v.code; this.from = t } return this.code } }

// ---------- контур руки поверх живого видео ----------
const HAND = [[-.117, .993], [-.392, .775], [-.577, .446], [-.696, .185], [-.89, .068], [-.256, .008], [-.307, -.348], [-.311, -.564], [-.294, -.751], [0, 0], [.048, -.407], [.092, -.635], [.131, -.817], [.22, .101], [.351, -.258], [.437, -.459], [.508, -.631], [.403, .278], [.584, .035], [.698, -.115], [.796, -.261]];
const off = document.createElement('canvas');
export function ghost(x, w, h, right, alpha) { // рисует в кадре без зеркала, зеркалит его уже окно
  off.width = w; off.height = h; const g = off.getContext('2d'), s = h * .25, k = right ? -1 : 1, P = HAND.map(p => [w * (right ? .33 : .67) + p[0] * s * k, h * .56 + p[1] * s]);
  g.lineCap = g.lineJoin = 'round'; g.strokeStyle = g.fillStyle = '#fff'; g.lineWidth = s * .3; g.beginPath(); for (const c of [[1, 2, 3, 4], [5, 6, 7, 8], [9, 10, 11, 12], [13, 14, 15, 16], [17, 18, 19, 20]]) c.forEach((i, n) => n ? g.lineTo(...P[i]) : g.moveTo(...P[i])); g.stroke(); g.beginPath(); [0, 1, 2, 5, 9, 13, 17].forEach((i, n) => n ? g.lineTo(...P[i]) : g.moveTo(...P[i])); g.closePath(); g.fill(); g.stroke();
  x.save(); x.globalAlpha = alpha; x.drawImage(off, 0, 0); x.restore() }

export const tips = (place, face) => [
  { top: 'Камера смотрит прямо на тебя.', low: 'Камера у нижнего края экрана, посередине, и наклонена вверх, к лицу.', left: 'Камера рядом с экраном, на высоте глаз, повёрнута к лицу.', right: 'Камера рядом с экраном, на высоте глаз, повёрнута к лицу.' }[place],
  face ? 'Рука сбоку от лица и глаза не закрывает.' : 'Рука сбоку от лица, локоть на столе.',
  face ? 'Свет спереди. На очках не должно быть бликов.' : 'Свет спереди, окно не за спиной.',
  ...(face ? ['После настройки камеру не двигай.'] : [])];
// Видно ли лицо для взгляда. eye: ширина глаза в точках картинки
export function face(m) { const f = m?.vz?.face; if (!f) return ['none', 'Лица не видно. Сядь перед камерой']; if (f.cover) return ['cover', 'Рука закрывает глаза. Отведи её в сторону']; if (f.cut) return ['edge', 'Глаза выходят за край кадра. Поверни камеру, чтобы лицо было посередине']; if (f.y - f.s < -.5 || Math.abs(f.x) + f.s > .5 * (m?.size ? m.size[0] / m.size[1] : 16 / 9)) return ['edge', 'Лицо у самого края кадра. Поверни камеру, чтобы лицо было посередине: ближе к экрану глаза уйдут из кадра']; if (f.eye < 17) return ['far', 'Лицо далеко. Сядь ближе или приблизь камеру']; if (Math.abs(f.yaw) > .75) return ['side', 'Камера видит лицо сбоку. Поверни её к себе']; return ['ok', f.eye < 26 ? 'Лицо видно, но мелко. Ближе будет точнее' : 'Лицо видно хорошо'] }
