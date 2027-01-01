// Browser build (--pre-js): keeps Penfield's SD card in the browser's storage (IndexedDB), so
// projects survive a reload. The card is loaded before main() runs, and saved every few seconds
// and when the page is closed.
//
// Each page has its own card: the storage is named after the folder it's mounted at, and pages
// on one site share the storage, so a branch's page (under b/) mounts its card somewhere else.
Module.kipple_sd_root = (function () {
	const branch = location.pathname.match(/\/b\/([^/]+)\//);
	if (!branch)
		return '/sd_card';
	return '/sd_card_' + branch[1].replace(/[^A-Za-z0-9_-]/g, '_');
})();

Module.preRun = Module.preRun || [];
Module.preRun.push(function () {
	FS.mkdir(Module.kipple_sd_root);
	FS.mount(IDBFS, {}, Module.kipple_sd_root);
	addRunDependency('load-sd-card');
	FS.syncfs(true, function (error) {
		if (error)
			console.warn('Penfield: couldn\'t load the saved SD card:', error);
		removeRunDependency('load-sd-card');
	});
});

Module.postRun = Module.postRun || [];
Module.postRun.push(function () {
	let saving = false;
	const save = function () {
		if (saving)
			return;
		saving = true;
		FS.syncfs(false, function (error) {
			saving = false;
			if (error)
				console.warn('Penfield: couldn\'t save the SD card:', error);
		});
	};
	setInterval(save, 3000);
	addEventListener('pagehide', save);
});

// The "Start afresh" button: forget the saved card, then reload.
Module.kipple_start_afresh = function () {
	if (!confirm('Forget everything Penfield has saved in this browser, and start afresh?'))
		return;
	const wipe = function (path) {
		for (const name of FS.readdir(path)) {
			if (name === '.' || name === '..')
				continue;
			const child = path + '/' + name;
			if (FS.isDir(FS.stat(child).mode)) {
				wipe(child);
				FS.rmdir(child);
			} else {
				FS.unlink(child);
			}
		}
	};
	wipe(Module.kipple_sd_root);
	FS.syncfs(false, function () {
		location.reload();
	});
};
