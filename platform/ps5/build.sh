#!/bin/sh
# Builds build/ultimateiptv.elf: the starter (starter/, GPL) with the app inside.
# Needs PS5_PAYLOAD_SDK (from source, December 2026 or newer for firmware 14.42) and SDL (the folder it was installed in).
set -e
cd "$(dirname "$0")/../.."
: "${PS5_PAYLOAD_SDK:?}" "${SDL:?}"
V="-DAPP_VERSION=\"${VERSION:-dev}\""
mkdir -p build
"$PS5_PAYLOAD_SDK/bin/prospero-clang++" -std=c++20 -O2 "$V" -I. -I"$SDL/include/SDL2" -isystem third_party -Wall -Wno-misleading-indentation -Wno-unused-function \
  core/*.cpp ui/*.cpp platform/sdl/main.cpp platform/sdl/assets.S -o build/app.elf \
  -L"$SDL/lib" -lSDL2 -lSceSystemService -lSceUserService -lScePad -lSceAudioOut -lSceVideoOut -lSceKeyboard -lSceImeDialog -lSceNet
"$PS5_PAYLOAD_SDK/bin/prospero-strip" build/app.elf
"$PS5_PAYLOAD_SDK/bin/prospero-clang" -O1 "$V" -Istarter -Wall -Wno-sign-compare starter/*.c starter/assets.S -o build/ultimateiptv.elf \
  -lkernel_sys -lSceSystemService -lSceUserService -lSceAppInstUtil
ls -l build/*.elf
