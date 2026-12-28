// Настройка взгляда и руки: какие точки и в каком порядке показать. Числа лица собирает и считает программа, здесь только экран
import { show as kist } from './kist.js';
import { arrow, nod, turn, nose, near, pose, rest as cup } from './risunki.js';
const $ = i => document.getElementById(i), wait = ms => new Promise(r => setTimeout(r, ms)), post = (u, d = {}) => fetch(u, { method: 'POST', body: JSON.stringify(d) }).then(r => r.json()), frame = () => new Promise(requestAnimationFrame);
export class Stop extends Error { }
export const mix = a => { const b = [...a]; for (let i = b.length - 1; i > 0; i--) { const j = Math.floor(Math.random() * (i + 1)); [b[i], b[j]] = [b[j], b[i]] } return b };
const far = (a, b) => Math.hypot(a[0] - b[0], (a[1] - b[1]) * .6);
// порядок случайный, но следующая точка не рядом с прошлой: тогда виден скачок глаз
export const route = (list, from = [.5, .5]) => { const left = mix(list), out = []; while (left.length) { let i = left.findIndex(p => far(p, from) > .25); if (i < 0) i = left.reduce((k, p, n) => far(p, from) > far(left[k], from) ? n : k, 0); from = left.splice(i, 1)[0]; out.push(from) } return out };
// каждая поза получает точки по всему экрану: все столбцы и почти все ряды, а вместе позы закрывают весь экран
const spread = (X, Y, order, n) => [...Array(n).keys()].map(k => X.map((x, i) => [x, Y[(order[i] + k) % Y.length]]));
export const EXACT = spread([.04, .19, .35, .5, .65, .81, .96], [.05, .23, .41, .59, .77, .95], [0, 1, 4, 3, 2, 5, 0], 6), FAST = spread([.05, .28, .5, .72, .95], [.06, .5, .94], [0, 2, 1, 0, 2], 3), NINE = [.08, .5, .92].flatMap(y => [.06, .5, .94].map(x => [x, y]));
// новые точки для проверки: по одной почти в каждой клетке, но не в её середине
const TEST = n => route(mix([...Array(12).keys()]).slice(0, n).map(k => [(k % 4 + .2 + .6 * Math.random()) / 4, (Math.floor(k / 4) + .2 + .6 * Math.random()) / 3]));
const EYES = 'Глаза остаются на точке';
const MOVES = { nod: ['Медленно кивай, вниз и вверх', EYES, nod], turn: ['Медленно поворачивай голову, влево и вправо', EYES, turn], circle: ['Рисуй носом круг', EYES, nose], near: ['Наклонись ближе к экрану, потом назад', EYES, near] };
// позы: [рисунок, что сделать, движение головы на одной точке, пояснение]. Начинаем с рабочей позы, остальные вокруг неё, а в самом конце она же для проверки
const WORK = 'Сядь так, как обычно работаешь';
const POSES = [['front', WORK, 'circle', [.5, .5], 'Не прямее и не ближе, чем всегда'], ['back', 'Откинься на спинку', 'nod', [.85, .2]], ['near', 'Сядь ближе к экрану', 'turn', [.15, .2]], ['left', 'Сдвинься левее', 'nod', [.85, .8]], ['far', 'Отодвинься подальше', 'turn', [.15, .8]], ['right', 'Сдвинься правее', 'circle', [.5, .5]]];
const SHORT = POSES.slice(0, 3);
const WHY = { face: 'Лица не видно', hand: 'Рука закрывает глаза', cut: 'Глаза выходят за край кадра. Сядь чуть дальше', blink: 'Смотри на точку' };
let sound = null; const click = (f = 880) => { try { sound = sound || new AudioContext(); const o = sound.createOscillator(), g = sound.createGain(); o.frequency.value = f; g.gain.setValueAtTime(.18, sound.currentTime); g.gain.exponentialRampToValueAtTime(.001, sound.currentTime + .18); o.connect(g).connect(sound.destination); o.start(); o.stop(sound.currentTime + .2) } catch { } };

const lost = get => get()?.err ? 'Нет картинки с камеры' : 'Руку не видно. Подними её';

export class Stage {
  constructor(get) { this.get = get; this.id = Math.floor(Math.random() * 1e6) * 1000; this.off = false; this.weak = []; this.seat = 0 }                 // get(): последнее сообщение программы
  async open(kind) { if ((screen.availLeft || 0) !== 0 && screen.isExtended) throw new Stop('screen'); $('stage').hidden = false; $('s-rec').hidden = !this.get()?.vz?.rec; this.words(''); await document.documentElement.requestFullscreen().catch(() => { }); await wait(700); this.gone = () => { if (!this.whole()) this.off = true }; if (!this.whole()) throw new Stop('full'); document.addEventListener('fullscreenchange', this.gone); addEventListener('resize', this.gone); await post('/cal/start', { kind }); await wait(150) }
  whole() { return !!document.fullscreenElement && Math.abs(innerWidth - screen.width) < 12 && Math.abs(innerHeight - screen.height) < 12 } // точки считаем в долях всего экрана, поэтому окно обязано его занимать
  async close() { document.removeEventListener('fullscreenchange', this.gone); removeEventListener('resize', this.gone); $('stage').hidden = true; $('s-dot').hidden = true; if (document.fullscreenElement) await document.exitFullscreen().catch(() => { }) }
  check() { if (this.off) throw new Stop('esc'); if (this.get()?.vz?.cal?.slid) throw new Stop('slid') }
  words(big, more = '', art = '') { $('s-dot').hidden = true; $('s-words').hidden = !big; $('s-big').textContent = big; $('s-more').textContent = more; $('s-art').innerHTML = art; this.hint('') }
  hint(s, at) { const e = $('s-hint'); e.textContent = s; if (at) e.style.top = far(at, [.5, .5]) > .2 ? '50%' : '75%' }                      // на экране только точка. Слова появляются, лишь если лицо пропало
  async say(big, more, art, ms = 2600) { this.words(big, more, art); for (const t = performance.now(); performance.now() - t < ms;) { await wait(50); this.check() } }
  async rest(sec, done) { let go = false; const key = e => { if (e.code === 'Space') go = true }; addEventListener('keydown', key); try { for (let n = sec; n > 0 && !go; n--) { this.words('Отдохни', `Поморгай, посмотри вдаль. ${done}. Дальше через ${n}`, cup); for (let i = 0; i < 20 && !go; i++) { await wait(50); this.check() } } } finally { removeEventListener('keydown', key) } }
  face() { const f = this.get()?.vz?.face; return f && [f.x / f.s, f.y / f.s, 4 * Math.log(f.s), 3 * f.yaw, 3 * f.pitch] }
  // попросить сесть иначе и дождаться, пока человек пересядет и успокоится. Не пересел за 7 секунд: идём дальше, ничего страшного
  async sit(big, more, art, least = 1700) { this.seat++; const was = this.face(), way = (a, b) => a && b ? Math.hypot(...a.map((v, i) => v - b[i])) : 0; let last = null, calm = 0; const t = performance.now(); this.words(big, more, art); for (; ;) { await wait(100); this.check(); const f = this.face(), long = performance.now() - t; calm = f && last && way(f, last) < .05 ? calm + 100 : 0; last = f; if (long > least && calm >= 400 && (!was || way(f, was) > .15) || long > 7000) break } await this.inside() }
  // глаза должны быть в кадре целиком: иначе точки на них выдуманы, и такие показы только портят взгляд
  async inside() { for (const t = performance.now(); this.get()?.vz?.face?.cut && performance.now() - t < 15000;) { this.words('Глаза выходят за край кадра', 'Отодвинься чуть дальше, чтобы камера видела всё лицо'); await wait(150); this.check() } }
  put([x, y]) { $('s-dot').style.transform = `translate(${x * innerWidth}px, ${y * innerHeight}px)` }
  // точка появляется большой и сразу сжимается: взгляд сам за неё цепляется
  pop() { $('s-dot').firstElementChild.animate([{ transform: 'scale(4.5)', opacity: .35 }, { transform: 'scale(1)', opacity: 1 }], { duration: 380, easing: 'cubic-bezier(.2,.7,.3,1)' }) }
  // показать точку и дождаться, пока программа её снимет. Возвращает, получилось ли
  async dot(p, part, { how = '', need = .5, old = 0 } = {}) { this.check(); $('s-words').hidden = true; const d = $('s-dot'), fill = d.querySelector('.fill'); this.put(p); fill.style.strokeDasharray = '0 100'; d.hidden = false; this.pop(); const id = ++this.id; await frame(); if (!(await post('/cal/point', { id, x: p[0], y: p[1], part, how, need, old, seat: this.seat })).ok) throw new Stop('gone'); let bad = 0, none = 0;
    for (; ;) { await frame(); this.check(); const c = this.get()?.vz?.cal; none = c ? 0 : none || performance.now(); if (none && performance.now() - none > 2000) throw new Stop('gone'); if (!c || c.id !== id) continue; fill.style.strokeDasharray = `${c.p * 100} 100`; const err = this.get()?.err; bad = c.why || err ? bad || performance.now() : 0; this.hint(bad && performance.now() - bad > 1200 ? err ? 'Нет картинки с камеры. Остановить: Esc' : WHY[c.why] : '', p); if (c.done) { this.hint(''); if (!c.weak) fill.style.strokeDasharray = '100 100'; await wait(c.weak ? 0 : 90); if (c.weak) this.weak.push(p); return !c.weak } } }
  async out(side, big, more) { this.check(); this.words(big, more, arrow(side)); await wait(1500); const id = ++this.id; await post('/cal/point', { id, x: .5, y: .5, part: 'out', how: side }); const t = performance.now(); for (; ;) { await wait(60); this.check(); const c = this.get()?.vz?.cal; if (c?.id === id && c.done || performance.now() - t > 6000) break } click(); await wait(250) }
  // точка бежит через углы и на каждом стоит секунду. Возвращает, где она была в каждый миг
  async run(corners, how, speed) { this.check(); $('s-words').hidden = true; $('s-dot').querySelector('.fill').style.strokeDasharray = '0 100'; const R = 34, px = ([x, y]) => [x ? innerWidth - R : R, y ? innerHeight - R : R], P = corners.map(px), legs = P.slice(1).map((b, i) => glide(Math.hypot(b[0] - P[i][0], b[1] - P[i][1]), speed)), HOLD = 1000, all = HOLD * P.length + legs.reduce((a, g) => a + g.long, 0);
    const at = t => { for (let i = 0; i < P.length; i++) { if (t < HOLD || i === P.length - 1) return P[i]; t -= HOLD; if (t < legs[i].long) { const k = legs[i].at(t); return [P[i][0] + (P[i + 1][0] - P[i][0]) * k, P[i][1] + (P[i + 1][1] - P[i][1]) * k] } t -= legs[i].long } };
    const show = p => this.put([p[0] / innerWidth, p[1] / innerHeight]); show(P[0]); $('s-dot').hidden = false; this.pop(); await wait(500); const id = ++this.id, a = performance.now(); if (!(await post('/cal/point', { id, part: 'edge', how })).ok) throw new Stop('gone'); const t0 = (a + performance.now()) / 2, path = [];
    for (let last = -99; ;) { const now = await frame(), t = Math.max(0, now - t0), p = at(Math.min(t, all)); show(p); if (t - last >= 28) { last = t; path.push([Math.round(t), +(p[0] / innerWidth).toFixed(4), +(p[1] / innerHeight).toFixed(4)]) } this.check(); if (t >= all) return { id, path } } }
}
// ровный ход с мягким началом и концом: доля пути в миг t
export function glide(way, speed, soft = 300) { const v = speed / 1000, full = way / v, long = full + soft; return { long, at: t => { const s = t < soft ? v * t * t / (2 * soft) : t > long - soft ? way - v * (long - t) ** 2 / (2 * soft) : v * (t - soft / 2); return Math.max(0, Math.min(1, s / way)) } } }
const TL = [0, 0], TR = [1, 0], BR = [1, 1], BL = [0, 1], ENDS = { top: [TL, TR], right: [TR, BR], bottom: [BL, BR], left: [TL, BL] };

async function edge(s) { const speed = 2 * (innerWidth + innerHeight) / 14; await s.say('Теперь веди глазами за точкой', 'Она медленно обойдёт экран по самому краю, потом обратно', '', 3200);
  const runs = [await s.run([TL, TR, BR, BL, TL], 'cw', speed)]; await wait(400); runs.push(await s.run([TL, BL, BR, TR, TL], 'ccw', speed)); s.words('Секунду'); let r = await post('/cal/track', { runs });
  if (r.ok && r.bad.length) { await s.say(r.bad.length === 1 ? 'Повторим одну сторону' : 'Повторим эти стороны', 'Там глаза отвлеклись', '', 2000); const more = []; for (const k of r.bad) more.push(await s.run([...ENDS[k], ENDS[k][0]], k, speed)); s.words('Секунду'); r = await post('/cal/track', { runs: more }) } return r }

export async function full(get, exact = true) { const s = new Stage(get), begun = performance.now(); try {
  await s.open(exact ? 'full' : 'fast'); await s.say('Сейчас появятся точки. Смотри в середину каждой', 'Пока кольцо не замкнётся. Двигаться можно, замирать не надо', '', 4200);
  const need = exact ? .7 : .5, poses = exact ? POSES : SHORT, sets = exact ? EXACT : FAST, seen = {}; let done = 0; s.all = sets.flat().length;
  for (let k = 0; k < poses.length; k++) { const [art, big, how, at, note] = poses[k], list = route(sets[k]), half = Math.ceil(list.length / 2);
    if (exact && (k === 2 || k === 4)) await s.rest(5, `Готово ${k} из ${poses.length}`);
    await s.sit(big, note || '', pose(art), seen.sit ? 1500 : 3200); seen.sit = 1;
    for (const p of list.slice(0, half)) await s.dot(p, 'main', { need });
    const [b, m, a] = MOVES[how]; await s.say(b, m, a, seen[how] ? 1500 : 2300); seen[how] = 1; await s.dot(at, 'move', { how });
    for (const p of list.slice(half)) await s.dot(p, 'main', { need }); done += list.length; if (s.weak.length > Math.max(4, done / 2)) return { fail: 'face' } }
  s.words('Секунду'); const c = await post('/cal/check'); s.check(); if (!c.ok) return { fail: c.why }; const redo = [...s.weak.splice(0).map(p => [p, 0]), ...c.again.map(q => [[q.x, q.y], q.id])].slice(0, 6); if (redo.length) { s.words(''); for (const [p, old] of redo) await s.dot(p, 'main', { need, old }) }
  const t = exact ? [TEST(8), TEST(8)] : [TEST(4), TEST(5)]; for (const p of t[0]) await s.dot(p, 'test', { how: 'same', need });          // проверка в той же позе
  s.words('Считаю', 'Секунду'); const f = await post('/cal/fit'); s.check(); if (!f.ok) return { fail: f.why }; if (exact) { await s.rest(5, 'Осталось чуть больше минуты'); const e = await edge(s); if (!e.ok) return { fail: e.why || 'gone' } }
  await s.say('Теперь посмотри мимо экрана', 'Услышишь щелчок, и переводи взгляд дальше', '', 2600); await s.out('left', 'Посмотри левее экрана', 'На стену или стол рядом'); await s.out('right', 'Посмотри правее экрана', ''); await s.out('top', 'Посмотри выше экрана', ''); await s.out('bottom', 'Посмотри на клавиатуру', ''); if (exact) { await s.out('bottom', 'И ещё раз на клавиатуру', '') }
  await s.sit('Привстань и сядь, как обычно работаешь', 'Это проверка, последние точки', pose('front'), 3600); for (const p of t[1]) await s.dot(p, 'test', { how: 'moved', need }); s.words('Считаю', 'Секунду'); const r = await post('/cal/end'); return { ...r, exact, sec: Math.round((performance.now() - begun) / 1000) };
} catch (e) { await post('/cal/stop'); if (e instanceof Stop) return { fail: e.message }; throw e } finally { await s.close() } }

const few = async (get, kind, list, part, words, need, later = []) => { const s = new Stage(get); try { await s.open(kind); await s.say(...words, '', 1700); for (const p of route(list)) await s.dot(p, part, { need }); for (const [art, big, dots] of later) { await s.sit(big, '', pose(art), 1500); for (const p of dots) await s.dot(p, part, { need }) } s.words('Секунду'); return await post('/cal/end') } catch (e) { await post('/cal/stop'); if (e instanceof Stop) return { fail: e.message }; throw e } finally { await s.close() } };
// Короткая проверка: девять точек в рабочей позе, потом по три в двух других. По одной позе видно только общий сдвиг, а сел иначе, и взгляд уезжал вверх или вниз. Шесть точек в двух новых позах помогают больше, чем шесть лишних в той же (proverka/dnevnoy.cpp)
const LATER = [['back', 'Откинься на спинку', [[.06, .08], [.94, .5], [.5, .92]]], ['near', 'Сядь ближе к экрану', [[.94, .92], [.06, .5], [.5, .08]]]];
export const short = get => few(get, 'short', NINE, 'short', ['Смотри на точки', 'Пятнадцать точек, по пути дважды сядешь иначе'], .5, LATER);
export const test = get => few(get, 'test', TEST(8), 'test', ['Проверка точности', 'Восемь точек. Сиди, как сидишь'], .6);
export const more = (get, points) => few(get, 'more', points, 'main', ['Доберём точки', 'Только там, где было неточно'], 1);

// ---------- рука: удобная область, расслабленная кисть, щепоть ----------
// Рука. want: о чём просить, n раз через every секунд. strip и at: что показывает нарисованная кисть через t секунд после сигнала
const ease = t => { t = Math.max(0, Math.min(1, t)); return t * t * (3 - 2 * t) }, sign = (a, b) => t => ease((t - a) / .3) - ease((t - b) / .3);
export const STEPS = [
  { part: 'area', big: 'Поводи рукой, где удобно', more: 'Локоть на столе, ладонь к камере. Обведи всё место, куда рука достаёт без усилия', sec: 7 },
  { part: 'still', big: 'Подержи руку просто так', more: 'Расслабь кисть перед камерой. Ничего не нажимай', sec: 6 },
  { part: 'left', big: 'Левый щелчок по сигналу', more: 'Коснись большим пальцем указательного и сразу разведи', want: 'L', n: 6, every: 2, strip: 'left', at: sign(0, .5) },
  { part: 'right', big: 'Правый щелчок по сигналу', more: 'Коснись большим пальцем среднего и сразу разведи', want: 'R', n: 6, every: 2, strip: 'right', at: sign(0, .5) },
  { part: 'sideleft', big: 'Поверни ладонь боком. Левый щелчок по сигналу', more: 'Поверни кисть примерно наполовину от камеры, как бывает во время работы', want: 'L', n: 4, every: 2, strip: 'left', at: sign(0, .5), side: true },
  { part: 'sideright', big: 'Так же боком. Правый щелчок по сигналу', more: 'Большой палец к среднему, и сразу разведи', want: 'R', n: 4, every: 2, strip: 'right', at: sign(0, .5), side: true },
  { part: 'wheel', big: 'Щелчок колёсиком по сигналу', more: 'Покажи два пальца и сразу раскрой ладонь', want: 'm', n: 6, every: 2.6, strip: 'two', at: sign(0, .9) },
  { part: 'lefthold', big: 'Подержи левую', more: 'По сигналу сведи большой и указательный. Держи до второго сигнала', want: 'LH', n: 2, every: 4.2, till: 2.3, strip: 'left', at: sign(0, 2.3) },
  { part: 'righthold', big: 'Подержи правую', more: 'По сигналу сведи большой и средний. Держи до второго сигнала', want: 'RH', n: 2, every: 4.2, till: 2.3, strip: 'right', at: sign(0, 2.3) },
  { part: 'roll', big: 'Прокрутка по сигналу', more: 'Покажи два пальца и сразу потяни руку вверх. После второго сигнала раскрой ладонь', want: 'S', n: 2, every: 4.4, till: 2.4, strip: 'two', at: sign(0, 2.4), up: t => -9 * (ease((t - .3) / .5) - ease((t - 2.5) / .5)) },
  { part: 'work', big: 'А теперь просто двигай рукой', more: 'Как будто ищешь что-то на экране. Ничего не нажимай', sec: 10 }];
// ui: art нарисованная кисть, words, bar, warn, pips. Возвращает итог или null, если человек ушёл
export async function hand(get, ui, alive) { const all = STEPS.reduce((a, s) => a + 2.2 + (s.sec || s.n * s.every), 0); let spent = 0, bar = 0; const off = () => Promise.all([post('/cal/stop'), post('/hand/stop')]).then(() => null), seen = () => get()?.hands?.length > 0, put = v => ui.bar(bar = Math.max(bar, v / all));
  const hold = async (sec, each) => { const t = performance.now(); for (let k; (k = (performance.now() - t) / 1000) < sec;) { await frame(); if (!alive()) return false; put(spent + k); each?.(k) } spent += sec; return true };
  const visible = async () => { let warned = false; while (!seen()) { if (!alive()) return false; ui.warn(lost(get)), warned = true; await wait(60) } if (warned) { ui.warn(''); await wait(500) } return alive() };
  let reach = null; await post('/cal/start', { kind: 'hand' }); await post('/hand/start');
  for (const s of STEPS) { ui.words(s.big, s.more); ui.pips(s.want ? Array(s.n).fill('') : []); ui.art.style.transform = ''; kist(ui.art, s.strip || 'left', 0); if (s.part === 'still') reach = await post('/cal/end');
    if (!await hold(1, k => s.at && kist(ui.art, s.strip, 0)) || !await hold(1.2, k => s.at && kist(ui.art, s.strip, s.at(k * .8)))) return off(); if (!await visible()) return off();
    if (s.part === 'area') { const id = Math.floor(Math.random() * 1e8); await post('/cal/point', { id, part: 'area' }); await post('/hand/part', { name: 'area' }); for (const t = performance.now(); ;) { await wait(50); if (!alive()) return off(); const c = get()?.vz?.cal; if (c?.id === id) { put(spent + s.sec * c.p); ui.warn(c.why || get()?.err ? lost(get) : ''); if (c.done) break } else if (performance.now() - t > 5000) return off() } spent += s.sec; click(660); continue }
    if (!(await post('/hand/part', { name: s.part })).ok) return off();
    if (!s.want) { if (!await hold(s.sec, () => ui.warn(seen() ? '' : lost(get)))) return off(); click(660); continue }
    const marks = Array(s.n).fill('');
    for (let i = 0; i < s.n; i++) { if (!await visible()) return off(); marks[i] = 'here'; ui.pips(marks); await post('/hand/cue', { want: s.want }); click(990); let ok = false, two = !s.till;
      if (!await hold(s.every, k => { kist(ui.art, s.strip, s.at(k)); ui.art.style.transform = s.up ? `translateY(${s.up(k)}%)` : s.side ? 'scaleX(.6)' : ''; if (!two && k > s.till) two = true, click(560); const h = get()?.hc; if (k > .25 && h) ok = h.ok; marks[i] = ok ? 'ok' : 'here'; ui.pips(marks) })) return off(); marks[i] = ok ? 'ok' : 'no'; ui.pips(marks) } }
  ui.warn(''); ui.words('Считаю', 'Несколько секунд'); ui.pips([]); const r = await post('/hand/end'); return { ...r, reach } }

