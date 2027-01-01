// The landing page's moving parts: the band (creatures like the app's, drawn
// as SVG: source in android/phone/creature.c), scenes that step as you scroll,
// the eight-bar loop they play, and the app's nine themes.
(function () {
  'use strict';
  var root = document.documentElement;
  root.classList.add('js');
  var $ = function (q, el) { return [].slice.call((el || document).querySelectorAll(q)); };
  var calm = matchMedia('(prefers-reduced-motion: reduce)').matches;

  // ---------------------------------------------------------- creatures ----
  // Each body is drawn three times: shadow, outline, colour.
  var BODY = {
    juno: ['<path d="M46 8 92 84 6 80Z" SW/>', 2, 46, 58],
    pluck: ['<path d="M42 14 66 36 38 62 60 84" fill="none" stroke-linecap="round" stroke-linejoin="round" SW/>', 4, 52, 44],
    bell: ['<circle cx="50" cy="52" r="38" SW/>', 1, 50, 48],
    drums: ['<circle cx="50" cy="52" r="38" SW/>', 3, 50, 48],
    shots: ['<path d="M44 2 84 2 62 38 84 38 22 98 40 54 18 54Z" SW/>', 5, 51, 42],
    dots: ['<path d="M26 28h.1M50 26h.1M74 28h.1M26 52h.1M50 52h.1M74 52h.1M26 76h.1M50 78h.1M74 76h.1" fill="none" stroke-linecap="round" SW/>', 2, 50, 48],
    cross: ['<path d="M50 20V84M18 52H82" fill="none" stroke-linecap="round" SW/>', 1, 50, 50]
  };
  var THICK = { pluck: 26, dots: 25, cross: 27 };
  var GAG = { juno: 'JUNO', pluck: 'PLUCK', bell: 'BELL', drums: 'DRUMS', shots: 'SHOTS', dots: 'DX7', cross: 'DRAW' };

  function draw(kind) {
    var b = BODY[kind], c = 'var(--k' + b[1] + ')', t = THICK[kind];
    var part = function (cls, style, grow, move) {
      return '<g class="' + cls + '" style="' + style + '"' + (move || '') + '>' +
        b[0].replace('SW', 'stroke-width="' + ((t || 0) + grow) + '" stroke-linejoin="round"') + '</g>';
    };
    var paint = t ? 'stroke:' + c : 'fill:' + c;
    var x = b[2], y = b[3], r = 12, eye = '', lid = '', pup = '';
    [-1, 1].forEach(function (s) {
      var ex = x + s * 12.6;
      eye += '<circle cx="' + ex + '" cy="' + y + '" r="' + r + '" fill="#fff" class="rim" style="stroke:var(--ink);stroke-width:2.6"/>';
      pup += '<circle cx="' + ex + '" cy="' + y + '" r="5.800" style="fill:var(--ink)"/>';
      lid += '<circle cx="' + ex + '" cy="' + y + '" r="' + r + '" style="fill:color-mix(in srgb,' + c + ' 55%,#fff);stroke:var(--ink);stroke-width:2.6"/>' +
        '<path d="M' + (ex - 9) + ' ' + (y + 3) + 'h18" style="stroke:var(--ink);stroke-width:3"/>';
    });
    return '<svg viewBox="0 0 100 100" aria-hidden="true">' + part('ink', '', 7, ' transform="translate(5 5)"') + part('ink', '', 7) + part('', paint, 0) +
      (kind === 'bell' ? '<circle cx="50" cy="60" r="22" style="fill:color-mix(in srgb,' + c + ' 50%,#fff)"/>' : '') +
      eye + '<g class="pupil">' + pup + '</g><g class="lid">' + lid + '</g></svg><i>z</i><i>z</i>';
  }

  var crew = $('.cr').map(function (el, n) {
    el.innerHTML = draw(el.dataset.k);
    if (el.tagName === 'BUTTON') el.setAttribute('aria-label', GAG[el.dataset.k] + ', say hello');
    var c = { el: el, k: el.dataset.k, svg: el.firstChild, pup: el.querySelector('.pupil'), n: n, y: 0, v: 0, sq: 0, seen: false, blink: 60 + n * 47 % 200, lx: 0, ly: 0 };
    el.addEventListener('click', function () {
      if (el.closest('footer')) el.classList.remove('asleep');
      hop(c, 1);
    });
    el._c = c;
    return c;
  });
  // The app's hop: up on a note, squashed as it lands.
  function hop(c, m) { if (!calm && c.y < 0.2) c.v = 0.1 + 0.09 * m; }

  var mouse = null, scrolled = 0;
  addEventListener('pointermove', function (e) { if (e.pointerType === 'mouse') mouse = { x: e.clientX, y: e.clientY }; }, { passive: true });

  var watcher = new IntersectionObserver(function (es) { es.forEach(function (e) { e.target._c.seen = e.isIntersecting; }); }, { rootMargin: '80px' });
  crew.forEach(function (c) { watcher.observe(c.el); });

  function live(c, tick) {
    c.v -= c.y > 0 || c.v > 0 ? 0.0125 : 0;
    c.y += c.v;
    if (c.y <= 0 && c.v < 0) { c.y = c.v = 0; c.sq = 1; }
    c.sq *= 0.82;
    var asleep = c.el.classList.contains('asleep');
    var breathe = asleep ? 0.03 * Math.sin(tick * 0.04 + c.n) : 0, sway = asleep ? 8 : Math.sin(tick * 0.045 + c.n * 2) * 4;
    c.svg.style.transform = 'translateY(' + (-c.y * 62) + '%) rotate(' + sway + 'deg) scale(' + (1 + 0.14 * c.sq) + ',' + (1 + breathe - 0.2 * c.sq + c.y * 0.08) + ')';
    if (--c.blink < 0) c.blink = 150 + (c.n * 53 + tick) % 160;
    c.el.classList.toggle('blink', c.blink < 7);
    var lx = Math.sin(tick * 0.021 + c.n) * 0.8, ly = Math.cos(tick * 0.016 + c.n) * 0.5;
    if (Math.abs(scrolled) > 1) ly = scrolled > 0 ? 1 : -1;
    else if (mouse) {
      var r = c.el.getBoundingClientRect(), dx = mouse.x - r.left - r.width / 2, dy = mouse.y - r.top - r.height / 2, d = Math.max(60, Math.hypot(dx, dy));
      lx = dx / d; ly = dy / d;
    }
    c.lx += (lx - c.lx) * 0.2; c.ly += (ly - c.ly) * 0.2;
    c.pup.setAttribute('transform', 'translate(' + (c.lx * 5.4).toFixed(2) + ' ' + (c.ly * 5.4).toFixed(2) + ')');
  }

  // ----------------------------------------------------------- the loop ----
  // Run It Back, patterns F and D. The app displays 40% of its maximum swing
  // (half a step). Each string covers two bars on the scrolling 32-step grid.
  // x = note or main drum hit, + = percussion, . = rest.
  var BPM = 132, SWING = 0.20, STEP = 60 / BPM / 4, PAGE = 32;
  var TRACKS = [
    { k: 'drums', name: 'DRUMS', c: 3, at: 1, file: 'drums', pages: [
      'x+++x++x.+x+x+++x+++x+x+x++xx+x+',
      'x++xx+++.x++x+++x+++x++xx+xxx+xx',
      'x++xx+++.x++x+++x+++x++xx+x+x++x',
      'x+++x++x.+x+x+++x+++x+x+x++xx+..'
    ] },
    { k: 'juno', name: 'BASS', c: 2, at: 2, file: 'bass', pages: [
      'x....x.x..x...xxx..x..x...xx....',
      'x..x...x.x...xx.x.....xx..x...xx',
      'x....x.x..x...xxx..x..x...xx....',
      'x..x...x.x...xx.x.....xx..x.....'
    ] },
    { k: 'pluck', name: 'PIANO', c: 4, at: 3, file: 'piano', pages: [
      '..x..x.....x......x....x..x.....',
      '.x....x....x......x..x....x.....',
      'x....x....x.....x....x....x.....',
      'x....x....x.....x....x....x.....'
    ] },
    { k: 'bell', name: 'BELL', c: 1, at: 4, file: 'bell', pages: [
      'x..x.x...xx...x..x..x.x....x....',
      'x..x.x..x..x..x.x...x.x...x..x.x',
      'x..x.x..x.x....x.x...x...xx.....',
      'x..x.x....xx..x.x..x..x...x.....'
    ] },
    { k: 'shots', name: 'SHOTS', c: 5, at: 5, file: 'shots', pages: [
      'x.........................x.....',
      '............x..........x..x..x..',
      '.x..............................',
      '.........x..................x...'
    ] }
  ];
  var LOOP = TRACKS[0].pages.length * PAGE * STEP;
  var stage = document.getElementById('stage'), gridEl = document.getElementById('grid');
  TRACKS.forEach(function (t) {
    var row = document.createElement('div');
    row.className = 'row'; row.dataset.at = t.at;
    row.style.setProperty('--rc', 'var(--k' + t.c + ')');
    row.innerHTML = '<b>' + t.name + '</b>';
    t.cells = [];
    for (var s = 0; s < PAGE; s++) {
      var cell = document.createElement('i');
      cell.style.setProperty('--s', s);
      row.appendChild(cell); t.cells.push(cell);
    }
    gridEl.appendChild(row);
    t.c_ = stage.querySelector('.cr[data-k=' + t.k + ']')._c;
    t.c_.el.setAttribute('aria-label', t.name + ', say hello');
  });

  var currentPage = -1;
  function showPage(page) {
    currentPage = page;
    TRACKS.forEach(function (t) {
      t.cells.forEach(function (cell, i) {
        var hit = t.pages[page][i];
        cell.classList.toggle('n', hit !== '.');
        cell.style.setProperty('--in', hit === '+' ? '36%' : '0');
      });
    });
  }
  showPage(0);

  var audio = null, sound = false, bandStep = -1, bandSeen = false;
  var btn = document.getElementById('sound');
  function level() {
    if (!audio) return;
    TRACKS.forEach(function (t) {
      if (t.g) t.g.gain.setTargetAtTime(sound && bandSeen && bandStep >= t.at ? 1 : 0, audio.currentTime, 0.04);
    });
  }
  function startSound() {
    var AC = window.AudioContext || window.webkitAudioContext;
    audio = new AC();
    // The five solo renders already include the in-app mix and effects.
    return Promise.all(TRACKS.map(function (t) {
      return fetch('media/band/run-it-back/' + t.file + '.m4a').then(function (r) {
        if (!r.ok) throw new Error(r.status);
        return r.arrayBuffer();
      }).then(function (b) { return new Promise(function (ok, no) { audio.decodeAudioData(b, ok, no); }); });
    })).then(function (bufs) {
      audio.t0 = audio.currentTime + 0.06;
      bufs.forEach(function (b, i) {
        var src = audio.createBufferSource(), g = audio.createGain();
        src.buffer = b; src.loop = true;
        src.loopStart = 0.15; src.loopEnd = 0.15 + LOOP;  // (a little of the loop either side, so it joins up)
        g.gain.value = 0;
        src.connect(g); g.connect(audio.destination);
        src.start(audio.t0, 0.15);
        TRACKS[i].g = g;
      });
    });
  }
  function label() { btn.textContent = sound ? 'Sound: on' : 'Hear it'; btn.setAttribute('aria-pressed', sound); }
  btn.addEventListener('click', function () {
    sound = !sound; label();
    if (!audio) {
      startSound().then(level).catch(function () { btn.textContent = "Can't play it here"; btn.disabled = true; sound = false; });
    } else { audio.resume(); level(); }
  });
  document.addEventListener('visibilitychange', function () { if (audio) document.hidden ? audio.suspend() : audio.resume(); });

  var last = -1;
  function beat(now) {
    var t = audio && audio.t0 && audio.state === 'running' ? audio.currentTime - audio.t0 : now / 1000;
    var pos = Math.max(0, t) % LOOP, pair = Math.floor(pos / (2 * STEP));
    var s = pair * 2 + (pos - pair * 2 * STEP >= STEP * (1 + SWING) ? 1 : 0);
    var page = Math.floor(s / PAGE);
    s %= PAGE;
    if (page === currentPage && s === last) return;
    if (page !== currentPage) showPage(page);
    TRACKS.forEach(function (t) {
      if (last >= 0) t.cells[last].classList.remove('at', 'lit');
      t.cells[s].classList.add('at');
      if (bandStep < t.at) return;
      t.cells[s].classList.add('lit');
      if (t.pages[page][s] === 'x') {
        hop(t.c_, bandStep >= 6 ? 0.8 : 0.4);
        if (bandStep >= 6) burst(t);
      }
    });
    last = s;
  }

  // The app throws shapes about when a note plays.
  var SHAPES = ['<path d="M50 12 90 84 10 84Z"/>', '<circle cx="50" cy="50" r="34"/>', '<path d="M42 14 66 36 38 62 60 84" fill="none" stroke-width="18"/>', '<path d="M44 2 84 2 62 38 84 38 22 98 40 54 18 54Z"/>', '<path d="M50 14V86M14 50H86" fill="none" stroke-width="22"/>', '<circle cx="50" cy="50" r="28" fill="none" stroke-width="16"/>'];
  function shape(kind, colour, size) {
    var hollow = /fill="none"/.test(SHAPES[kind]);
    return '<svg viewBox="-6 -6 120 120" width="' + size + '" height="' + size + '"><g transform="translate(9 9)" style="' + (hollow ? 'stroke' : 'fill') + ':var(--ink)">' + SHAPES[kind] +
      '</g><g style="' + (hollow ? 'stroke' : 'fill') + ':' + colour + '">' + SHAPES[kind] + '</g></svg>';
  }
  var flying = 0;
  function burst(t) {
    if (calm || flying > 24 || !Element.prototype.animate) return;
    var r = t.c_.el.getBoundingClientRect(), R = stage.getBoundingClientRect();
    var el = document.createElement('span');
    el.className = 'conf';
    el.style.cssText = 'left:' + (r.left - R.left + r.width / 2 - 12) + 'px;top:' + (r.top - R.top) + 'px;z-index:1';
    el.innerHTML = shape(Math.floor(Math.random() * SHAPES.length), 'var(--c' + t.c + ')', 26);
    stage.appendChild(el); flying++;
    var dx = (Math.random() - 0.5) * 260, up = 120 + Math.random() * 170;
    el.animate([{ transform: 'translate(0,0) rotate(0)', opacity: 1 }, { transform: 'translate(' + dx * 0.7 + 'px,' + -up + 'px) rotate(200deg)', opacity: 1, easing: 'ease-in', offset: 0.5 }, { transform: 'translate(' + dx + 'px,' + (-up + 190) + 'px) rotate(420deg)', opacity: 0 }], { duration: 1300, easing: 'ease-out' }).onfinish = function () { el.remove(); flying--; };
  }

  // ------------------------------------------------------------- scenes ----
  var scenes = $('.scene').map(function (el) {
    var n = +el.dataset.steps, pips = el.querySelector('.pips');
    el.style.height = 'calc(' + n + ' * 62vh + 100vh)';
    for (var i = 0; i < n; i++) pips.appendChild(document.createElement('i'));
    return { el: el, n: n, step: -2, els: $('[data-at]', el), pips: $('i', pips), phone: el.querySelector('.phone') };
  });
  function apply(s, step) {
    s.step = step;
    s.els.forEach(function (el) {
      var at = +el.dataset.at, only = !el.classList.contains('row');
      el.classList.toggle('on', only ? Math.max(0, step) === at : step >= at);
      el.classList.toggle('past', only && step > at);
      if (el._c && step === at) hop(el._c, 0.5);
    });
    s.pips.forEach(function (p, i) { p.classList.toggle('on', i <= step); });
    if (s.el.id === 'band') {
      bandStep = step;
      TRACKS.forEach(function (t) {
        var was = t.c_.el.classList.contains('asleep'), now = step < t.at;
        t.c_.el.classList.toggle('asleep', now);
        if (was && !now) hop(t.c_, 1);
      });
      level();
    }
  }

  // Big see-through triangles and confetti behind the blue parts.
  var drift = [];
  function rnd(seed) { return function () { seed = (seed * 16807) % 2147483647; return (seed - 1) / 2147483646; }; }
  $('.tris').forEach(function (box, b) {
    var r = rnd(77 + b * 131), html = '', i;
    for (i = 0; i < 5; i++) {
      var size = 34 + r() * 40, c = 'var(--c' + (1 + i % 5) + ')', id = 'st' + b + i;
      html += '<svg data-v="' + (0.06 + r() * 0.2).toFixed(2) + '" data-r="' + Math.floor(r() * 360) + '" viewBox="0 0 100 100" style="width:' + size + 'vmax;left:' + (i * 21 - 14) + '%;top:' + (r() * 70 - 25) + '%;opacity:.34">' +
        (i % 2 ? '<defs><pattern id="' + id + '" width="10" height="7" patternUnits="userSpaceOnUse"><rect width="10" height="3.6" style="fill:' + c + '"/></pattern></defs><path d="M50 6 94 88 6 80Z" fill="url(#' + id + ')"/>' : '<path d="M50 6 94 88 6 80Z" style="fill:' + c + '"/>') + '</svg>';
    }
    box.innerHTML = html;
    for (i = 0; i < 12; i++) {
      var s = document.createElement('span'), x = r() * 96, y = r() * 96;
      if (x > 14 && x < 84) x = x < 50 ? x * 0.14 : 100 - (100 - x) * 0.14 - 3;  // (not behind the words)
      s.className = 'conf';
      s.dataset.v = (0.1 + r() * 0.5).toFixed(2); s.dataset.r = Math.floor(r() * 360);
      s.style.cssText = 'left:' + x + '%;top:' + y + '%';
      s.innerHTML = shape(Math.floor(r() * SHAPES.length), 'var(--c' + (1 + Math.floor(r() * 5)) + ')', 18 + r() * 20);
      box.appendChild(s);
    }
    $('[data-v]', box).forEach(function (el) { drift.push({ el: el, box: box, v: +el.dataset.v, r: +el.dataset.r }); });
  });
  var waves = $('.wave path'), hero = document.getElementById('top');

  var roller = document.getElementById('roller'), roll = roller.firstElementChild;
  roller.innerHTML = draw('drums').replace(/<i>z<\/i>/g, '');
  roll = roller.firstElementChild;

  var dirty = true, lastY = scrollY;
  function layout() {
    dirty = false;
    var vh = innerHeight, y = scrollY, boxes = new Map();
    scenes.forEach(function (s) {
      var r = s.el.getBoundingClientRect();
      var p = Math.max(0, Math.min(1, -r.top / (r.height - vh)));
      var step = r.top > vh * 0.5 ? -1 : Math.min(s.n - 1, Math.floor(p * s.n));
      if (s.el.id === 'band') { var see = r.top < vh * 0.5 && r.bottom > vh * 0.5; if (see !== bandSeen) { bandSeen = see; level(); } }
      if (step !== s.step) apply(s, step);
      if (s.phone && !calm) {  // it swings in as the scene arrives, then sways with the scroll
        var come = Math.max(0, Math.min(1, r.top / vh));
        s.phone.style.transform = 'translateX(' + come * 60 + 'vw) rotate(' + (come * 40 - 4 + p * 8) + 'deg)';
      }
    });
    if (!calm) drift.forEach(function (d) {
      if (!boxes.has(d.box)) boxes.set(d.box, d.box.getBoundingClientRect());
      var r = boxes.get(d.box);
      if (r.bottom < 0 || r.top > vh) return;
      d.el.style.transform = 'translateY(' + (r.top * d.v).toFixed(1) + 'px) rotate(' + (d.r + r.top * d.v * 0.14).toFixed(1) + 'deg)';
    });
    var max = root.scrollHeight - vh, done = max > 0 ? Math.min(1, y / max) : 0, x = done * (root.clientWidth - 34);
    roller.style.transform = 'translateX(' + x + 'px)';
    if (!calm) roll.style.transform = 'rotate(' + x / 13 * 57.3 + 'deg)';
  }
  addEventListener('scroll', function () { dirty = true; }, { passive: true });
  addEventListener('resize', function () { dirty = true; });

  var tick = 0, prev = 0;
  function frame(now) {
    requestAnimationFrame(frame);
    if (now - prev < 14) return;  // (the same speed on a 120 Hz screen)
    prev = now; tick++;
    if (dirty) layout();
    scrolled = scrolled * 0.9 + (scrollY - lastY) * 0.1; lastY = scrollY;
    if (bandSeen) beat(now); else if (last >= 0) { TRACKS.forEach(function (t) { t.cells[last].classList.remove('at', 'lit'); }); last = -1; }
    if (calm) return;
    crew.forEach(function (c) { if (c.seen) live(c, tick); });
    if (scrollY < innerHeight) {
      var d = 'M0 45';
      for (var x = 0; x <= 1000; x += 20) d += 'L' + x + ' ' + (45 + 13 * Math.sin(x * 0.013 + tick * 0.05) * Math.sin(x * 0.0041 - tick * 0.017) + 5 * Math.sin(x * 0.06 + tick * 0.11)).toFixed(1);
      waves.forEach(function (w) { w.setAttribute('d', d); });
      if (tick % 32 === 0) { var h = $('.cr', hero); hop(h[(tick / 32) % h.length]._c, 0.3); }  // one at a time, in turn
    }
  }

  var reveal = new IntersectionObserver(function (es) {
    es.forEach(function (e) { if (e.isIntersecting) { e.target.classList.add('seen'); reveal.unobserve(e.target); } });
  }, { threshold: 0.25 });
  $('.rise, .bit').forEach(function (el) { reveal.observe(el); });

  // ------------------------------------------------------------- themes ----
  // source/theme.c: sky a, sky b, ink, on the sky, card, five colours.
  var THEMES = [
    ['PRISM', '2B1E8C', '18B6E0', '140A33', 'FFFFFF', 'FFF6FB', 'FF2E93', '19D3F2', '2B4BD8', 'FFA23A', '9B3BE0'],
    ['GRAPH PAPER', 'F8F8F8', 'ECECEC', '1C1C28', '1C1C28', 'FFFFFF', 'FF5FA2', '3FD1D1', 'E3F23A', '1F6FD1', 'A88BEB'],
    ['MIDNIGHT', '121212', '1E1530', '000000', 'FFFFFF', 'FFFFFF', 'FF2E9A', '22D3EE', 'FFE600', '7CFF3B', 'B07CFF'],
    ['TEAL POP', '3CCBCB', '2AA7B8', '111111', '111111', 'FFFFFF', 'FFD23F', 'FF3E7F', '111111', 'FFFFFF', '7B4BC4'],
    ['LIME RAVE', '9BE53A', '6FD12A', '111111', '111111', 'FFFFFF', 'FF2E9A', '1E5BFF', '111111', 'FFE600', '2CD5E8'],
    ['GRAPE SODA', '8E62BC', '6B3FA0', '111111', 'FFFFFF', 'FFFFFF', '111111', 'FFD23F', '4FE3E8', 'FF4FA3', 'FFFFFF'],
    ['LEOPARD', 'FF4FA3', 'E0338A', '2A1035', '2A1035', 'FFFFFF', '2CC5C8', '2A1035', '7A2FA8', 'FFD23F', 'FFFFFF'],
    ['SUNSHINE', 'FFD23F', 'FFB21F', '111111', '111111', 'FFFFFF', '111111', '1F6FD1', 'FF3E7F', '2CC5C8', 'FFFFFF'],
    ['VAPOR SUNSET', '120A2A', 'FF71CE', '0B0618', 'FFFFFF', 'D9C6F5', 'FF71CE', '01CDFE', '05FFA1', 'B967FF', 'FFFB96']
  ];
  function lum(h) {
    var v = [0, 2, 4].map(function (i) { var c = parseInt(h.substr(i, 2), 16) / 255; return c <= 0.03928 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4); });
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
  }
  function setTheme(t) {
    ['--sky-a', '--sky-b', '--ink', '--on-sky', '--card'].forEach(function (n, i) { root.style.setProperty(n, '#' + t[i + 1]); });
    for (var i = 1; i <= 5; i++) {
      var c = t[5 + i], l = lum(c), ink = lum(t[3]);
      root.style.setProperty('--c' + i, '#' + c);
      root.style.setProperty('--t' + i, (l + 0.05) / (ink + 0.05) > 1.05 / (l + 0.05) ? '#' + t[3] : '#fff');
      // a creature as dark as its outline gets lighter, as in the app
      root.style.setProperty('--k' + i, l < ink + 0.02 ? 'color-mix(in srgb, #' + c + ' 62%, #' + t[5] + ')' : '#' + c);
    }
  }
  var box = document.getElementById('theme-list'), buttons = THEMES.map(function (t, i) {
    var b = document.createElement('button');
    b.type = 'button';
    b.innerHTML = '<span>' + t.slice(6).map(function (c) { return '<i style="background:#' + c + '"></i>'; }).join('') + '</span>' + t[0];
    b.setAttribute('aria-pressed', i === 0);
    b.addEventListener('click', function () {
      setTheme(t);
      buttons.forEach(function (o) { o.setAttribute('aria-pressed', o === b); });
      crew.forEach(function (c) { if (c.seen) hop(c, 1); });
    });
    box.appendChild(b);
    return b;
  });
  setTheme(THEMES[0]);

  // Use each film's WebVTT chapters for the menu, including on browsers
  // without a chapter picker. The actual movie loads only on demand.
  var films = $('.player video');
  function playFrom(video, seconds) {
    video.currentTime = seconds;
    video.play().catch(function () { /* Native controls remain available. */ });
    var rect = video.getBoundingClientRect();
    if (rect.top < 64 || rect.bottom > innerHeight) {
      video.scrollIntoView({ block: 'center', behavior: calm ? 'instant' : 'smooth' });
    }
  }
  films.forEach(function (video) {
    video.addEventListener('play', function () {
      films.forEach(function (other) { if (other !== video) other.pause(); });
    });
    var chapters = video.querySelector('track[kind="chapters"]');
    var menu = document.createElement('select');
    menu.setAttribute('aria-label', 'Jump to a chapter in ' + video.getAttribute('aria-label'));
    function populate() {
      var cues = chapters.track.cues;
      if (menu.options.length || !cues || !cues.length) return;
      menu.add(new Option('Jump to a chapter', ''));
      for (var i = 0; i < cues.length; i++) {
        var t = Math.floor(cues[i].startTime);
        var stamp = Math.floor(t / 60) + ':' + ('0' + t % 60).slice(-2);
        menu.add(new Option(stamp + '  ' + cues[i].text, cues[i].startTime));
      }
      menu.addEventListener('change', function () {
        if (menu.value !== '') playFrom(video, Number(menu.value));
        menu.selectedIndex = 0;
      });
      video.parentNode.appendChild(menu);
    }
    chapters.addEventListener('load', populate);
    chapters.track.mode = 'hidden';
    populate();
  });
  $('.cue-list a').forEach(function (link) {
    link.addEventListener('click', function (event) {
      if (event.ctrlKey || event.metaKey || event.shiftKey || event.altKey) return;
      event.preventDefault();
      playFrom(document.getElementById('studio'), Number(link.hash.slice(3)));
    });
  });

  // ?at=band,3 goes straight to a scene's step (for links and screenshots).
  var go = /[?&]at=([a-z]+),(\d+)/.exec(location.search);
  if (go && document.getElementById(go[1])) {
    var el = document.getElementById(go[1]), n = +el.dataset.steps || 1;
    root.style.scrollBehavior = 'auto';
    scrollTo(0, el.offsetTop + (+go[2] + 0.5) / n * Math.max(0, el.offsetHeight - innerHeight));
  }
  layout();
  if (calm) crew.forEach(function (c) { c.pup.setAttribute('transform', 'translate(2 1)'); });
  requestAnimationFrame(frame);
})();
