// The control page that the robot itself shows on the phone.
// %NAME% and %MODEL% are filled in by cocorover.ino.
#pragma once
#include <Arduino.h>

const char PAGE[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="id">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,user-scalable=no">
<title>%NAME%</title>
<style>
  body{margin:0;font-family:ui-rounded,system-ui,sans-serif;background:#dbefff;color:#14213d;text-align:center;
       user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
  header{display:flex;justify-content:space-between;align-items:center;gap:3vmin;padding:3vmin 5vmin;text-align:left}
  header b{display:block;font-size:6vmin;line-height:1.1}
  header small{display:block;font-size:3.6vmin;font-weight:700;color:#3d4a6b}
  #lang{font:inherit;font-size:4.5vmin;border:3px solid #14213d;border-radius:99px;background:#fff;color:#14213d;padding:1vmin 4vmin}
  .pad{display:grid;grid-template-columns:repeat(3,27vmin);grid-auto-rows:27vmin;gap:3vmin;justify-content:center;margin:5vmin 0}
  .pad button{font-family:inherit;font-weight:800;font-size:11vmin;line-height:1;border:3px solid #14213d;border-radius:7vmin;background:#ffc928;color:#14213d;
       box-shadow:0 1.6vmin 0 #14213d;touch-action:none}
  .pad button:active{transform:translateY(1vmin);box-shadow:0 .6vmin 0 #14213d;background:#8fe0ae}
  .pad small{display:block;font-size:4vmin;margin-top:1.5vmin}
  p{font-size:5vmin;font-weight:700}
  input{width:80%;accent-color:#14213d}
  .extra{display:none}
  .premium .extra{display:block}
  .talk,.moods{display:grid;gap:3vmin;margin:5vmin 5vmin 0}
  .talk{grid-template-columns:repeat(3,1fr)}
  .moods{grid-template-columns:repeat(4,1fr);margin-bottom:6vmin}
  .extra button{font-family:inherit;font-weight:800;font-size:4.2vmin;line-height:1.15;min-height:13vmin;padding:1vmin;color:#14213d;
       background:#fff;border:3px solid #14213d;border-radius:4vmin;box-shadow:0 1vmin 0 #14213d}
  .moods button{font-size:7.5vmin}
  .extra button:active{transform:translateY(1vmin);box-shadow:none;background:#8fe0ae}
  @media (orientation:landscape){
    header{padding:2vmin 5vmin}
    main{display:flex;justify-content:center;align-items:center;gap:6vmin}
    .pad{grid-template-columns:repeat(3,19vmin);grid-auto-rows:19vmin;gap:2.5vmin;margin:1vmin 0}
    .pad button{font-size:8vmin}
    .pad small{font-size:3.5vmin;margin-top:1vmin}
    p{margin:2vmin 0 0;font-size:4.5vmin}
    .extra{width:75vmin}
    .talk,.moods{margin:0 0 4vmin}
  }
</style>
</head>
<body class="%MODEL%">
  <header><div><b>%NAME%</b><small>powered by FikraKit</small></div><button id="lang">English</button></header>
  <main>
  <section>
  <div class="pad">
    <span></span><button data-d="F">&#9650;&#xFE0E;<small data-id="Maju" data-en="Forward"></small></button><span></span>
    <button data-d="L">&#9664;&#xFE0E;<small data-id="Kiri" data-en="Left"></small></button><span></span>
    <button data-d="R">&#9654;&#xFE0E;<small data-id="Kanan" data-en="Right"></small></button>
    <span></span><button data-d="B">&#9660;&#xFE0E;<small data-id="Mundur" data-en="Back"></small></button><span></span>
  </div>
  <p><span data-id="Kecepatan" data-en="Speed"></span>: <span id="val">80</span>%</p>
  <input id="speed" type="range" min="60" max="100" value="80">
  </section>
  <section class="extra">
    <div class="talk">
      <button data-n="0" data-id="Halo" data-en="Hello"></button>
      <button data-n="1" data-id="Ayo main" data-en="Let's play"></button>
      <button data-n="2" data-id="Terima kasih" data-en="Thank you"></button>
      <button data-n="3" data-id="Hore!" data-en="Hooray!"></button>
      <button data-n="4" data-id="Permisi" data-en="Excuse me"></button>
      <button data-n="5" data-id="Sampai jumpa" data-en="Bye"></button>
    </div>
    <div class="moods">
      <button data-f="happy" aria-label="Happy">&#128578;</button>
      <button data-f="love" aria-label="Love">&#10084;&#65039;</button>
      <button data-f="wow" aria-label="Wow">&#128558;</button>
      <button data-f="sleep" aria-label="Sleep">&#128564;</button>
    </div>
  </section>
  </main>
<script>
  const speed = document.getElementById('speed');
  let dir = 'S', busy = false, english = false;

  function words() {
    document.querySelectorAll('[data-id]').forEach(e => e.textContent = english ? e.dataset.en : e.dataset.id);
    document.getElementById('lang').textContent = english ? 'Indonesia' : 'English';
  }
  document.getElementById('lang').addEventListener('click', () => { english = !english; words(); });
  words();

  function send() {
    if (busy) return;
    busy = true;
    const sent = dir;
    const abort = new AbortController();
    const timer = setTimeout(() => abort.abort(), 800);
    fetch('/c?d=' + sent + '&s=' + speed.value, {signal: abort.signal, cache: 'no-store'})
      .catch(() => {})
      .finally(() => {
        clearTimeout(timer);
        busy = false;
        if (dir !== sent) send();
      });
  }

  function stop() { dir = 'S'; send(); }

  document.querySelectorAll('.pad button').forEach(b => {
    b.addEventListener('pointerdown', e => { e.preventDefault(); dir = b.dataset.d; send(); });
    ['pointerup', 'pointercancel', 'pointerleave'].forEach(n =>
      b.addEventListener(n, () => { if (dir === b.dataset.d) stop(); }));
    b.addEventListener('contextmenu', e => e.preventDefault());
  });

  // CocoRover Premium: talk and change the face
  const ask = url => fetch(url, {cache: 'no-store'}).catch(() => {});
  document.querySelectorAll('[data-n]').forEach(b =>
    b.addEventListener('click', () => ask('/say?n=' + b.dataset.n + '&l=' + (english ? 'en' : 'id'))));
  document.querySelectorAll('[data-f]').forEach(b =>
    b.addEventListener('click', () => ask('/face?f=' + b.dataset.f)));

  speed.addEventListener('input', () => document.getElementById('val').textContent = speed.value);
  window.addEventListener('blur', stop);
  document.addEventListener('visibilitychange', () => { if (document.hidden) stop(); });
  setInterval(() => { if (dir !== 'S') send(); }, 150);
</script>
</body>
</html>
)HTML";
