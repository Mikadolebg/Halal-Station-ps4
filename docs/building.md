# Building

`build/build.sh` on Linux, or `build\build.bat` on Windows (it goes through
WSL). The package ends up in `out/Halal-Station.pkg`.

The first build downloads the OpenOrbis toolchain, Mbed TLS, libwebp and the root
certificates. Their versions and checksums are in `build/pins.env`.

| | |
|---|---|
| `build.sh complete` | Build the complete edition too |
| `build.sh test [NAME]` | Run the tests on your computer, or `tests/test_NAME.c` alone |
| `build.sh render [NAME]` | Play `tools/render/*.txt` and draw the screens into `out/renders/` |

The complete edition carries the packages of the apps. `python tools/packages.py`
brings the last releases of those in the catalog into `data/packages/`. To put in
one of yours that isn't released, name it:
`python tools/packages.py my-app=path/to/My-app.pkg`.

`render` needs the console's fonts, which I can't include. Copy the ones
listed in `app/main.c` from `/preinst/common/font/` to `build/fonts/`.

## The code

- `store/shelf.c`: the apps, what the console has of them, what is asked for
- `store/scout.c`: the thread that asks what is new
- `store/porter.c`: the thread that brings the packages, checks them and has the
  console install them
- `store/installer_ps4.c`: the console's installer. Its libraries are looked for
  the first time an app is installed: the program names none the console may
  refuse it, so that it always starts
- `store/catalog.c`, `release.c`, `package.c`: what the catalog, GitHub and a
  package say
- `app/home.c`, `homes.c`: the apps, and how each theme lays them out
- `app/detail.c`, `mates.c`, `chooser.c`, `menu.c`: an app from close by, the
  companions, the themes, the settings
- `app/notice.c`, `dialog.c`: the windows that ask something
- `app/theme.c`, `ui.c`: what a theme is made of, and what the screens share
- `app/plates.c`: the backgrounds, and the way from one to the next
- `app/waves.c`: the one that moves by itself. The rest of the screen is taken off
  it once (`take_off()` in `app/screen.c`), and only the waves are drawn again
- `app/signs.c`: the letters that go with it, computed: there is no font of them
- `app/gallery.c`, `maker.c`, `sprite.c`, `cards.c`: the images, unpacked and put
  together by threads of their own, so that a frame only lays them down
- `app/ahead.c`: what may be shown next, drawn out of sight while nothing moves,
  so that nothing has to come once it is on the screen. `tests/test_moves.c`
  checks it, theme by theme, with images slower than the console's
- `app/paint.c`, `canvas.c`: the strokes, shared by five threads
- `app/font.c`, `faces.c`: the letters, the console's and those of the themes
- `app/qr.c`: the codes to scan
- `app/app.c`, `screen.c`: all of it together, without the console: what the
  controller does, what the screen shows, and the way from a view to the next
- `app/main.c`, `video.c`, `pad.c`: the console
- `update/`: later versions of Halal Station, from the list of their pieces
  (`manifest.c`) to the folder they are put in (`install.c`)
- `net/`: HTTPS, with Mbed TLS
- `common/`: files, texts, jailbreak, crash reports

The app logs to `/user/home/halal-station/app.log`. What the console said to each
installation is there, how long the images of the screen take, and how many had
something missing.

The package is of the category `gde` (`tools/make_sfo.py`), that of small apps: it
opens over a game, and can start another app.

## The pictures

What is in `art/` was made by the scripts of `tools/art/`:

- `pictures.py`: the backgrounds. The living room and the mountains are computed
  by the two programs beside it (`room/`, `summit/`), which need an NVIDIA card,
  CUDA and Visual Studio
- `fonts.py`: the letters of the themes, from free fonts (`art/FONTS.md`)
- `looks.py`: the small pictures of the themes, from the screens that
  `build/build.sh render themes` draws
- `icon.py`: the icon

`tools/shots.py` takes the pictures of the apps from their own projects, cloned
beside this one.

A new theme is a line in `app/theme.c`, a layout in `app/homes.c`, a background in
`app/plates.c`, and its name in `i18n/`. No word, button or card goes over a
picture of an app: it may show a page of the Quran.

## Releasing a version

1. Write its number in `VERSION`: three digits, as `0.9.3`. The system shows it
   as 0.93.
2. Run `python tools/catalog.py`, then `python tools/packages.py`, then
   `build.sh complete`.
3. Put the four files of `out/` on a GitHub release whose tag is `v0.9.3`, marked
   as the latest one: `Halal-Station.pkg`, `Halal-Station-Complete.pkg`,
   `Halal-Station.manifest`, the list of the version's pieces, and
   `Halal-Station.update`, the pieces themselves.

The consoles look at `releases/latest/download/Halal-Station.manifest`, then take
the pieces they lack from `releases/download/v0.9.3/Halal-Station.update`.
`python3 tools/update.py compare OLD NEW` tells how much an update from one
manifest to another downloads.

Only `eboot.bin`, `art.bin` and `catalog.bin` are updated that way. What belongs
to the package itself, its icon, its name on the home screen, the version the
system shows and the packages the complete edition carries, changes when someone
installs the package. When a version cannot be started by the packages people
already have, raise `PACKAGE` in `tools/update.py`: the app then asks them to
install the new package by hand.

To try an update before releasing it, serve a folder laid out as GitHub does
(`latest/download/Halal-Station.manifest`,
`download/v0.9.3/Halal-Station.update`) from a server that answers partial
requests, and write its address in `/user/home/halal-station/releases` on the
console.

The packaged program starts first, and has the console run the later one from
`/data/self/HalalStation.self`. What is installed is in
`/user/home/halal-station/versions`: a folder for each version, and `list`, which
names those that are whole. Deleting that folder brings back the package as it was
installed.

## Translating

Texts are in `i18n/` for the app and in `catalog/apps/*/` for what it says of the
others, one file per language. Correct them there. To add a language, copy
`en.json`, translate the values, and add your language to `i18n/languages.json`.

Keep `%d` and `%s` in the same order as in English. Keys ending in `_one` are for
a count of 1; leave them out if your language doesn't need them.
`python3 tools/i18n.py check` tells you what's missing.
