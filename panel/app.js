/* Shows what the QNX programs report. Nothing here decides whether the chair may move. */
'use strict';
const $ = id => document.getElementById(id), NS = 'http://www.w3.org/2000/svg', SCALE = 125;
const el = (tag, attrs, into) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); into.appendChild(e); return e; };
const reduced = matchMedia('(prefers-reduced-motion: reduce)');

/* The room, same walls as lib/sim.c, in centimetres. */
function drawRoom(g) {
  el('rect', { x: 0, y: 0, width: 800, height: 600, class: 'floor' }, g);
  el('rect', { x: 120, y: 60, width: 140, height: 80, class: 'box' }, g);
  el('rect', { x: 680, y: 460, width: 80, height: 80, class: 'box' }, g);
  el('path', { d: 'M0 0H800V600H0ZM500 0V190M500 410V600', class: 'wall' }, g);
}

/* ring */
const ring = $('ring'), ticks = [];
for (let i = 0; i < 100; i++) ticks.push(el('line', { y1: -342, y2: -312, transform: `rotate(${i * 3.6})`, class: i % 25 ? 'tick' : 'tick q' }, ring));
const defs = el('defs', {}, ring), clip = el('clipPath', { id: 'disc' }, defs);
el('circle', { r: 294 }, clip);
el('circle', { r: 294, class: 'floor' }, ring);
const inside = el('g', { 'clip-path': 'url(#disc)' }, ring), world = el('g', {}, inside);
drawRoom(world);
const trail = el('polyline', { class: 'trail' }, world);
const near = el('path', { class: 'near' }, inside);
const chair = el('g', { class: 'chair' }, inside);
for (const x of [-38, 27]) el('rect', { x, y: -24, width: 11, height: 56, rx: 5 }, chair);
el('path', { d: 'M-15-22H15Q20-22 20-17V15Q20 20 15 20H-15Q-20 20-20 15V-17Q-20-22-15-22ZM-20 26H20V34H-20ZM-17-42H-4V-28H-17ZM4-42H17V-28H4Z' }, chair);

/* map */
const map = $('map');
drawRoom(map);
const dot = el('circle', { r: 35, class: 'mapdot' }, map), dir = el('line', { class: 'mapdir' }, map);

/* programs, and the ways to break each one */
const PARTS = [
  ['intent', 'AI steering', [['a', 'Crash'], ['h', 'Freeze'], ['e', 'Go rogue']]],
  ['safety', 'Safety', [['s', 'Crash'], ['S', 'Freeze']]],
  ['motor', 'Motor', [['m', 'Crash'], ['M', 'Freeze'], ['x', 'Break in']]],
  ['world', 'Sensors', [['w', 'Crash'], ['W', 'Freeze']]],
  ['', 'Chair', [['t', 'Tilt'], ['r', 'Reset']]]];
const ASKED = { a: 'Crashing the AI.', h: 'Freezing the AI.', x: 'Another program is trying to command the motor.', s: 'Crashing the safety program.', S: 'Freezing the safety program.', w: 'Crashing the sensors.', W: 'Freezing the sensors.', m: 'Crashing the motor program.', M: 'Freezing the motor program.', r: 'The chair is back at the start.' };
const partB = {}, buttons = {};
let rogue = false;
for (const [k, name, does] of PARTS) {
  const li = document.createElement('li'), p = document.createElement('p'), b = document.createElement('b'), row = document.createElement('div');
  p.append(name, b); row.className = 'does'; li.append(p, row); $('parts').append(li);
  if (k) partB[k] = b;
  for (const [c, text] of does) {
    const btn = document.createElement('button');
    btn.type = 'button'; btn.textContent = text; btn.disabled = true; buttons[c] = btn; row.append(btn);
    btn.setAttribute('aria-label', `${text}: ${name}`);
    btn.onclick = () => {
      if (!send(c === 't' || c === 'r' ? c : 'd ' + c)) return;
      if (c === 'e') { setRogue(!rogue); news(rogue ? 'The AI now always says full speed ahead. The safety program limits it to what your hand does.' : 'The AI is back to normal.'); }
      if (c === 'r') path.length = 0;
      if (ASKED[c]) news(ASKED[c]);
    };
  }
}
function setRogue(on) { rogue = on; buttons.e.setAttribute('aria-pressed', on); }
function news(t) {
  const list = $('news');
  if (list.firstChild.textContent === t) return;
  const li = document.createElement('li');
  li.textContent = t; list.prepend(li);
  while (list.children.length > 2) list.lastChild.remove();
}

/* connection */
let ws, last, lastAt = 0, prev, path = [];
function connect() {
  const mine = new WebSocket(`ws://${location.host}/ws`);
  ws = mine;
  mine.onmessage = e => { if (mine === ws) take(JSON.parse(e.data)); };
  mine.onclose = () => { if (mine === ws) setTimeout(connect, 400); };
}
function send(t) { if (!ws || ws.readyState !== 1) return false; ws.send(t); return true; }

const NAMES = { motor: 'motor program', safety: 'safety program', world: 'sensor program', intent: 'AI', panel: 'screen program' };
let restarted = '';
function noticeRestarts(m) {
  if (!prev) return;
  for (const k in m.kids) if (m.kids[k].restarts > prev.kids[k].restarts) { news(`The ${NAMES[k]} failed. The guardian restarted it.${k === 'world' ? ' The simulated chair is back at the start.' : ''}`); if (k === 'intent') setRogue(false); if (k === 'safety' || k === 'motor') restarted = k; }
    else if (m.kids[k].gaveUp && !prev.kids[k].gaveUp) news(`The ${NAMES[k]} kept failing. The guardian stopped restarting it.`);
  const b = m.breakin;
  if (b.tries && b.errno >= 0 && (b.tries !== prev.breakin.tries || b.errno !== prev.breakin.errno))
    news(b.errno === 0 ? 'The other program got in. This is a bug.' : b.errno === 1 || b.errno === 13 ? 'QNX refused. Only the safety program may use the motor.' : `The attempt failed with error ${b.errno}.`);
  if (m.world.ok && prev.world.ok && Math.abs(m.world.tilt) !== Math.abs(prev.world.tilt)) news(m.world.tilt ? `The chair is tilted ${Math.round(Math.abs(m.world.tilt))} degrees.` : 'The chair is level again.');
}
function take(m) {
  noticeRestarts(m);
  if (m.safety && m.reason < 3) restarted = '';
  prev = m; last = m; lastAt = performance.now();
  if (m.world.ok) {
    const e = path[path.length - 1];
    if (e && Math.hypot(m.world.x - e[0], m.world.y - e[1]) > .5) path.length = 0;
    if (!e || Math.hypot(m.world.x - e[0], m.world.y - e[1]) > .06) { path.push([m.world.x, m.world.y]); if (path.length > 120) path.shift(); }
  }
  keep(rawTrace, m.raw); keep(aiTrace, m.aiAge >= 0 && m.aiAge < 100 ? m.ai : null);
  show();
}

/* what to say */
function nearest(m) {
  return m.side < 0 ? [Math.min(m.range[4], m.range[3], m.range[5]), 'behind'] : [Math.min(m.range[0], m.range[1], m.range[7]), 'ahead'];
}
function sentence(m) {
  const back = 'Let go of the joystick. Then you can move again.';
  if (!m) return ['stop', 'No connection', 'The chair stops by itself when this screen goes quiet.'];
  for (const k of ['motor', 'safety', 'world']) if (m.kids[k].gaveUp) return ['stop', `Stopped: ${NAMES[k]} keeps failing`, 'It will not be restarted again, so the chair stays still. To go on, run scripts/boot.sh again.'];
  if (!m.motor.ok) return ['stop', 'Stopped: motor not answering', 'No permission, no movement.'];
  if (!m.safety) return ['stop', 'Stopped: safety not answering', 'Nobody renewed the permission to move, so the motor stopped itself.'];
  if (m.motor.left <= 0) return ['stop', 'Stopped: permission ran out', 'Nobody renewed the permission to move, so the motor stopped itself.'];
  if (m.world.hit) return ['stop', 'The chair touched something', 'Press Reset room.'];
  const held = m.reason === 7, why = held ? m.cause : m.reason;
  if (m.reason >= 3) {
    if (restarted) return ['stop', `Stopped: ${NAMES[restarted]} restarted`, back];
    if (why === 3) return ['stop', held ? 'Stopped: joystick signal was lost' : 'Stopped: no joystick signal', held ? back : m.driver ? 'Waiting for the joystick.' : 'The driving screen is quiet.'];
    if (why === 4) return ['stop', 'Stopped: no sensor signal', held ? back : 'The chair will not move blind.'];
    if (why === 5) { const [d, side] = nearest(m); return ['stop', d < 1 ? `Stopped: something ${d.toFixed(1)} m ${side}` : 'Stopped: too close', held ? 'Let go of the joystick, then steer away.' : back]; }
    if (why === 6) return ['stop', 'Stopped: tilted too far', held ? back : 'Waiting until the chair is level.'];
    return ['stop', 'Stopped: waiting for you', back];
  }
  const moving = Math.abs(m.motor.v) > .02 || Math.abs(m.motor.w) > .05;
  if (m.reason === 1) return moving || Math.hypot(...m.raw) > .1 ? ['go', 'Slow: AI not in use', 'You still steer. Your own joystick drives the chair at a lower speed.'] : ['go', 'Ready, without AI', 'You can still drive, at a lower speed.'];
  if (m.reason === 2) { const [d, side] = nearest(m); return ['go', 'Slowing down', `Something is ${d.toFixed(1)} m ${side}.`]; }
  if (!moving) return ['go', m.driver ? 'Ready' : 'Watching', m.driver ? 'Move the joystick.' : 'Another screen is driving.'];
  const turn = Math.abs(m.motor.w) > .6 * Math.abs(m.motor.v) + .1 ? (m.motor.w > 0 ? 'Turning right' : 'Turning left') : '';
  return ['go', turn || (m.motor.v < 0 ? 'Moving back' : 'Moving'), 'The ring is your permission to move. The safety program keeps renewing it.'];
}
let said = '', saidAt = 0, wait, shown = ['', '', ''], shownAt = 0;
function show() {
  const age = last ? performance.now() - lastAt : 1e9, live = age < 400 && ws && ws.readyState === 1, m = live ? last : null;
  let [state, text, hint] = sentence(m);
  if (m && m.world.ok && Math.abs(m.world.v) > .05) {           /* a stop order takes a moment to slow the chair */
    if (state === 'stop') text = text.replace('Stopped', 'Stopping');
    else if (text === 'Ready') { text = 'Stopping'; hint = 'You let go of the joystick.'; }
  }
  /* While moving, hold each message long enough to read. A stop or a lost AI shows at once. */
  const aiLost = m && m.reason === 1 && (m.aiAge < 0 || m.aiAge >= 100);
  if (state === 'go' && shown[0] === 'go' && !aiLost && text !== shown[1] && performance.now() - shownAt < 900) [, text, hint] = shown;
  else { if (text !== shown[1]) shownAt = performance.now(); shown = [state, text, hint]; }
  document.body.dataset.live = live ? 'yes' : 'no';
  document.body.dataset.state = state;
  if ($('say').textContent !== text) $('say').textContent = text;
  if ($('hint').textContent !== hint) $('hint').textContent = hint;
  if (text !== said && !wait) wait = setTimeout(() => { wait = 0; said = $('say').textContent; $('announce').textContent = said; }, 700);
  /* Lit ticks are the real time left on the motor's permission. A stop order is not permission to move. */
  const on = m && age < 150 && m.motor.ok && state === 'go' ? Math.max(0, Math.min(100, m.motor.left)) : 0;
  ticks.forEach((t, i) => t.classList.toggle('on', i < on));
  for (const k in partB) {
    const kid = m && m.kids[k], b = partB[k];
    let t = 'Unknown', bad = true;
    if (kid) {
      bad = !kid.up || kid.gaveUp || (k === 'motor' && !m.motor.ok) || (k === 'safety' && !m.safety) || (k === 'intent' && (m.aiAge < 0 || m.aiAge > 300)) || (k === 'world' && !m.world.ok);
      t = kid.gaveUp ? 'Off' : bad ? 'Not answering' : kid.restarts ? `On, ${kid.restarts} restart${kid.restarts === 1 ? '' : 's'}` : 'On';
    }
    b.textContent = t; b.className = bad ? 'down' : '';
  }
  for (const c in buttons) buttons[c].disabled = !(m && m.driver);
  buttons.t.setAttribute('aria-pressed', !!(m && m.world.tilt));
}

/* joystick */
const keys = new Set(), stick = $('stick');
let drag = null, held = [0, 0];
const KEY = { ArrowUp: [0, 1], ArrowDown: [0, -1], ArrowLeft: [-1, 0], ArrowRight: [1, 0] };
function letGo() { keys.clear(); drag = null; held = [0, 0]; }
const ignored = new Set();   /* held when Escape was pressed */
addEventListener('keydown', e => { if (KEY[e.key] && (innerWidth >= 1080 || document.activeElement === stick) && !ignored.has(e.key) && !e.ctrlKey && !e.altKey && !e.metaKey) { keys.add(e.key); e.preventDefault(); } if (e.key === 'Escape') { keys.forEach(k => ignored.add(k)); letGo(); } });
addEventListener('keyup', e => { keys.delete(e.key); ignored.delete(e.key); });
addEventListener('blur', letGo);
document.addEventListener('visibilitychange', letGo);
function point(e) {
  const r = stick.getBoundingClientRect(), R = r.width / 2 * .72;
  let x = (e.clientX - r.left - r.width / 2) / R, y = -(e.clientY - r.top - r.height / 2) / R;
  const n = Math.max(1, Math.hypot(x, y));
  held = [x / n, y / n];
}
stick.addEventListener('pointerdown', e => { if (e.button) return; drag = e.pointerId; stick.setPointerCapture(drag); point(e); });
stick.addEventListener('pointermove', e => { if (e.pointerId === drag) point(e); });
for (const t of ['pointerup', 'pointercancel', 'lostpointercapture']) stick.addEventListener(t, e => { if (e.pointerId === drag) { drag = null; held = [0, 0]; } });

/* Pretend tremor: added before sending, so the chair only ever sees the shaky joystick. */
function now() {
  let x, y;
  if (drag !== null) [x, y] = held;
  else {
    x = y = 0;
    for (const k of keys) { x += KEY[k][0]; y += KEY[k][1]; }
    const n = Math.max(1, Math.hypot(x, y)); x *= .8 / n; y *= .8 / n;
  }
  if ($('shake').checked && Math.hypot(x, y) > .1) {
    const t = performance.now() / 1000;
    x += .22 * Math.sin(2 * Math.PI * 5.3 * t) + .1 * Math.sin(2 * Math.PI * 7.1 * t);
    y += .2 * Math.sin(2 * Math.PI * 4.7 * t + 1);
    const n = Math.max(1, Math.hypot(x, y)); x /= n; y /= n;
  }
  return [x, y];
}
let stickNow = [0, 0];
setInterval(() => { stickNow = now(); if (!document.hidden && last && last.driver) send(`j ${stickNow[1].toFixed(4)} ${stickNow[0].toFixed(4)}`); }, 25);
setInterval(show, 100);

const rawTrace = [], aiTrace = [];
function keep(a, p) { if (p && p[0] != null && p[1] != null) a.push(p); else a.length = 0; if (a.length > 100) a.shift(); }
/* newest on the right, right turn up */
const line = a => a.map((p, i) => `${(286 - (a.length - 1 - i) * 2.88).toFixed(1)},${(48 - p[1] * 44).toFixed(1)}`).join(' ');

/* drawing, smoothed between reports */
let at = null;
function frame() {
  requestAnimationFrame(frame);
  $('knob').setAttribute('cx', stickNow[0] * 70); $('knob').setAttribute('cy', -stickNow[1] * 70);
  if (!last || !last.world.ok) return;
  const w = last.world;
  if (!at || Math.hypot(w.x - at.x, w.y - at.y) > .5) at = { x: w.x, y: w.y, h: w.h };
  at.x += (w.x - at.x) * .25; at.y += (w.y - at.y) * .25;
  at.h += Math.atan2(Math.sin(w.h - at.h), Math.cos(w.h - at.h)) * .25;
  const deg = at.h * 180 / Math.PI, turn = reduced.matches ? 0 : -90 - deg, k = SCALE / 100, up = reduced.matches ? deg + 90 : 0;
  world.setAttribute('transform', `rotate(${turn}) scale(${k}) translate(${-at.x * 100} ${-at.y * 100})`);
  trail.setAttribute('points', path.map(p => `${p[0] * 100},${p[1] * 100}`).join(' '));
  chair.setAttribute('transform', `rotate(${up})`);
  /* The sensors report the nearest thing in a 45 degree cone, so draw the whole cone edge at that distance. */
  const cones = last.motor.v < 0 ? [3, 4, 5] : [7, 0, 1], cone = cones.reduce((a, c) => last.range[c] < last.range[a] ? c : a), gap = last.range[cone];
  const showGap = last.safety && gap < 1.5, r = 44 + gap * SCALE, a = cone * 45 + up, rad = x => (x - 90) * Math.PI / 180;
  const pt = (x, q) => `${(q * Math.cos(rad(x))).toFixed(1)} ${(q * Math.sin(rad(x))).toFixed(1)}`;
  near.setAttribute('visibility', showGap ? 'visible' : 'hidden');
  near.setAttribute('d', `M${pt(a - 22.5, r)}A${r} ${r} 0 0 1 ${pt(a + 22.5, r)}`);
  $('rawline').setAttribute('points', line(rawTrace)); $('ailine').setAttribute('points', line(aiTrace));
  dot.setAttribute('cx', at.x * 100); dot.setAttribute('cy', at.y * 100);
  dir.setAttribute('x1', at.x * 100); dir.setAttribute('y1', at.y * 100);
  dir.setAttribute('x2', at.x * 100 + 62 * Math.cos(at.h)); dir.setAttribute('y2', at.y * 100 + 62 * Math.sin(at.h));
}
connect(); frame();
