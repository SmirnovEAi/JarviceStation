chrome.commands.onCommand.addListener(async command => {
  if (command !== "toggle-mic") return;
  const tabs = await chrome.tabs.query({url:["http://localhost:8787/*","http://127.0.0.1:8787/*"]});
  const tab = tabs.find(item => item.active) || tabs[0];
  if (tab) await chrome.tabs.sendMessage(tab.id, "toggle-mic").catch(() => {});
});
