# Halal Station

All my Islamic apps for a jailbroken PS4, in one place. Choose one, and it is
downloaded and installed.

![An app being installed](docs/screenshots/home.png)

I had made an app to listen to the Quran, one to read it, one to learn how to
read Arabic. Each had its own page, its own package, its own versions to keep an
eye on. This one brings them together, and the next ones will come here too.

## What's in it

| | |
|---|---|
| [Quran](https://github.com/Mikadolebg/Quran-ps4) | Listen to the Quran: 389 recitations, which go on when you close the app |
| [Mushaf](https://github.com/Mikadolebg/Mushaf-ps4) | Read it on the 604 pages of a printed mushaf, with its tajweed colours |
| [Rules of Medinah](https://github.com/Mikadolebg/rules-of-medina-ps4) | Learn to read Arabic: choose a letter, hear it |

You can [see them all on the website](https://mikadolebg.github.io/Halal-Station-website/).

## Two editions

They are the same app. Take the one that suits your console, from the
[latest release](https://github.com/Mikadolebg/Halal-Station-ps4/releases/latest):

- **`Halal-Station.pkg`**, 8 MB. The apps come from their own releases on GitHub
  when you choose them.
- **`Halal-Station-Complete.pkg`**, 251 MB. The apps are inside, so nothing needs
  the internet. When there is a connection, it takes their latest versions all
  the same.

You need GoldHEN. Install the package with its Package Installer, then open Halal
Station. You can put one edition over the other: your settings stay.

## Around an app

□ shows more of an app: its pictures, what it does, what is new. △ installs
everything that is missing, one after the other, while you look around.

![Inside Mushaf](docs/screenshots/inside.png)

✕ installs it, opens it once it is there, or brings its new version. The bar under
its icon says how far it is.

You can open Halal Station while you play, without closing the game.

If the connection breaks, the download goes on from there the next time. A
package is checked against the SHA-256 GitHub gives before the console installs
it.

## On your phone

Some apps have a companion: a remote control, the same book on Android, a PDF.
Scan the code on the television.

![The companions, with a code to scan](docs/screenshots/phone.png)

## Nine themes

They change more than the colours: each has its own letters, its own layout and
its own way to go from an app to the next. They are in the third tab.

<table>
  <tr>
    <td width="50%"><img src="docs/screenshots/day.png" alt=""><br>Daylight</td>
    <td width="50%"><img src="docs/screenshots/cinema.png" alt=""><br>Cinema</td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/room.png" alt=""><br>Living room: the app on the television lights the room</td>
    <td><img src="docs/screenshots/paper.png" alt=""><br>Paper</td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/glass.png" alt=""><br>Glass</td>
    <td><img src="docs/screenshots/pixel.png" alt=""><br>8-bit</td>
  </tr>
  <tr>
    <td><img src="docs/screenshots/summit.png" alt=""><br>Summit: another hour of the day for each app</td>
    <td><img src="docs/screenshots/poster.png" alt=""><br>Poster</td>
  </tr>
  <tr>
    <td colspan="2"><img src="docs/screenshots/waves.png" alt=""><br>Waves: they move, and the letters are made of the buttons of the controller</td>
  </tr>
</table>

If you would rather have nothing move, turn Motion off in the settings.

## New versions

When it starts, Halal Station asks GitHub for its list of apps and their last
releases, and tells you if one you have is behind. The very first time, it asks
nothing: it only puts a mark on the icon. A new app shows up by itself, without
anything to install.

It also updates itself. It downloads the pieces that changed, usually less than
the whole package, then starts again. The installed package is never modified: if
a new version does not start, the one before comes back by itself. You can also
go back yourself: hold L1 and R1 while it starts.

![A new version is there](docs/screenshots/update.png)

You can turn both messages off. These requests to GitHub, and the downloads you
ask for, are the only times it goes online. It sends nothing about you.

## Languages

15 of them: English, French, German, Dutch, Spanish, Italian, Portuguese, Polish,
Turkish, Russian, Simplified and Traditional Chinese, Japanese, Korean and
Arabic. Most of the translations were made by AI and haven't been checked by a
native speaker. If something reads badly in yours, please open an issue.

## More

- [Add an app to the station](docs/catalog.md)
- [Build it, release it, translate it](docs/building.md)

## License

[GPLNC-1.0](LICENSE): the GPL-3.0 plus the
[No-Claude Clause](https://github.com/CodeOfMe/GPLNC).

It doesn't cover the work of others: libjbc, the Nix recipes in
`build/openorbis/oo_nixos/`, OpenOrbis, Mbed TLS, libwebp, Mozilla's
certificates, and what the pictures of the apps show.

## Thanks

- LightningMods' [PS4 Homebrew Store](https://github.com/LightningMods/PS4-Store)
  and [Itemzflow](https://github.com/LightningMods/Itemzflow), cy33hc's
  [ezRemote Client](https://github.com/cy33hc/ps4-ezremote-client) and flatz's
  [Remote Package Installer](https://github.com/flatz/ps4_remote_pkg_installer),
  which showed how an app can have the console install another
- [sleirsgoevy](https://github.com/sleirsgoevy/ps4-libjbc), for libjbc
- [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain),
  [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) and
  [libwebp](https://chromium.googlesource.com/webm/libwebp)
