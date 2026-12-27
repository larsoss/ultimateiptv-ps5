#!/bin/sh
# Builds ultimateiptv.elf. Needs PS5_PAYLOAD_SDK and SDL (SDL=folder it was installed in; see README).
set -e
cd "$(dirname "$0")/../.."
: "${PS5_PAYLOAD_SDK:?}" "${SDL:?}"
mkdir -p build
"$PS5_PAYLOAD_SDK/bin/prospero-clang++" -std=c++20 -O2 -DAPP_VERSION="\"${VERSION:-dev}\"" -I. -I"$SDL/include/SDL2" -Wall -Wno-misleading-indentation -Wno-unused-function \
  core/*.cpp ui/*.cpp platform/sdl/main.cpp platform/sdl/assets.S -o build/ultimateiptv.elf \
  -L"$SDL/lib" -lSDL2 -lSceSystemService -lSceUserService -lScePad -lSceAudioOut -lSceVideoOut -lSceKeyboard -lSceImeDialog -lSceNet
"$PS5_PAYLOAD_SDK/bin/prospero-strip" build/ultimateiptv.elf
ls -l build/ultimateiptv.elf
