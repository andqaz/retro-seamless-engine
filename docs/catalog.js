/**
 * Каталог сравнений RSE Pages. Каждая игра задаёт сцены, варианты рендера
 * и условия съёмки. Имена файлов строятся из ключа сцены и суффикса варианта.
 */
const games = [{
  id: 'half-life', title: 'Half-Life', path: 'images/',
  method: 'GoldSrc · 1280 × 720. The left frame uses classic models, Valve rendering and r_shadows 0 with RSE disabled. The right frame uses RSE Studio OpenGL. Separate runs from matching saves can differ slightly in animation and lighting.',
  variants: [
    {id:'hd', title:'RSE + Valve HD', note:'Valve supplies the optional HD character models. RSE loads them from the installed game. They are not bundled with the launcher.'},
    {id:'after', title:'RSE · Classic models', note:'Both frames use classic models. Choose this view to compare the renderer alone.'}
  ],
  scenes: [
    ['desk','Security desk','Compare the guard’s helmet and vest, then the vents on the monitor.'],
    ['scientist','Scientist','Look at the hairline, the collar and the lighting along the corridor.'],
    ['hall','Control room','Follow the shadows beneath the scientists and the light on their coats.'],
    ['canteen','Canteen','Check the seated scientist’s hands and the floor beneath the chair.'],
    ['guard','Workstation','Compare the back of the helmet, the uniform and the terminal housing.']
  ]
}];
