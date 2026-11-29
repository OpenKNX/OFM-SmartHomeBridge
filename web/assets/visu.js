// Web visualisation of the SmartHomeBridge (page /visu), a single page app.
// The page carries the static device list (window.VISU), the state travels binary over
// the UI socket under the key "visu". Protocol: OFM-SmartHomeBridge/doc/WebVisu.md,
// constants in src/WebVisuWidgetBase.h -- keep both in sync.
(function () {
    'use strict';

    const KIND = { SWITCH: 1, DIMMER: 2, RGB: 3, SCENE: 4, ROLLADEN: 5, JALOUSIE: 6, THERMOSTAT: 7, DISPLAY: 8, ALARM: 9, FAN: 10, DOORWINDOW: 11, MEDIA: 12, LOCK: 13 };
    const OP = { CLICK: 1, POWER: 2, LEVEL: 3, SLAT: 4, RGB: 5, TARGET: 6, MODE: 7, AUTO: 8, ACTIVATE: 9, PLAY: 10, NEXT: 11, PREV: 12, LOCK: 13 };
    const MSG_STATE = 1, MSG_HELLO = 2;
    const C_HELLO = 1, C_COMMAND = 2, C_KEEPALIVE = 3;
    const KEEPALIVE_MS = 20000;

    function init() {
        const root = document.getElementById('visu');
        if (!root) return;
        const info = document.getElementById('visu-info');
        const view = document.getElementById('visu-view');
        const cfg = window.VISU;
        const ob = window.OpenBUS;

        if (!cfg) {
            // Device still starting: the channels do not exist yet
            info.textContent = 'Geräte werden initialisiert …';
            setTimeout(function () { location.reload(); }, 3000);
            return;
        }
        if (!ob) {
            info.textContent = 'Seitenrahmen fehlt (base.js), keine Verbindung möglich.';
            return;
        }

        const decoder = new TextDecoder();
        const devices = new Map(); // channel -> device
        cfg.d.forEach(function (d) { devices.set(d[0], { ch: d[0], kind: d[1], name: d[2], st: null, card: null }); });

        let detail = null;    // device shown in the detail view
        let detailUpd = null; // refreshes its controls
        let loaded = null;    // OpenBUS.need() overlay, removed by the first state

        // ── Socket ──────────────────────────────────────────────────────────
        // Bytes travel as one char per byte; the device reverses the UTF-8 of chars >= 0x80.
        function send(bytes) {
            let s = '';
            for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i] & 0xFF);
            return ob.send('visu', s);
        }
        function hello() { send([C_HELLO]); }
        function cmd(ch, op, args) { send([C_COMMAND, ch, op].concat(args || [])); }

        function text(b, o, n) { return decoder.decode(b.subarray(o, o + n)); }

        ob.on('visu', function (b) {
            if (!(b instanceof Uint8Array) || b.length < 1) return;
            if (b[0] === MSG_HELLO && b.length >= 5) {
                // Another boot id: the device restarted, the device list of this page may be outdated
                const boot = (b[1] | (b[2] << 8) | (b[3] << 16) | (b[4] << 24)) >>> 0;
                if (boot !== cfg.b) location.reload();
                return;
            }
            if (b[0] !== MSG_STATE || b.length < 2) return;
            let o = 2;
            for (let n = b[1]; n > 0 && o + 5 <= b.length; n--) {
                const ch = b[o], flags = b[o + 1];
                o += 2;
                const il = b[o++], img = text(b, o, il);
                o += il;
                const vl = b[o++], val = text(b, o, vl);
                o += vl;
                const xl = b[o++], ext = b.slice(o, o + xl);
                o += xl;
                const d = devices.get(ch);
                if (!d) continue;
                d.st = { on: !!(flags & 1), recolor: !!(flags & 2), click: !!(flags & 4), img: img, val: val, ext: ext };
                renderCard(d);
                if (d === detail && detailUpd) detailUpd(d.st);
            }
            if (loaded) {
                loaded();
                loaded = null;
            }
        });

        ob.onState(function (state) {
            if (state === 'open') {
                hello();
                info.textContent = '';
            } else {
                info.textContent = state === 'closed' ? 'Keine Verbindung zum Gerät …' : 'Verbinde …';
                devices.forEach(function (d) { if (d.card) d.card.classList.add('stale'); });
            }
        });
        // Keeps the device sending updates; it stops a minute after the last sign of a visu page
        setInterval(function () { if (ob.connected) send([C_KEEPALIVE]); }, KEEPALIVE_MS);
        loaded = ob.need('visu', hello);

        // ── DOM helpers ─────────────────────────────────────────────────────
        function h(tag, props) {
            const e = document.createElement(tag);
            if (props) {
                Object.keys(props).forEach(function (k) {
                    const v = props[k];
                    if (k === 'class') e.className = v;
                    else if (k.slice(0, 2) === 'on') e.addEventListener(k.slice(2), v);
                    else e[k] = v;
                });
            }
            for (let i = 2; i < arguments.length; i++) {
                const c = arguments[i];
                if (c !== null && c !== undefined) e.append(c);
            }
            return e;
        }
        function imgUrl(name) { return '/visu/img/' + encodeURIComponent(name); }

        // Icon, name and value; shared by the overview and the detail view
        function cardParts(d) {
            const img = h('img', { alt: '' });
            // The device always answers (own upload, built-in icon or placeholder); hide it if it still fails
            img.addEventListener('error', function () { img.style.visibility = 'hidden'; });
            img.addEventListener('load', function () { img.style.visibility = ''; });
            const icon = h('div', { class: 'vc-icon', title: '' }, img);
            icon.addEventListener('click', function (e) {
                if (!d.st || !d.st.click) return;
                e.stopPropagation();
                cmd(d.ch, OP.CLICK);
            });
            const val = h('span', { class: 'vc-val' }, '…');
            const el = h('div', { class: 'vc stale' }, icon, h('div', { class: 'vc-text' }, h('span', { class: 'vc-name', textContent: d.name, title: d.name }), val));
            return { el: el, icon: icon, img: img, val: val, imgName: null };
        }
        function paintCard(p, st) {
            if (!st) return;
            p.el.classList.remove('stale');
            p.el.classList.toggle('on', st.on);
            p.icon.classList.toggle('click', st.click);
            p.icon.title = st.click ? 'Schalten' : '';
            if (p.imgName !== st.img) {
                p.imgName = st.img;
                if (st.img) p.img.src = imgUrl(st.img);
                else p.img.style.visibility = 'hidden';
            }
            p.img.className = st.recolor ? (st.on ? 'rc on' : 'rc') : '';
            p.val.textContent = st.val;
        }
        function renderCard(d) {
            if (d.card) paintCard(d.card, d.st);
            if (d === detail && d.detailCard) paintCard(d.detailCard, d.st);
        }

        // ── Controls ────────────────────────────────────────────────────────
        function row(label) {
            const r = h('div', { class: 'vd-row' });
            if (label) r.append(h('label', { textContent: label }));
            for (let i = 1; i < arguments.length; i++) r.append(arguments[i]);
            return r;
        }
        function button(label, onclick) { return h('button', { type: 'button', textContent: label, onclick: onclick }); }
        // A slider sends on release only; while it is held, updates do not move it
        function slider(min, max, step, unit, onchange) {
            const out = h('output');
            const s = h('input', { type: 'range', min: min, max: max, step: step });
            let held = false;
            const show = function () { out.textContent = s.value + unit; };
            s.addEventListener('pointerdown', function () { held = true; });
            s.addEventListener('input', show);
            s.addEventListener('change', function () { held = false; onchange(Number(s.value)); });
            return {
                els: [s, out],
                set: function (v) {
                    if (held || document.activeElement === s && s.matches(':active')) return;
                    s.value = v;
                    show();
                }
            };
        }
        function onOff(ch, op, onLabel, offLabel) {
            const on = button(onLabel || 'Ein', function () { cmd(ch, op, [1]); });
            const off = button(offLabel || 'Aus', function () { cmd(ch, op, [0]); });
            return { els: [on, off], set: function (v) { on.classList.toggle('act', !!v); off.classList.toggle('act', !v); } };
        }
        function int16(x, o) { const v = x[o] | (x[o + 1] << 8); return v & 0x8000 ? v - 0x10000 : v; }
        function degree(tenth) { return (tenth / 10).toFixed(1).replace('.', ',') + ' °'; }
        function hex2(v) { return (v < 16 ? '0' : '') + v.toString(16); }

        // Builds the kind specific rows; returns the function that refreshes them from a state
        function buildControls(d, box) {
            const ch = d.ch;
            const add = function (r) { box.append(r); };
            switch (d.kind) {
                case KIND.SWITCH: {
                    const p = onOff(ch, OP.POWER);
                    add(row('Schalten', ...p.els));
                    return function (st) { p.set(st.on); };
                }
                case KIND.DIMMER: {
                    const p = onOff(ch, OP.POWER);
                    const s = slider(0, 100, 1, ' %', function (v) { cmd(ch, OP.LEVEL, [v]); });
                    add(row('Schalten', ...p.els));
                    add(row('Helligkeit', ...s.els));
                    return function (st) { p.set(st.ext[0] > 0); s.set(st.ext[0]); };
                }
                case KIND.RGB: {
                    const p = onOff(ch, OP.POWER);
                    const color = h('input', { type: 'color' });
                    color.addEventListener('change', function () {
                        const v = parseInt(color.value.slice(1), 16);
                        cmd(ch, OP.RGB, [(v >> 16) & 255, (v >> 8) & 255, v & 255]);
                    });
                    add(row('Schalten', ...p.els));
                    add(row('Farbe', color));
                    return function (st) {
                        p.set(st.ext[0]);
                        if (document.activeElement !== color) color.value = '#' + hex2(st.ext[1]) + hex2(st.ext[2]) + hex2(st.ext[3]);
                    };
                }
                case KIND.SCENE: {
                    const b = button('Aktivieren', function () { cmd(ch, OP.ACTIVATE); });
                    add(row('Szene', b));
                    return function (st) { b.classList.toggle('act', st.ext[0] === 1); };
                }
                case KIND.ROLLADEN:
                case KIND.JALOUSIE: {
                    const move = h('span');
                    const pos = slider(0, 100, 1, ' %', function (v) { cmd(ch, OP.LEVEL, [v]); });
                    add(row('Fahren', button('▲ Auf', function () { cmd(ch, OP.LEVEL, [0]); }), button('▼ Ab', function () { cmd(ch, OP.LEVEL, [100]); }), move));
                    add(row('Position', ...pos.els));
                    let slat = null;
                    if (d.kind === KIND.JALOUSIE) {
                        slat = slider(0, 100, 1, ' %', function (v) { cmd(ch, OP.SLAT, [v]); });
                        add(row('Lamellen', ...slat.els));
                    }
                    return function (st) {
                        pos.set(st.ext[0]);
                        move.textContent = st.ext[1] === 1 ? 'fährt auf' : st.ext[1] === 2 ? 'fährt ab' : '';
                        if (slat) slat.set(st.ext[2]);
                    };
                }
                case KIND.THERMOSTAT: {
                    const target = h('output');
                    const current = h('output');
                    const state = h('span');
                    let tenth = 0;
                    const step = function (delta) { tenth += delta; target.textContent = degree(tenth); cmd(ch, OP.TARGET, [tenth & 255, (tenth >> 8) & 255]); };
                    const mode = h('select', null, ...['Aus', 'Heizen', 'Kühlen', 'Automatik'].map(function (t, i) { return h('option', { value: i, textContent: t }); }));
                    mode.addEventListener('change', function () { cmd(ch, OP.MODE, [Number(mode.value)]); });
                    add(row('Ist', current, state));
                    add(row('Soll', button('−', function () { step(-5); }), target, button('+', function () { step(5); })));
                    add(row('Modus', mode));
                    return function (st) {
                        tenth = int16(st.ext, 0);
                        target.textContent = degree(tenth);
                        current.textContent = degree(int16(st.ext, 2));
                        if (document.activeElement !== mode) mode.value = st.ext[4];
                        state.textContent = st.ext[5] === 1 ? 'heizt' : st.ext[5] === 2 ? 'kühlt' : '';
                    };
                }
                case KIND.ALARM: {
                    const s = h('span');
                    add(row('Zustand', s));
                    return function (st) { s.textContent = st.ext[0] ? 'Ausgelöst' : 'Ruhe'; s.className = st.ext[0] ? 'vd-warn' : ''; };
                }
                case KIND.FAN: {
                    const p = onOff(ch, OP.POWER);
                    const a = onOff(ch, OP.AUTO, 'Automatik', 'Manuell');
                    add(row('Schalten', ...p.els));
                    add(row('Betrieb', ...a.els));
                    return function (st) { p.set(st.ext[0]); a.set(st.ext[1]); };
                }
                case KIND.DOORWINDOW: {
                    const move = h('span');
                    const pos = slider(0, 100, 1, ' %', function (v) { cmd(ch, OP.LEVEL, [v]); });
                    add(row('Fahren', button('Öffnen', function () { cmd(ch, OP.LEVEL, [100]); }), button('Schließen', function () { cmd(ch, OP.LEVEL, [0]); }), move));
                    add(row('Öffnung', ...pos.els));
                    return function (st) {
                        pos.set(st.ext[0]);
                        move.textContent = st.ext[2] ? 'Blockiert!' : st.ext[1] === 1 ? 'schließt' : st.ext[1] === 2 ? 'öffnet' : '';
                        move.className = st.ext[2] ? 'vd-warn' : '';
                    };
                }
                case KIND.MEDIA: {
                    const title = h('span');
                    const play = button('▶', function () { cmd(ch, OP.PLAY, [playing ? 0 : 1]); });
                    const vol = slider(0, 100, 1, ' %', function (v) { cmd(ch, OP.LEVEL, [v]); });
                    let playing = false;
                    add(row('Titel', title));
                    add(row('Wiedergabe', button('⏮', function () { cmd(ch, OP.PREV); }), play, button('⏭', function () { cmd(ch, OP.NEXT); })));
                    add(row('Lautstärke', ...vol.els));
                    return function (st) {
                        playing = !!st.ext[0];
                        play.textContent = playing ? '⏸' : '▶';
                        vol.set(st.ext[1]);
                        title.textContent = text(st.ext, 2, st.ext.length - 2);
                    };
                }
                case KIND.LOCK: {
                    const p = onOff(ch, OP.LOCK, 'Verriegeln', 'Entriegeln');
                    const s = h('span');
                    add(row('Schloss', ...p.els));
                    add(row('Zustand', s));
                    return function (st) {
                        const b = st.ext[0];
                        p.set(b & 1);
                        s.textContent = b & 2 ? 'Blockiert' : b & 8 ? 'verriegelt …' : b & 4 ? 'entriegelt …' : (b & 1 ? 'Verriegelt' : 'Entriegelt');
                        s.className = b & 2 ? 'vd-warn' : '';
                    };
                }
            }
            // Display and unknown kinds: the value and the main function only
            const b = button('Schalten', function () { cmd(ch, OP.CLICK); });
            const r = row('Aktion', b);
            add(r);
            return function (st) { r.hidden = !st.click; };
        }

        // ── Views ───────────────────────────────────────────────────────────
        function showOverview() {
            detail = detailUpd = null;
            const grid = h('div', { class: 'visu-grid' });
            devices.forEach(function (d) {
                if (!d.card) {
                    d.card = cardParts(d);
                    d.card.el.addEventListener('click', function () { location.hash = '#' + (d.ch + 1); });
                }
                paintCard(d.card, d.st);
                grid.append(d.card.el);
            });
            if (!devices.size) grid.append(h('p', { class: 'meta', textContent: 'Keine Geräte für die Visualisierung konfiguriert.' }));
            view.replaceChildren(h('h1', { textContent: 'Visualisierung' }), grid);
        }

        function showDetail(d) {
            detail = d;
            d.detailCard = cardParts(d);
            const box = h('div', { class: 'vd' }, d.detailCard.el);
            detailUpd = buildControls(d, box);
            if (d.st) {
                paintCard(d.detailCard, d.st);
                detailUpd(d.st);
            }
            view.replaceChildren(h('a', { class: 'vd-back', href: '#', textContent: '← Übersicht' }), h('h1', { textContent: d.name }), box);
        }

        function route() {
            const ch = parseInt(location.hash.slice(1), 10) - 1;
            const d = devices.get(ch);
            if (d) showDetail(d);
            else showOverview();
            window.scrollTo(0, 0);
        }
        window.addEventListener('hashchange', route);
        route();
    }

    // base.js is deferred like this script but comes later in the page. While deferred scripts run,
    // readyState is already 'interactive', so wait for DOMContentLoaded, which fires after all of them.
    let started = false;
    const start = function () {
        if (started) return;
        started = true;
        init();
    };
    if (document.readyState === 'complete') start();
    else {
        document.addEventListener('DOMContentLoaded', start);
        window.addEventListener('load', start);
    }
})();
