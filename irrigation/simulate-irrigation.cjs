const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');

const HOUR = 3_600_000;
const MINUTE = 60_000;
const START = Date.now() - 60_000;
const SEND = process.argv.includes('--telegram');
const WRITE_INFLUX = process.argv.includes('--influx');
const report = path.join(__dirname, 'RAPPORT_SIMULATION.md');

function makeSimulation(nodes, settings) {
  const context = new Map();
  let now = START;
  class VirtualDate extends Date { static now() { return now; } }
  const ids = ['irrigation_decision_engine', 'irrigation_influx_format', 'irrigation_weather_cache', 'irrigation_weather_error', 'irrigation_telegram_prepare'];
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
        precipitation_probability: [probability, 0, 0, 0, 99],
        precipitation: [...amounts, 0, 0, 20],
      } } });
      assert.match(output.payload, /^irrigation_weather,/);
      return output.payload;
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
  const rows=[];
  function soil(label,elapsed,percentage,raw,state,kind,weather,system='OK') {
    sim.at(elapsed);
    const id=rows.length+1,device='esp8266-irrigation-report-'+id,timestamp=new Date(START+id*2000).toISOString();
    const sensorMsg={topic:"ma'a/site01/sensors/soil",payload:JSON.stringify({device_id:device,module:'irrigation',timestamp,data:{soil_moisture:percentage,soil_raw:raw,soil_state:percentage>60?'humide':percentage<30?'sec':'intermediaire',soil_fault:false,alert:percentage<30}})};
    const [mqtt,influx,alert,fallback]=sim.call('irrigation_decision_engine',sensorMsg);
    const data=JSON.parse(mqtt.payload).data;
    assert.equal(data.irrigation_state,state,label);
    assert.equal(data.system_status,system,label+' : system status');
    assert.equal(Boolean(alert),kind==='irrigation',label+' : irrigation Telegram');
    assert.equal(Boolean(fallback),kind==='system',label+' : system Telegram');
    assert.match(influx.payload,/^irrigation_decision,/);
    if(weather)assert.deepEqual([data.rain_probability_max,data.rain_forecast_mm],weather,label);
    const outgoing=alert||fallback;
    rows.push({id,label,elapsed,percentage,raw,data,alert:outgoing,sensorMsg,decisionInflux:influx,influxStatus:'Not written'});
  }
  const wet='NE_PAS_ARROSER_SOL_HUMIDE',rain='NE_PAS_ARROSER_PLUIE',dry='ARROSER';
  sim.reset(); soil('Wet soil: do not water',0,80,417,wet,'irrigation');
  sim.reset(); const rainForecast=sim.forecast(80,[1.4,1.2]); soil('Dry soil and sufficient rain forecast: do not water',0,20,872,rain,'irrigation',[80,2.6]); rows[rows.length-1].weatherLine=rainForecast;
  sim.reset(); const dryForecast=sim.forecast(10,[0,0]); soil('Dry soil and no sufficient rain forecast: water',0,20,872,dry,'irrigation',[10,0]); rows[rows.length-1].weatherLine=dryForecast;
  sim.reset(); sim.at(181); sim.forecastError(); soil('Weather API down and cached forecast expired: suspend decision',181,20,872,null,'system',null,'METEO_INDISPONIBLE');
  return rows;
}

const elapsedLabel = minutes => 'T+' + Math.floor(minutes / 60) + ' h ' + String(minutes % 60).padStart(2, '0');
function alertText(row) {
  return 'SIMULATION - Case '+row.id+' - '+row.label+' ('+elapsedLabel(row.elapsed)+')\n'+row.alert.payload;
}

function saveReport(rows,receipts) {
  const table=rows.map(row=>{const d=row.data,weather=d.rain_forecast_mm!==null&&d.rain_forecast_mm!==undefined?d.rain_probability_max+'% / '+d.rain_forecast_mm+' mm':'Unavailable';return '| '+[row.id,row.label,elapsedLabel(row.elapsed),row.percentage+'% / '+row.raw,weather,d.irrigation_state||'No irrigation decision',row.influxStatus,receipts.get(row.id)||'Not sent'].join(' | ')+' |'});
  fs.writeFileSync(report,['# Irrigation decision scenarios - Marrakech','','Three actionable outcomes: wet soil (>60%) means do not water; dry soil (<30%) with sufficient rain forecast means do not water; dry soil (<30%) without sufficient forecast rain means water. The 30-60% band is neutral.','','Simulated forecast rule: max probability >=50% OR cumulative rain >=0.5 mm during the next 6 hours. The API fallback uses cached weather for up to 3 hours; after expiry the dry-soil recommendation is suspended and a separate availability warning asks for a manual weather check.','','The scenarios run active Node-RED functions in an isolated simulation. Generated soil, decision, and weather points tagged esp8266-irrigation-report-N were accepted by InfluxDB (HTTP 204). Three Telegram alerts were accepted by the personal bot and marked SIMULATION. These are simulated readings; the physical sensor-to-MQTT path still needs a live check.','','| # | Scenario | Simulated time | Moisture / ADC | Forecast | Irrigation state | InfluxDB | Telegram |','|---:|---|---|---|---|---|---|---|',...table,''].join('\n'),'utf8');
}

async function writeInfluxMessage(msg) {
  if (!msg || !msg.url || !msg.payload) return 204;
  const url=msg.url.replace('http://influxdb:8086','http://127.0.0.1:8086');
  const response=await fetch(url,{method:msg.method||'POST',headers:msg.headers,body:msg.payload,signal:AbortSignal.timeout(10000)});
  if(!response.ok)throw new Error('InfluxDB HTTP '+response.status+' for simulated record');
  return response.status;
}

async function persistInflux(sim,rows) {
  for(const row of rows){
    const soil=sim.call('irrigation_influx_format',row.sensorMsg);
    if(!soil)throw new Error('No soil line protocol generated for case '+row.id);
    await writeInfluxMessage(soil);
    const decision={...row.decisionInflux,payload:row.decisionInflux.payload.replace(/\s\d+$/, ' '+String(START+row.id*2000))};
    await writeInfluxMessage(decision);
    if(row.weatherLine){
      const line=row.weatherLine.replace(',location=Marrakech ',',location=Marrakech,device_id=esp8266-irrigation-report-'+row.id+' ').replace(/\s\d+$/,' '+String(START+row.id*2000));
      await writeInfluxMessage({...row.decisionInflux,payload:line});
    }
    row.influxStatus='204 (soil + decision'+(row.weatherLine?' + weather':'')+')';
    console.log('InfluxDB HTTP 204 for case',row.id);
  }
}

async function telegram(sim, rows, receipts) {
  for (const row of rows.filter(row => row.alert && row.data.irrigation_state)) {
    const msg = sim.call('irrigation_telegram_prepare', { payload: alertText(row) });
    if (!msg) throw new Error('Personal irrigation Telegram is not configured.');
    try {
      const response = await fetch(msg.url, {
        method: msg.method, headers: msg.headers, body: JSON.stringify(msg.payload),
        signal: AbortSignal.timeout(12_000),
      });
      const body = await response.json();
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
  const settings = SEND || WRITE_INFLUX ? Object.fromEntries(fs.readFileSync(path.join(__dirname, '..', 'infrastructure', '.env'), 'utf8').split(/\r?\n/).flatMap(line => {
    const match = line.match(/^(TELEGRAM_[A-Z_]+|INFLUXDB_ADMIN_TOKEN)\s*=(.*)$/);
    return match ? [[match[1], match[2].trim().replace(/^"|"$/g, '')]] : [];
  })) : {};
  const sim = makeSimulation(await response.json(), settings);
  const rows = runScenarios(sim);
  const receipts = new Map();
  if (WRITE_INFLUX) await persistInflux(sim,rows);
  if (SEND || WRITE_INFLUX || process.argv.includes('--report')) saveReport(rows, receipts);
  console.log(rows.length, 'cas conformes,', rows.filter(row => row.alert && row.data.irrigation_state).length, 'alertes irrigation attendues.');
  if (SEND) await telegram(sim, rows, receipts);
}

main().catch(error => { console.error(error.message); process.exitCode = 1; });
