# Third-party notices

## minimp3

The 3DS radio uses [minimp3](https://github.com/lieff/minimp3) for MP3
decoding. The vendored header `third_party/minimp3.h` includes the
authors' [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)
dedication and warranty disclaimer.

## AMY

- Source: https://github.com/shorepine/amy (git submodule at `third_party/amy`)
- Licence: MIT. The full text is in `third_party/amy/LICENSE` and is
  reproduced with binary distributions of Vibe Machine.
- Used for: all sound synthesis (Juno-6 and DX7 patch emulation, PCM drums,
  echo, chorus, reverb and EQ).

## Drum samples (AMY's Gamma9001 drum banks)

The drum kits (TR-808, TR-909, Linn 9000, MR-12, Tokyo Synthetics, Power,
Percussion) play the samples AMY ships in `third_party/amy/sounds/gamma9001/`,
packed at build time into `romfs/drums.bin` by AMY's own generator
(`tools/make-drums.sh`). They come with AMY; AMY's `docs/gamma9001/` describes
where they were gathered from (the Koblo Tokyo sample banks, an 808 SoundFont
and others). No separate licence for the samples is stated there.

## Song sharing on 3DS

- The devkitPro portlibs provide [libcurl](https://curl.se/), [Mbed TLS](https://github.com/Mbed-TLS/mbedtls)
  and [zlib](https://zlib.net/) for HTTPS. See the included LICENSE-NETWORK.txt
  for their notices. This build uses Mbed TLS under Apache 2.0.
- `romfs/share-ca.pem` contains GTS Root R1 through R4 and ISRG Root X1 and X2
  from the Mozilla CA bundle distributed with Git for Windows. See
  [Google Trust Services](https://pki.goog/repository/) and
  [Let's Encrypt](https://letsencrypt.org/certificates/).

## stb_truetype (Android build only)

- Source: https://github.com/nothings/stb (`third_party/stb/stb_truetype.h`, v1.28)
- Licence: public domain (Unlicense) or MIT, at your choice; the text is at
  the end of the file.
- Used for: drawing the Android app's text.

## Fredoka (Android build only)

- Source: https://github.com/hafontia/Fredoka-One, the Fredoka project
  (`android/assets/font.ttf`: weight 600, cut down to the ASCII characters)
- Licence: SIL Open Font License 1.1 (`android/assets/font-OFL.txt`, which is
  in the APK too).
- Used for: the Android app's lettering.
