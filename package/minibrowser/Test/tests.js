// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
// The test page's JavaScript checks. Times are with the interpreter (no JIT).
(function () {
  var table = document.getElementById('js');
  function row(name, ok, detail) {
    var tr = document.createElement('tr');
    var a = document.createElement('td'), b = document.createElement('td');
    a.textContent = name;
    b.textContent = (ok ? 'PASS' : 'FAIL') + (detail ? ': ' + detail : '');
    b.className = ok ? 'pass' : 'fail';
    tr.appendChild(a); tr.appendChild(b); table.appendChild(tr);
  }
  function check(name, f) {
    try { var r = f(); row(name, r[0], r[1]); }
    catch (e) { row(name, false, String(e)); }
  }
  check('Arithmetic and strings', function () {
    return [6 * 7 === 42 && 'Risc'.concat(' OS').length === 7, '6 x 7 = 42'];
  });
  check('Primes below 100 000 (timed)', function () {
    var t = performance.now(), n = 0;
    for (var i = 2; i < 100000; i++) {
      var p = true;
      for (var j = 2; j * j <= i; j++) if (i % j === 0) { p = false; break; }
      if (p) n++;
    }
    return [n === 9592, n + ' primes in ' + Math.round(performance.now() - t) + ' ms'];
  });
  check('Classes, arrow functions, Map', function () {
    class A { constructor(x) { this.x = x; } get twice() { return this.x * 2; } }
    var m = new Map([['a', new A(21)]]);
    var v = [1, 2, 3].map(x => x * 10).reduce((a, b) => a + b);
    return [m.get('a').twice === 42 && v === 60, 'class getter 42, map/reduce 60'];
  });
  check('Dates and the time zone', function () {
    var d = new Date();
    return [!isNaN(d.getTime()), d.toString()];
  });
  check('Intl (ICU): number and date formats', function () {
    var n = new Intl.NumberFormat('de-DE').format(1234567.891);
    var m = new Intl.DateTimeFormat('fr-FR', { month: 'long' }).format(new Date(2026, 9, 1));
    return [n === '1.234.567,891' && m === 'octobre', n + ', ' + m];
  });
  check('JSON', function () {
    var o = JSON.parse(JSON.stringify({ a: [1, { b: 'c' }] }));
    return [o.a[1].b === 'c', JSON.stringify(o)];
  });
  check('Regular expressions', function () {
    var m = /(\d{4})-(\d{2})-(\d{2})/.exec('Today is 2026-10-22.');
    return [m && m[2] === '10', m ? m[0] : 'no match'];
  });
  check('DOM: making elements', function () {
    var ul = document.createElement('ul');
    for (var i = 0; i < 100; i++) ul.appendChild(document.createElement('li'));
    return [ul.children.length === 100, '100 elements'];
  });
  var asyncRow = function (name) {
    var tr = document.createElement('tr');
    var a = document.createElement('td'), b = document.createElement('td');
    a.textContent = name; b.textContent = 'waiting...';
    tr.appendChild(a); tr.appendChild(b); table.appendChild(tr);
    return function (ok, detail) { b.textContent = (ok ? 'PASS' : 'FAIL') + ': ' + detail; b.className = ok ? 'pass' : 'fail'; };
  };
  // Timers: once the page has loaded (so loading doesn't hold them up),
  // five 200 ms timers one after another. Each should fire after 200 ms
  // plus the time the task takes to wake (a few cs): the slowest is shown.
  var timer = asyncRow('Timer (setTimeout 200 ms, 5 times after loading)');
  window.addEventListener('load', function () {
    var slowest = 0, fastest = Infinity, left = 5;
    function next() {
      var t0 = performance.now();
      setTimeout(function () {
        var ms = Math.round(performance.now() - t0);
        slowest = Math.max(slowest, ms);
        fastest = Math.min(fastest, ms);
        if (--left > 0)
          return next();
        timer(fastest >= 190 && slowest < 400, fastest + ' to ' + slowest + ' ms');
      }, 200);
    }
    next();
  });
  var promise = asyncRow('Promises and async functions');
  (async function () { var v = await new Promise(r => setTimeout(() => r(7), 10)); return v * 6; })()
    .then(v => promise(v === 42, 'got ' + v), e => promise(false, String(e)));

  // Canvas
  try {
    var c = document.getElementById('canvas').getContext('2d');
    var g = c.createLinearGradient(0, 0, 360, 0);
    g.addColorStop(0, '#2b5876'); g.addColorStop(1, '#e96443');
    c.fillStyle = g; c.fillRect(10, 10, 340, 60);
    c.fillStyle = '#11998e'; c.beginPath(); c.arc(60, 115, 35, 0, Math.PI * 2); c.fill();
    c.strokeStyle = '#904e95'; c.lineWidth = 6; c.strokeRect(120, 85, 80, 60);
    c.fillStyle = '#222'; c.font = '20px sans-serif'; c.fillText('Canvas on RISC OS', 120, 50);
  } catch (e) { row('Canvas', false, String(e)); }

  document.getElementById('ua').textContent = navigator.userAgent;
})();
