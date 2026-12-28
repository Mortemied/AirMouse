#!/bin/sh
# Собирает AirMouse.exe на Linux. Что поставить и откуда взять части: SBORKA.md
# sh sobrat.sh ГДЕ_ЧАСТИ КУДА_ОБЪЕКТЫ     ГДЕ_ЧАСТИ: папка, внутри которой src, cvwin и ffwin
set -e
P=$(cd "$1" && pwd); O=$2; mkdir -p "$O"; O=$(cd "$O" && pwd); cd "$(dirname "$0")"; G=x86_64-w64-mingw32-g++-posix
for f in *.cpp; do echo "$G -std=c++20 -O2 -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -I$P/src -I$P/src/eigen -I$P/src/opencv-5.1.0/3rdparty/zlib -I$P/cvwin/3rdparty/zlib -I$P/cvwin/install/include/opencv5 -I$P/src/ff/FFmpeg-n7.1.1 -I$P/ffwin -c $f -o $O/${f%.cpp}.o"; done | xargs -P4 -I{} sh -c '{}'
# Части Windows для камеры подключаются только при первом обращении: в Windows N их нет, и обычная связь не дала бы программе даже открыться
delay() { d=$1; shift; { echo "LIBRARY $d.dll"; echo EXPORTS; printf '%s\n' "$@"; } > "$O/$d.def"; x86_64-w64-mingw32-dlltool -m i386:x86-64 -d "$O/$d.def" -y "$O/libzh_$d.a"; }
delay mf MFEnumDeviceSources
delay mfplat MFCreateAttributes MFCreateMediaType MFCreateMemoryBuffer MFCreateSample MFFrameRateToAverageTimePerFrame MFShutdown MFStartup
delay mfreadwrite MFCreateSinkWriterFromURL MFCreateSourceReaderFromMediaSource MFCreateSourceReaderFromURL
(cd res && x86_64-w64-mingw32-windres znachok.rc -O coff -o "$O/znachok.res")
$G "$O"/*.o "$O/znachok.res" -o "$O/AirMouse.exe" -s -static -municode -mwindows -Wl,--gc-sections -Wl,--start-group "$P"/cvwin/install/lib/libopencv_*.a "$P"/cvwin/install/lib/opencv5/3rdparty/*.a -Wl,--end-group "$P/ffwin/install/lib/libavcodec.dll.a" "$P/ffwin/install/lib/libavutil.dll.a" -lws2_32 "$O/libzh_mf.a" "$O/libzh_mfplat.a" "$O/libzh_mfreadwrite.a" -ldelayimp -lmfuuid -lstrmiids -lole32 -loleaut32 -luuid -lgdi32 -lshlwapi -lavrt -lshell32 -ladvapi32 -lcomdlg32 -lcomctl32 -lvfw32 -ld3d11 -ldxgi -lwinmm -lwinhttp
ls -la "$O/AirMouse.exe"
