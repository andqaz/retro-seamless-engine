/**
 * Управление сравнением RSE Pages. Загружает пару целиком перед показом,
 * хранит выбор в URL и синхронизирует границу с доступным ползунком.
 */
(() => {
  const byId = id => document.getElementById(id);
  const game = byId('game'), scene = byId('scene'), variant = byId('variant');
  const viewer = byId('viewer'), range = viewer.querySelector('input');
  const query = new URLSearchParams(location.search);
  let request = 0;
  const current = () => games[game.selectedIndex];

  function options(select, entries, preferred) {
    select.replaceChildren(...entries.map(([key, title]) => new Option(title,key)));
    if (entries.some(([key]) => key === preferred)) select.value = preferred;
  }
  function chooseGame(initial) {
    options(scene, current().scenes, initial && query.get('scene'));
    options(variant, current().variants.map(v => [v.id,v.title]), initial && query.get('view'));
    byId('next').disabled = byId('prev').disabled = scene.length < 2;
    render();
  }
  async function render() {
    const serial = ++request;
    const entry = current(), view = entry.variants[variant.selectedIndex];
    const [key,title,note] = entry.scenes[scene.selectedIndex];
    viewer.setAttribute('aria-busy','true');
    byId('status').textContent = 'Loading frames…';
    byId('left').href = entry.path + key + '-before.png';
    byId('right').href = entry.path + key + '-' + view.id + '.png';
    byId('enhanced').textContent = view.title;
    byId('note').textContent = note;
    byId('method').textContent = entry.method + ' ' + view.note;
    const pad = number => String(number).padStart(2,'0');
    byId('count').textContent = pad(scene.selectedIndex+1) + ' / ' + pad(scene.length);
    if (location.protocol !== 'file:') {
      const params = new URLSearchParams({game:entry.id,scene:key,view:view.id});
      history.replaceState(null,'','?' + params + location.hash);
    }
    try {
      const frames = await Promise.all(['right','left'].map(async side => {
        const image = new Image();
        image.src = byId(side).href;
        image.id = side === 'right' ? 'after' : 'before';
        image.alt = title + ' — ' + (side === 'right' ? view.title : 'Original');
        await image.decode();
        return image;
      }));
      if (serial !== request) return;
      for (const frame of frames) byId(frame.id).replaceWith(frame);
      viewer.setAttribute('aria-busy','false');
      byId('status').textContent = '';
    } catch {
      if (serial === request) byId('status').textContent = 'Capture unavailable. Choose another scene or reload.';
    }
  }
  function split() {
    viewer.style.setProperty('--split',range.value + '%');
    range.setAttribute('aria-valuetext',range.value + '% original');
  }
  function drag(event) {
    const box = viewer.getBoundingClientRect();
    range.value = 100 * (event.clientX - box.left) / box.width;
    split();
  }
  range.onpointerdown = event => {
    if (event.button !== 0) return;
    event.preventDefault();
    range.focus({preventScroll:true});
    range.setPointerCapture(event.pointerId);
    drag(event);
  };
  range.onpointermove = event => {
    if (range.hasPointerCapture(event.pointerId)) drag(event);
  };
  range.oninput = split;
  game.onchange = () => chooseGame(false);
  scene.onchange = variant.onchange = render;
  for (const [id,step] of [['prev',-1],['next',1]]) {
    byId(id).onclick = () => {
      scene.selectedIndex = (scene.selectedIndex + step + scene.length) % scene.length;
      render();
    };
  }
  options(game,games.map(g => [g.id,g.title]),query.get('game'));
  chooseGame(true);
  split();
})();
