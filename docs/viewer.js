// Keep the clipping edge and handle in one coordinate system across all scenes.
const scenes = [
 ['desk','Security desk','Follow the edge of the helmet and look at the uniform under the bank of monitors.'],
 ['scientist','Scientist','Compare the face, shirt collar and wall gradient. The character uses the same classic mesh.'],
 ['hall','Control room','Watch the floor beneath the two scientists and the light on their coats.'],
 ['canteen','Canteen','Check the seated character, the chair and the dark tiles under the table.'],
 ['guard','Workstation','Look at the back of the chair and the metal housing of the terminal.']
];
const stage = document.querySelector('#viewer');
const slider = stage.querySelector('input');
slider.oninput = () => stage.style.setProperty('--split', slider.value + '%');
slider.oninput();
const tabs = document.querySelector('.tabs');
for (const [id,title,note] of scenes) {
 const button = document.createElement('button');
 button.textContent = title;
 button.onclick = () => {
  for(const tab of tabs.children) tab.setAttribute('aria-pressed',String(tab===button));
  for(const [side,link] of [['before','left'],['after','right']]){
   const image = document.getElementById(side);
   image.alt = title + (side==='before'?' — original':' — RSE');
   image.src = document.getElementById(link).href = 'images/'+id+'-'+side+'.png';
  }
  document.getElementById('note').textContent = note;
 };
 tabs.append(button);
}
tabs.firstChild.click();
