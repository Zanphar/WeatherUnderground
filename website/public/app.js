// WeatherUnderground Web. Fetches live data from the site's own /api endpoints.
(function () {
  "use strict";

  var MAX_PLACES = 8;
  var STORE_PLACE = "wu.place";
  var STORE_PLACES = "wu.places";
  var STORE_UNITS = "wu.units";
  var STORE_INTERVAL = "wu.interval";

  var state = {
    data: null,
    place: null,
    metric: false,
    hasUnitChoice: false,
    stale: false,
    loading: false,
    places: [],
    intervalMinutes: 10,
    refreshTimer: null,
    suggestTimer: null,
    suggestSeq: 0,
    toastTimer: null
  };

  function $(id) { return document.getElementById(id); }

  function esc(text) {
    return String(text === undefined || text === null ? "" : text)
      .replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;").replace(/'/g, "&#39;");
  }

  function storageGet(key) {
    try { return window.localStorage.getItem(key); } catch (e) { return null; }
  }
  function storageSet(key, value) {
    try { window.localStorage.setItem(key, value); } catch (e) { /* private mode */ }
  }

  // ---- Units and formatting ----------------------------------------------
  function tempText(celsius) {
    var value = state.metric ? celsius : celsius * 9 / 5 + 32;
    return Math.round(value) + "\u00B0";
  }
  function tempLong(celsius) {
    var value = state.metric ? celsius : celsius * 9 / 5 + 32;
    return Math.round(value) + "\u00B0";
  }
  function speedText(kmh) {
    var value = state.metric ? kmh : kmh * 0.621371;
    return { value: Math.round(value), unit: state.metric ? "km/h" : "mph" };
  }
  function distanceText(km) {
    var value = state.metric ? km : km * 0.621371;
    return { value: value.toFixed(1), unit: state.metric ? "km" : "mi" };
  }
  function pressureText(hpa) {
    if (state.metric) return { value: hpa.toFixed(0), unit: "hPa" };
    return { value: (hpa * 0.02953).toFixed(2), unit: "inHg" };
  }
  function precipText(mm) {
    if (state.metric) return { value: mm.toFixed(1), unit: "mm" };
    return { value: (mm / 25.4).toFixed(2), unit: "in" };
  }
  function isoMinutes(iso) {
    if (!iso || iso.length < 16 || iso[10] !== "T") return -1;
    var h = parseInt(iso.slice(11, 13), 10);
    var m = parseInt(iso.slice(14, 16), 10);
    if (!isFinite(h) || !isFinite(m) || h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return h * 60 + m;
  }
  function time12h(iso) {
    var mins = isoMinutes(iso);
    if (mins < 0) return "--";
    var h = Math.floor(mins / 60), m = mins % 60;
    var h12 = h % 12; if (h12 === 0) h12 = 12;
    return h12 + ":" + (m < 10 ? "0" + m : m) + " " + (h < 12 ? "AM" : "PM");
  }
  function hourLabel(iso) {
    var mins = isoMinutes(iso);
    if (mins < 0) return "--";
    var h = Math.floor(mins / 60);
    var h12 = h % 12; if (h12 === 0) h12 = 12;
    return h12 + " " + (h < 12 ? "AM" : "PM");
  }
  function dateShort(iso) {
    var months = ["JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"];
    if (!iso || iso.length < 10) return "";
    var mon = parseInt(iso.slice(5, 7), 10), day = parseInt(iso.slice(8, 10), 10);
    if (!(mon >= 1 && mon <= 12 && day >= 1 && day <= 31)) return "";
    return months[mon - 1] + " " + day;
  }

  // ---- Weather icons ------------------------------------------------------
  function kindFor(code) {
    switch (code) {
      case 31: case 32: case 33: case 34: case 25: case 36: return "clear";
      case 28: case 29: case 30: case 44: return "partly";
      case 26: case 27: return "cloudy";
      case 0: case 1: case 2: case 3: case 4: case 17: case 35: case 37: case 38: case 47: return "storm";
      case 5: case 6: case 7: case 8: case 9: case 10: case 11: case 12: case 39: case 40: case 45: return "rain";
      case 13: case 14: case 15: case 16: case 18: case 41: case 42: case 43: case 46: return "snow";
      case 19: case 20: case 21: case 22: return "fog";
      case 23: case 24: return "wind";
      default: return "partly";
    }
  }
  function nightCode(code) {
    return code === 27 || code === 29 || code === 31 || code === 33 || code === 37 || code === 42 || code === 47;
  }
  function sceneClass(code, isNight) {
    var kind = kindFor(code);
    var night = isNight || nightCode(code);
    if (kind === "clear" || kind === "partly") return "scene-" + kind + (night ? "-night" : "-day");
    return "scene-" + kind;
  }

  function sunSvg(cx, cy, r, color) {
    var rays = "";
    for (var i = 0; i < 8; i++) {
      var a = i * Math.PI / 4;
      var x1 = cx + Math.cos(a) * (r + 5), y1 = cy + Math.sin(a) * (r + 5);
      var x2 = cx + Math.cos(a) * (r + 9), y2 = cy + Math.sin(a) * (r + 9);
      rays += '<line x1="' + x1.toFixed(1) + '" y1="' + y1.toFixed(1) + '" x2="' + x2.toFixed(1) + '" y2="' + y2.toFixed(1) + '" stroke="' + color + '" stroke-width="3" stroke-linecap="round"/>';
    }
    return rays + '<circle cx="' + cx + '" cy="' + cy + '" r="' + r + '" fill="' + color + '"/>';
  }
  function moonSvg(cx, cy, r) {
    return '<circle cx="' + cx + '" cy="' + cy + '" r="' + r + '" fill="#dfe6ff"/>' +
      '<circle cx="' + (cx + r * 0.45) + '" cy="' + (cy - r * 0.2) + '" r="' + (r * 0.86) + '" fill="#2C3C80"/>';
  }
  function cloudSvg(x, y, scale, color) {
    return '<g transform="translate(' + x + ' ' + y + ') scale(' + scale + ')">' +
      '<circle cx="14" cy="16" r="9" fill="' + color + '"/>' +
      '<circle cx="27" cy="11" r="12" fill="' + color + '"/>' +
      '<circle cx="41" cy="17" r="9" fill="' + color + '"/>' +
      '<rect x="10" y="15" width="36" height="12" rx="6" fill="' + color + '"/></g>';
  }
  function iconSvg(code, isNight, size) {
    var kind = kindFor(code);
    var night = isNight || nightCode(code);
    var s = size || 40;
    var body = "";
    if (kind === "clear") {
      body = night ? moonSvg(32, 30, 15) : sunSvg(32, 32, 13, "#FFD36E");
    } else if (kind === "partly") {
      body = (night ? moonSvg(22, 22, 11) : sunSvg(22, 22, 10, "#FFD36E")) + cloudSvg(20, 27, 0.78, "#F4F7FF");
    } else if (kind === "cloudy") {
      body = cloudSvg(5, 14, 0.86, "#C9D6F0") + cloudSvg(14, 24, 0.88, "#F4F7FF");
    } else if (kind === "rain") {
      body = cloudSvg(8, 8, 0.8, "#E4ECFA") +
        '<line x1="23" y1="45" x2="19" y2="55" stroke="#8EDBFF" stroke-width="3.4" stroke-linecap="round"/>' +
        '<line x1="33" y1="45" x2="29" y2="55" stroke="#8EDBFF" stroke-width="3.4" stroke-linecap="round"/>' +
        '<line x1="43" y1="45" x2="39" y2="55" stroke="#8EDBFF" stroke-width="3.4" stroke-linecap="round"/>';
    } else if (kind === "snow") {
      body = cloudSvg(8, 8, 0.8, "#EAF1FF") +
        '<circle cx="22" cy="49" r="2.6" fill="#FFFFFF"/><circle cx="32" cy="49" r="2.6" fill="#FFFFFF"/><circle cx="42" cy="49" r="2.6" fill="#FFFFFF"/>' +
        '<circle cx="27" cy="57" r="2.2" fill="#DCE9FF"/><circle cx="38" cy="57" r="2.2" fill="#DCE9FF"/>';
    } else if (kind === "storm") {
      body = cloudSvg(8, 6, 0.8, "#D9D3F5") +
        '<path d="M34 41 L26 52 H33 L29 62 L44 48 H36 L40 41 Z" fill="#FFE07A"/>';
    } else if (kind === "fog") {
      body = '<line x1="10" y1="24" x2="54" y2="24" stroke="#E4ECFA" stroke-width="4" stroke-linecap="round"/>' +
        '<line x1="16" y1="34" x2="50" y2="34" stroke="#C5D2EC" stroke-width="4" stroke-linecap="round"/>' +
        '<line x1="10" y1="44" x2="46" y2="44" stroke="#E4ECFA" stroke-width="4" stroke-linecap="round"/>' +
        '<line x1="18" y1="54" x2="40" y2="54" stroke="#C5D2EC" stroke-width="4" stroke-linecap="round"/>';
    } else {
      body = '<line x1="10" y1="24" x2="42" y2="24" stroke="#E4ECFA" stroke-width="4" stroke-linecap="round"/>' +
        '<path d="M38 20 q8 4 0 8" fill="none" stroke="#E4ECFA" stroke-width="4" stroke-linecap="round"/>' +
        '<line x1="10" y1="38" x2="50" y2="38" stroke="#BCEBFF" stroke-width="4" stroke-linecap="round"/>' +
        '<path d="M46 34 q8 4 0 8" fill="none" stroke="#BCEBFF" stroke-width="4" stroke-linecap="round"/>';
    }
    return '<svg viewBox="0 0 64 64" width="' + s + '" height="' + s + '" aria-hidden="true">' + body + "</svg>";
  }

  // ---- Toast --------------------------------------------------------------
  function toast(text) {
    var el = $("toast");
    el.textContent = text;
    el.hidden = false;
    if (state.toastTimer) clearTimeout(state.toastTimer);
    state.toastTimer = setTimeout(function () { el.hidden = true; }, 2600);
  }

  // ---- Units toggle -------------------------------------------------------
  function applyUnitsButtons() {
    $("unitF").setAttribute("aria-pressed", state.metric ? "false" : "true");
    $("unitC").setAttribute("aria-pressed", state.metric ? "true" : "false");
  }
  function setMetric(metric, save) {
    state.metric = metric;
    if (save) {
      state.hasUnitChoice = true;
      storageSet(STORE_UNITS, metric ? "C" : "F");
    }
    applyUnitsButtons();
    if (state.data) render();
  }

  // ---- Saved places -------------------------------------------------------
  function loadPlaces() {
    try {
      var raw = storageGet(STORE_PLACES);
      var list = raw ? JSON.parse(raw) : [];
      if (!Array.isArray(list)) list = [];
      state.places = list.filter(function (p) { return p && p.placeId && p.name; }).slice(0, MAX_PLACES);
    } catch (e) {
      state.places = [];
    }
  }
  function savePlaces() { storageSet(STORE_PLACES, JSON.stringify(state.places)); }
  function placeIsSaved(placeId) {
    return state.places.some(function (p) { return p.placeId === placeId; });
  }
  function renderPlaces() {
    var wrap = $("places");
    var html = "";
    state.places.forEach(function (p, i) {
      var current = state.place && state.place.placeId === p.placeId;
      html += '<span class="chip' + (current ? " current" : "") + '">' +
        '<button type="button" class="chipname" data-place="' + i + '" title="' + esc(p.name + (p.context ? " - " + p.context : "")) + '">' + esc(p.name) + "</button>" +
        '<button type="button" class="chipx" data-remove="' + i + '" aria-label="Remove ' + esc(p.name) + '">\u2715</button></span>';
    });
    wrap.innerHTML = html;
    var saveBtn = $("saveplace");
    var currentSaved = state.place && placeIsSaved(state.place.placeId);
    if (currentSaved) {
      saveBtn.textContent = "Current place is saved";
      saveBtn.disabled = true;
    } else if (state.places.length >= MAX_PLACES) {
      saveBtn.textContent = "Places list is full";
      saveBtn.disabled = true;
    } else {
      saveBtn.textContent = "+ Save current place";
      saveBtn.disabled = !state.place;
    }
  }
  function addCurrentPlace() {
    if (!state.place || placeIsSaved(state.place.placeId) || state.places.length >= MAX_PLACES) return;
    state.places.push(state.place);
    savePlaces();
    renderPlaces();
    toast("Saved " + state.place.name + " to your places");
  }
  function removePlace(index) {
    if (index < 0 || index >= state.places.length) return;
    var name = state.places[index].name;
    state.places.splice(index, 1);
    savePlaces();
    renderPlaces();
    toast("Removed " + name + " from your places");
  }
  function selectSavedPlace(index) {
    if (index < 0 || index >= state.places.length) return;
    loadPlace(state.places[index], false);
  }

  // ---- Auto refresh -------------------------------------------------------
  function loadInterval() {
    var raw = parseInt(storageGet(STORE_INTERVAL) || "", 10);
    if (raw === 5 || raw === 10 || raw === 15 || raw === 30) state.intervalMinutes = raw;
    $("interval").value = String(state.intervalMinutes);
  }
  function scheduleRefresh() {
    if (state.refreshTimer) clearTimeout(state.refreshTimer);
    state.refreshTimer = setTimeout(function () {
      if (state.place && !state.loading) loadPlace(state.place, true);
    }, state.intervalMinutes * 60000);
  }
  function setIntervalMinutes(minutes) {
    state.intervalMinutes = minutes;
    storageSet(STORE_INTERVAL, String(minutes));
    scheduleRefresh();
    toast("Auto-refresh every " + minutes + " minutes");
  }

  // ---- Data load ----------------------------------------------------------
  function showLoading(placeName) {
    $("loadingtext").textContent = placeName ? "Fetching live conditions for " + placeName + "\u2026" : "Fetching live conditions\u2026";
    $("loading").hidden = false;
    $("error").hidden = true;
    $("dash").hidden = true;
    $("banner").hidden = true;
  }
  function showError(message) {
    $("errortext").textContent = message;
    $("error").hidden = false;
    $("loading").hidden = true;
    $("dash").hidden = true;
    $("banner").hidden = true;
  }

  function weatherUrl(place) {
    var q = new URLSearchParams();
    q.set("placeId", place.placeId);
    q.set("name", place.name || "");
    q.set("context", place.context || "");
    q.set("countryCode", place.countryCode || "");
    q.set("lat", String(place.latitude || 0));
    q.set("lon", String(place.longitude || 0));
    return "/api/weather?" + q.toString();
  }

  function loadPlace(place, background) {
    if (!place || !place.placeId) return;
    if (state.loading && background) return;
    state.loading = true;
    $("refresh").classList.add("spinning");
    var hadData = !!state.data;
    if (!background || !hadData) showLoading(place.name);

    fetch(weatherUrl(place), { headers: { "Accept": "application/json" } })
      .then(function (res) { return res.json().catch(function () { return { ok: false, error: "The weather service returned an unreadable reply." }; }); })
      .then(function (payload) {
        if (!payload || !payload.ok || !payload.data) {
          throw new Error((payload && payload.error) || "The weather service is not available.");
        }
        var data = payload.data;
        state.data = data;
        state.place = {
          placeId: data.location.placeId,
          name: data.location.name,
          context: data.location.context,
          countryCode: data.location.countryCode,
          latitude: data.location.latitude,
          longitude: data.location.longitude
        };
        state.stale = false;
        if (!state.hasUnitChoice && state.place.countryCode) {
          state.metric = state.place.countryCode !== "US";
          applyUnitsButtons();
        }
        storageSet(STORE_PLACE, JSON.stringify(state.place));
        $("loading").hidden = true;
        $("error").hidden = true;
        $("dash").hidden = false;
        render();
        renderPlaces();
        scheduleRefresh();
      })
      .catch(function (err) {
        var message = (err && err.message) || "The weather service is not available.";
        if (state.data && state.place && state.place.placeId === place.placeId) {
          state.stale = true;
          render();
          toast("Last update failed - " + message);
        } else {
          showError(message);
        }
      })
      .then(function () {
        state.loading = false;
        $("refresh").classList.remove("spinning");
      });
  }

  // ---- Render -------------------------------------------------------------
  function fact(label, value, unit) {
    return "<div><dt>" + esc(label) + "</dt><dd>" + esc(value) + (unit ? "<small>" + esc(unit) + "</small>" : "") + "</dd></div>";
  }

  function render() {
    var d = state.data;
    if (!d) return;
    var cur = d.current;

    // Alert banner
    var banner = $("banner");
    if (d.alerts && d.alerts.length) {
      var severe = d.alerts.some(function (a) { return a.severity === "Extreme" || a.severity === "Severe"; });
      banner.hidden = false;
      banner.className = "banner" + (severe ? " severe" : "");
      $("bannertext").textContent = (d.alerts[0].event || "Weather alert").toUpperCase();
      $("bannercount").textContent = d.alerts.length + (d.alerts.length === 1 ? " alert" : " alerts") + "  \u203A";
    } else {
      banner.hidden = true;
    }

    // Hero
    var hero = $("hero");
    hero.className = "card hero " + sceneClass(cur.iconCode, cur.isNight);
    $("placename").textContent = d.location.name;
    $("placecontext").textContent = d.location.context || "";
    $("phrase").textContent = cur.phrase || "";
    $("temp").textContent = tempLong(cur.temperature);
    $("feels").textContent = "Feels like " + tempLong(cur.feelsLike);
    $("heroicon").innerHTML = iconSvg(cur.iconCode, cur.isNight, 128);
    $("highlow").textContent = d.days.length ? "High " + tempLong(d.days[0].high) + "  Low " + tempLong(d.days[0].low) : "";
    $("updated").textContent = "Updated " + time12h(cur.validLocal) + (state.stale ? " \u00B7 Last update failed" : "");

    // Hourly (next 12)
    var hoursHtml = "";
    for (var i = 0; i < d.hours.length && i < 12; i++) {
      var h = d.hours[i];
      hoursHtml += '<div class="hour' + (i === 0 ? " now" : "") + '">' +
        '<span class="htime">' + esc(i === 0 ? "Now" : hourLabel(h.timeLocal)) + "</span>" +
        iconSvg(h.iconCode, h.isNight, 34) +
        '<span class="htemp">' + esc(tempText(h.temperature)) + "</span>" +
        '<span class="hrain">' + Math.round(h.precipChance) + "% rain</span></div>";
    }
    $("hourly").innerHTML = hoursHtml;

    // Daily (7 day)
    var daysHtml = "";
    for (var j = 0; j < d.days.length && j < 7; j++) {
      var day = d.days[j];
      var name = j === 0 ? "Today" : (j === 1 ? "Tomorrow" : (day.dayName || "").slice(0, 3));
      daysHtml += '<div class="day' + (j === 0 ? " today" : "") + '">' +
        '<span class="dname">' + esc(name) + "</span>" +
        '<span class="ddate">' + esc(dateShort(day.dateIso)) + "</span>" +
        iconSvg(day.iconCode, false, 34) +
        '<span class="dhigh">' + esc(tempText(day.high)) + "</span>" +
        '<span class="dlow">Low ' + esc(tempText(day.low)) + "</span>" +
        '<span class="drain">' + Math.round(day.precipChance || 0) + "% rain</span></div>";
    }
    $("daily").innerHTML = daysHtml;

    // Wind
    var ws = speedText(cur.windSpeed);
    var windHtml = '<div class="compass" aria-hidden="true">' +
      '<span class="cardinal-label n">N</span><span class="cardinal-label e">E</span>' +
      '<span class="cardinal-label s">S</span><span class="cardinal-label w">W</span>' +
      '<div class="needle" style="transform: rotate(' + (cur.windDirection || 0) + 'deg)"></div></div>' +
      '<div class="windfacts"><span class="big">' + ws.value + "<small>" + ws.unit + "</small></span>" +
      '<span class="line">From ' + esc(cur.windCardinal || "---") + " / " + Math.round(cur.windDirection || 0) + "\u00B0</span>";
    if (cur.hasGust) {
      var gs = speedText(cur.windGust);
      windHtml += '<span class="line">Gusts ' + gs.value + " " + gs.unit + "</span>";
    }
    windHtml += "</div>";
    $("wind").innerHTML = windHtml;

    // Air and comfort
    var pr = pressureText(cur.pressure);
    var vis = distanceText(cur.visibility);
    $("comfort").innerHTML =
      fact("Humidity", Math.round(cur.humidity) + "%") +
      fact("Dew point", tempText(cur.dewPoint)) +
      fact("Visibility", vis.value, vis.unit) +
      fact("Pressure", pr.value, pr.unit) +
      fact("UV index", Math.round(cur.uvIndex).toString(), cur.uvDescription || "") +
      fact("Cloud cover", Math.round(cur.cloudCover) + "%");

    // Sun and moon
    var moon = d.moon || {};
    var moonAge = (Math.round(moon.age || 0)) + (moon.age === 1 ? " day" : " days");
    $("sun").innerHTML =
      fact("Sunrise", time12h(cur.sunriseLocal)) +
      fact("Sunset", time12h(cur.sunsetLocal)) +
      fact("Moon phase", moon.phase || "--") +
      fact("Moon age", moonAge) +
      fact("Moonrise", time12h(moon.riseLocal)) +
      fact("Moonset", time12h(moon.setLocal));

    // Alert list in the dialog
    var alertHtml = "";
    (d.alerts || []).forEach(function (a) {
      var severe = a.severity === "Extreme" || a.severity === "Severe";
      alertHtml += '<div class="alertrow' + (severe ? " severe" : "") + '">' +
        (a.severity ? '<span class="asev">' + esc(a.severity) + "</span>" : "") +
        '<div class="aevent">' + esc((a.event || a.headline || "Weather alert").toUpperCase()) + "</div>" +
        '<div class="ahead">' + esc(a.headline || "") + "</div>" +
        '<div class="ameta">Expires ' + esc(dateShort(a.expiresLocal) + " " + time12h(a.expiresLocal)) +
        (a.source ? "  \u00B7  " + esc(a.source) : "") + "</div></div>";
    });
    $("alertlist").innerHTML = alertHtml;
  }

  // ---- Search -------------------------------------------------------------
  function hideSuggestions() {
    var list = $("suggest");
    list.hidden = true;
    list.innerHTML = "";
    $("search").setAttribute("aria-expanded", "false");
  }

  function showSuggestions(locations) {
    var list = $("suggest");
    var html = "";
    locations.forEach(function (loc, i) {
      html += '<li role="option"><button type="button" data-suggest="' + i + '">' +
        '<span class="sname">' + esc(loc.name) + "</span>" +
        '<span class="sctx">' + esc(loc.context) + "</span></button></li>";
    });
    list.innerHTML = html;
    list.hidden = false;
    $("search").setAttribute("aria-expanded", "true");
    list._locations = locations;
  }

  function searchSuggestions(query) {
    var seq = ++state.suggestSeq;
    fetch("/api/search?q=" + encodeURIComponent(query), { headers: { "Accept": "application/json" } })
      .then(function (res) { return res.json().catch(function () { return { ok: false, error: "Search failed." }; }); })
      .then(function (payload) {
        if (seq !== state.suggestSeq) return;
        if (payload && payload.ok && payload.locations && payload.locations.length) {
          showSuggestions(payload.locations);
        } else {
          var list = $("suggest");
          list.innerHTML = '<li class="smsg" role="option">' + esc((payload && payload.error) || "No place found.") + "</li>";
          list.hidden = false;
          list._locations = [];
        }
      })
      .catch(function () {
        if (seq !== state.suggestSeq) return;
        var list = $("suggest");
        list.innerHTML = '<li class="smsg" role="option">Search is not available. Try again.</li>';
        list.hidden = false;
        list._locations = [];
      });
  }

  function onSearchInput() {
    var q = $("search").value.trim();
    if (state.suggestTimer) clearTimeout(state.suggestTimer);
    if (!q) {
      state.suggestSeq++;
      hideSuggestions();
      return;
    }
    state.suggestTimer = setTimeout(function () { searchSuggestions(q); }, 260);
  }

  function chooseSuggestion(index) {
    var list = $("suggest");
    var locations = list._locations || [];
    if (index < 0 || index >= locations.length) return;
    var loc = locations[index];
    hideSuggestions();
    $("search").value = "";
    loadPlace(loc, false);
  }

  function commitSearch() {
    var list = $("suggest");
    var locations = list._locations || [];
    if (!list.hidden && locations.length) {
      chooseSuggestion(0);
      return;
    }
    var q = $("search").value.trim();
    if (!q) return;
    // Search, then load the best match.
    fetch("/api/search?q=" + encodeURIComponent(q), { headers: { "Accept": "application/json" } })
      .then(function (res) { return res.json().catch(function () { return { ok: false, error: "Search failed." }; }); })
      .then(function (payload) {
        if (payload && payload.ok && payload.locations && payload.locations.length) {
          hideSuggestions();
          $("search").value = "";
          loadPlace(payload.locations[0], false);
        } else {
          toast((payload && payload.error) || "No place found.");
        }
      })
      .catch(function () { toast("Search is not available. Try again."); });
  }

  // ---- Wiring -------------------------------------------------------------
  function wire() {
    $("search").addEventListener("input", onSearchInput);
    $("search").addEventListener("keydown", function (e) {
      if (e.key === "Enter") {
        e.preventDefault();
        if (state.suggestTimer) clearTimeout(state.suggestTimer);
        commitSearch();
      } else if (e.key === "Escape") {
        hideSuggestions();
        $("search").blur();
      }
    });
    $("search").addEventListener("focus", function () {
      if ($("search").value.trim() && ($("suggest")._locations || []).length) $("suggest").hidden = false;
    });
    $("suggest").addEventListener("click", function (e) {
      var btn = e.target.closest("button[data-suggest]");
      if (btn) chooseSuggestion(parseInt(btn.getAttribute("data-suggest"), 10));
    });
    document.addEventListener("click", function (e) {
      if (!e.target.closest(".searchwrap")) hideSuggestions();
    });

    $("unitF").addEventListener("click", function () { setMetric(false, true); });
    $("unitC").addEventListener("click", function () { setMetric(true, true); });

    $("refresh").addEventListener("click", function () {
      if (state.place && !state.loading) loadPlace(state.place, true);
      else if (!state.place && state.lastError) retryLast();
    });
    $("retry").addEventListener("click", function () {
      if (state.place) loadPlace(state.place, false);
      else startDefault();
    });

    $("places").addEventListener("click", function (e) {
      var nameBtn = e.target.closest("button[data-place]");
      if (nameBtn) { selectSavedPlace(parseInt(nameBtn.getAttribute("data-place"), 10)); return; }
      var xBtn = e.target.closest("button[data-remove]");
      if (xBtn) removePlace(parseInt(xBtn.getAttribute("data-remove"), 10));
    });
    $("saveplace").addEventListener("click", addCurrentPlace);

    $("interval").addEventListener("change", function () {
      setIntervalMinutes(parseInt($("interval").value, 10));
    });

    $("bannerbtn").addEventListener("click", function () {
      var dlg = $("alertdlg");
      if (typeof dlg.showModal === "function") dlg.showModal();
      else dlg.setAttribute("open", "");
    });
    $("alertclose").addEventListener("click", function () { $("alertdlg").close(); });
    $("alertdlg").addEventListener("click", function (e) {
      if (e.target === $("alertdlg")) $("alertdlg").close();
    });
  }

  function retryLast() {
    var saved = savedPlace();
    if (saved) loadPlace(saved, false);
    else startDefault();
  }

  function savedPlace() {
    try {
      var raw = storageGet(STORE_PLACE);
      if (!raw) return null;
      var p = JSON.parse(raw);
      if (p && p.placeId && p.name) return p;
    } catch (e) { /* ignore */ }
    return null;
  }

  function startDefault() {
    // No stored place yet: open New York City, like the desktop app.
    fetch("/api/search?q=" + encodeURIComponent("New York City"), { headers: { "Accept": "application/json" } })
      .then(function (res) { return res.json().catch(function () { return { ok: false, error: "The weather service returned an unreadable reply. Try again." }; }); })
      .then(function (payload) {
        if (payload && payload.ok && payload.locations && payload.locations.length) {
          loadPlace(payload.locations[0], false);
        } else {
          showError((payload && payload.error) || "The weather service is not available.");
        }
      })
      .catch(function () { showError("Could not reach the weather service. Try again."); });
  }

  function showFileNotice() {
    $("errortext").textContent = "This page was opened from a file on this computer. The web app needs the website server for live weather. Open the hosted web app instead.";
    $("error").hidden = false;
    $("loading").hidden = true;
    $("dash").hidden = true;
    $("banner").hidden = true;
    $("retry").hidden = true;
    $("hostedlink").hidden = false;
  }

  function init() {
    if (window.location.protocol !== "http:" && window.location.protocol !== "https:") {
      showFileNotice();
      return;
    }
    wire();
    loadPlaces();
    loadInterval();
    state.hasUnitChoice = storageGet(STORE_UNITS) === "F" || storageGet(STORE_UNITS) === "C";
    if (state.hasUnitChoice) state.metric = storageGet(STORE_UNITS) === "C";
    applyUnitsButtons();
    renderPlaces();
    var place = savedPlace();
    if (place) loadPlace(place, false);
    else startDefault();
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", init);
  else init();
})();
