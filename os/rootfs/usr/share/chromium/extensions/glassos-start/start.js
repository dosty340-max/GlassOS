const $ = id => document.getElementById(id);

function tick() {
  const now = new Date();
  $("clock").textContent = now.toLocaleTimeString([], { hour: "2-digit", minute: "2-digit", hour12: false });
  $("date").textContent = now.toLocaleDateString([], { weekday: "long", day: "numeric", month: "long" });
  setTimeout(tick, 60000 - now % 60000 + 20);
}
tick();

$("search").addEventListener("submit", event => {
  event.preventDefault();
  const text = event.target.q.value.trim();
  if (!text) return;
  if (/^https?:\/\/\S+$/i.test(text)) location.href = text;
  else if (/^[^\s/]+\.[a-z]{2,}([/:?#]\S*)?$/i.test(text)) location.href = "https://" + text;
  else chrome.search.query({ text, disposition: "CURRENT_TAB" });
});

chrome.topSites.get(sites => {
  for (const { url, title } of sites.filter(s => /^https?:/.test(s.url)).slice(0, 8)) {
    const link = document.createElement("a");
    link.className = "glass";
    link.href = url;
    const icon = document.createElement("img");
    icon.alt = "";
    icon.src = chrome.runtime.getURL("/_favicon/?size=64&pageUrl=" + encodeURIComponent(url));
    const name = document.createElement("span");
    name.textContent = title || new URL(url).hostname;
    link.append(icon, name);
    $("sites").append(link);
  }
});
