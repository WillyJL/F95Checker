// Firefox only returns promises from the browser namespace, Chrome only has chrome
const api = typeof browser !== 'undefined' ? browser : chrome;
const rpcURL = 'http://127.0.0.1:57095';
const listEl = document.getElementById('list');
const statusEl = document.getElementById('status');

// Black or white text depending on the tab color brightness
const foregroundFor = (hex) => {
    const r = parseInt(hex.slice(1, 3), 16);
    const g = parseInt(hex.slice(3, 5), 16);
    const b = parseInt(hex.slice(5, 7), 16);
    return (r * 299 + g * 587 + b * 114) / 1000 > 140 ? '#000000' : '#ffffff';
};

const main = async () => {
    const [activeTab] = await api.tabs.query({ active: true, currentWindow: true });
    if (!activeTab || !/threads\/(?:(?:[^\.\/]*)\.)?\d+/.test(activeTab.url || '')) {
        statusEl.textContent = 'This page is not an F95zone thread.';
        return;
    }

    let tabs;
    try {
        const res = await fetch(`${rpcURL}/tabs`);
        if (!res.ok) throw res.status;
        tabs = await res.json();
    } catch {
        statusEl.textContent = 'Could not connect to F95Checker! Is it open and updated? Is RPC enabled?';
        return;
    }

    for (const tab of tabs) {
        const entry = document.createElement('div');
        entry.className = 'entry';
        entry.style.setProperty('--tab-color', tab.color);
        entry.style.setProperty('--tab-fg', foregroundFor(tab.color));
        const icon = document.createElement('span');
        icon.className = 'icon';
        icon.textContent = tab.icon;
        const name = document.createElement('span');
        name.textContent = tab.name;
        entry.append(icon, name);
        entry.addEventListener('click', () => {
            api.runtime.sendMessage({
                type: 'add-to-tab',
                url: activeTab.url,
                tabId: activeTab.id,
                rpcTab: tab.id,
            });
            window.close();
        });
        listEl.append(entry);
    }
};

main();
