# Adding an app to the station

The consoles read `catalog/catalog.json` from this repository each time Halal
Station starts. Change it, push, and every console has the new app the next
time. Halal Station itself doesn't need a new version.

You never write that file by hand. Each app has a folder in `catalog/apps/`, and
`tools/catalog.py` makes the rest.

## A new release of an app that is there already

Nothing to do: the consoles ask GitHub for the last release of each app. It has to
have a file whose name ends in `.pkg`, and a tag such as `v1.2` or `v0.9.3`: one
digit in each place, the way the console numbers its packages.

Running `python tools/catalog.py` and pushing is still a good idea now and then.
The catalog also remembers the last release it saw, for the consoles GitHub does
not answer (it takes 60 questions an hour from each address).

## A new app

1. Make a folder in `catalog/apps/`, named in small letters: `my-app/`.
2. Put `app.json` in it:

   ```json
   {
     "title_id": "ABCD00001",
     "repo": "Mikadolebg/my-app-ps4",
     "name": "My app",
     "arabic": "تطبيقي",
     "color": "#e2b04a",
     "screens": ["first", "second"],
     "companions": [
       {"id": "phone", "name": "My app", "kind": "android", "image": "phone", "url": "https://github.com/Mikadolebg/my-app/releases/latest"}
     ]
   }
   ```

   | | |
   |---|---|
   | `title_id` | That of the package. One with another title ID is refused |
   | `repo` | Where its releases are |
   | `color` | The light behind it, in the themes that have one |
   | `screens` | The pictures shown inside, 8 at most, in that order |
   | `companions` | 4 at most. `kind` is `android`, `web` or `pdf`; the code to scan leads to `url` |
   | `later` | If the app updates itself as this one does: the folder of its versions, `/user/home/my-app/versions` |
   | `coming` | `true` announces an app that has no release yet |

3. Add the pictures, all in WebP: `icon.webp`, 512 × 512, the icon of its package
   as it is, and `screens/first.webp`, 1280 × 720. The pictures of companions are
   540 × 960.
4. Write its texts in `en.json`, and in the other languages if you can, on the
   model of `catalog/apps/quran/`. What a language lacks shows in English.
   `python tools/catalog.py check` tells you what is missing.
5. Run `python tools/catalog.py`, look at the result with
   `build/build.sh render home`, then push.

The packages people install from then on should have it too: they carry the
catalog of the day they were built. [Release a version](building.md#releasing-a-version)
when you feel like it.

## Trying it before pushing

Serve the `catalog/` folder from your computer, and write its address, such as
`http://192.168.0.10:8000`, in `/user/home/halal-station/source` on the console.
