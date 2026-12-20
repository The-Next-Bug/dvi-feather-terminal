// The guide's version picker (bd lx7): on the site, which has every
// release's guide beside this one (docs/guide/gen/pages_site.py), a list of them
// in the menu bar, and a line above a page that is not the latest
// release's. Elsewhere (the guide in the ZIP, a local build) nothing.
(function () {
	'use strict';
	if (!/^https?:$/.test(location.protocol) || !document.currentScript) {
		return;
	}
	const guide = new URL('.', document.currentScript.src); // this version's directory
	const site = new URL('..', guide);
	const here = guide.pathname.slice(site.pathname.length, -1);
	const page = location.pathname.slice(guide.pathname.length);

	// The same page in another version, or its first where that has none.
	function go(path) {
		const there = new URL(path + '/', site);
		const same = new URL(page, there);
		fetch(same, {method: 'HEAD'}).then(function (r) {
			location.href = r.ok ? same.href + location.hash : there.href;
		}, function () {
			location.href = there.href;
		});
	}

	function picker(versions) {
		const bar = document.querySelector('.right-buttons');
		if (!bar) {
			return;
		}
		const select = document.createElement('select');
		select.setAttribute('aria-label', 'Version of the guide');
		select.style.margin = '0 8px';
		versions.forEach(function (v) {
			const option = document.createElement('option');
			option.value = v.path;
			option.textContent = v.name;
			option.selected = v.path === here;
			select.appendChild(option);
		});
		select.addEventListener('change', function () {
			go(select.value);
		});
		bar.insertBefore(select, bar.firstChild);
	}

	function notice(latest) {
		const main = document.querySelector('main');
		if (!main || here === 'latest' || here === latest) {
			return;
		}
		const p = document.createElement('p');
		p.style.cssText = 'border: 1px solid; border-radius: 4px; padding: 8px 12px;';
		p.textContent = here === 'latest-dev'
			? 'This is the guide of the version in development, which may differ from what you have. '
			: 'This is the guide of an older version, ' + here + '. ';
		const a = document.createElement('a');
		a.href = new URL('latest/', site).href;
		a.textContent = 'The latest release\'s (' + latest + ')';
		a.addEventListener('click', function (e) {
			e.preventDefault();
			go('latest');
		});
		p.appendChild(a);
		main.insertBefore(p, main.firstChild);
	}

	fetch(new URL('versions.json', site)).then(function (r) {
		return r.ok ? r.json() : null;
	}).then(function (all) {
		if (all && all.versions.some(function (v) { return v.path === here; })) {
			picker(all.versions);
			notice(all.latest);
		}
	}).catch(function () {}); // no list: the guide as it is
})();
