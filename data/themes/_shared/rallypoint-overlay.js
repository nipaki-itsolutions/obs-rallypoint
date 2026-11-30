/* Rallypoint overlay engine — shared by every theme (plain JS, no framework).
 *
 * A theme's overlay.js calls:  Rallypoint.start({ id: 'broadcast-dark', animation: true })
 * Served by the plugin at /themes/<id>/index.html?view=side|endline and fed over ws://<host>/ws
 * (docs/API.md §2). Opened from disk (file://) or with ?demo=1 it runs on demo data.
 *
 * Rules (docs/UI-HANDOFF.md §5): re-render at the requested scale (never stretch), stay inside
 * the safe area, ≤ 300 ms motion, corrections don't flip, idle CPU ≈ 0 (timers only for the
 * timeout countdown and logo rotation), keep the last state on screen if the server goes away.
 */
(function () {
  'use strict';

  const LABELS = {
    set: 'Set', bestOf: 'Best of', setPoint: 'Set point', matchPoint: 'Match point', matchWon: 'Match won',
    timeout: 'Time-out', tto: 'Technical time-out', upNext: 'Up next', challenge: 'Video challenge',
    challengeOk: 'Challenge successful', challengeFail: 'Challenge failed', sets: 'Sets', serving: 'Serving'
  };
  const THEMES = ['broadcast-dark', 'broadcast-light', 'team-colours', 'minimal-bar', 'arena-gold', 'classic-led'];

  const qs = new URLSearchParams(location.search);
  const demo = location.protocol === 'file:' || qs.has('demo');
  let opts = { id: 'broadcast-dark', animation: true };
  let ui = null;          // DOM references
  let prev = null;        // last rendered state
  let lastRev = -1;
  let timeoutTag = null;  // { kind: 'team'|'tto', team, seconds, until }
  let countdownTimer = 0;
  let challenge = null;   // { team, result, until }
  let rotate = { timer: 0, index: 0, seconds: 0, count: 0 };

  // ---------------------------------------------------------------- helpers
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text != null) e.textContent = text; return e; };
  const other = (k) => (k === 'A' ? 'B' : 'A');
  const setText = (node, text) => { const t = text == null ? '' : String(text); if (node.textContent !== t) node.textContent = t; };
  const show = (node, on) => node.classList.toggle('off', !on);
  const img = (src) => { const i = el('img'); i.alt = ''; i.decoding = 'async'; i.onerror = () => { i.remove(); console.warn('[rallypoint] missing image', src); }; i.src = src; return i; };
  function fillImgs(node, srcs) {
    const want = (srcs || []).filter(Boolean);
    const have = Array.from(node.querySelectorAll('img')).map((i) => i.getAttribute('src'));
    if (want.length === have.length && want.every((s, i) => s === have[i])) return;
    node.replaceChildren(...want.map(img));
  }
  function serveIcon() {
    const s = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    s.setAttribute('class', 'serve'); s.setAttribute('viewBox', '0 0 24 24'); s.setAttribute('aria-hidden', 'true');
    s.innerHTML = '<circle cx="12" cy="12" r="10"/><path d="M12 2a10 10 0 0 0 0 20M2.5 9c5 1 11 0 15-5M5 19c3-5 9-8 16-7"/>';
    return s;
  }
  function strip(order) { const s = el('div', 'strip'); order.forEach((c) => s.append(el('i', c))); return s; }
  function paintStrip(node, t) { const c1 = node.querySelector('.c1'), c2 = node.querySelector('.c2'); if (c1) c1.style.background = t.colors[0]; if (c2) c2.style.background = t.colors[1]; }

  // Digits: only the digit that changed flips; corrections (animate=false) swap instantly.
  function digits(node, value, animate) {
    const s = String(value);
    const old = node.dataset.v || '';
    if (old === s) return;
    node.replaceChildren(...s.split('').map((ch, i) => {
      const sp = el('span', 'digit', ch);
      const oldCh = old[old.length - (s.length - i)];
      if (animate && oldCh !== ch) sp.classList.add('flip');
      return sp;
    }));
    node.dataset.v = s;
  }

  // Team Colours theme: darken a main colour until white text reaches 4.5:1.
  function lum(hex) {
    const n = parseInt(hex.slice(1), 16);
    const ch = [(n >> 16) & 255, (n >> 8) & 255, n & 255].map((v) => { v /= 255; return v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); });
    return 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2];
  }
  function darkenForWhite(hex) {
    if (!/^#[0-9a-f]{6}$/i.test(hex)) return '#0a101c';
    let n = parseInt(hex.slice(1), 16), r = (n >> 16) & 255, g = (n >> 8) & 255, b = n & 255;
    for (let i = 0; i < 20; i++) {
      const h = '#' + [r, g, b].map((v) => v.toString(16).padStart(2, '0')).join('');
      if (1.05 / (lum(h) + 0.05) >= 4.5) return h;
      r = Math.round(r * 0.88); g = Math.round(g * 0.88); b = Math.round(b * 0.88);
    }
    return '#0a101c';
  }

  // Names longer than the box shrink down to 80 %, then CSS elides with "…".
  function fitName(node, basePx, k) {
    node.style.fontSize = basePx * k + 'px';
    if (node.scrollWidth <= node.clientWidth) return;
    for (let f = 0.95; f >= 0.8; f -= 0.05) {
      node.style.fontSize = basePx * k * f + 'px';
      if (node.scrollWidth <= node.clientWidth) return;
    }
  }

  const statusLabel = (kind) => ({ setPoint: LABELS.setPoint, matchPoint: LABELS.matchPoint, matchWon: LABELS.matchWon }[kind] || '');

  // ---------------------------------------------------------------- DOM
  function build() {
    const root = document.body;
    const r = {};
    const team = (side) => {
      const t = el('div', 'team ' + side);
      const parts = { strip: strip(side === 'left' ? ['c1', 'c2'] : ['c2', 'c1']), logos: el('div', 'tlogos'), names: el('div', 'names'), serve: serveIcon() };
      parts.name = el('span', 'name'); parts.sub = el('span', 'sub'); parts.names.append(parts.name, parts.sub);
      if (side === 'left') t.append(parts.strip, parts.logos, parts.names, parts.serve);
      else t.append(parts.serve, parts.names, parts.logos, parts.strip);
      t._p = parts; return t;
    };

    // corner logo slots
    r.corners = {};
    ['top-left', 'top-right', 'bottom-left', 'bottom-right'].forEach((pos) => { const c = el('div', 'logos corner pos-' + pos); r.corners[pos] = c; root.append(c); });

    // side view
    r.side = el('div', 'side gfx off');
    r.tab = el('div', 'tab label'); r.tabEvent = el('span', 'tab-event'); r.tabStatus = el('span', 'tab-status'); r.tab.append(r.tabEvent, r.tabStatus);
    r.row = el('div', 'row');
    r.besideL = el('div', 'logos beside'); r.besideR = el('div', 'logos beside');
    r.bar = el('div', 'bar');
    r.sLeft = team('left'); r.sRight = team('right');
    r.sSetsL = el('div', 'sets num'); r.sSetsR = el('div', 'sets num');
    r.score = el('div', 'score num'); r.sPtsL = el('span', 'digits'); r.sPtsR = el('span', 'digits');
    // Each side sits on top of an invisible "00" in the same font, so both cells are always exactly
    // two digits wide: the bar never changes width when a score reaches 10.
    const pbox = (d) => { const b = el('span', 'pbox'); b.append(el('span', 'ghost', '00'), d); return b; };
    r.score.append(pbox(r.sPtsL), el('span', 'colon', ':'), pbox(r.sPtsR));
    r.bar.append(r.sLeft, r.sSetsL, r.score, r.sSetsR, r.sRight);
    r.row.append(r.besideL, r.bar, r.besideR);
    r.chips = el('div', 'chips label');
    r.under = el('div', 'logos under');
    r.side.append(r.tab, r.row, r.chips, r.under);
    root.append(r.side);

    // end line
    r.end = el('div', 'endline gfx off');
    r.bug = el('div', 'bug');
    r.eh = el('div', 'eh label'); r.eEvent = el('span'); r.eBestOf = el('span'); r.eh.append(r.eEvent, r.eBestOf);
    r.eRows = { A: el('div', 'erow'), B: el('div', 'erow') };
    r.ef = el('div', 'ef label'); r.eSet = el('span'); r.eStatus = el('span', 'ef-status'); r.ef.append(r.eSet, r.eStatus);
    r.bug.append(r.eh, r.eRows.A, r.eRows.B, r.ef);
    r.end.append(r.bug);
    root.append(r.end);
    ['A', 'B'].forEach((k) => {
      const row = r.eRows[k];
      const p = { strip: strip(['c1', 'c2']), logos: el('div', 'tlogos'), names: el('div', 'names'), serve: serveIcon(), hist: [0, 1, 2].map(() => el('div', 'hist num')), sets: el('div', 'esets num'), pts: el('div', 'epts num') };
      p.name = el('span', 'name'); p.sub = el('span', 'sub'); p.names.append(p.name, p.sub);
      p.pdig = el('span', 'digits'); p.pts.append(p.pdig);
      row.append(p.strip, p.logos, p.names, p.serve, ...p.hist, p.sets, p.pts);
      row._p = p;
    });

    // banner + tags
    r.banner = el('div', 'banner off');
    r.bLabel = el('div', 'bl label'); r.bTeam = el('div', 'bt'); r.bStrip = strip(['c1', 'c2']); r.bName = el('span', 'name');
    r.bTeam.append(r.bStrip, r.bName); r.banner.append(r.bLabel, r.bTeam);
    r.tag = el('div', 'tag gfx off');
    r.tagLabel = el('span', 'label'); r.tagTeam = el('span', 'name'); r.tagCount = el('span', 'count num'); r.tagDots = el('span', 'dots');
    r.tag.append(r.tagLabel, r.tagTeam, r.tagCount, r.tagDots);
    r.chal = el('div', 'tag challenge gfx off'); r.chalText = el('span', 'label'); r.chal.append(r.chalText);
    root.append(r.banner, r.tag, r.chal);

    // Server tag: bottom corner on the serving team's side ("SERVING  #7  SANTOS").
    r.serveTag = el('div', 'servetag off');
    r.stLabel = el('div', 'sl label', LABELS.serving);
    r.stNum = el('div', 'sn num');
    r.stName = el('div', 'sm name');
    r.serveTag.append(r.stLabel, r.stNum, r.stName);
    root.append(r.serveTag);

    // full scoreboard + up next, logo card
    r.fullWrap = el('div', 'center gfx off');
    r.full = el('div', 'full'); r.fh = el('div', 'fh label'); r.fhL = el('span'); r.fhR = el('span'); r.fh.append(r.fhL, r.fhR);
    r.table = el('table'); r.full.append(r.fh, r.table);
    r.upnext = el('div', 'upnext'); r.uLabel = el('span', 'ul label', LABELS.upNext); r.uVs = el('span', 'uv'); r.uRound = el('span', 'ur label');
    r.upnext.append(r.uLabel, r.uVs, r.uRound);
    r.fullWrap.append(r.full, r.upnext);
    r.card = el('div', 'center card gfx off');
    root.append(r.fullWrap, r.card);

    r.conn = el('div', 'conn', 'Overlay not connected — retrying');
    root.append(r.conn);
    if (qs.has('debug')) document.documentElement.classList.add('debug');
    return r;
  }

  // ---------------------------------------------------------------- render
  function render(st) {
    if (!ui) ui = build();
    const s = st.settings || {}, v = st.visibility || {}, m = st.match, ev = st.event || {};

    // Theme switch: instant, mid-match, without touching the browser source settings.
    if (!demo && s.theme && s.theme !== opts.id && THEMES.indexOf(s.theme) >= 0) {
      location.replace('/themes/' + s.theme + '/index.html' + location.search);
      return;
    }

    const docStyle = document.documentElement.style;
    const u = window.innerWidth / 1280, scale = Math.min(1.5, Math.max(0.5, Number(s.scale) || 1)), k = u * scale;
    docStyle.setProperty('--u', String(u));
    docStyle.setProperty('--scale', String(scale));
    // Event logos have their own size, independent of the scoreboard size.
    const logoScale = Math.min(2, Math.max(0.5, Number(v.logoScale) || 1));
    docStyle.setProperty('--logo-scale', String(logoScale));
    docStyle.setProperty('--safe', String(s.safeArea != null ? s.safeArea : 0.05));
    let anim = opts.animation === false ? 'none' : (s.animation || 'slide-flip');
    if (s.reduceMotion) anim = 'none';
    document.body.className = 'anim-' + anim;

    const teams = m.teams;
    docStyle.setProperty('--cA1', teams.A.colors[0]); docStyle.setProperty('--cA2', teams.A.colors[1]);
    docStyle.setProperty('--cB1', teams.B.colors[0]); docStyle.setProperty('--cB2', teams.B.colors[1]);
    docStyle.setProperty('--tA', darkenForWhite(teams.A.colors[0])); docStyle.setProperty('--tB', darkenForWhite(teams.B.colors[0]));

    const L = m.leftTeam || 'A', R = other(L);
    const view = (qs.get('view') || s.view || 'side') === 'endline' ? 'endline' : 'side';
    const p = m.points, pp = prev && prev.match;
    // Flip only when a point was added in the same set of the same match (never on −1 / undo).
    const animate = !!(pp && pp.id === m.id && pp.set === m.set && p.A + p.B > pp.points.A + pp.points.B);
    const status = m.status || { kind: 'none' };
    const statusText = status.team && statusLabel(status.kind) ? statusLabel(status.kind) + ' · ' + teams[status.team].name : '';
    const serving = (key) => m.serve === key && !m.tossNeeded && !m.finished;

    // --- side view
    // The full scoreboard (between sets / final) takes the stage; the live scorebug steps aside.
    const bugOn = !!v.scoreboard && !v.fullScoreboard;
    show(ui.side, view === 'side' && bugOn);
    ui.side.style.display = view === 'side' ? '' : 'none';
    if (view === 'side') {
      setText(ui.tabEvent, (ev.title ? ev.title + ' · ' : '') + LABELS.set + ' ' + m.set);
      setText(ui.tabStatus, statusText);
      [[ui.sLeft, L], [ui.sRight, R]].forEach(([box, key]) => {
        const t = teams[key], pt = box._p;
        setText(pt.name, t.name); setText(pt.sub, t.subtitle || '');
        fillImgs(pt.logos, t.logos); paintStrip(pt.strip, t);
        box.classList.toggle('serving', serving(key));
        box.style.setProperty('--team', 'var(--t' + key + ')');
        box.dataset.team = key;
      });
      setText(ui.sSetsL, m.sets[L]); setText(ui.sSetsR, m.sets[R]);
      digits(ui.sPtsL, p[L], animate); digits(ui.sPtsR, p[R], animate);
      const hist = v.setScores ? (m.history || []) : [];
      const chipText = hist.map((h, i) => 'S' + (i + 1) + ' ' + h[L] + '–' + h[R]);
      if (ui.chips.dataset.v !== chipText.join('|')) { ui.chips.replaceChildren(...chipText.map((t) => el('span', null, t))); ui.chips.dataset.v = chipText.join('|'); }
      fitName(ui.sLeft._p.name, 28, k); fitName(ui.sRight._p.name, 28, k);
    }

    // --- end line
    show(ui.end, view === 'endline' && bugOn);
    ui.end.style.display = view === 'endline' ? '' : 'none';
    if (view === 'endline') {
      setText(ui.eEvent, ev.title || '');
      setText(ui.eBestOf, LABELS.bestOf + ' ' + m.rules.bestOf);
      setText(ui.eSet, m.finished ? '' : LABELS.set + ' ' + m.set);
      setText(ui.eStatus, statusText);
      const hist = m.history || [], first = Math.max(0, hist.length - 3);
      ['A', 'B'].forEach((key) => {
        const t = teams[key], pt = ui.eRows[key]._p, o = other(key);
        setText(pt.name, t.name); setText(pt.sub, t.subtitle || '');
        fillImgs(pt.logos, t.logos); paintStrip(pt.strip, t);
        pt.serve.classList.toggle('on', serving(key));
        pt.hist.forEach((cell, i) => {
          const h = hist[first + i];
          setText(cell, h ? h[key] : '');
          cell.classList.toggle('won', !!h && h[key] > h[o]);
          cell.style.visibility = v.setScores ? '' : 'hidden';
        });
        setText(pt.sets, m.sets[key]);
        digits(pt.pdig, p[key], animate);
        fitName(pt.name, 27, k);
      });
    }

    renderLogos(st, view, v, k);
    renderBanner(st, view, v, statusText, status);
    renderTags(st, view, v);
    renderServer(st, L, bugOn);
    renderFull(st, v);

    // Timeout tag hides on the next rally.
    if (pp && pp.id === m.id && p.A + p.B !== pp.points.A + pp.points.B && timeoutTag && timeoutTag.kind === 'team') stopCountdown();
    if (timeoutTag && timeoutTag.kind === 'tto' && !m.technicalTimeout) stopCountdown();

    prev = st;
  }

  function renderLogos(st, view, v, k) {
    const s = st.settings || {}, logos = (st.event && st.event.logos) || [];
    const on = !!v.eventLogos && s.logoPlacement !== 'off' && logos.length > 0;
    let layout = s.logoLayout || 'corners';
    if (v.rotateLogos) layout = 'rotate';
    const twoSided = layout === 'corners' || layout === 'beside';
    if (twoSided && logos.length === 1) layout = 'row';
    let corner = s.corner || 'top-right';
    // End line: the scorebug owns the top-left corner, so every logo goes right.
    if (view === 'endline') { if (layout !== 'rotate') layout = 'row'; if (corner === 'top-left') corner = 'top-right'; if (corner === 'bottom-left') corner = 'bottom-right'; }
    if (view === 'side' && (layout === 'beside' || layout === 'under') && !v.scoreboard) layout = 'row';

    // One order everywhere: Left logos first, then Right (each side keeps the order it was added in),
    // so the logo card, a single-corner row, the strip under the scoreboard and the rotation match
    // the left / right corners.
    const src = (side) => (side ? logos.filter((l) => l.side === side) : logos.filter((l) => l.side !== 'R').concat(logos.filter((l) => l.side === 'R'))).map((l) => l.src);
    const want = { 'top-left': [], 'top-right': [], 'bottom-left': [], 'bottom-right': [] };
    let besideL = [], besideR = [], under = [], rot = [];
    if (on) {
      if (layout === 'corners') { want['top-left'] = src('L'); want['top-right'] = src('R'); }
      else if (layout === 'row') want[corner] = src();
      else if (layout === 'beside') { besideL = src('L'); besideR = src('R'); }
      else if (layout === 'under') under = src();
      else if (layout === 'rotate') rot = src();
    }
    Object.keys(want).forEach((pos) => { if (!(layout === 'rotate' && on && pos === corner)) fillImgs(ui.corners[pos], want[pos]); });
    fillImgs(ui.besideL, view === 'side' ? besideL : []);
    fillImgs(ui.besideR, view === 'side' ? besideR : []);
    fillImgs(ui.under, view === 'side' ? under : []);
    setupRotation(rot, corner, Number(s.rotateSeconds) || 10);
    // Logo card: full-screen.
    show(ui.card, !!v.logoCard && logos.length > 0);
    fillImgs(ui.card, v.logoCard ? src() : []);
    void k;
  }

  function setupRotation(srcs, corner, seconds) {
    const key = srcs.join('|') + '@' + corner + '/' + seconds;
    if (rotate.key === key) return;
    rotate.key = key;
    clearInterval(rotate.timer); rotate.timer = 0;
    Object.values(ui.corners).forEach((c) => { if (c.querySelector('.rot')) c.replaceChildren(); });
    if (!srcs.length) return;
    const wrap = el('div', 'rot-wrap'), slot = el('div', 'rot'), dots = el('div', 'dots');
    srcs.forEach((s, i) => { const im = img(s); if (i === 0) im.classList.add('on'); slot.append(im); dots.append(el('i', i === 0 ? 'on' : '')); });
    wrap.append(slot, dots);
    ui.corners[corner].replaceChildren(wrap);
    rotate.index = 0;
    if (srcs.length > 1) {
      rotate.timer = setInterval(() => {
        const imgs = slot.querySelectorAll('img'), ds = dots.querySelectorAll('i');
        if (!imgs.length) return;
        imgs[rotate.index % imgs.length].classList.remove('on'); ds[rotate.index % ds.length].classList.remove('on');
        rotate.index = (rotate.index + 1) % imgs.length;
        imgs[rotate.index].classList.add('on'); ds[rotate.index].classList.add('on');
      }, Math.max(3, seconds) * 1000);
    }
  }

  // Set/match point banner: shows when the situation starts (or changes: other team, set point →
  // match point, new set) and hides by itself after BANNER_MS. The tab/footer line keeps the
  // status on screen meanwhile. One timer only while a banner is up (idle CPU stays ~0).
  const BANNER_MS = 5000;
  let bannerKey = '';
  let bannerTimer = 0;
  function renderBanner(st, view, v, statusText, status) {
    const m = st.match;
    const active = !!v.autoBanner && !m.finished && (status.kind === 'setPoint' || status.kind === 'matchPoint') && !!status.team;
    ui.banner.classList.toggle('at-side', view === 'side');
    ui.banner.classList.toggle('at-end', view === 'endline');
    const key = active ? m.id + '|' + m.set + '|' + status.kind + '|' + status.team : '';
    if (!active) {
      clearTimeout(bannerTimer); bannerTimer = 0;
      ui.banner.classList.add('off');
    } else if (key !== bannerKey) {
      const t = m.teams[status.team];
      setText(ui.bLabel, statusLabel(status.kind));
      setText(ui.bName, t.name);
      paintStrip(ui.bStrip, t);
      ui.bTeam.style.setProperty('--team', 'var(--t' + status.team + ')');
      ui.banner.classList.remove('off');
      clearTimeout(bannerTimer);
      bannerTimer = setTimeout(() => { ui.banner.classList.add('off'); bannerTimer = 0; }, BANNER_MS);
    }
    bannerKey = key;
    void statusText;
  }

  // ---------------------------------------------------------------- server tag
  let lastServerKey = '';
  let lastShowId = null;    // serverTagShowId already handled (null = page just loaded)
  let lastHideId = null;    // serverTagHideId already handled
  let serverHidden = true;  // auto-hide mode: hidden until a show request
  let serverTimer = 0;
  function renderServer(st, L, bugOn) {
    const m = st.match, v = st.visibility || {};
    const p = m.server && m.server[m.serve];
    const secs = Number(v.serverTagSeconds) || 0;
    let on = !!v.serverTag && bugOn && !!p && !m.tossNeeded && !m.finished;
    if (on) {
      const left = m.serve === L;
      ui.serveTag.classList.toggle('left', left);
      ui.serveTag.classList.toggle('right', !left);
      ui.serveTag.style.setProperty('--team', 'var(--c' + m.serve + '1)');
      setText(ui.stNum, p.number != null ? '#' + p.number : '');
      setText(ui.stName, p.name || '');
      // Slide in again when a different player starts serving.
      const key = m.serve + '|' + (p.number != null ? p.number : '') + '|' + (p.name || '');
      if (key !== lastServerKey && lastServerKey && !serverHidden) {
        ui.serveTag.classList.remove('enter'); void ui.serveTag.offsetWidth; ui.serveTag.classList.add('enter');
      }
      lastServerKey = key;
    } else {
      lastServerKey = '';
    }
    // Auto-hide mode: the tag appears only on an explicit show request (serverTagShowId changes:
    // picking a server, "Show server tag now", its hotkey) — never because points were scored.
    const showId = Number(v.serverTagShowId) || 0;
    const hideId = Number(v.serverTagHideId) || 0;
    if (secs > 0) {
      if (lastShowId !== null && showId !== lastShowId) {
        clearTimeout(serverTimer); serverHidden = false;
        serverTimer = setTimeout(() => { serverHidden = true; serverTimer = 0; ui.serveTag.classList.add('off'); }, secs * 1000);
      }
      // Quick hide: off right away, countdown cancelled.
      if (lastHideId !== null && hideId !== lastHideId) { clearTimeout(serverTimer); serverTimer = 0; serverHidden = true; }
      if (serverHidden) on = false;
    } else {
      clearTimeout(serverTimer); serverTimer = 0; serverHidden = true; // ready for auto-hide later
      if (v.serverTagHeld) on = false; // always-on mode: Hide keeps it down until Show / a pick
    }
    lastShowId = showId;
    lastHideId = hideId;
    ui.serveTag.classList.toggle('off', !on);
  }

  // ---------------------------------------------------------------- timeout / TTO tag
  function startCountdown(kind, team, seconds) {
    timeoutTag = { kind, team, seconds, until: Date.now() + seconds * 1000 };
    clearInterval(countdownTimer);
    countdownTimer = setInterval(tick, 250);
    tick();
  }
  function stopCountdown() {
    timeoutTag = null;
    clearInterval(countdownTimer); countdownTimer = 0;
    if (ui) ui.tag.classList.add('off');
  }
  function tick() {
    if (!timeoutTag || !prev) return;
    const left = Math.max(0, Math.ceil((timeoutTag.until - Date.now()) / 1000));
    setText(ui.tagCount, Math.floor(left / 60) + ':' + String(left % 60).padStart(2, '0'));
    if (left <= 0) stopCountdown();
  }
  function renderTags(st, view, v) {
    const m = st.match;
    [ui.tag, ui.chal].forEach((t) => { t.classList.toggle('at-side', view === 'side'); t.classList.toggle('at-end', view === 'endline'); });
    if (timeoutTag) {
      if (timeoutTag.kind === 'tto') {
        setText(ui.tagLabel, LABELS.tto); setText(ui.tagTeam, ''); ui.tagDots.replaceChildren();
      } else {
        const t = m.teams[timeoutTag.team];
        setText(ui.tagLabel, LABELS.timeout); setText(ui.tagTeam, t ? t.name : '');
        const max = (m.rules && m.rules.timeouts) || 0, used = (m.timeoutsUsed && m.timeoutsUsed[timeoutTag.team]) || 0;
        ui.tagDots.replaceChildren(...Array.from({ length: max }, (_, i) => el('i', i < max - used ? 'on' : '')));
      }
      tick();
    }
    show(ui.tag, !!timeoutTag && !!v.timeoutTag && !!v.scoreboard);
    const chalOn = !!challenge && Date.now() < challenge.until && !!v.scoreboard;
    if (chalOn) {
      ui.chal.classList.toggle('ok', challenge.result === 'success');
      ui.chal.classList.toggle('fail', challenge.result === 'failed');
      setText(ui.chalText, challenge.result === 'success' ? LABELS.challengeOk : challenge.result === 'failed' ? LABELS.challengeFail
        : LABELS.challenge + (challenge.team && m.teams[challenge.team] ? ' · ' + m.teams[challenge.team].name : ''));
    }
    show(ui.chal, chalOn);
  }

  // ---------------------------------------------------------------- full scoreboard
  function renderFull(st, v) {
    const m = st.match, on = !!v.fullScoreboard;
    show(ui.fullWrap, on);
    if (!on) return;
    setText(ui.fhL, (st.event && st.event.title) || '');
    setText(ui.fhR, m.round || '');
    const L = m.leftTeam || 'A', order = [L, other(L)], n = (m.rules && m.rules.bestOf) || 5;
    const rows = order.map((key) => {
      const t = m.teams[key], o = other(key), tr = el('tr');
      const tn = el('td', 'tn'), cell = el('div', 'tcell'), s = strip(['c1', 'c2']); paintStrip(s, t);
      cell.append(s, el('span', 'name', t.name)); tn.append(cell); tr.append(tn);
      for (let i = 0; i < n; i++) {
        const h = (m.history || [])[i];
        let txt = '–', won = false;
        if (h) { txt = h[key]; won = h[key] > h[o]; }
        else if (!m.finished && i === m.set - 1) txt = m.points[key];
        const td = el('td', 'num' + (won ? ' won' : ''), txt); tr.append(td);
      }
      tr.append(el('td', 'num tot', m.sets[key]));
      return tr;
    });
    ui.table.replaceChildren(...rows);
    const next = st.next;
    ui.upnext.style.display = next ? '' : 'none';
    if (next) { setText(ui.uVs, next.label); setText(ui.uRound, next.round || ''); }
  }

  // ---------------------------------------------------------------- events
  function onEvent(name, data) {
    if (!prev) return;
    if (name === 'timeoutStarted') startCountdown('team', data.team, data.seconds || (prev.match.rules && prev.match.rules.timeoutSeconds) || 30);
    else if (name === 'technicalTimeout') startCountdown('tto', null, data.seconds || 30);
    else if (name === 'timeoutCancelled') { if (timeoutTag && timeoutTag.kind === 'team' && timeoutTag.team === data.team) stopCountdown(); }
    else if (name === 'challenge') { challenge = { team: data.team, result: data.result, until: Date.now() + 8000 }; setTimeout(() => prev && render(prev), 8100); }
    render(prev);
  }

  // ---------------------------------------------------------------- transport
  function connect() {
    let delay = 1000;
    const open = () => {
      const ws = new WebSocket((location.protocol === 'https:' ? 'wss://' : 'ws://') + location.host + '/ws');
      ws.onopen = () => { delay = 1000; if (ui) ui.conn.classList.remove('show'); ws.send(JSON.stringify({ type: 'hello', role: 'overlay' })); };
      ws.onmessage = (e) => {
        let msg; try { msg = JSON.parse(e.data); } catch (_) { return; }
        if (msg.type === 'state' && msg.rev > lastRev) { lastRev = msg.rev; render(msg.state); }
        else if (msg.type === 'event') onEvent(msg.name, msg.data || {});
      };
      // Keep the last state on screen; reconnect with backoff 1, 2, 4, 8 s.
      ws.onclose = () => { if (ui) ui.conn.classList.add('show'); lastRev = -1; setTimeout(open, delay); delay = Math.min(delay * 2, 8000); };
      ws.onerror = () => ws.close();
    };
    open();
  }

  // ---------------------------------------------------------------- demo mode
  const demoLogo = (t) => 'data:image/svg+xml,' + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 80 80"><circle cx="40" cy="40" r="36" fill="none" stroke="#d5dde6" stroke-width="3" stroke-dasharray="6 5"/><text x="40" y="45" font-family="sans-serif" font-size="13" font-weight="700" fill="#fff" text-anchor="middle">' + t + '</text></svg>');
  function demoState() {
    return {
      event: { title: '[Event name]', logos: [{ src: demoLogo('LOGO 1'), side: 'L' }, { src: demoLogo('LOGO 2'), side: 'L' }, { src: demoLogo('LOGO 3'), side: 'R' }, { src: demoLogo('LOGO 4'), side: 'R' }] },
      settings: { theme: opts.id, view: qs.get('view') || 'side', scale: Number(qs.get('scale') || 1), logoLayout: qs.get('logos') || 'corners', logoPlacement: 'both', corner: 'top-right', rotateSeconds: 4, safeArea: 0.05, animation: 'slide-flip' },
      visibility: { onAir: true, scoreboard: true, setScores: true, autoBanner: true, timeoutTag: true, eventLogos: true, fullScoreboard: qs.has('full'), logoCard: false, rotateLogos: false, serverTag: true },
      match: {
        id: 'demo', round: 'Final', rules: { bestOf: 5, timeouts: 2, timeoutSeconds: 30 },
        teams: {
          A: { name: 'ALPHA', subtitle: '[Team subtitle]', colors: ['#e0463c', '#ffffff'], logos: [demoLogo('A1'), demoLogo('A2')] },
          B: { name: 'BRAVO', subtitle: '[Team subtitle]', colors: ['#2f7de1', '#ffc72c'], logos: [demoLogo('B1')] }
        },
        leftTeam: 'A', set: 4, points: { A: 20, B: 19 }, sets: { A: 2, B: 1 },
        history: [{ A: 25, B: 21 }, { A: 22, B: 25 }, { A: 25, B: 19 }],
        serve: 'A', timeoutsUsed: { A: 1, B: 0 }, status: { kind: 'none' }, tossNeeded: false, finished: false,
        server: { A: { number: 7, name: 'SANTOS' }, B: { number: 12, name: 'REYES' } }
      },
      next: { id: 'm3', label: 'CHARLIE vs DELTA', round: '[Round]' }
    };
  }
  function runDemo() {
    let st = demoState(); render(st);
    setInterval(() => {
      st = JSON.parse(JSON.stringify(st));
      const key = Math.random() < 0.55 ? 'A' : 'B', m = st.match;
      m.points[key] += 1; m.serve = key;
      const { A, B } = m.points;
      if ((A >= 25 || B >= 25) && Math.abs(A - B) >= 2) {
        m.history.push({ A, B }); m.sets[A > B ? 'A' : 'B'] += 1; m.set += 1; m.points = { A: 0, B: 0 };
        if (m.history.length > 4) st = demoState();
      }
      const p = st.match.points, lead = p.A > p.B ? 'A' : p.B > p.A ? 'B' : null;
      st.match.status = lead && Math.max(p.A, p.B) >= 24 && Math.abs(p.A - p.B) >= 1 ? { kind: st.match.sets[lead] === 2 ? 'matchPoint' : 'setPoint', team: lead } : { kind: 'none' };
      render(st);
    }, 2000);
  }

  // ---------------------------------------------------------------- public
  window.Rallypoint = {
    labels: LABELS,
    start(o) {
      opts = Object.assign(opts, o || {});
      window.addEventListener('resize', () => prev && render(prev));
      if (demo) runDemo(); else connect();
    }
  };
})();
