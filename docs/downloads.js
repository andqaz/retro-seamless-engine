/**
 * Ссылки на последний стабильный выпуск RSE для Windows.
 * Обновляет обе кнопки одновременно после проверки файлов GitHub Releases.
 * При сетевом сбое остаётся последняя полная пара из кэша или разметки.
 */
(() => {
  const repo = 'andqaz/retro-seamless-engine';
  const releases = 'https://github.com/' + repo + '/releases/';
  const cacheKey = 'rse-windows-release-v1';
  const interval = 15 * 60 * 1000;
  const formats = [
    ['installer', 'EXE', /^RSE[-_.].*(?:setup|installer).*\.exe$/i],
    ['portable', 'ZIP', /^RSE[-_.].*(?:win(?:dows)?|portable).*\.zip$/i]
  ];

  function display(release) {
    if (!release || release.draft || release.prerelease || !Array.isArray(release.assets)) return false;
    const tag = release.tag_name;
    if (typeof tag !== 'string' || !/^v?\d+(?:\.\d+){1,3}$/i.test(tag)) return false;
    const version = 'v' + tag.replace(/^v/i,'');
    const pair = formats.map(([id, format, pattern]) => {
      const matches = release.assets.filter(file =>
        file.state === 'uploaded' && Number.isSafeInteger(file.size) && file.size > 0 &&
        pattern.test(file.name) && /[-_.](?:x64|amd64)[-_.]/i.test(file.name) &&
        /^[\w.-]+$/.test(file.name) &&
        file.browser_download_url === releases + 'download/' + tag + '/' + file.name);
      if (matches.length !== 1) return null;
      const file = matches[0];
      return {id, url:file.browser_download_url, label:format + ' · ' + version + ' · ' +
        (file.size / 1e6).toFixed(1) + ' MB'};
    });
    if (pair.includes(null)) return false;
    for (const {id,url,label} of pair) {
      const button = document.getElementById(id);
      button.href = url;
      button.querySelector('small').textContent = label;
    }
    const link = document.getElementById('release');
    link.textContent = version;
    link.href = releases + 'tag/' + tag;
    return true;
  }

  let checked = 0;
  async function refresh() {
    if (document.hidden || Date.now() - checked < interval) return;
    checked = Date.now();
    try {
      const response = await fetch('https://api.github.com/repos/' + repo + '/releases/latest',
        {cache:'no-cache',signal:AbortSignal.timeout(10000)});
      if (!response.ok) throw new Error('GitHub HTTP ' + response.status);
      const release = await response.json();
      if (!display(release)) throw new Error('Incomplete Windows release');
      const {tag_name,assets} = release;
      localStorage.setItem(cacheKey,JSON.stringify({tag_name,assets:assets.map(
        ({name,state,size,browser_download_url}) => ({name,state,size,browser_download_url}))}));
    } catch (error) {
      console.warn('RSE release refresh or cache unavailable',error);
    }
  }

  try { display(JSON.parse(localStorage.getItem(cacheKey))); }
  catch (error) { console.warn('RSE release cache unavailable',error); }
  refresh();
  document.addEventListener('visibilitychange',refresh);
  setInterval(refresh,interval);
})();
