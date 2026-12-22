// Every time the page opens, ask GitHub for the releases and list the files of the newest one.
// If GitHub cannot be reached (offline, rate limit), the fallback links in index.html stay.
var REPO = "alperen1116/openroad";

function nums(tag) {
  return (tag.match(/\d+/g) || []).map(Number);
}

function isNewer(a, b) { // true if tag a is a higher version than tag b
  var x = nums(a), y = nums(b);
  for (var i = 0; i < Math.max(x.length, y.length); i++) {
    var d = (x[i] || 0) - (y[i] || 0);
    if (d !== 0) return d > 0;
  }
  return false;
}

function size(bytes) {
  return bytes >= 1048576 ? (bytes / 1048576).toFixed(1) + " MB" : Math.round(bytes / 1024) + " KB";
}

function show(rel) {
  var box = document.getElementById("files");
  document.getElementById("title").textContent = "Newest release: " + (rel.name || rel.tag_name) + " (" + rel.tag_name + ")";
  document.getElementById("date").textContent = rel.published_at ? rel.published_at.slice(0, 10) : "";
  while (box.children.length > 1) box.removeChild(box.lastChild);
  rel.assets.forEach(function (a) {
    var row = document.createElement("div");
    row.className = "row";
    var link = document.createElement("a");
    link.href = a.browser_download_url;
    link.textContent = a.name;
    var meta = document.createElement("span");
    meta.className = "meta";
    meta.textContent = size(a.size);
    row.appendChild(link);
    row.appendChild(meta);
    box.appendChild(row);
  });
  [["Source code (zip)", "zip"], ["Source code (tar.gz)", "tar.gz"]].forEach(function (f) {
    var row = document.createElement("div");
    row.className = "row";
    var link = document.createElement("a");
    link.href = "https://github.com/" + REPO + "/archive/refs/tags/" + rel.tag_name + "." + f[1];
    link.textContent = f[0];
    row.appendChild(link);
    box.appendChild(row);
  });
}

fetch("https://api.github.com/repos/" + REPO + "/releases?per_page=100")
  .then(function (r) { return r.ok ? r.json() : Promise.reject(); })
  .then(function (list) {
    var best = null;
    list.forEach(function (rel) {
      if (rel.draft || rel.prerelease || !rel.assets.length) return;
      if (!best || isNewer(rel.tag_name, best.tag_name)) best = rel;
    });
    if (best) show(best);
    else document.getElementById("title").textContent = "Download";
  })
  .catch(function () {
    document.getElementById("title").textContent = "Download (latest release)";
  });
