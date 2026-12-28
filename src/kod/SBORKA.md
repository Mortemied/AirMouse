# Как собрать AirMouse.exe
Собирается на Linux (проверено на Ubuntu 24.04), получается программа для Windows. Нужно: `g++-mingw-w64-x86-64-posix` 13, `cmake`, `ninja-build`, `make`, `nasm`.

Части кладутся в одну папку, например `~/cpp`:
- `src/json.hpp`: JSON for Modern C++ 3.11.3, один файл.
- `src/eigen`: Eigen, снимок 3147391d946bb4b6c68edd901f2add6ac1f31f8c с gitlab.com/libeigen/eigen.
- `src/opencv-5.1.0`: исходник OpenCV 5.1.0. В его папке `patch -p1 < opencv.patch` (файл рядом с этим), потом в пустой папке `cvwin`:
  `cmake -G Ninja ../src/opencv-5.1.0 -DCMAKE_TOOLCHAIN_FILE=../win.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-w -DBUILD_LIST=core,imgproc,features,geometry,flann,imgcodecs,videoio -DCPU_BASELINE=SSE3 -DCMAKE_INSTALL_PREFIX=$PWD/install $(cat ../opencv.txt) && ninja install`. Файлы `win.cmake` и `opencv.txt` лежат рядом с этим, их надо положить в `~/cpp`.
- `src/ff/FFmpeg-n7.1.1`: исходник FFmpeg, лежит в выпуске (`src/ffmpeg-7.1.1.tar.gz`). `patch -p1 < ffmpeg.patch`: одна строка в `libavcodec/Makefile`, иначе с одним H.264 не соберётся. Собрать в `ffwin`:
  `configure --disable-everything --disable-programs --disable-doc --disable-avformat --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample --disable-network --disable-autodetect --enable-decoder=h264 --enable-parser=h264 --enable-shared --disable-static --enable-w32threads --target-os=mingw32 --arch=x86_64 --enable-cross-compile --cross-prefix=x86_64-w64-mingw32- --prefix=$PWD/install --extra-ldflags=-static-libgcc && make && make install`

Потом `sh sobrat.sh ~/cpp /tmp/obj`.

Рядом с exe должны лежать: `avcodec-61.dll`, `avutil-59.dll` (из `ffwin/install/bin`), `libwinpthread-1.dll` (из mingw), `libmediapipe.dll` и `dxcompiler.dll` (из колеса `mediapipe-1.5.0-py3-none-win_amd64.whl`, папка `mediapipe/tasks/c`), две модели `.task`, папки `web` и `adb`. `libmediapipe.dll` можно положить сжатой, `libmediapipe.dll.gz`: программа распакует её при первом запуске.

Для Linux (проверки) те же файлы собираются обычным g++ с OpenCV, FFmpeg и `-lz -lpthread -ldl`, рядом нужна `libmediapipe.so` из колеса для Linux.

Переменные для проверок: `RUKA_PROBA` (видео или .jpg вместо камеры), `RUKA_PROBA_IGRA`, `RUKA_BEZ_OKNA`, `RUKA_KURSOR`, `RUKA_KURSOR_VES`, `RUKA_KLAVISHI`, `RUKA_OKOSHKO`, `RUKA_ODNA`, `RUKA_ADMIN`, `ADB`, `RUKA_PAPKA` (где web и модели), `RUKA_YAZYK=en` (как будто Windows по-английски), `RUKA_OBNOVLENIE` (свой адрес обновлений, только http://127.0.0.1). Сами проверки: `../proverka`, для них нужны Python, playwright и Google Chrome, а папка `web` должна лежать рядом с `kod`.
`-DKAK_V_15`: прежние правила мыши 15, только чтобы сверять числа.
