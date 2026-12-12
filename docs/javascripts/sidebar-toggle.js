// Button in the header that hides or shows the left navigation (desktop only).
// The choice is kept in localStorage.
(function () {
  var KEY = "nav-hidden";
  var root = document.documentElement;

  if (localStorage.getItem(KEY) === "1") { root.classList.add("nav-hidden"); }

  var inner = document.querySelector(".md-header__inner");
  if (!inner || inner.querySelector(".nav-toggle")) { return; }

  var button = document.createElement("button");
  button.className = "md-header__button md-icon nav-toggle";
  button.type = "button";
  button.title = "Show or hide the navigation";
  button.setAttribute("aria-label", "Show or hide the navigation");
  button.innerHTML =
    '<svg viewBox="0 0 24 24"><path d="M3 6h18v2H3zm0 5h18v2H3zm0 5h18v2H3z"/></svg>';

  button.addEventListener("click", function () {
    var hidden = root.classList.toggle("nav-hidden");
    localStorage.setItem(KEY, hidden ? "1" : "0");
  });

  inner.insertBefore(button, inner.firstChild);
})();
