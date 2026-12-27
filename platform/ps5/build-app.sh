#!/bin/sh
# Builds the app as a title of its own: build/PPSA98686.zip, a folder with eboot.bin and sce_sys, for /data/homebrew.
# Needs BOILER: a checkout of https://github.com/blackbearrevived/ps5-native-app-boilerplate where `make` has run once (its linker script,
# start-up code, converter and libc.prx are used, GPL 3.0 or later), and SDL and AV as for build.sh.
set -e
cd "$(dirname "$0")/../.."
: "${BOILER:?}" "${SDL:?}" "${AV:?}"
ID=PPSA98686; V=${VERSION:-dev}; S="$BOILER/.deps/native/ps5-payload-sdk"; N="$BOILER/tooling/native"; T="$BOILER/build/host/ps5-native-tool"; O=build/native
export PS5_PAYLOAD_SDK="$S" USE_CCACHE=0
CC="sh $BOILER/tooling/prospero-clang18"
rm -rf $O build/$ID build/$ID.zip; mkdir -p $O build/$ID/sce_sys build/$ID/sce_module
for f in core/*.cpp ui/*.cpp media/*.cpp third_party/qrcodegen.cpp platform/sdl/main.cpp; do
  $CC -std=c++20 -O2 -fexceptions -frtti -ffunction-sections -fdata-sections "-DAPP_VERSION=\"$V\"" -DNATIVE_APP $DEBUG -D__PROSPERO__ -I. -I"$SDL/include/SDL2" -I"$AV/include" -isystem third_party -Wall -Wno-misleading-indentation -Wno-unused-function -c "$f" -o "$O/$(echo "$f" | tr / _).o"
done
$CC -c platform/sdl/assets.S -o $O/assets.o
$CC -std=c11 -O2 $DEBUG -c platform/ps5/app/compat.c -o $O/compat.o
$CC -std=gnu11 -O2 -w -fno-builtin -I. -c platform/ps5/app/heap.c -o $O/heap.o
$CC -std=c++20 -O2 -fno-exceptions -fno-rtti -c "$N/app_crt.cpp" -o $O/crt.o
sed -e 's/KEEP(\*(\.eh_frame_hdr))/__eh_frame_hdr_start = .; & __eh_frame_hdr_end = .;/' -e 's/KEEP(\*(\.eh_frame))/__eh_frame_start = .; & __eh_frame_end = .;/' -e '0,/QUAD(/s/QUAD(/__image_base = .; QUAD(/' "$N/ps5-pie.ld" > $O/link.ld
"$S/bin/prospero-lld" -T $O/link.ld --eh-frame-hdr --gc-sections --wrap=fcntl --wrap=pthread_create --no-dependent-libraries --version-script "$N/app-symbols.map" -e _start -o $O/pie.elf $O/*.o \
  --start-group "$SDL/lib/libSDL2.a" "$AV"/lib/*.a "$S/target/lib/libc++.a" "$S/target/lib/libc++abi.a" "$S/target/lib/libunwind.a" "$S/target/lib/libc.a" --end-group --as-needed "$S"/target/lib/*.so
"$T" link --in $O/pie.elf --out $O/eboot.elf --stub-dir "$S/target/lib" --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
"$T" self --sign --in $O/eboot.elf --out build/$ID/eboot.bin --magic 0x1D3D154F
cp platform/ps5/app/sce_sys/* build/$ID/sce_sys/; cp "$BOILER/runtime/libc.prx" build/$ID/sce_module/; cp LICENSE build/$ID/LICENSE.txt
python3 "$BOILER/tools/package-app.py" build/$ID build/$ID.zip
