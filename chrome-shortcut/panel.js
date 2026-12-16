chrome.runtime.onMessage.addListener(message => {
  if (message === "toggle-mic") window.dispatchEvent(new Event("smartboard-mic-shortcut"));
});
