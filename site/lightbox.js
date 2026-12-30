/* SPDX-License-Identifier: GPL-3.0-or-later */
(() => {
  const dialog = document.querySelector('#image-viewer');
  if (!dialog || typeof dialog.showModal !== 'function') return;
  const image = dialog.querySelector('img');
  const caption = dialog.querySelector('figcaption');
  const close = dialog.querySelector('button');
  let origin;

  document.querySelectorAll('a[data-lightbox]').forEach(link => {
    link.setAttribute('aria-haspopup', 'dialog');
    link.addEventListener('click', event => {
      if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
      const figure = link.closest('figure');
      image.src = link.href;
      image.alt = link.querySelector('img').alt;
      caption.textContent = figure.querySelector('figcaption').textContent;
      origin = link;
      dialog.showModal();
      close.focus();
      event.preventDefault();
    });
  });
  close.addEventListener('click', () => dialog.close());
  dialog.addEventListener('click', event => {
    if (event.target !== dialog) return;
    const bounds = dialog.getBoundingClientRect();
    if (event.clientX < bounds.left || event.clientX > bounds.right || event.clientY < bounds.top || event.clientY > bounds.bottom) dialog.close();
  });
  dialog.addEventListener('close', () => {
    image.removeAttribute('src');
    origin?.focus({ preventScroll: true });
  });
})();
