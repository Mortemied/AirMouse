// Язык окна. Весь текст в программе написан по-русски, а при английском каждая надпись переводится по словарю en.json прямо перед показом.
// {} в словаре: место для числа или другой надписи. Тот же словарь читает и программа (kod/slova.cpp), для окошка поверх окон
const get = u => fetch(u).then(r => r.json());
export const lang = (await get('/yazyk')).lang;
const RU = /[а-яё]/i, book = new Map(), masks = [], done = new Map();
export const missed = new Set();
// словарь пропал или испорчен: окно работает по-русски
if (lang === 'en') { for (const [a, b] of Object.entries(await get('/en.json').catch(() => ({})))) a.includes('{}') ? /[^{}]/.test(a) && masks.push([a.replace(/{}/g, '').length, new RegExp('^' + a.split('{}').map(s => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('(.+?)') + '$', 's'), b]) : book.set(a, b); masks.sort((a, b) => b[0] - a[0]) }
const number = s => s.replace(/(\d),(\d)/g, '$1.$2');
function find(s) { if (!RU.test(s)) return number(s); if (book.has(s)) return book.get(s); const big = s[0].toUpperCase() + s.slice(1); if (big !== s && book.has(big)) { const r = book.get(big); return r[0].toLowerCase() + r.slice(1) }
  for (const [, re, to] of masks) { const m = re.exec(s); if (!m) continue; const got = m.slice(1).map(find); if (got.every(g => g !== null)) { let i = 0; return to.replace(/{}/g, () => got[i++]) } }
  // несколько предложений подряд: ищем в словаре самое длинное начало, остаток переводим так же
  const p = s.split(/(?<=[.!?]) (?=[А-ЯЁ])/); for (let k = p.length - 1; k > 0; k--) { const a = find(p.slice(0, k).join(' ')), b = a === null ? null : find(p.slice(k).join(' ')); if (b !== null) return a + ' ' + b }
  for (const cut of [/, /]) { const p = s.split(cut); if (p.length < 2) continue; const got = p.map(find); if (got.every(g => g !== null)) return got.join(', ') } return null }
export function tr(s) { if (lang !== 'en' || !s || !/[а-яё]|\d,\d/i.test(s)) return s; const t = s.trim(); let r = done.get(t); if (r === undefined) { r = find(t); if (r === null) missed.add(t), r = t; if (done.size > 4000) done.clear(); done.set(t, r) } return s.replace(t, () => r) }
// надписи на странице: первые сразу, новые в тот же миг, до показа на экране
function walk(n) { if (n.nodeType === 3) { const r = tr(n.data); if (r !== n.data) n.data = r; return } if (n.nodeType !== 1 || n.localName === 'script') return; const a = n.getAttribute('aria-label'); if (a) { const r = tr(a); if (r !== a) n.setAttribute('aria-label', r) } for (const c of n.childNodes) walk(c) }
if (lang === 'en') { document.documentElement.lang = 'en'; walk(document.body); new MutationObserver(l => { for (const m of l) if (m.type === 'characterData') walk(m.target); else m.addedNodes.forEach(walk) }).observe(document.body, { childList: true, subtree: true, characterData: true }) }
