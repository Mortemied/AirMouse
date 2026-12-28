// Жесты: список, большая кисть, которая показывает знак, и какая кнопка нажата прямо сейчас
import { show, still } from './kist.js';
const $ = i => document.getElementById(i), now = () => performance.now(), calm = matchMedia('(prefers-reduced-motion: reduce)').matches, byFinger = () => document.body.dataset.way === 'B';
export const PRESS = { press: ['left'], drag: ['left'], right: ['right'], aim: ['right'], shot: ['left', 'right'], mid: ['wheel'], midhold: ['wheel'], peace: ['wheel'] }, HOLD = ['drag', 'aim', 'shot', 'midhold'];
const LIVE = { press: 'left', drag: 'drag', right: 'right', aim: 'right', mid: 'wheel', peace: 'wheel', midhold: 'mhold', shot: 'both', roll: 'roll', fist: 'fist' };
const ease = t => { t = Math.max(0, Math.min(1, t)); return t * t * (3 - 2 * t) }, to = (t, a, b) => ease((t - a) / .35) - ease((t - b) / .35), glide = t => Math.sin(t * 2.1) * 9;
const tap = k => t => [k, to(t, .4, .95) + to(t, 1.6, 9)], keep = k => t => [k, to(t, .3, 99)];
// жест: заголовок, что он делает, лента и кадр в каждый миг, сдвиг кисти в процентах
const SHOW = {
  move: ['Движение курсора', 'Подними руку и раскрой ладонь к камере. Курсор идёт за рукой.', () => ['left', 0], t => [glide(t), 0]],
  left: ['Левый щелчок', 'Коснись большим пальцем указательного и разведи. Два раза подряд: двойной щелчок.', tap('left')],
  right: ['Правый щелчок', 'Коснись большим пальцем среднего и разведи. Держишь: правая остаётся зажатой.', tap('right')],
  wheel: ['Щелчок колёсиком', 'Подними указательный и средний, остальные согни, и сразу убери. Щелчок будет, когда уберёшь.', t => ['two', to(t, .3, 1.3)]],
  drag: ['Перетаскивание', 'Сведи большой и указательный, держи и веди рукой. Разведи пальцы, чтобы отпустить.', keep('left'), t => [t > .7 ? glide(t - .7) : 0, 0]],
  both: ['Обе кнопки', 'Держи одну кнопку и коснись большого ещё и вторым пальцем. Отведи палец, и его кнопка отпустится.', t => t < 1.4 ? ['left', to(t, .3, 99)] : ['both', to(t, 1.4, 99)]],
  roll: ['Прокрутка', 'Покажи два пальца и сразу тяни руку вверх или вниз. Чем дальше отвёл, тем быстрее листает.', keep('two'), t => [0, t > .7 ? glide(t - .7) * .5 : 0]],
  mhold: ['Зажать колёсико', 'Покажи два пальца и подержи руку на месте. Когда колёсико зажмётся, веди рукой. Убери пальцы, чтобы отпустить.', keep('two'), t => [t > 1.6 ? glide(t - 1.6) : 0, 0]],
  fist: ['Пауза', 'Сожми кулак: курсор замрёт. Передвинь руку, разожми, и он поедет с того же места.', t => ['fist', to(t, .3, 2.6)], t => [t < .7 || t > 2.6 ? 0 : Math.sin((t - .7) * 1.65) * 9, 0]],
  leap: ['Перенос взглядом', '', t => byFinger() ? ['one', to(t, .3, 99)] : ['left', 0], t => [byFinger() ? 0 : glide(t), 0]] };
const LONG = 3.4, rows = [...$('list').children]; let who = 'left', from = 0, frame = 0, last = '';
export const icons = still;
export function pick(k) { if (k === who && from) { from = now(); return tick() } who = k; from = now(); for (const b of rows) b.setAttribute('aria-pressed', b.dataset.show === k); $('g-name').textContent = SHOW[k][0]; $('about').textContent = k === 'leap' ? byFinger() ? 'Посмотри на место и подними один указательный палец. Курсор перескочит туда.' : 'Посмотри на место и поведи рукой в ту сторону. Курсор перескочит туда.' : SHOW[k][1]; tick() }
for (const b of rows) b.onclick = () => pick(b.dataset.show);
function tick() { cancelAnimationFrame(frame); const t = (now() - from) / 1000, going = t < LONG && !calm, s = SHOW[who], end = who === 'fist' ? 1.6 : LONG, [k, at] = s[2](going ? t : end), [x, y] = going && s[3]?.(t) || [0, 0], back = going ? Math.min(1, (LONG - t) / .4) : 0;
  show($('kist'), k, at); $('kist').style.transform = `translate(${x * back}%, ${y * back}%)`; if (going) frame = requestAnimationFrame(tick) }
const WORD = { left: ['нажата', 'зажата'], right: ['нажата', 'зажата'], wheel: ['нажато', 'зажато'] };
export function scene(m) { const on = m.on && !m.err, press = on && PRESS[m.st] || [], hold = HOLD.includes(m.st), live = on && LIVE[m.st] || '', key = [press, hold, live].join(); if (key === last) return; last = key;
  for (const b of $('keys').children) { const k = b.dataset.key, p = press.includes(k); b.classList.toggle('on', p); b.lastElementChild.textContent = p ? m.st === 'peace' ? 'убери или потяни' : WORD[k][+hold] : b.dataset.how }
  for (const b of rows) b.classList.toggle('on', b.dataset.show === live); if (live && live !== who && document.body.dataset.screen === 'zhesty') pick(live) }
pick('left'); cancelAnimationFrame(frame); from = -1e6; tick();
