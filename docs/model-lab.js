/**
 * Интерактивная лаборатория RSE Pages. Передаёт выбранную область кадра в
 * texture-network.js. Снимок остаётся неизменным, результат выводится отдельно.
 */
import {compileNetwork} from './texture-network.js';

const picker = document.querySelector('#pick');
const frame = picker.querySelector('img');
const frameWidth = +frame.getAttribute('width'), frameHeight = +frame.getAttribute('height');
const context = document.querySelector('#patch').getContext('2d',{willReadFrequently:true});
const network = document.querySelector('#network');
const status = document.querySelector('#model-status');
const prediction = document.querySelector('#prediction');
const targets = document.querySelectorAll('.targets button');
const descriptions = {
  world_wide:'96 and 64 hidden units. The wider environment model has more capacity to interpret patterns in walls, grilles and floors.',
  world_weights:'48 and 32 hidden units. A compact environment model for compatible GPUs where the wider shader cannot run.',
  character_weights:'48 and 32 hidden units. A separate set of weights for character textures, followed in game by a filter for directional detail.'
};
const cache = new Map();
let infer, x, y;

function sample(a,b) {
  x = Math.max(2,Math.min(frameWidth-3,Math.round(a)));
  y = Math.max(2,Math.min(frameHeight-3,Math.round(b)));
  picker.style.setProperty('--x',100*(x+.5)/frameWidth+'%');
  picker.style.setProperty('--y',100*(y+.5)/frameHeight+'%');
  for(const button of targets) {
    button.setAttribute('aria-pressed',String(x===+button.dataset.x && y===+button.dataset.y));
  }
  if (!infer) return;
  context.drawImage(frame,x-2,y-2,5,5,0,0,5,5);
  const values = infer(context.getImageData(0,0,5,5).data);
  prediction.replaceChildren(...values.map(value => {
    const cell = document.createElement('span');
    cell.textContent = (value >= .05 ? '+' : '') + (Math.abs(value)<.05 ? '0.0' : value.toFixed(1));
    cell.style.backgroundColor = 'rgba(' + (value>0?'255,147,56':'74,173,255') + ',' +
      (Math.abs(value)<.05 ? 0 : Math.min(.46,.11+Math.abs(value)*.025)) + ')';
    return cell;
  }));
  status.textContent = 'Pixel ' + x + ' × ' + y + '  /  ' + network.selectedOptions[0].text.split(' · ')[0];
}

async function selectModel() {
  const id = network.value;
  document.querySelector('#network-copy').textContent = descriptions[id];
  status.textContent = 'Loading model…';
  prediction.replaceChildren();
  infer = null;
  try {
    if (!cache.has(id)) {
      const response = await fetch('models/'+id+'.json');
      if (!response.ok) throw new Error('Missing weights');
      cache.set(id,compileNetwork(await response.json()));
    }
    await frame.decode();
    if (network.value !== id) return;
    infer = cache.get(id);
    sample(x,y);
  } catch (error) {
    if (network.value !== id) return;
    infer = null;
    status.textContent = 'Model unavailable. Select another network or reload.';
    console.error(error);
  }
}

picker.onclick = event => {
  const box = picker.getBoundingClientRect();
  sample((event.clientX-box.left)*frameWidth/box.width,(event.clientY-box.top)*frameHeight/box.height);
};
picker.onkeydown = event => {
  const directions = {ArrowUp:[0,-1],ArrowDown:[0,1],ArrowLeft:[-1,0],ArrowRight:[1,0]};
  const dir = directions[event.key];
  if (!dir) return;
  event.preventDefault();
  const step = event.shiftKey ? 10 : 1;
  sample(x+step*dir[0],y+step*dir[1]);
};
for(const button of targets) button.onclick = () => sample(+button.dataset.x,+button.dataset.y);
network.onchange = selectModel;
targets[0].click();
selectModel();
