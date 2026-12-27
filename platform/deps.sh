#!/bin/sh
# Builds what the player needs, without GPL parts: mbedTLS (Apache 2.0) and FFmpeg (LGPL 3).
#   platform/deps.sh ps5|host <folder with the sources of ffmpeg 7.1 and mbedtls 3.6> <folder to install in>
# ps5 needs PS5_PAYLOAD_SDK. The sources must be in <sources>/ffmpeg and <sources>/mbedtls.
set -e
WHAT=$1; SRC=$(realpath "$2"); mkdir -p "$3"; OUT=$(realpath "$3"); WORK="$OUT/build"; mkdir -p "$WORK/tls" "$WORK/av"
OFF="-DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DMBEDTLS_FATAL_WARNINGS=OFF"
if [ "$WHAT" = ps5 ]; then
  B="$PS5_PAYLOAD_SDK/bin"
  CROSS="--enable-cross-compile --arch=x86_64 --target-os=freebsd --cc=$B/prospero-clang --cxx=$B/prospero-clang++ --ld=$B/prospero-clang --ar=$B/prospero-ar --nm=$B/prospero-nm --ranlib=$B/prospero-ranlib --strip=$B/prospero-strip --pkg-config=false"
  CMAKE="$B/prospero-cmake"
else CROSS="--pkg-config=false"; CMAKE=cmake; fi
if [ ! -f "$OUT/lib/libmbedtls.a" ]; then
  for o in MBEDTLS_THREADING_C MBEDTLS_THREADING_PTHREAD; do python3 "$SRC/mbedtls/scripts/config.py" -f "$SRC/mbedtls/include/mbedtls/mbedtls_config.h" set $o; done
  (cd "$WORK/tls" && DESTDIR= $CMAKE $OFF -DCMAKE_INSTALL_PREFIX="$OUT" -DCMAKE_INSTALL_LIBDIR=lib "$SRC/mbedtls" && make -j2 && make DESTDIR= install)
fi
cd "$WORK/av"
"$SRC/ffmpeg/configure" --prefix="$OUT" $CROSS --enable-static --disable-shared --enable-pic --disable-debug --disable-doc --disable-programs --disable-autodetect \
  --enable-version3 --enable-mbedtls --extra-cflags="-I$OUT/include" --extra-ldflags="-L$OUT/lib" --extra-libs="-lmbedtls -lmbedx509 -lmbedcrypto" \
  --disable-avdevice --disable-encoders --disable-muxers --disable-filters --disable-bsfs --disable-devices --disable-vulkan \
  --enable-filter=bwdif,format,buffer,buffersink --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,aac_adtstoasc,extract_extradata,vp9_superframe_split,av1_frame_split \
  --disable-protocols --enable-protocol=file,http,https,tcp,tls,udp,rtp,crypto,hls,httpproxy,data \
  --disable-decoders --enable-decoder=h264,hevc,mpeg1video,mpeg2video,mpeg4,msmpeg4v1,msmpeg4v2,msmpeg4v3,vp8,vp9,av1,vc1,wmv1,wmv2,wmv3,flv,h263,mjpeg,theora,rawvideo \
  --enable-decoder=aac,aac_latm,ac3,eac3,mp1,mp2,mp3,mp3float,mp2float,dca,truehd,mlp,flac,alac,opus,vorbis,wmav1,wmav2,wmapro,pcm_s16le,pcm_s16be,pcm_s24le,pcm_f32le,pcm_bluray,pcm_dvd,pcm_u8,pcm_alaw,pcm_mulaw,webp,png \
  --enable-decoder=subrip,srt,ass,ssa,webvtt,movtext,text,dvbsub,dvdsub,pgssub,ccaption \
  --disable-demuxers --enable-demuxer=mpegts,mpegps,mpegvideo,hls,matroska,mov,avi,flv,live_flv,asf,ogg,aac,ac3,eac3,mp3,h264,hevc,rtsp,rtp,wav,flac,srt,webvtt,ass,m4v
make -j2
make install
