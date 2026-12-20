// The theme button of the header, on the website and in the manual. They share the choice (localStorage.theme).
(function () {
  "use strict";
  const button = document.querySelector(".phon-header .theme-toggle");
  if (!button) return;
  button.addEventListener("click", function () {
    const dark = matchMedia("(prefers-color-scheme: dark)").matches;
    const order = dark ? ["auto", "light", "dark"] : ["auto", "dark", "light"];
    const next = order[(order.indexOf(document.body.dataset.theme) + 1) % 3];
    document.body.dataset.theme = next;
    try { localStorage.setItem("theme", next); } catch (e) { /* not allowed: the choice lasts until the page is left */ }
  });
})();
