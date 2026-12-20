// Screenshots at full size, on the website and in the manual: the links with data-full open their image over the page. On
// a phone, or without this script, they open the image itself, so that the browser can zoom in.
(function () {
  "use strict";
  const viewer = document.createElement("dialog");
  if (!viewer.showModal || !document.querySelector("[data-full]")) return;
  viewer.className = "viewer";
  viewer.setAttribute("aria-label", "Screenshot");
  viewer.innerHTML = '<img alt=""><button type="button" aria-label="Close"><svg viewBox="0 0 24 24" fill="none" ' +
    'stroke="currentColor" stroke-width="2" stroke-linecap="round" aria-hidden="true"><path d="M5 5l14 14M19 5 5 19"/></svg></button>';
  document.body.append(viewer);
  viewer.addEventListener("click", function () { viewer.close(); });
  document.querySelectorAll("[data-full]").forEach(function (link) {
    link.addEventListener("click", function (e) {
      if (innerWidth < 700 || e.ctrlKey || e.metaKey || e.shiftKey) return;
      e.preventDefault();
      const picture = viewer.querySelector("img");
      const small = (link.closest(".capture") || link).querySelector("img");
      picture.src = link.href;
      picture.alt = small.alt;
      // The pictures have two pixels for one of the interface.
      picture.style.maxWidth = "min(100vw - 144px, " + small.getAttribute("width") / 2 + "px)";
      viewer.showModal();
    });
  });
})();
