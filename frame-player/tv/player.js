/* Frame Player – spelar upp en spellista från Frame Player-servern i loop.
 * Fungerar både som Tizen-app på Samsung Frame och som vanlig webbsida (/player/).
 * Skriven i ES5-kompatibel stil för äldre Tizen-webbmotorer (2018-års Frame och framåt).
 */
(function () {
  'use strict';

  var POLL_MS = 15000;
  var STORAGE_KEY = 'framePlayer.server';

  var video = document.getElementById('video');
  var titleEl = document.getElementById('title');
  var messageEl = document.getElementById('message');
  var setupEl = document.getElementById('setup');
  var serverInput = document.getElementById('serverInput');
  var osdEl = document.getElementById('osd');

  var isTizen = typeof window.tizen !== 'undefined';
  var servedByServer = /^https?:$/.test(location.protocol) && !isTizen;

  var server = servedByServer ? location.origin : (localStorage.getItem(STORAGE_KEY) || '');
  var playlist = { version: -1, settings: { crossfade: 1.5, shuffle: false, fit: 'contain', showTitle: false }, items: [] };
  var order = [];          // index-ordning (blandad eller ej)
  var pos = -1;            // position i order
  var currentId = null;
  var fadingOut = false;
  var paused = false;
  var pollTimer = null;
  var titleTimer = null;
  var osdTimer = null;
  var errorCount = 0;

  // ---------- TV-specifikt ----------

  function tvSetup() {
    if (!isTizen) return;
    try {
      var keys = ['MediaPlayPause', 'MediaPlay', 'MediaPause', 'MediaFastForward', 'MediaRewind',
        'MediaTrackNext', 'MediaTrackPrevious', 'ChannelUp', 'ChannelDown', 'Info'];
      keys.forEach(function (k) { try { tizen.tvinputdevice.registerKey(k); } catch (e) { /* finns ej */ } });
    } catch (e) { /* ignore */ }
    // Håll skärmen vaken / stäng av skärmsläckaren.
    try { tizen.power.request('SCREEN', 'SCREEN_NORMAL'); } catch (e) { /* ignore */ }
    loadScript('$WEBAPIS/webapis/webapis.js', function () {
      try {
        webapis.appcommon.setScreenSaver(webapis.appcommon.AppCommonScreenSaverState.SCREEN_SAVER_OFF);
      } catch (e) { /* ignore */ }
    });
  }

  function loadScript(src, cb) {
    var s = document.createElement('script');
    s.src = src;
    s.onload = cb;
    s.onerror = function () {};
    document.head.appendChild(s);
  }

  function exitApp() {
    try { tizen.application.getCurrentApplication().exit(); } catch (e) { /* webbläsare */ }
  }

  // ---------- nätverk ----------

  function getJSON(url, ok, fail) {
    var xhr = new XMLHttpRequest();
    xhr.open('GET', url + (url.indexOf('?') < 0 ? '?' : '&') + '_=' + Date.now());
    xhr.timeout = 8000;
    xhr.onload = function () {
      if (xhr.status >= 200 && xhr.status < 300) {
        try { ok(JSON.parse(xhr.responseText)); } catch (e) { fail(e); }
      } else { fail(new Error('HTTP ' + xhr.status)); }
    };
    xhr.onerror = xhr.ontimeout = function () { fail(new Error('network')); };
    xhr.send();
  }

  function normalizeServer(s) {
    s = (s || '').trim().replace(/\/+$/, '');
    if (!s) return '';
    if (!/^https?:\/\//i.test(s)) s = 'http://' + s;
    if (!/:\d+$/.test(s.replace(/^https?:\/\//i, ''))) s += ':8080';
    return s;
  }

  // ---------- spellista ----------

  function poll() {
    clearTimeout(pollTimer);
    getJSON(server + '/api/playlist', function (data) {
      errorCount = 0;
      if (data.version !== playlist.version) applyPlaylist(data);
      pollTimer = setTimeout(poll, POLL_MS);
    }, function () {
      errorCount++;
      // Fortsätt spela det som redan går; visa bara fel om inget spelas.
      if (!currentId) showMessage('Ingen kontakt med servern', server + '<br>Kontrollera att servern körs på datorn. Försöker igen…<br><br>↑ för att byta adress');
      pollTimer = setTimeout(poll, Math.min(POLL_MS, 3000 * errorCount));
    });
  }

  // ---------- live-kanal: direkta ändringar och fjärrkontroll från mobilen ----------

  var events = null;

  function connectEvents() {
    if (typeof window.EventSource === 'undefined' || !server) return;
    if (events) events.close();
    events = new EventSource(server + '/api/events?role=tv');
    events.addEventListener('hello', function () { reportStatus(); });
    events.addEventListener('playlist', function (e) {
      var d = JSON.parse(e.data);
      if (d.version !== playlist.version) poll();
    });
    events.addEventListener('command', function (e) {
      handleCommand(JSON.parse(e.data));
    });
    // EventSource återansluter själv om servern startas om.
  }

  function handleCommand(cmd) {
    switch (cmd.action) {
      case 'next': next(); showOsd('Nästa'); break;
      case 'prev': prev(); showOsd('Föregående'); break;
      case 'toggle': togglePause(); break;
      case 'play': if (video.paused) togglePause(); break;
      case 'pause': if (!video.paused) togglePause(); break;
      case 'goto': gotoItem(cmd.id); break;
    }
  }

  function gotoItem(id) {
    for (var k = 0; k < order.length; k++) {
      var item = playlist.items[order[k]];
      if (item && item.id === id) {
        pos = k;
        transitionTo(item);
        return;
      }
    }
    // Inte i spellistan ännu (t.ex. nyss uppladdad) – hämta och försök igen.
    getJSON(server + '/api/playlist', function (data) {
      applyPlaylist(data);
      for (var k = 0; k < order.length; k++) {
        if (playlist.items[order[k]].id === id) { pos = k; transitionTo(playlist.items[order[k]]); return; }
      }
    }, function () {});
  }

  function reportStatus() {
    if (!server) return;
    try {
      var xhr = new XMLHttpRequest();
      xhr.open('POST', server + '/api/status');
      xhr.setRequestHeader('Content-Type', 'application/json');
      xhr.send(JSON.stringify({ currentId: currentId, paused: paused, index: pos, total: playlist.items.length }));
    } catch (e) { /* ignore */ }
  }

  function applyPlaylist(data) {
    var oldItems = playlist.items;
    playlist = data;
    video.classList.toggle('cover', data.settings.fit === 'cover');
    video.muted = data.settings.sound === false;
    video.style.transition = 'opacity ' + Math.max(0.05, data.settings.crossfade / 2) + 's ease';

    var changedSet = oldItems.map(function (i) { return i.id; }).join() !== data.items.map(function (i) { return i.id; }).join();
    if (changedSet || order.length !== data.items.length) buildOrder();

    if (!data.items.length) {
      stop();
      showMessage('Inga filmer än', 'Ladda upp filmer från mobilen eller datorn på <b>' + server + '</b>');
      return;
    }
    hideMessage();

    var stillThere = currentId && data.items.some(function (i) { return i.id === currentId; });
    if (!stillThere) {
      pos = -1;
      next();
    } else {
      // Peka om positionen till det som spelas nu.
      for (var k = 0; k < order.length; k++) if (data.items[order[k]].id === currentId) pos = k;
      video.loop = data.items.length === 1;
    }
  }

  function buildOrder() {
    order = playlist.items.map(function (_, i) { return i; });
    if (playlist.settings.shuffle) {
      for (var i = order.length - 1; i > 0; i--) {
        var j = Math.floor(Math.random() * (i + 1));
        var t = order[i]; order[i] = order[j]; order[j] = t;
      }
    }
  }

  // ---------- uppspelning ----------

  function next() { step(1); }
  function prev() { step(-1); }

  function step(dir) {
    var n = playlist.items.length;
    if (!n) return;
    pos = (pos + dir + n) % n;
    if (dir > 0 && pos === 0 && playlist.settings.shuffle && n > 2) buildOrder();
    var item = playlist.items[order[pos]];
    transitionTo(item);
  }

  function transitionTo(item) {
    var fade = playlist.settings.crossfade;
    var swap = function () {
      fadingOut = false;
      currentId = item.id;
      video.loop = playlist.items.length === 1;
      video.src = server + item.url;
      video.muted = playlist.settings.sound === false;
      video.load();
      var p = video.play();
      if (p && p.catch) p.catch(function () {
        // Om uppspelning med ljud nekas: spela ljudlöst hellre än inte alls.
        if (!video.muted) { video.muted = true; video.play(); }
      });
      paused = false;
      reportStatus();
    };
    if (video.classList.contains('visible') && fade > 0) {
      fadingOut = true;
      video.classList.remove('visible');
      setTimeout(swap, (fade / 2) * 1000);
    } else {
      video.classList.remove('visible');
      swap();
    }
  }

  function stop() {
    currentId = null;
    video.removeAttribute('src');
    video.load();
    video.classList.remove('visible');
    reportStatus();
  }

  video.addEventListener('playing', function () {
    hideMessage();
    video.classList.add('visible');
    showTitle();
  });

  // Tona ut strax före slutet så nästa film tonar in från svart.
  video.addEventListener('timeupdate', function () {
    if (video.loop || fadingOut || paused) return;
    var fade = playlist.settings.crossfade;
    if (fade > 0 && video.duration && video.duration - video.currentTime <= fade / 2 + 0.05) {
      next();
    }
  });

  video.addEventListener('ended', function () {
    if (!fadingOut) next();
  });

  video.addEventListener('error', function () {
    if (!currentId) return;
    var item = currentItem();
    showOsd('Kan inte spela "' + (item ? item.title : '') + '" – hoppar över');
    currentId = null;
    setTimeout(function () {
      if (playlist.items.length > 1) next(); else poll();
    }, 3000);
  });

  function currentItem() {
    for (var i = 0; i < playlist.items.length; i++) if (playlist.items[i].id === currentId) return playlist.items[i];
    return null;
  }

  function togglePause() {
    if (!currentId) return;
    if (video.paused) { video.play(); paused = false; showOsd('▶'); }
    else { video.pause(); paused = true; showOsd('❚❚'); }
    reportStatus();
  }

  // ---------- overlays ----------

  function showTitle() {
    if (!playlist.settings.showTitle) return;
    var item = currentItem();
    if (!item) return;
    titleEl.textContent = item.title;
    titleEl.classList.remove('hidden');
    clearTimeout(titleTimer);
    setTimeout(function () { titleEl.classList.add('show'); }, 50);
    titleTimer = setTimeout(function () { titleEl.classList.remove('show'); }, 5000);
  }

  function showOsd(text) {
    osdEl.textContent = text;
    osdEl.classList.remove('hidden');
    clearTimeout(osdTimer);
    osdTimer = setTimeout(function () { osdEl.classList.add('hidden'); }, 2500);
  }

  function showMessage(title, html) {
    document.getElementById('msgTitle').textContent = title;
    document.getElementById('msgText').innerHTML = html;
    messageEl.classList.remove('hidden');
  }
  function hideMessage() { messageEl.classList.add('hidden'); }

  // ---------- inställning av server ----------

  function openSetup(err) {
    if (servedByServer) return;
    setupEl.classList.remove('hidden');
    hideMessage();
    document.getElementById('setupError').textContent = err || '';
    serverInput.value = server || 'http://192.168.1.';
    setTimeout(function () { serverInput.focus(); }, 100);
  }

  function closeSetup() {
    setupEl.classList.add('hidden');
    serverInput.blur();
  }

  function submitSetup() {
    var candidate = normalizeServer(serverInput.value);
    if (!candidate) return;
    document.getElementById('setupError').textContent = 'Ansluter…';
    getJSON(candidate + '/api/playlist', function (data) {
      server = candidate;
      localStorage.setItem(STORAGE_KEY, server);
      closeSetup();
      playlist.version = -1;
      applyPlaylist(data);
      poll();
      connectEvents();
    }, function () {
      document.getElementById('setupError').textContent = 'Hittade ingen server på ' + candidate;
    });
  }

  serverInput.addEventListener('keydown', function (e) {
    if (e.keyCode === 13 || e.keyCode === 65376) { // Enter / Tizen IME "Klar"
      e.preventDefault();
      submitSetup();
    }
  });

  // ---------- fjärrkontroll ----------

  var KEY = {
    LEFT: 37, UP: 38, RIGHT: 39, DOWN: 40, ENTER: 13, BACK: 10009, ESC: 27,
    PLAYPAUSE: 10252, PLAY: 415, PAUSE: 19, FF: 417, RW: 412, NEXT: 10233, PREV: 10232,
    CH_UP: 427, CH_DOWN: 428, INFO: 457, SPACE: 32
  };

  document.addEventListener('keydown', function (e) {
    var k = e.keyCode;
    if (!setupEl.classList.contains('hidden')) {
      if (k === KEY.BACK || k === KEY.ESC) {
        e.preventDefault();
        if (server) closeSetup(); else exitApp();
      }
      return; // låt textfältet hantera övriga tangenter
    }
    switch (k) {
      case KEY.RIGHT: case KEY.FF: case KEY.NEXT: case KEY.CH_UP:
        next(); showOsd('Nästa'); break;
      case KEY.LEFT: case KEY.RW: case KEY.PREV: case KEY.CH_DOWN:
        prev(); showOsd('Föregående'); break;
      case KEY.ENTER: case KEY.PLAYPAUSE: case KEY.SPACE:
        togglePause(); break;
      case KEY.PLAY:
        if (video.paused) togglePause(); break;
      case KEY.PAUSE:
        if (!video.paused) togglePause(); break;
      case KEY.UP:
        openSetup(); break;
      case KEY.INFO: case KEY.DOWN: {
        var it = currentItem();
        showOsd((it ? it.title + ' · ' : '') + (pos + 1) + '/' + playlist.items.length + ' · ' + server);
        break;
      }
      case KEY.BACK:
        exitApp(); break;
      default:
        return;
    }
    e.preventDefault();
  });

  // Återuppta efter att TV:n varit i Art Mode / standby.
  document.addEventListener('visibilitychange', function () {
    if (document.hidden) { video.pause(); return; }
    if (currentId && !paused) { var p = video.play(); if (p && p.catch) p.catch(function () {}); }
    poll();
  });

  // ---------- start ----------

  tvSetup();
  if (server) { poll(); connectEvents(); } else openSetup();
})();
