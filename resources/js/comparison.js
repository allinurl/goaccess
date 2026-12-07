/**
 *    ______      ___
 *   / ____/___  /   | _____________  __________
 *  / / __/ __ \/ /| |/ ___/ ___/ _ \/ ___/ ___/
 * / /_/ / /_/ / ___ / /__/ /__/  __(__  |__  )
 * \____/\____/_/  |_\___/\___/\___/____/____/
 *
 * The MIT License (MIT)
 * Copyright (c) 2009-2026 Gerardo Orellana <hello @ goaccess.io>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

(function () {
'use strict';

GoAccess.Comparison = {
	// Fixed SVG coordinates keep the chart independent of card size and resize events.
	width: 240,
	height: 56,
	padding: 3,
	// Keep inspection markers small and tooltips clear of cards and viewport edges.
	markerRadius: 2.5,
	tooltipGap: 8,
	// Match the terminal's preferred directions; other metrics stay neutral.
	preferences: {valid_requests: 1, unique_visitors: 1, unique_referrers: 1, http_errors: -1, http_error_rate: -1, unique_not_found: -1},

	// Ratios reuse summed counters; no additional identity sets are retained.
	ratios: {
		average_response_size: {numerator: 'bandwidth', scale: 1},
		http_error_rate: {numerator: 'http_errors', scale: 100}
	},

	/* Format missing observations explicitly instead of treating them as zero. */
	formatValue: function (value, type) {
		if (value === null || value === undefined)
			return '–';
		if (type === 'percent')
			return value.toLocaleString(undefined, {minimumFractionDigits: 2, maximumFractionDigits: 2}) + '%';

		return GoAccess.Util.fmtValue(value, type);
	},

	/* Compute report or window ratios from their totals, never from averaged samples. */
	deriveValues: function (values) {
		var derived = Object.assign({}, values);

		Object.keys(this.ratios).forEach(function (key) {
			var ratio = this.ratios[key];
			if (values[ratio.numerator] === undefined || values.analyzed_requests === undefined)
				return;

			derived[key] = values.analyzed_requests ? values[ratio.numerator] / values.analyzed_requests * ratio.scale : null;
		}.bind(this));

		return derived;
	},

	/* Derive aligned sample ratios, preserving gaps for intervals with no requests. */
	deriveWindow: function (selected) {
		var derived = Object.assign({}, selected);

		derived.current = this.deriveValues(selected.current);
		derived.previous = this.deriveValues(selected.previous);
		derived.series = Object.assign({}, selected.series);

		Object.keys(this.ratios).forEach(function (key) {
			var ratio = this.ratios[key];
			var numerator = selected.series[ratio.numerator];
			var denominator = selected.series.analyzed_requests;
			if (!numerator || !denominator)
				return;

			derived.series[key] = {};

			['current', 'previous'].forEach(function (period) {
				derived.series[key][period] = numerator[period].map(function (value, index) {
					var count = denominator[period][index];

					return count ? value / count * ratio.scale : null;
				});
			});
		}.bind(this));

		return derived;
	},

	period: function (start, end) {
		return start + (start !== end ? ' – ' + end : '');
	},

	selectedWindow: function (data) {
		var saved = GoAccess.getPrefs().compareWindow;
		var id = typeof saved === 'string' ? saved : data.default_window;

		return data.windows.find(function (item) {
			return item.id === id;
		}) || data.windows.find(function (item) {
			return item.id === data.default_window;
		}) || data.windows[0];
	},

	change: function (current, previous, key) {
		if (current === null || previous === null)
			return '–';
		if (key === 'http_error_rate') {
			var difference = Math.abs(current - previous);

			return (current === previous ? '→ ' : current > previous ? '↑ ' : '↓ ') +
				(difference && difference < 0.01 ? '<0.01' : difference.toFixed(2)) + ' pp';
		}

		if (!previous && current)
			return GoAccess.i18n.compare_no_baseline_short;
		if (current === previous)
			return '→ 0.0%';

		var percent = Math.abs((current - previous) / previous * 100);

		// Very small changes still have a direction, but must not display as zero.
		return (current > previous ? '↑ ' : '↓ ') + (percent < 0.1 ? '<0.1' : percent.toFixed(1)) + '%';
	},

	/* Return the semantic badge style, keeping missing baselines and unchanged counts neutral. */
	changeClass: function (key, current, previous) {
		if (current === null || previous === null || (!previous && key !== 'http_error_rate') ||
			current === previous || !this.preferences[key])
			return 'comparison-neutral';

		return (current > previous ? 1 : -1) === this.preferences[key] ? 'comparison-positive' : 'comparison-negative';
	},

	/* Select a retained window without replacing the focused control. */
	selectWindow: function (option) {
		GoAccess.AppPrefs.compareWindow = option.getAttribute('data-window');
		GoAccess.setPrefs();
		GoAccess.OverallStats.initialize();
	},

	/* Move within the segmented radio group using the standard arrow keys. */
	windowKeydown: function (event) {
		var options = Array.prototype.slice.call(event.currentTarget.querySelectorAll('[data-window]'));
		var index = options.indexOf(event.target);

		if (index < 0 || ['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown', 'Home', 'End'].indexOf(event.key) === -1)
			return;

		event.preventDefault();

		if (event.key === 'Home')
			index = 0;
		else if (event.key === 'End')
			index = options.length - 1;
		else
			index = (index + (event.key === 'ArrowLeft' || event.key === 'ArrowUp' ? -1 : 1) + options.length) % options.length;

		options[index].focus();
		this.selectWindow(options[index]);
	},

	/* Build the retained-window controls once so live updates preserve focus. */
	createControls: function (container, data) {
		var label = document.createElement('span');
		var windows = document.createElement('div');

		label.id = 'comparison-label';
		label.textContent = GoAccess.i18n.compare;
		windows.id = 'comparison-window';
		windows.setAttribute('role', 'radiogroup');
		windows.setAttribute('aria-labelledby', label.id);
		windows.title = GoAccess.i18n.compare_history_note;

		data.windows.forEach(function (window) {
			var option = document.createElement('button');

			option.type = 'button';
			option.setAttribute('role', 'radio');
			option.setAttribute('data-window', window.id);
			option.setAttribute('aria-label', GoAccess.i18n['compare_' + window.id]);
			option.textContent = window.id === 'off' ? GoAccess.i18n.compare_off : window.id;
			windows.appendChild(option);
		});

		windows.addEventListener('click', function (event) {
			var option = event.target.closest('[data-window]');
			if (option)
				this.selectWindow(option);
		}.bind(this));
		windows.addEventListener('keydown', this.windowKeydown.bind(this));
		container.appendChild(label);
		container.appendChild(windows);

	},

	/* Shorten calendar intervals while retaining complete boundaries in the title. */
	windowPeriod: function (start, end) {
		var date = function (value) {
			return new Date(this.boundaryTime(value)).toLocaleDateString(undefined, {
				day: 'numeric', month: 'short', timeZone: 'UTC'
			});
		}.bind(this);
		var from = date(start), to = date(end);

		if (start.indexOf(' ') >= 0) {
			from += ' ' + start.slice(11);
			to = (start.slice(0, 10) === end.slice(0, 10) ? '' : to + ' ') + end.slice(11);
		}

		return from + (start === end ? '' : '–' + to);
	},

	/* Describe the sample width using the browser's localized time units. */
	intervalLabel: function (selected) {
		var minutes = selected.interval_minutes;
		var hours = minutes % 60 === 0;
		var duration = new Intl.NumberFormat(undefined, {
			style: 'unit', unit: hours ? 'hour' : 'minute', unitDisplay: 'long'
		}).format(hours ? minutes / 60 : minutes);

		return GoAccess.i18n.compare_interval.replace('%s', duration);
	},

	/* Update the selected segment and dates without rebuilding the controls. */
	renderControls: function (container, data, selected) {
		if (!container.querySelector('#comparison-window'))
			this.createControls(container, data);

		var range = document.querySelector('#overall .comparison-range');
		var detail = document.querySelector('#overall .comparison-detail');

		Array.prototype.forEach.call(container.querySelectorAll('[data-window]'), function (option) {
			var checked = option.getAttribute('data-window') === selected.id;

			option.setAttribute('aria-checked', String(checked));
			option.tabIndex = checked ? 0 : -1;
		});

		range.textContent = '';
		detail.textContent = '';
		range.removeAttribute('title');

		if (selected.id === 'off')
			return;

		if (selected.current_end) {
			range.textContent = selected.id + ' = ' + this.windowPeriod(selected.current_start, selected.current_end) +
				' ' + GoAccess.i18n.compare_vs + ' ' + this.windowPeriod(selected.previous_start, selected.previous_end);
			range.title = this.period(selected.current_start, selected.current_end) +
				' ' + GoAccess.i18n.compare_vs + ' ' + this.period(selected.previous_start, selected.previous_end);
		}

		if (!selected.available)
			range.textContent = GoAccess.i18n.compare_unavailable + (range.textContent ? '. ' + range.textContent : '');
		if (selected.available) {
			detail.textContent = this.intervalLabel(selected) + '. ' + GoAccess.i18n.compare_completed_note;
			if (selected.live_points)
				detail.textContent += ' ' + GoAccess.i18n[selected.id.endsWith('h') ? 'compare_live_hour' : 'compare_live_day'];
		}
	},

	/* Return a sample coordinate on the common scale; missing samples retain only their x position. */
	point: function (values, index, maximum) {
		return {
			x: this.padding + index * (this.width - 2 * this.padding) / Math.max(values.length - 1, 1),
			y: this.height - this.padding - (values[index] || 0) / maximum * (this.height - 2 * this.padding)
		};
	},

	/* Build separate line or area segments so empty ratio intervals remain visible gaps. */
	seriesPath: function (values, maximum, area) {
		var path = '', last = null;

		values.forEach(function (value, index) {
			if (value === null) {
				if (last && area)
					path += 'L' + last.x + ',' + this.height + 'Z';

				last = null;
				return;
			}

			var point = this.point(values, index, maximum);

			if (!last)
				path += area ? 'M' + point.x + ',' + this.height + 'L' : 'M';
			else
				path += 'L';

			path += point.x + ',' + point.y;
			last = point;
		}.bind(this));

		if (last && area)
			path += 'L' + last.x + ',' + this.height + 'Z';

		return path;
	},

	/* Add a shared vertical fade for both areas in this chart. */
	renderGradient: function (svg, id) {
		var defs = document.createElementNS(svg.namespaceURI, 'defs');
		var gradient = document.createElementNS(svg.namespaceURI, 'linearGradient');

		gradient.id = id;
		gradient.setAttribute('gradientUnits', 'userSpaceOnUse');
		gradient.setAttribute('x1', 0);
		gradient.setAttribute('x2', 0);
		gradient.setAttribute('y1', this.padding);
		gradient.setAttribute('y2', this.height);

		[0, 1].forEach(function (offset) {
			var stop = document.createElementNS(svg.namespaceURI, 'stop');

			stop.setAttribute('offset', offset);
			stop.setAttribute('stop-color', 'currentColor');
			stop.setAttribute('stop-opacity', 1 - offset);
			gradient.appendChild(stop);
		});

		defs.appendChild(gradient);
		svg.appendChild(defs);
	},

	/* Close a series against the card bottom and fill it with the chart gradient. */
	renderArea: function (svg, path, gradient, previous) {
		var area = document.createElementNS(svg.namespaceURI, 'path');

		area.setAttribute('d', path);
		area.setAttribute('class', 'comparison-area' + (previous ? ' comparison-area-previous' : ''));
		area.setAttribute('fill', 'url(#' + gradient + ')');
		svg.appendChild(area);
	},

	/* Hide the shared tooltip and return the inspected card to its normal state. */
	hideTooltip: function () {
		var tooltip = document.getElementById('comparison-tooltip');
		var card = document.querySelector('#overall .comparison-active');

		if (tooltip)
			tooltip.hidden = true;
		if (!card)
			return;

		card.classList.remove('comparison-active');
		card.removeAttribute('aria-describedby');
	},

	/* Create the shared tooltip lazily; return its element for inspection updates. */
	tooltip: function () {
		var tooltip = document.getElementById('comparison-tooltip');
		if (tooltip)
			return tooltip;

		tooltip = document.createElement('aside');
		tooltip.id = 'comparison-tooltip';
		tooltip.className = 'chart-tooltip comparison-tooltip';
		tooltip.setAttribute('role', 'tooltip');
		tooltip.setAttribute('aria-live', 'polite');
		tooltip.hidden = true;
		tooltip.innerHTML = '<strong class="comparison-tooltip-heading"></strong>';

		['current', 'previous'].forEach(function (period) {
			var row = document.createElement('div');

			row.className = 'comparison-sample comparison-sample-' + period;
			row.innerHTML = '<span class="comparison-sample-label"></span><b class="comparison-sample-value"></b>' +
				'<small class="comparison-sample-time"></small>';
			tooltip.appendChild(row);
		});

		document.getElementById('overall').appendChild(tooltip);
		return tooltip;
	},

	/* Parse a report boundary as calendar time, without applying the browser timezone.
	 * Returns milliseconds on success, or NaN for an invalid boundary. */
	boundaryTime: function (value) {
		return Date.parse(value.indexOf(' ') < 0 ? value + 'T00:00:00Z' : value.replace(' ', 'T') + ':00Z');
	},

	/* Format a sample's start and exclusive end using the report's calendar times.
	 * Returns the labeled interval for a valid window and sample index. */
	samplePeriod: function (selected, period, index) {
		var current = this.boundaryTime(selected.current_start);
		var previous = this.boundaryTime(selected.previous_start);
		var step = selected.interval_minutes * 60 * 1000;
		var start = (period === 'current' ? current : previous) + index * step;
		var from = new Date(start).toISOString().slice(0, 16).replace('T', ' ');
		var to = new Date(start + step).toISOString().slice(0, 16).replace('T', ' ');

		return from + ' – ' + (from.slice(0, 10) === to.slice(0, 10) ? to.slice(11) : to);
	},

	/* Place the tooltip below the card, or above it when the viewport is short. */
	positionTooltip: function (tooltip, card, svg, point) {
		var gap = this.tooltipGap;
		var bounds = card.getBoundingClientRect(), chart = svg.getBoundingClientRect();
		var box = tooltip.getBoundingClientRect();
		var left = chart.left + point.x / this.width * chart.width - box.width / 2;
		var top = bounds.bottom + gap;

		if (top + box.height > window.innerHeight - gap)
			top = bounds.top - box.height - gap;

		tooltip.style.left = Math.max(gap, Math.min(left, window.innerWidth - box.width - gap)) + 'px';
		tooltip.style.top = Math.max(gap, top) + 'px';
	},

	/* Highlight one aligned sample and show both periods' values and time ranges. */
	showSample: function (card, selected, key, index) {
		var series = selected.series[key];
		var svg = card.querySelector('.comparison-chart');
		var tooltip = this.tooltip();
		var ui = GoAccess.getPanelUI('general').items[key];
		var maximum = Number(card.dataset.comparisonMaximum);
		var current = this.point(series.current, index, maximum);
		var guide = svg.querySelector('.comparison-guide');

		if (!card.classList.contains('comparison-active'))
			this.hideTooltip();
		card.dataset.comparisonIndex = index;
		card.classList.add('comparison-active');
		card.setAttribute('aria-describedby', tooltip.id);
		tooltip.querySelector('.comparison-tooltip-heading').textContent = ui.label;
		guide.setAttribute('x1', current.x);
		guide.setAttribute('x2', current.x);

		['current', 'previous'].forEach(function (period) {
			var point = this.point(series[period], index, maximum);
			var marker = svg.querySelector('.comparison-marker-' + period);
			var row = tooltip.querySelector('.comparison-sample-' + period);
			var label = GoAccess.i18n['compare_' + period + '_interval'];
			var partial = period === 'current' && selected.live_points && index === series.current.length - 1;

			marker.style.display = series[period][index] === null ? 'none' : '';
			marker.setAttribute('cx', point.x);
			marker.setAttribute('cy', point.y);
			row.querySelector('.comparison-sample-label').textContent = label +
				(partial ? ' (' + GoAccess.i18n.compare_in_progress + ')' : '');
			row.querySelector('.comparison-sample-value').textContent = this.formatValue(series[period][index], ui.dataType);
			row.querySelector('.comparison-sample-time').textContent = this.samplePeriod(selected, period, index);
		}.bind(this));

		tooltip.hidden = false;
		this.positionTooltip(tooltip, card, svg, current);
	},

	/* Show the nearest sample to the pointer without allocating per-sample elements. */
	inspectPointer: function (card, selected, key, event) {
		var bounds = card.querySelector('.comparison-chart').getBoundingClientRect();
		var count = selected.series[key].current.length;
		var x = (event.clientX - bounds.left) / bounds.width * this.width;
		var index = Math.round((x - this.padding) / (this.width - 2 * this.padding) * (count - 1));

		index = Math.max(0, Math.min(count - 1, index));
		if (card.classList.contains('comparison-active') && Number(card.dataset.comparisonIndex) === index)
			return;

		this.showSample(card, selected, key, index);
	},

	/* Move the inspected sample with the keyboard while leaving page scrolling intact. */
	inspectKey: function (card, selected, key, event) {
		var last = selected.series[key].current.length - 1;
		var index = Number(card.dataset.comparisonIndex);

		if (['ArrowLeft', 'ArrowRight', 'Home', 'End'].indexOf(event.key) === -1)
			return;

		event.preventDefault();
		if (event.key === 'Home')
			index = 0;
		else if (event.key === 'End')
			index = last;
		else
			index += event.key === 'ArrowLeft' ? -1 : 1;

		this.showSample(card, selected, key, Math.max(0, Math.min(last, index)));
	},

	/* Add one guide and two reusable markers for chart inspection. */
	renderCursor: function (svg) {
		var cursor = document.createElementNS(svg.namespaceURI, 'g');
		var guide = document.createElementNS(svg.namespaceURI, 'line');

		cursor.setAttribute('class', 'comparison-cursor');
		guide.setAttribute('class', 'comparison-guide');
		guide.setAttribute('y1', this.padding);
		guide.setAttribute('y2', this.height - this.padding);
		guide.setAttribute('vector-effect', 'non-scaling-stroke');
		cursor.appendChild(guide);

		['previous', 'current'].forEach(function (period) {
			var marker = document.createElementNS(svg.namespaceURI, 'circle');

			marker.setAttribute('class', 'comparison-marker-' + period);
			marker.setAttribute('r', this.markerRadius);
			marker.setAttribute('vector-effect', 'non-scaling-stroke');
			cursor.appendChild(marker);
		}.bind(this));

		svg.appendChild(cursor);
	},

	/* Replace inspection handlers so retained cards always read the latest samples. */
	bindChart: function (card, selected, key) {
		var last = selected.series[key].current.length - 1;
		var index = Number(card.dataset.comparisonIndex);
		var count = Number(card.dataset.comparisonCount);

		card.tabIndex = 0;
		// An inspected live endpoint follows the newest sample as intervals advance.
		card.dataset.comparisonIndex = !count || index === count - 1 ? last : Math.min(index, last);
		card.dataset.comparisonCount = last + 1;
		card.dataset.comparisonKey = key;
		card.setAttribute('role', 'group');
		card.onpointermove = function (event) {
			if (event.pointerType !== 'touch')
				this.inspectPointer(card, selected, key, event);
		}.bind(this);
		card.onpointerup = function (event) {
			if (event.pointerType === 'touch')
				this.inspectPointer(card, selected, key, event);
		}.bind(this);
		card.onpointerleave = function (event) {
			if (event.pointerType !== 'touch')
				this.hideTooltip();
		}.bind(this);
		card.onpointercancel = this.hideTooltip.bind(this);
		card.onfocus = function () {
			this.showSample(card, selected, key, Number(card.dataset.comparisonIndex));
		}.bind(this);
		card.onblur = this.hideTooltip.bind(this);
		card.onkeydown = this.inspectKey.bind(this, card, selected, key);
	},

	/* Remove inspection state when a metric no longer has a comparison series. */
	clearChart: function (card) {
		var svg = card.querySelector('.comparison-chart');

		if (card.classList.contains('comparison-active'))
			this.hideTooltip();
		if (document.activeElement === card)
			card.blur();
		if (svg)
			svg.remove();
		card.classList.remove('has-comparison-chart');
		['tabindex', 'role', 'aria-label', 'aria-describedby'].forEach(function (name) {
			card.removeAttribute(name);
		});
		['comparisonKey', 'comparisonIndex', 'comparisonCount', 'comparisonMaximum'].forEach(function (name) {
			delete card.dataset[name];
		});
		['pointermove', 'pointerup', 'pointerleave', 'pointercancel', 'focus', 'blur', 'keydown'].forEach(function (name) {
			card['on' + name] = null;
		});
	},

	/* Create the chart structure once and return its SVG for subsequent updates. */
	createChart: function (card, key) {
		var svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
		var gradient = 'comparison-gradient-' + key;
		var live = document.createElementNS(svg.namespaceURI, 'circle');

		svg.setAttribute('viewBox', '0 0 ' + this.width + ' ' + this.height);
		svg.setAttribute('preserveAspectRatio', 'none');
		svg.setAttribute('class', 'comparison-chart');
		svg.setAttribute('aria-hidden', 'true');

		this.renderGradient(svg, gradient);

		// Draw both fills before either line so the previous outline stays visible.
		[true, false].forEach(function (previous) {
			this.renderArea(svg, '', gradient, previous);
		}.bind(this));

		['previous', 'current'].forEach(function (period) {
			var line = document.createElementNS(svg.namespaceURI, 'path');

			line.setAttribute('class', 'comparison-' + period);
			line.setAttribute('vector-effect', 'non-scaling-stroke');
			svg.appendChild(line);
		}.bind(this));

		live.setAttribute('class', 'comparison-live');
		live.setAttribute('r', this.markerRadius);
		live.setAttribute('vector-effect', 'non-scaling-stroke');
		svg.appendChild(live);
		this.renderCursor(svg);
		card.appendChild(svg);
		return svg;
	},

	/* Refresh chart paths and any inspected sample without replacing the hover target. */
	renderChart: function (card, selected, key, distinct) {
		var series = selected.series[key];
		var svg = null, maximum = 0;
		var live = null, point = null;

		if (!series) {
			this.clearChart(card);
			return;
		}

		svg = card.querySelector('.comparison-chart') || this.createChart(card, key);
		maximum = Math.max.apply(null, series.current.concat(series.previous)) || 1;
		card.setAttribute('aria-label', GoAccess.getPanelUI('general').items[key].label + '. ' +
			GoAccess.i18n[distinct ? 'compare_distinct_legend' : 'compare_legend'] + '. ' + GoAccess.i18n.compare_inspect);
		card.classList.add('has-comparison-chart');
		card.dataset.comparisonMaximum = maximum;
		live = svg.querySelector('.comparison-live');
		point = this.point(series.current, series.current.length - 1, maximum);
		live.style.display = selected.live_points && series.current[series.current.length - 1] !== null ? '' : 'none';
		live.setAttribute('cx', point.x);
		live.setAttribute('cy', point.y);

		['previous', 'current'].forEach(function (period) {
			var area = svg.querySelector(period === 'previous' ? '.comparison-area-previous' : '.comparison-area:not(.comparison-area-previous)');

			area.setAttribute('d', this.seriesPath(series[period], maximum, true));
			svg.querySelector('.comparison-' + period).setAttribute('d', this.seriesPath(series[period], maximum, false));
		}.bind(this));

		this.bindChart(card, selected, key);
		if (card.classList.contains('comparison-active'))
			this.showSample(card, selected, key, Number(card.dataset.comparisonIndex));
	},

	missingChartNote: function (selected, key) {
		if (selected.series[key])
			return '';
		if (key === 'total_requests')
			return GoAccess.i18n.compare_total_note;
		if (key === 'failed_requests')
			return GoAccess.i18n.compare_failed_note;

		return '';
	},

	explainMissingCharts: function (selected) {
		var values = document.querySelectorAll('#overall li > div > span[id]');

		Array.prototype.forEach.call(values, function (value) {
			var reason = this.missingChartNote(selected, value.id);
			if (!reason)
				return;

			var card = value.parentNode;
			var note = card.querySelector('.comparison-value');

			card.title = reason;

			if (note)
				note.title += '. ' + reason;
		}.bind(this));
	},

	/* Create the comparison totals once and return their container. */
	createMetricNote: function (card) {
		var note = document.createElement('small');

		note.className = 'comparison-value';
		['period', 'count', 'change'].forEach(function (name) {
			var value = document.createElement('span');

			value.className = 'comparison-' + name;
			note.appendChild(value);
		});
		card.appendChild(note);
		return note;
	},

	renderMetric: function (data, selected, key) {
		var value = document.getElementById(key);
		if (!value)
			return;

		var card = value.parentNode;
		var note = card.querySelector('.comparison-value') || this.createMetricNote(card);
		var period = note.querySelector('.comparison-period');
		var count = note.querySelector('.comparison-count');
		var change = note.querySelector('.comparison-change');
		var type = GoAccess.getPanelUI('general').items[key].dataType;
		var current = selected.current[key], previous = selected.previous[key];
		var currentText = this.formatValue(current, type);
		var previousText = this.formatValue(previous, type);
		var distinct = data.distinct_metrics.indexOf(key) !== -1;

		card.removeAttribute('title');
		change.removeAttribute('title');
		period.textContent = selected.id;
		count.textContent = currentText;
		change.className = 'comparison-change ' + this.changeClass(key, current, previous);
		change.textContent = this.change(current, previous, key);

		note.title = GoAccess.i18n.compare_current + ' (' + GoAccess.i18n['compare_' + selected.id] + '): ' + currentText + '; ' +
			GoAccess.i18n.compare_previous + ': ' + previousText;

		if (key === 'unique_visitors')
			note.title += '. ' + GoAccess.i18n.compare_visitors_window;
		if (distinct)
			note.title += '. ' + GoAccess.i18n.compare_distinct_note;
		if (!previous && current && key !== 'http_error_rate')
			change.title = GoAccess.i18n.compare_no_baseline;

		this.renderChart(card, selected, key, distinct);
	},

	/* Clear comparison details that are unavailable in the selected window. */
	clearMetrics: function (selected) {
		var values = document.querySelectorAll('#overall .overall-card-total');

		Array.prototype.forEach.call(values, function (value) {
			var card = value.parentNode, note = card.querySelector('.comparison-value');

			if (selected && selected.id !== 'off' && selected.available && selected.current.hasOwnProperty(value.id))
				return;

			this.clearChart(card);
			card.removeAttribute('title');
			if (note)
				note.remove();
		}.bind(this));
	},

	render: function (data) {
		var container = document.getElementById('overall-comparison');
		var selected = data && data.max_window !== 'off' ? this.selectedWindow(data) : null;
		if (!container)
			return;

		selected = selected && selected.available ? this.deriveWindow(selected) : selected;
		this.clearMetrics(selected);
		document.getElementById('overall').classList.toggle('overall-totals', !selected || selected.id === 'off');
		container.hidden = !selected;
		document.querySelector('#overall .comparison-range').hidden = container.hidden;
		document.querySelector('#overall .comparison-detail').hidden = container.hidden;

		if (container.hidden)
			return;

		this.renderControls(container, data, selected);

		if (selected.id === 'off' || !selected.available)
			return;

		Object.keys(selected.current).forEach(function (key) {
			this.renderMetric(data, selected, key);
		}.bind(this));

		this.explainMissingCharts(selected);
	},

	/* Register dismissal once, without retaining cards replaced by live updates. */
	events: function () {
		document.addEventListener('pointerdown', function (event) {
			if (!event.target.closest('.has-comparison-chart'))
				this.hideTooltip();
		}.bind(this));

		document.addEventListener('keydown', function (event) {
			if (event.key === 'Escape')
				this.hideTooltip();
		}.bind(this));
		document.addEventListener('scroll', this.hideTooltip.bind(this), true);
		window.addEventListener('resize', this.hideTooltip.bind(this));
	}
};

GoAccess.Comparison.events();
}());
