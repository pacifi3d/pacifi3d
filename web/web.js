/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

/* Keeps the player's ROMs in the browser's storage, and starts the game. */
'use strict';

const STORAGE = '/libsdl'; // where SDL saves things
const HOME = STORAGE + '/Pacifi3D';
const ROMS = HOME + '/roms';
const MAXSIZE = 16 * 1024 * 1024; // these are much smaller

const WELCOME = `Plays the original arcade game in 3D. The game isn't included:
    choose your own copy of its ROMs, such as puckman.zip.`.replace(/\s+/g, ' ');
const NOT_ENOUGH = `Those files don't have all the ROMs of a game that Pacifi3D knows.
    Some games also need puckman.zip, so choose both files together.`.replace(/\s+/g, ' ');

const find = (id) => document.getElementById(id);
let game;

function show(message, ready) {
    find('message').textContent = message;
    find('play').hidden = find('forget').hidden = !ready;
    find('choose').hidden = ready;
}

// true to read what the browser has kept, false to keep what there is now
function sync(read) {
    return new Promise((resolve, reject) => {
        game.FS.syncfs(read, (error) => (error ? reject(error) : resolve()));
    });
}

function removeRoms() {
    for (const name of game.FS.readdir(ROMS)) {
        if (name !== '.' && name !== '..') game.FS.unlink(`${ROMS}/${name}`);
    }
}

async function keep() {
    try {
        await sync(false);
        return '';
    } catch (error) {
        console.error(error);
        return " This browser couldn't keep them for next time.";
    }
}

async function chosen(files) {
    if (files.length === 0) return;
    removeRoms();
    for (const [number, file] of [...files].entries()) {
        if (file.size > MAXSIZE) continue;
        game.FS.writeFile(`${ROMS}/chosen${number}.zip`, new Uint8Array(await file.arrayBuffer()));
    }
    const ready = Boolean(game._web_has_roms());
    if (!ready) removeRoms();
    const problem = await keep();
    show(ready ? 'Ready to play.' + problem : NOT_ENOUGH, ready);
}

function play() {
    document.body.classList.add('playing');
    find('canvas').focus();
    // from a click, as browsers allow no sound before one
    game.callMain([]);
}

// Leave these to the browser, before SDL takes them. The game's own use of them is
// for testing, and for saving pictures
addEventListener('keydown', (event) => {
    if (event.key === 'F5' || event.key === 'F12') event.stopImmediatePropagation();
}, true);

async function start() {
    if (!document.createElement('canvas').getContext('webgl2')) {
        show('Pacifi3D needs WebGL 2, which this browser or computer does not have.', false);
        find('choose').hidden = true;
        return;
    }

    game = await createPacifi3D({canvas: find('canvas')});
    game.FS.mkdirTree(STORAGE);
    game.FS.mount(game.IDBFS, {autoPersist: true}, STORAGE);
    try {
        await sync(true);
    } catch (error) {
        console.error(error); // it still works, but only until the page is closed
    }
    game.FS.mkdirTree(ROMS);

    find('play').onclick = play;
    find('choose').onclick = () => find('files').click();
    find('files').onchange = (event) => chosen(event.target.files);
    find('forget').onclick = async () => {
        removeRoms();
        await keep();
        show(WELCOME, false);
    };
    const ready = Boolean(game._web_has_roms());
    show(ready ? 'Ready to play.' : WELCOME, ready);
}

start().catch((error) => {
    console.error(error);
    show(`Pacifi3D could not start.\n${error}`, false);
    find('choose').hidden = true;
});
