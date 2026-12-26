function (event, funcs) {
    // Moves the needles, makes the tubes glow, lets a click pick a voicing, and runs the cabinet list. mod-ui turns the
    // knobs and flips the levers by itself.
    var ticks = [[-20, -46.0], [-10, -35.5], [-7, -24.5], [-5, -14.0], [-3, -4.0], [0, 17.5], [1, 28.0], [2, 38.5], [3, 48.0]];    // [dB, degrees] of the marks on the dial
    var models = ["8x10 Cone", "8x10 Edge", "1x15 Vintage", "4x10 Horn", "Custom IR"];
    var custom = 4;      // the model that plays the loaded file
    var fileUri = 'urn:mod-cookbook:crypta#impulse';

    var icon = event.icon;
    var data = event.data;      // stays with this pedal between calls

    function angle(db) {
        var i = 1;
        while (i < ticks.length - 1 && db > ticks[i][0]) {
            i++;
        }
        var a = ticks[i - 1], b = ticks[i];
        var t = Math.max(0, Math.min(1, (db - a[0]) / (b[0] - a[0])));
        return a[1] + t * (b[1] - a[1]);
    }

    function point(dial, db) {
        icon.find('.crypta-meter' + dial + ' .crypta-needle').css('transform', 'rotate(' + angle(db).toFixed(1) + 'deg)');
    }

    // From idle at -40 dB to full at -3 dB. The level is the output needle's, so it comes for free.
    function glow(db) {
        var level = Math.max(0, Math.min(1, (db + 40) / 37));
        icon.find('.crypta-glow').css('opacity', (0.15 + 0.85 * Math.pow(level, 1.5)).toFixed(2));
    }

    function showCabinet() {
        var own = data.cabinet === custom;
        var name = own ? (data.file || 'No file yet') : models[data.cabinet];
        icon.find('.crypta-cabinet').attr('title', 'Cabinet: ' + name).find('span').text(name);
        icon.find('.crypta-cabinets').toggleClass('custom', own);
        icon.find('.crypta-choice').each(function () {
            jQuery(this).toggleClass('selected', parseInt(jQuery(this).attr('crypta-value')) === data.cabinet);
        });
    }

    function show(symbol, value) {
        if (symbol === 'inputLevel') {
            point('input', value);
        } else if (symbol === 'outputLevel') {
            point('output', value);
            glow(value);
        } else if (symbol === 'gateReduction') {
            point('gate', -value);          // rests at 0 and swings left
        } else if (symbol === 'compReduction') {
            point('comp', -value);
        } else if (symbol === 'cabinet') {
            data.cabinet = Math.round(value);
            showCabinet();
        }
    }

    function showFile(path) {
        var name = String(path || '').split(/[\\/]/).pop();
        var dot = name.lastIndexOf('.');
        data.file = dot > 0 ? name.slice(0, dot) : name;
        showCabinet();
    }

    function open(yes) {
        icon.find('.crypta-cabinets').toggleClass('open', yes);
    }

    function pickCabinet(model) {
        funcs.set_port_value('cabinet', model);
        funcs.set_port_value('irEnabled', 1);
        data.cabinet = model;
        showCabinet();
    }

    // A file picked here or in the plugin's settings. Folders open instead, and never get here.
    function pickFile() {
        var path = jQuery(this).attr('mod-parameter-value') || '';
        if (path.indexOf('://') < 0) {
            pickCabinet(custom);
            open(false);
        }
    }

    function start() {
        var i;
        data.cabinet = 0;
        data.file = '';
        point('gate', 0);
        point('comp', 0);
        for (i = 0; i < event.ports.length; i++) {
            show(event.ports[i].symbol, event.ports[i].value);
        }
        for (i = 0; i < (event.parameters || []).length; i++) {
            if (event.parameters[i].uri === fileUri) {
                showFile(event.parameters[i].value);
            }
        }

        icon.find('.crypta-zone').on('mousedown touchstart', function (press) {
            var zone = jQuery(this);
            press.preventDefault();
            press.stopPropagation();
            funcs.set_port_value(zone.attr('crypta-pick'), parseInt(zone.attr('crypta-value')));
        });

        // Presses and scrolling in the list mustn't drag or zoom the pedalboard.
        icon.find('.crypta-cabinet, .crypta-cabinets').on('mousedown touchstart wheel mousewheel DOMMouseScroll', function (press) {
            press.stopPropagation();
        });
        icon.find('.crypta-cabinet').on('click', function () {
            open(!icon.find('.crypta-cabinets').hasClass('open'));
        });
        icon.find('.crypta-choice').on('click', function () {
            pickCabinet(parseInt(jQuery(this).attr('crypta-value')));
            open(false);
        });
        icon.on('mousedown touchstart', function () {
            open(false);
        });
        icon.on('click', '.crypta-files [mod-role=enumeration-option]', pickFile);
        if (event.settings) {
            event.settings.on('click', '[mod-parameter-uri="' + fileUri + '"] [mod-role=enumeration-option]', pickFile);
        }
    }

    if (event.type === 'start') {
        start();
    } else if (event.type === 'change' && event.uri === fileUri) {
        showFile(event.value);
    } else if (event.type === 'change' && event.symbol) {
        show(event.symbol, event.value);
    }
}
