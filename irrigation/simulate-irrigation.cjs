const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const HOUR = 3_600_000;
const MINUTE = 60_000;
const START = Date.UTC(2026, 11, 6, 8, 15);
const SEND = process.argv.includes('--telegram');
const report = path.join(__dirname, 'RAPPORT_SIMULATION.md');

function makeSimulation(nodes, settings) {
  const context = new Map();
  let now = START;
  class VirtualDate extends Date { static now() { return now; } }
  const ids = ['irrigation_decision_engine', 'irrigation_weather_cache', 'irrigation_weather_error', 'leak_telegram', 'leak_telegram_result'];
  const functions = new Map(ids.map(id => {
    const node = nodes.find(n => n.id === id && n.type === 'function');
    assert.ok(node, 'Fonction active introuvable : ' + id);
    return [id, new Function('msg', 'flow', 'env', 'node', 'Date', node.func)];
  }));
  const flow = { get: key => context.get(key), set: (key, value) => context.set(key, value) };
  const node = { status() {}, warn() {}, error() {} };
  const env = { get: key => settings[key] };
  const call = (id, msg) => functions.get(id)(msg, flow, env, node, VirtualDate);
  return {
    call,
    at: minutes => { now = START + minutes * MINUTE; },
    reset() { context.clear(); now = START; flow.set('irrigationWeatherStartedAt', now); },
    forecast(probability, amounts) {
      const first = (Math.floor(now / HOUR) + 1) * HOUR;
      const times = [first, first + HOUR, first + 2 * HOUR, first + 3 * HOUR, first + 12 * HOUR];
      const output = call('irrigation_weather_cache', { statusCode: 200, payload: { hourly: {
        time: times.map(t => new Date(t).toISOString().slice(0, 16)),
        precipitation_probability: [probability, 15, 10, 5, 99],
        precipitation: [...amounts, 0, 0, 20],
      } } });
      assert.match(output.payload, /^irrigation_weather,/);
    },
    forecastError() {
      const before = flow.get('irrigationWeather');
      assert.equal(call('irrigation_weather_cache', { statusCode: 503, payload: {} }), null);
      call('irrigation_weather_error', {});
      assert.equal(flow.get('irrigationWeather'), before);
    },
  };
}

function runScenarios(sim) {
  const rows = [];
  function soil(label, elapsed, percentage, raw, state, notify, weather) {
    sim.at(elapsed);
    const [mqtt, influx, alert] = sim.call('irrigation_decision_engine', {
      topic: "ma'a/site01/sensors/soil",
      payload: JSON.stringify({ device_id: 'esp8266-irrigation-01', module: 'irrigation', data: {
        soil_moisture: percentage, soil_raw: raw, soil_fault: false,
      } }),
    });
    const data = JSON.parse(mqtt.payload).data;
    assert.equal(data.irrigation_state, state, label);
    assert.equal(Boolean(alert), notify, label + ' : notification');
    assert.match(influx.payload, /^irrigation_decision,/);
    if (weather) assert.deepEqual([data.rain_probability_max, data.rain_forecast_mm], weather, label);
    rows.push({ id: rows.length + 1, label, elapsed, percentage, raw, data, alert });
  }
  const wet = 'NE_PAS_ARROSER_SOL_HUMIDE';
  const rain = 'NE_PAS_ARROSER_PLUIE';
  const dry = 'ARROSER';
  const middle = 'ZONE_INTERMEDIAIRE';
  const unavailable = 'METEO_INDISPONIBLE';
  const fault = 'CAPTEUR_HORS_PLAGE';
  const rainForecast = () => sim.forecast(80, [1.4, 1.2]);
  const dryForecast = () => sim.forecast(49, [0.3, 0.1]);

  sim.reset();
  dryForecast();
  soil('Sol humide', 0, 80, 417, wet, true);
  soil('Sol humide maintenu pendant 3 h', 180, 80, 417, wet, false);
  soil('Entrée en zone intermédiaire', 181, 45, 682, middle, false);
  soil('Borne basse de la zone intermédiaire', 182, 30, 796, middle, false);
  soil('Borne haute de la zone intermédiaire', 183, 60, 569, middle, false);

  sim.reset();
  rainForecast();
  soil('Sol sec et pluie annoncée', 0, 20, 872, rain, true, [80, 2.6]);
  sim.at(180);
  rainForecast();
  soil('Pluie toujours annoncée après 3 h', 180, 20, 872, rain, false);
  sim.reset();
  sim.forecast(50, [0.2, 0.1]);
  soil('Seuil de probabilité atteint', 0, 20, 872, rain, true, [50, 0.3]);
  sim.reset();
  sim.forecast(40, [0.25, 0.25]);
  soil('Seuil de cumul atteint', 0, 20, 872, rain, true, [40, 0.5]);

  sim.reset();
  dryForecast();
  soil('Sol sec, aucun seuil de pluie atteint', 0, 20, 872, dry, true, [49, 0.4]);
  soil('Arrosage, une minute avant le rappel', 179, 20, 872, dry, false);
  sim.at(180);
  dryForecast();
  soil('Rappel d’arrosage après 3 h', 180, 20, 872, dry, true);

  sim.reset();
  dryForecast();
  sim.at(150);
  sim.forecastError();
  soil('API en panne, cache encore valide', 150, 20, 872, dry, true, [10, 0]);
  soil('Sol sec et météo expirée après 3 h', 181, 20, 872, unavailable, true, [null, null]);
  soil('Météo expirée, une minute avant le rappel', 360, 20, 872, unavailable, false);
  soil('Rappel météo indisponible après 3 h', 361, 20, 872, unavailable, true);
  sim.at(362);
  rainForecast();
  soil('Météo rétablie avec pluie annoncée', 362, 20, 872, rain, true, [80, 2.6]);
  sim.reset();
  sim.forecastError();
  soil('Démarrage sans météo, avant 3 h', 179, 20, 872, unavailable, false);
  soil('Démarrage sans météo, après 3 h', 181, 20, 872, unavailable, true);

  sim.reset();
  rainForecast();
  soil('Défaut capteur prioritaire sur la pluie', 0, 0, 1024, fault, true);
  soil('Défaut capteur, une minute avant le rappel', 179, 0, 1024, fault, false);
  soil('Rappel de défaut capteur après 3 h', 180, 0, 1024, fault, true);
  soil('Capteur rétabli en zone intermédiaire', 181, 45, 682, middle, false);
  return rows;
}

const elapsedLabel = minutes => 'T+' + Math.floor(minutes / 60) + ' h ' + String(minutes % 60).padStart(2, '0');
function alertText(row) {
  let text = row.alert.payload;
  for (const [broken, correct] of [
    ['?? Alerte irrigation ? ', 'Alerte irrigation — '], ['Humidit? du sol', 'Humidité du sol'],
    [' ? Alerte : ', ' — Alerte : '], ['M?t?o', 'Météo'], ['probabilit?', 'probabilité'],
    ['cumul pr?vu', 'cumul prévu'], ['D?cision', 'Décision'], ['v?rifiez', 'vérifiez'],
    ['Pr?visions m?t?o', 'Prévisions météo'], ['d?arroser', 'd’arroser'], ['annonc?e', 'annoncée'],
  ]) text = text.replaceAll(broken, correct);
  return '🧪 SIMULATION — Cas ' + row.id + ' · ' + row.label + ' (' + elapsedLabel(row.elapsed) + ')\n' +
    text.replace('\nHeure : ', '\nHeure fictive (UTC) : ');
}

function saveReport(rows, receipts) {
  const fence = String.fromCharCode(96).repeat(3);
  const table = rows.map(row => {
    const { data } = row;
    const weather = data.weather_available ? data.rain_probability_max + ' % / ' + data.rain_forecast_mm.toLocaleString('fr') + ' mm' : 'Indisponible';
    const delivery = receipts.get(row.id) ?? (row.alert ? 'Non envoyée' : 'Aucune');
    return '| ' + [row.id, row.label, elapsedLabel(row.elapsed), row.percentage + ' % / ' + row.raw, weather, data.irrigation_state, delivery].join(' | ') + ' |';
  });
  const confirmed = [...receipts.values()].filter(status => status.startsWith('Acceptée')).length;
  const text = [
    '# Simulation du module d’irrigation à Marrakech',
    '',
    'Les fonctions lues depuis le flux Node-RED actif ont été exécutées dans un contexte isolé avec des mesures et des réponses Open-Meteo fictives. Une horloge de simulation permet de vérifier les rappels de trois heures. Les sorties MQTT et InfluxDB ont été inspectées en mémoire. Les alertes Telegram contiennent la mention **SIMULATION**.',
    '',
    'La pluie est annoncée si la probabilité maximale atteint 50 % ou si le cumul atteint 0,5 mm sur six heures. Un point fictif à 99 % et 20 mm situé hors de cette fenêtre est exclu du calcul.',
    '',
    '## Résultats',
    '',
    rows.length + ' cas conformes. ' + rows.filter(row => row.alert).length + ' notifications générées. ' + confirmed + ' acceptées par l’API Telegram.',
    '',
    '| Nº | Situation | Horloge simulée | Humidité / ADC | Prévision (6 h) | Décision | Telegram |',
    '|---:|---|---|---|---|---|---|',
    ...table,
    '',
    '## Exemple d’alerte de pluie',
    '',
    fence + 'text',
    alertText(rows.find(row => row.id === 6)),
    fence,
    '',
    'Les identifiants Telegram proviennent de la réponse du bot au moment des envois.',
    '',
  ].join('\n');
  fs.writeFileSync(report, text, 'utf8');
}

async function telegram(sim, rows, receipts) {
  for (const row of rows.filter(row => row.alert)) {
    const [msg] = sim.call('leak_telegram', { payload: alertText(row) });
    if (!msg) throw new Error('Configuration Telegram absente.');
    try {
      const response = await fetch(msg.url, {
        method: msg.method, headers: msg.headers, body: JSON.stringify(msg.payload),
        signal: AbortSignal.timeout(12_000),
      });
      const body = await response.json();
      sim.call('leak_telegram_result', { statusCode: response.status, payload: body });
      if (!response.ok || !body.ok) throw new Error('HTTP ' + response.status);
      receipts.set(row.id, 'Acceptée (ID ' + body.result.message_id + ')');
      console.log('Telegram accepté pour le cas', row.id, 'ID', body.result.message_id);
    } catch (error) {
      receipts.set(row.id, 'Envoi non confirmé');
      throw new Error('Telegram, cas ' + row.id + ' (' + (error.cause?.code ?? (error.message.startsWith('HTTP ') ? error.message : error.name)) + ')');
    } finally {
      saveReport(rows, receipts);
    }
    await new Promise(resolve => setTimeout(resolve, 1250));
  }
}

async function main() {
  const response = await fetch('http://127.0.0.1:1880/flows', { signal: AbortSignal.timeout(5000) });
  if (!response.ok) throw new Error('Node-RED HTTP ' + response.status);
  const settings = SEND ? Object.fromEntries(fs.readFileSync(path.join(__dirname, '..', 'infrastructure', '.env'), 'utf8').split(/\r?\n/).flatMap(line => {
    const match = line.match(/^(TELEGRAM_[A-Z_]+)\s*=(.*)$/);
    return match ? [[match[1], match[2].trim().replace(/^"|"$/g, '')]] : [];
  })) : {};
  const sim = makeSimulation(await response.json(), settings);
  const rows = runScenarios(sim);
  const receipts = new Map();
  if (SEND || process.argv.includes('--report')) saveReport(rows, receipts);
  console.log(rows.length, 'cas conformes,', rows.filter(row => row.alert).length, 'notifications attendues.');
  if (SEND) await telegram(sim, rows, receipts);
}

main().catch(error => { console.error(error.message); process.exitCode = 1; });
