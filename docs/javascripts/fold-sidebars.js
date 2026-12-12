// Fold buttons for the left navigation and the right table of contents (desktop only).
// A chevron at the top of each sidebar hides it; a small tab at the screen edge brings it back.
// The choice is kept in localStorage.
(function () {
  var root = document.documentElement;
  var ICON = {
    left: '<svg viewBox="0 0 24 24"><path d="M15.41 7.41 14 6l-6 6 6 6 1.41-1.41L10.83 12z"/></svg>',
    right: '<svg viewBox="0 0 24 24"><path d="M8.59 16.59 13.17 12 8.59 7.41 10 6l6 6-6 6z"/></svg>'
  };
  var SIDES = [
    { name: "nav", css: "nav-hidden", sidebar: ".md-sidebar--primary", edge: "left", label: "navigation" },
    { name: "toc", css: "toc-hidden", sidebar: ".md-sidebar--secondary", edge: "right", label: "table of contents" }
  ];

  function button(cls, edge, label, action) {
    var b = document.createElement("button");
    b.type = "button";
    b.className = cls;
    b.title = action + " " + label;
    b.setAttribute("aria-label", action + " " + label);
    b.innerHTML = ICON[edge];
    return b;
  }

  function set(side, hidden) {
    root.classList.toggle(side.css, hidden);
    localStorage.setItem(side.css, hidden ? "1" : "0");
  }

  // Edge tabs live in the body and are created once
  SIDES.forEach(function (side) {
    if (localStorage.getItem(side.css) === "1") { root.classList.add(side.css); }

    // The tab points into the page; the close chevron points to the edge
    var inward = side.edge === "left" ? "right" : "left";
    var tab = button("fold-tab fold-tab--" + side.edge, inward, side.label, "Show");
    tab.classList.add("fold-tab--" + side.name);
    tab.addEventListener("click", function () { set(side, false); });
    document.body.appendChild(tab);
  });

  // Close buttons live inside the sidebars, which are replaced on every page change
  function init() {
    root.classList.toggle("has-toc", !!document.querySelector(".md-sidebar--secondary .md-nav__item"));

    SIDES.forEach(function (side) {
      var sidebar = document.querySelector(side.sidebar);
      if (!sidebar || sidebar.querySelector(":scope > .fold-btn")) { return; }

      var close = button("fold-btn", side.edge, side.label, "Hide");
      close.addEventListener("click", function (e) {
        e.preventDefault();
        e.stopPropagation();
        set(side, true);
      });
      sidebar.appendChild(close);
    });
  }

  if (window.document$) { window.document$.subscribe(init); } else { init(); }
})();
