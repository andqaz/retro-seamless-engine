/** Переключает локальные снимки Clear. Без JavaScript ссылки открывают полноразмерные кадры. */
for (const gallery of document.querySelectorAll('.clear-shot')) {
  const image = gallery.querySelector('img');
  const choices = gallery.querySelectorAll('.clear-options a');
  for (const choice of choices) {
    choice.addEventListener('click', event => {
      if (event.ctrlKey || event.metaKey || event.shiftKey || event.altKey) return;
      event.preventDefault();
      for (const item of choices) item.removeAttribute('aria-current');
      choice.setAttribute('aria-current', 'true');
      image.src = choice.href;
      image.alt = gallery.dataset.game + ' — ' + choice.textContent;
      image.parentElement.href = choice.href;
    });
  }
}
