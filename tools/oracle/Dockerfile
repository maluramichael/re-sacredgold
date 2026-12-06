# Orakel für re-sacredgold (docs/plan.md, Abschnitt "Orakel"): das Original Sacred.exe unter Wine in einem virtuellen
# X-Schirm, unsichtbar und ohne Ton. Nur Debian-Pakete, kein fremdes Wine-Image. GStreamer (i386) spielt die WMV-Filme.
#   docker build -t re-sacredgold-oracle tools/oracle
FROM debian:trixie
RUN dpkg --add-architecture i386 \
 && apt-get update \
 && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      wine wine32:i386 libgl1-mesa-dri:i386 libgl1:i386 \
      xvfb xdotool x11-utils x11-apps imagemagick innoextract procps ca-certificates mesa-utils \
      gstreamer1.0-plugins-base:i386 gstreamer1.0-plugins-good:i386 gstreamer1.0-plugins-bad:i386 gstreamer1.0-plugins-ugly:i386 gstreamer1.0-libav:i386 \
 && rm -rf /var/lib/apt/lists/*
RUN useradd -m -u 1000 oracle
USER oracle
ENV WINEDEBUG=-all WINEARCH=win32 WINEPREFIX=/home/oracle/.wine
WORKDIR /home/oracle
