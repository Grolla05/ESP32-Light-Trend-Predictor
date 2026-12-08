#pragma once
// Dashboard servido em GET / — HTML + CSS + JS sem dependências externas
// (gráfico desenhado à mão em <canvas>, funciona sem internet).
// Os limiares LO/HI do JS devem bater com LIMIAR_ESCURO/LIMIAR_CLARO do .ino.

static const char DASHBOARD_HTML[] = R"HTML(<!DOCTYPE html>
<html lang="pt-BR">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Luminosidade — tendência</title>
<style>
  :root{--bg:#0f1115;--card:#181b22;--txt:#e7e9ee;--mut:#8a90a0;--up:#4cc38a;--dn:#e5636b;--st:#d9b44a;--ln:#5aa9ff}
  *{box-sizing:border-box}
  body{margin:0;font-family:system-ui,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--txt)}
  header{padding:18px 20px 4px}
  h1{margin:0;font-size:1.25rem;font-weight:600}
  header p{margin:4px 0 0;color:var(--mut);font-size:.85rem}
  main{padding:12px 20px 24px;display:grid;gap:14px;max-width:960px}
  .cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));gap:12px}
  .card{background:var(--card);border-radius:10px;padding:12px 14px}
  .lbl{color:var(--mut);font-size:.75rem;text-transform:uppercase;letter-spacing:.05em}
  .val{font-size:1.6rem;font-weight:600;margin-top:4px;font-variant-numeric:tabular-nums}
  .subindo{color:var(--up)} .descendo{color:var(--dn)} .estavel{color:var(--st)}
  canvas{width:100%;height:300px;background:var(--card);border-radius:10px;display:block}
  footer{color:var(--mut);font-size:.75rem;padding:0 20px 20px}
</style>
</head>
<body>
<header>
  <h1>Estação de Luminosidade — predição de tendência</h1>
  <p>LDR a 10 Hz → EMA → janela de 120 amostras (12 s) → mínimos quadrados</p>
</header>
<main>
  <section class="cards">
    <div class="card"><div class="lbl">Agora</div><div class="val" id="last">--</div></div>
    <div class="card"><div class="lbl">Tendência</div><div class="val" id="trend">--</div></div>
    <div class="card"><div class="lbl">Slope</div><div class="val" id="slope">--</div></div>
    <div class="card"><div class="lbl">Previsão</div><div class="val" id="eta">--</div></div>
    <div class="card"><div class="lbl">Mín / Máx</div><div class="val" id="mm">--</div></div>
    <div class="card"><div class="lbl">Banda morta (pot)</div><div class="val" id="band">--</div></div>
  </section>
  <canvas id="g"></canvas>
</main>
<footer id="st">conectando…</footer>
<script>
const LO = 20, HI = 80;
const $ = id => document.getElementById(id);
const SETA = {subindo: "▲ subindo", descendo: "▼ descendo", estavel: "▬ estável"};
let tr = null, serie = null;

function fmtEta(s){
  if (s === null) return "—";
  if (s < 60) return Math.round(s) + " s";
  if (s < 3600) return (s/60).toFixed(1) + " min";
  return (s/3600).toFixed(1) + " h";
}

function desenha(){
  const c = $("g"), dpr = window.devicePixelRatio || 1;
  const W = c.clientWidth, H = c.clientHeight;
  c.width = W*dpr; c.height = H*dpr;
  const x = c.getContext("2d"); x.scale(dpr, dpr);
  const L = 40, R = 10, T = 10, B = 24, w = W-L-R, h = H-T-B;
  const py = v => T + h - (v/100)*h;
  x.font = "11px system-ui"; x.fillStyle = "#8a90a0"; x.strokeStyle = "#2a2f3a"; x.lineWidth = 1;
  for (let v = 0; v <= 100; v += 20){ x.beginPath(); x.moveTo(L, py(v)); x.lineTo(L+w, py(v)); x.stroke(); x.fillText(v+"%", 4, py(v)+4); }
  x.setLineDash([5,4]);
  [[LO,"#e5636b"],[HI,"#4cc38a"]].forEach(([v,cor]) => { x.strokeStyle = cor; x.beginPath(); x.moveTo(L, py(v)); x.lineTo(L+w, py(v)); x.stroke(); });
  x.setLineDash([]);
  if (!serie || !serie.y.length) return;
  const n = serie.y.length, dur = (n-1)*serie.dt || 1;
  const px = i => L + (i/(n-1 || 1))*w;
  x.fillText("-" + dur.toFixed(0) + " s", L, H-6); x.fillText("agora", L+w-30, H-6);
  x.strokeStyle = "#5aa9ff"; x.lineWidth = 2; x.beginPath();
  serie.y.forEach((v,i) => i ? x.lineTo(px(i), py(v)) : x.moveTo(px(i), py(v))); x.stroke();
  if (tr && tr.slope !== null && tr.last !== null){   // reta de regressão terminando no último valor
    const sps = tr.slope/60, y0 = tr.last - sps*dur;
    x.strokeStyle = "rgba(255,255,255,.55)"; x.lineWidth = 1.5; x.setLineDash([3,3]);
    x.beginPath(); x.moveTo(px(0), py(y0)); x.lineTo(px(n-1), py(tr.last)); x.stroke(); x.setLineDash([]);
  }
}

async function atualiza(){
  try{
    const [a, b] = await Promise.all([fetch("/api/trend"), fetch("/api/series")]);
    tr = await a.json(); serie = await b.json();
    $("last").textContent = tr.last === null ? "--" : tr.last.toFixed(1) + " %";
    $("trend").textContent = SETA[tr.trend] || tr.trend; $("trend").className = "val " + tr.trend;
    $("slope").textContent = tr.slope === null ? "--" : (tr.slope >= 0 ? "+" : "") + tr.slope.toFixed(1) + " %/min";
    $("eta").textContent = tr.eta_s === null ? "—" : fmtEta(tr.eta_s) + " → " + tr.threshold.toFixed(0) + "%";
    $("mm").textContent = tr.min.toFixed(0) + " / " + tr.max.toFixed(0) + " %";
    $("band").textContent = "±" + tr.band.toFixed(1) + " %/min";
    $("st").textContent = "atualizado " + new Date().toLocaleTimeString() + " · " + tr.n + " amostras na janela";
    desenha();
  }catch(e){ $("st").textContent = "sem resposta do ESP32 (" + e.message + ")"; }
}
window.addEventListener("resize", desenha);
atualiza(); setInterval(atualiza, 1000);
</script>
</body>
</html>
)HTML";
