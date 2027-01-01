// Serves the static site, the web app data endpoints and the download files.
// The web app calls /api/search and /api/weather. These read the same public
// Weather Underground endpoints as the desktop app.

const FALLBACK_KEY = "f6d2efe5720d47ea92efe5720df7eaa8";
const API_BASE = "https://api.weather.com";
const USER_AGENT = "WeatherUnderground-web/1.1";

let cachedKey = null;
let keyFromPage = false;

function isHexKey(key) {
  return typeof key === "string" && key.length >= 16 && key.length <= 64 && /^[0-9a-fA-F]+$/.test(key);
}

function keyAfterMarker(body, marker) {
  const pos = body.indexOf(marker);
  if (pos < 0) return "";
  const start = pos + marker.length;
  const end = body.indexOf('"', start);
  if (end < 0) return "";
  const key = body.slice(start, end);
  return isHexKey(key) ? key : "";
}

async function discoverKey() {
  try {
    const res = await fetch("https://www.wunderground.com/", { headers: { "User-Agent": USER_AGENT } });
    if (!res.ok) return "";
    const body = await res.text();
    for (const marker of ['"API_KEY":"', '"apiKey":"', '"api_key":"', '"key":"', "apiKey="]) {
      const key = keyAfterMarker(body, marker);
      if (key) return key;
    }
  } catch (e) {
    // Fall through to the built-in key.
  }
  return "";
}

async function ensureKey() {
  if (cachedKey) return cachedKey;
  const found = await discoverKey();
  if (found) {
    cachedKey = found;
    keyFromPage = true;
  } else {
    cachedKey = FALLBACK_KEY;
    keyFromPage = false;
  }
  return cachedKey;
}

async function refreshKey() {
  cachedKey = null;
  keyFromPage = false;
  return ensureKey();
}

function jsonResponse(data, status) {
  return new Response(JSON.stringify(data), {
    status: status || 200,
    headers: {
      "Content-Type": "application/json; charset=utf-8",
      "Cache-Control": "no-store",
      "Access-Control-Allow-Origin": "*",
    },
  });
}

// Call one Weather Underground endpoint. Returns { ok, status, data, error }.
async function callApi(path, params, key) {
  const query = new URLSearchParams();
  for (const name of Object.keys(params)) query.set(name, params[name]);
  query.set("language", "en-US");
  query.set("format", "json");
  query.set("apiKey", key);
  let res;
  let text;
  try {
    res = await fetch(API_BASE + path + "?" + query.toString(), { headers: { "User-Agent": USER_AGENT } });
    text = await res.text();
  } catch (e) {
    return { ok: false, status: 0, error: "Could not reach Weather Underground." };
  }
  if (res.status === 401 || res.status === 403) {
    if (key === FALLBACK_KEY && !keyFromPage) {
      return { ok: false, status: res.status, error: "The Weather Underground page no longer shows its data key, and the built-in key was refused." };
    }
    return { ok: false, status: res.status, error: "The Weather Underground data key was refused." };
  }
  if (res.status === 204) return { ok: true, status: 204, data: null };
  if (res.status < 200 || res.status >= 300) {
    return { ok: false, status: res.status, error: "Weather Underground returned HTTP " + res.status + "." };
  }
  try {
    return { ok: true, status: res.status, data: JSON.parse(text) };
  } catch (e) {
    return { ok: false, status: res.status, error: "Weather Underground returned data in a new format that this page cannot read." };
  }
}

function str(value, fallback) {
  return typeof value === "string" && value.length > 0 ? value : (fallback === undefined ? "" : fallback);
}

function num(value, fallback) {
  return typeof value === "number" && Number.isFinite(value) ? value : fallback;
}

function strAt(list, index, fallback) {
  if (!Array.isArray(list) || index >= list.length) return fallback === undefined ? "" : fallback;
  return str(list[index], fallback);
}

function numAt(list, index, fallback) {
  if (!Array.isArray(list) || index >= list.length) return fallback;
  return num(list[index], fallback);
}

async function handleSearch(url) {
  const query = (url.searchParams.get("q") || "").trim();
  if (!query) return jsonResponse({ ok: false, error: "Type a city or postcode to search." }, 400);
  let key = await ensureKey();
  const params = { query: query, locationType: "city,airport,postCode" };
  let result = await callApi("/v3/location/search", params, key);
  if ((result.status === 401 || result.status === 403) && result.error) {
    const fresh = await refreshKey();
    if (fresh !== key) {
      key = fresh;
      result = await callApi("/v3/location/search", params, key);
    }
  }
  if (!result.ok) return jsonResponse({ ok: false, error: result.error }, 502);
  const loc = result.data && result.data.location ? result.data.location : {};
  const names = loc.displayName || [];
  const places = loc.placeId || [];
  const contexts = loc.displayContext || [];
  const countries = loc.countryCode || [];
  const lats = loc.latitude || [];
  const lons = loc.longitude || [];
  const types = loc.type || [];
  const admin = loc.adminDistrict || [];
  const countryNames = loc.country || [];
  const out = [];
  for (let i = 0; i < names.length && i < places.length && out.length < 6; i++) {
    if (typeof names[i] !== "string" || typeof places[i] !== "string" || !names[i] || !places[i]) continue;
    if (strAt(types, i) === "pws") continue;
    let context = strAt(contexts, i);
    if (!context) {
      const a = strAt(admin, i);
      const c = strAt(countryNames, i);
      context = a ? (c ? a + ", " + c : a) : c;
    }
    const place = {
      placeId: places[i],
      name: names[i],
      context: context,
      countryCode: strAt(countries, i),
      latitude: numAt(lats, i, 0),
      longitude: numAt(lons, i, 0),
    };
    if (!out.some(function (p) { return p.placeId === place.placeId; })) out.push(place);
  }
  if (out.length === 0) return jsonResponse({ ok: false, error: "No place matched '" + query + "'." }, 404);
  return jsonResponse({ ok: true, locations: out });
}

async function handleWeather(url) {
  const placeId = (url.searchParams.get("placeId") || "").trim();
  const name = (url.searchParams.get("name") || "").trim();
  const context = (url.searchParams.get("context") || "").trim();
  const countryCode = (url.searchParams.get("countryCode") || "").trim().toUpperCase();
  const latitude = parseFloat(url.searchParams.get("lat") || "0") || 0;
  const longitude = parseFloat(url.searchParams.get("lon") || "0") || 0;
  if (!placeId) return jsonResponse({ ok: false, error: "This place has no Weather Underground place ID." }, 400);

  let key = await ensureKey();
  const base = { placeid: placeId, units: "m" };
  let cur = await callApi("/v3/wx/observations/current", base, key);
  if ((cur.status === 401 || cur.status === 403) && cur.error) {
    const fresh = await refreshKey();
    if (fresh !== key) {
      key = fresh;
      cur = await callApi("/v3/wx/observations/current", base, key);
    }
  }
  if (!cur.ok || !cur.data) return jsonResponse({ ok: false, error: cur.error || "Weather Underground did not return current conditions." }, 502);

  const alertParams = { geocode: latitude.toFixed(4) + "," + longitude.toFixed(4) };
  const jobs = [
    callApi("/v3/wx/forecast/hourly/2day", base, key),
    (latitude !== 0 || longitude !== 0) ? callApi("/v3/alerts/headlines", alertParams, key) : Promise.resolve({ ok: false, status: 0, error: "" }),
    callApi("/v3/wx/forecast/daily/7day", base, key),
  ];
  const results = await Promise.all(jobs);
  const hourly = results[0];
  const alertRes = results[1];
  const daily = results[2];
  if (!hourly.ok || !hourly.data) return jsonResponse({ ok: false, error: hourly.error || "Weather Underground did not return an hourly forecast." }, 502);
  if (!daily.ok || !daily.data) return jsonResponse({ ok: false, error: daily.error || "Weather Underground did not return a daily forecast." }, 502);

  const c = cur.data;
  const current = {
    temperature: num(c.temperature, 0),
    feelsLike: num(c.temperatureFeelsLike, num(c.temperature, 0)),
    dewPoint: num(c.temperatureDewPoint, 0),
    humidity: num(c.relativeHumidity, 0),
    windSpeed: num(c.windSpeed, 0),
    windGust: num(c.windGust, 0),
    hasGust: typeof c.windGust === "number" && Number.isFinite(c.windGust),
    windDirection: num(c.windDirection, 0),
    windCardinal: str(c.windDirectionCardinal),
    pressure: num(c.pressureMeanSeaLevel, num(c.pressureAltimeter, 0)),
    pressureChange: num(c.pressureChange, 0),
    visibility: num(c.visibility, 0),
    uvIndex: num(c.uvIndex, 0),
    uvDescription: str(c.uvDescription),
    cloudCover: num(c.cloudCover, 0),
    precip1h: num(c.precip1Hour, 0),
    iconCode: Math.round(num(c.iconCode, 32)),
    isNight: c.dayOrNight === "N",
    phrase: str(c.wxPhraseLong) || str(c.wxPhraseShort) || "Current conditions",
    pressureTrend: str(c.pressureTendencyTrend),
    validLocal: str(c.validTimeLocal),
    sunriseLocal: str(c.sunriseTimeLocal),
    sunsetLocal: str(c.sunsetTimeLocal),
  };

  const h = hourly.data;
  const hTimes = Array.isArray(h.validTimeLocal) ? h.validTimeLocal : [];
  const hours = [];
  for (let i = 0; i < hTimes.length && i < 24; i++) {
    hours.push({
      timeLocal: str(hTimes[i]),
      temperature: numAt(h.temperature, i, current.temperature),
      precipChance: numAt(h.precipChance, i, 0),
      windSpeed: numAt(h.windSpeed, i, 0),
      iconCode: Math.round(numAt(h.iconCode, i, current.iconCode)),
      isNight: strAt(h.dayOrNight, i) === "N",
      phrase: strAt(h.wxPhraseShort, i),
    });
  }

  const d = daily.data;
  const dMax = d.temperatureMax || [];
  const dMin = d.temperatureMin || [];
  const dp = (d.daypart && d.daypart[0]) || {};
  const dpIcon = dp.iconCode || [];
  const dpPrecip = dp.precipChance || [];
  const dpNarrative = dp.narrative || [];
  const dpWind = dp.windSpeed || [];
  const count = Math.min(8, dMax.length, dMin.length);
  const days = [];
  for (let i = 0; i < count; i++) {
    days.push({
      dayName: strAt(d.dayOfWeek, i),
      dateIso: strAt(d.validTimeLocal, i),
      high: numAt(dMax, i, current.temperature),
      low: numAt(dMin, i, current.temperature),
      iconCode: Math.round(numAt(dpIcon, i * 2, current.iconCode)),
      precipChance: numAt(dpPrecip, i * 2, 0),
      narrative: strAt(dpNarrative, i * 2),
      windSpeed: numAt(dpWind, i * 2, 0),
    });
  }

  const alerts = [];
  const alertList = alertRes.ok && alertRes.data && Array.isArray(alertRes.data.alerts) ? alertRes.data.alerts : [];
  for (let i = 0; i < alertList.length && alerts.length < 5; i++) {
    const item = alertList[i] || {};
    const alert = {
      event: str(item.eventDescription),
      headline: str(item.headlineText),
      severity: str(item.severity),
      expiresLocal: str(item.expireTimeLocal),
      source: str(item.source),
    };
    if (!alert.event && !alert.headline) continue;
    if (!alert.headline) alert.headline = alert.event;
    if (!alerts.some(function (a) { return a.event === alert.event && a.headline === alert.headline; })) alerts.push(alert);
  }

  if (hours.length === 0 || days.length === 0) {
    return jsonResponse({ ok: false, error: "Weather Underground did not return a complete forecast for this place." }, 502);
  }

  return jsonResponse({
    ok: true,
    data: {
      location: {
        placeId: placeId,
        name: name || placeId,
        context: context,
        countryCode: countryCode,
        latitude: latitude,
        longitude: longitude,
      },
      fetched: Math.floor(Date.now() / 1000),
      current: current,
      hours: hours,
      days: days,
      alerts: alerts,
      moon: {
        phase: strAt(d.moonPhase, 0),
        age: numAt(d.moonPhaseDay, 0, 0),
        riseLocal: strAt(d.moonriseTimeLocal, 0),
        setLocal: strAt(d.moonsetTimeLocal, 0),
      },
    },
  });
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.pathname === "/api/search") return handleSearch(url);
    if (url.pathname === "/api/weather") return handleWeather(url);
    return env.ASSETS.fetch(request);
  },
};
