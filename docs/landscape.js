/**
 * Декоративный пиксельный закат RSE Pages. Рельеф рассчитывается только
 * при изменении размера. Анимация останавливается за пределами видимой области.
 */
(() => {
  const canvas = document.getElementById('sunset'), ctx = canvas.getContext('2d');
  const background = document.createElement('canvas'), pen = background.getContext('2d');
  const button = document.getElementById('motion');
  const reduce = matchMedia('(prefers-reduced-motion: reduce)');
  let radius;
  let paused = reduce.matches, visible = false, timer, tick = 0, width, sun;
  try { paused = JSON.parse(localStorage.getItem('rse-pause')) ?? paused; } catch { /* Хранилище недоступно в приватном режиме. */ }
  const wave = Math.sin;
  const random = n => Math.abs(wave(n * 537.56) * 8791) % 1;
  function gradient(top,bottom,colors) {
    const fill = pen.createLinearGradient(0,top,0,bottom);
    colors.forEach((color,i) => fill.addColorStop(i/(colors.length-1),color));
    pen.fillStyle = fill;
  }
  function terrain() {
    width = Math.max(136, Math.round(canvas.clientWidth * 180 / canvas.clientHeight));
    sun = Math.floor(width * (width < 300 ? .87 : .72));
    canvas.width = background.width = width;
    canvas.height = background.height = 180;
    gradient(0,126,['#0b1026','#252351','#70396c','#f37658','#ffc373']);
    pen.fillRect(0,0,width,180);
    radius = Math.min(41, Math.floor(width * .16));
    gradient(110-radius*2,110,['#ffeda4','#ffab52','#fa545d']);
    for (let y=-radius;y<=radius;y++) {
      if (y>0 && y%7 < y/14) continue;
      const r = Math.round(Math.sqrt(radius*radius-y*y));
      pen.fillRect(sun-r,110-radius+y,r*2,1);
    }
    for (let layer=0;layer<3;layer++) {
      pen.fillStyle = ['#633157','#38254c','#201e3c'][layer];
      for (let x=0;x<width;x++) {
        const d = x-sun, p = x+layer*85;
        const ridge = Math.abs(wave(p*.04)*15+wave(p*.09)*7+wave(p*.25)*2);
        const y = Math.floor(115+layer*6-Math.min(1,Math.abs(d)/90)*(ridge+34-layer*10)-random(p)*2);
        pen.fillRect(x,y,1,128-y);
      }
    }
    gradient(127,180,['#874769','#362346','#111827']);
    pen.fillRect(0,127,width,53);
    for(let x=0;x<width;x++) {
      const dist = Math.abs(x-sun);
      if(dist<84)continue;
      const y = 158-Math.floor(Math.min(37,(dist-84)*.52)+wave(x*.11)*3);
      pen.fillStyle = '#111329';
      pen.fillRect(x,y,1,180-y);
      if(x%4===0){
        const h = Math.floor(random(x)*Math.min(44,(dist-84)*.5));
        for(let j=0;j<h;j++) {
          const half = Math.floor((j+(j%6))/6);
          pen.fillRect(x-half,y-h+j,half*2+1,1);
        }
      }
    }
    draw();
  }
  function draw() {
    ctx.drawImage(background,0,0);
    for(let i=0;i<width/3;i++){
      const x = Math.floor(random(i)*width), y = Math.floor(random(i+85)*76);
      if(Math.hypot(x-sun,y-110+radius)<radius+2)continue;
      ctx.fillStyle = 'rgba(255,240,208,'+(.55+.36*wave(i+tick*.09))+')';
      ctx.fillRect(x,y,1,1);
    }
    for(let i=0;i<120;i++){
      const y = Math.floor(random(i)*42);
      const x = Math.round(sun+(random(i+44)-.5)*(54+y)+wave(tick*.05+i)*4);
      ctx.fillStyle = i%3 ? '#ffb26277' : '#ff657555';
      ctx.fillRect(x,y+127,Math.floor(2+random(i+1)*10),1);
    }
    for(let i=0;i<10;i++) {
      const x = Math.floor((random(i+3)*width+tick*.11)%(width+75))-75;
      const y = Math.floor(18+random(i)*64);
      ctx.fillStyle='#ffaf9f33';
      ctx.fillRect(x,y,44,1);
      ctx.fillRect(x+12,y-2,20,2);
      ctx.fillRect(x+39,y+2,15,1);
    }
  }
  function schedule() {
    clearInterval(timer);
    const title = paused ? 'Play background' : 'Pause background';
    button.setAttribute('aria-label',title);
    button.title = title;
    button.classList.toggle('paused',paused);
    if (!paused && visible && !document.hidden) timer = setInterval(() => { tick++; draw(); }, 100);
  }
  button.onclick = () => {
    paused = !paused;
    try { localStorage.setItem('rse-pause',JSON.stringify(paused)); } catch { /* Выбор действует до перезагрузки. */ }
    schedule();
  };
  new ResizeObserver(terrain).observe(canvas);
  new IntersectionObserver(([entry]) => {visible = entry.isIntersecting; schedule();}).observe(canvas);
  document.addEventListener('visibilitychange',schedule);
  reduce.onchange = () => {paused = reduce.matches; schedule();};
  terrain();
  schedule();
})();
