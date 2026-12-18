// The browser opens its first tab before extensions load, so that tab misses our page. Open it again.
const reopen = async () => {
  for (const tab of await chrome.tabs.query({}))
    if ((tab.pendingUrl || tab.url).startsWith("chrome://new")) chrome.tabs.update(tab.id, { url: "chrome://newtab" });
};
chrome.runtime.onInstalled.addListener(reopen);
chrome.runtime.onStartup.addListener(reopen);
