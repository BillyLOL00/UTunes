# UTunes

A standalone SoundCloud client for the Nintendo Wii U, written in C++17 against
devkitPPC + WUT and shipped as a standard `.wuhb` bundle for the Aroma
environment.

## Features

- Native Wii U internet check (`nn::ac`) with a readable offline error screen.
- libcurl + mbedTLS HTTPS with a bundled Mozilla root store, so TLS handshakes
  with `api-v2.soundcloud.com` succeed on real hardware.
- Persistent OAuth token login: the `oauth_token` is typed once with the Wii U
  software keyboard (`nn::swkbd`) and stored in `sd:/wiiu/apps/UTunes/auth.json`.
  A public `client_id` is discovered from the SoundCloud web player on first run
  and cached alongside the token.
- Profile, liked tracks, playlists and track search via API v2, parsed with
  jansson.
- Progressive MP3 streaming: one worker thread pulls the stream through libcurl
  into a thread-safe byte ring, a second thread decodes with mpg123 and feeds an
  `SDL_AudioStream` that SDL2_mixer plays through `Mix_HookMusic`. Play/pause,
  skip, seek and volume are all wired up.
- One UI, two screens. A toggle swaps both the interface and the audio routing
  between **TV mode** (1280x720, TV speakers) and **GamePad mode** (854x480,
  GamePad speakers / headphone jack); the inactive screen shows a single
  centered notice.

## Requirements

- devkitPro with `devkitPPC`, `wut`, and the Wii U portlibs:
  `ppc-sdl2`, `ppc-sdl2_mixer`, `ppc-mpg123`, `ppc-curl`, `ppc-mbedtls`,
  `ppc-jansson`.
- `make`, plus `curl` (or `wget`) once, to download the CA bundle.

## Build

```sh
export DEVKITPRO=/opt/devkitpro

make ca-bundle     # one-off: romfs/ca-bundle.crt (also done automatically in CI)
make -j$(nproc)    # produces UTunes.wuhb
```

Copy `UTunes.wuhb` to `sd:/wiiu/apps/` and start it from the Wii U Menu or the
Aroma Homebrew Launcher.

`make ca-bundle` is only a convenience; the CA bundle is not committed, and
`romfs/ca-bundle.crt` is packed into the bundle's content partition, which the
app reads as `romfs:/ca-bundle.crt`.

## SD card layout

```
sd:/wiiu/apps/UTunes.wuhb          the bundle
sd:/wiiu/apps/UTunes/auth.json     written on first successful login:
                                     client_id, oauth_token, username, user_id
sd:/wiiu/apps/UTunes/utunes.log    verbose log, also mirrored to the OSReport
                                     console (visible in a log server / Cemu)
```

`auth.json` is plain text and contains a live OAuth token; delete the file to
sign out.

## Controls

Works with the Wii U GamePad, a Wii U Pro Controller and a Wii Remote (held
on its side or with a Classic Controller attached). Touch input is available on
the GamePad screen whenever the UI is displayed there.

| Input | Action |
| --- | --- |
| D-pad / stick Up, Down | Move the selection (hold to repeat) |
| D-pad / stick Left, Right | Previous / next tab |
| A (Wii Remote 2) | Open the selected playlist or play the selected track |
| B (Wii Remote 1) | Leave a playlist / quit from the offline or login screen |
| X | Play or pause |
| Y | Swap between GamePad mode and TV mode |
| L / R | Previous / next track in the queue |
| ZL / ZR (Wii Remote Z / C) | Volume down / up |
| Minus | Open the search keyboard |
| Plus | Quit |
| Tap | Tabs, search box, list rows, transport buttons, volume, seek bar |

Tapping the search box or pressing Minus opens the system keyboard; typing a
query and confirming runs `/search/tracks`. On the login screen, A or a tap
opens the keyboard so the OAuth token can be pasted.

## How the two screens are handled

SDL2's Wii U video driver mirrors a single texture to both displays, which
cannot satisfy "UI on one screen, notice on the other". UTunes therefore drives
GX2 through WHBGfx directly: two `GX2Texture`s (one per screen) are used as
software canvases, and each frame a full-screen textured quad is drawn into the
TV and GamePad render targets separately.

Audio routing uses the AX device volume, so the screen that does not own the UI
is muted (TV speakers or GamePad speakers / headphones, never both).

## Continuous integration

`.github/workflows/build.yml` runs in the official `devkitpro/devkitppc`
container. That image already contains `wut` and the Wii U portlibs, so the
workflow never calls `dkp-pacman` (devkitPro answers GitHub Actions IPs with
`403 Forbidden`). The CA bundle is downloaded during the run unless a valid
`romfs/ca-bundle.crt` is committed, and the resulting `.wuhb` is uploaded as a
build artifact, or attached to a release when a `v*` tag is pushed.

## Layout

```
src/        C++17 sources, one module per concern
  app.*       boot sequence, auth flow, input routing, main loop
  gfx.*       software canvas + GX2 two-screen presenter
  ui.*        immediate-mode UI, layout and hit testing
  input.*     VPAD / KPAD unification, touch
  audio.*     fetch thread, ring buffer, mpg123, SDL_AudioStream, AX routing
  net.*       libcurl + bundled CA store, GET/POST/streaming
  sc_api.*    API v2 client (me, likes, playlists, search, transcoding)
  auth.*      auth.json persistence and client_id discovery
  keyboard.*  nn::swkbd wrapper
  util.*      logging, files, strings, JSON helpers
  font8x8_basic.h  8x8 bitmap font used by the canvas
romfs/      content partition: ca-bundle.crt, quad.gsh (GX2 shader)
meta/       bundle artwork: 128x128 icon, TV and GamePad boot splashes
Makefile    devkitPro two-pass build, links SDL2_mixer/SDL2/mpg123/curl/...
```

## Third-party code and assets

- `romfs/quad.gsh` is a GFD shader blob (a full-screen textured quad) in the
  format produced by devkitPro's shader tooling; the GFD loading code is part of
  WUT's `whb`. The blob originates from the SDL2 Wii U renderer, which is
  distributed under the zlib licence.
- `src/font8x8_basic.h` is the public-domain 8x8 font by Daniel Hepper
  (dhepper/font8x8).
- SDL2, SDL2_mixer, mpg123, libcurl, mbedTLS and jansson are linked from the
  devkitPro Wii U portlibs under their respective licences.

## Notes and limitations

- Playback uses SoundCloud's progressive MP3 transcodings; tracks that only
  offer HLS are reported as unplayable instead of being silently skipped.
- Artwork is drawn as a generated placeholder; no image decoding is performed.
- The bundled `ca-bundle.crt` is required for verified TLS. Without it the app
  logs a warning and falls back to an unverified connection so that the client
  can still be tested from a fresh checkout.
