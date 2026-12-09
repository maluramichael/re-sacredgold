# re-sacredgold-master als Container (docs/module-net.md "Als Container"). Baukontext ist die Wurzel des Repos
# (siehe compose.yaml), gebraucht werden nur master_server/ und engine/net/.
#
# Laufstufe: das gemeinsame Basisimage der Spiel-Master (Projekt game-master-server, Karte #3792). Es ist hier noch
# nicht festgelegt; bis dahin "scratch" (leer, die statische Datei braucht nichts). Mit dem Namen des gemeinsamen
# Images bauen: docker build --build-arg RUNTIME_BASE=<name:tag> -f master_server/Dockerfile .
ARG RUNTIME_BASE=scratch

# Baustufe: Alpine (musl), der Master wird vollständig statisch gelinkt (kein libc, kein libstdc++ im Image) und
# gestrippt. In die Laufstufe kommt nur diese eine Datei.
FROM alpine:3.21 AS build
RUN apk add --no-cache g++ make
WORKDIR /src
COPY engine/net engine/net
COPY master_server master_server
RUN make -C master_server CXXFLAGS="-Os -ffunction-sections -fdata-sections" LDFLAGS="-static -Wl,--gc-sections -s" \
 && ./master_server/re-sacredgold-master -help > /dev/null

FROM ${RUNTIME_BASE}
COPY --from=build /src/master_server/re-sacredgold-master /re-sacredgold-master
USER 65534:65534
EXPOSE 26181/udp
# Einstellung per Umgebung (alles optional, Vorgaben stehen in master_server/main.cpp): SACRED_MASTER_PORT, _BIND,
# _EXPIRY, _MAX_SESSIONS, _MAX_PER_ADDRESS, _RATE, _BURST, _STATUS, _LOG_ADDRESSES.
ENV SACRED_MASTER_PORT=26181 SACRED_MASTER_STATUS=300
# Ohne Shell: der Master prüft sich selbst (eine Listenanfrage an 127.0.0.1, Antwort binnen 2 s).
HEALTHCHECK --interval=30s --timeout=5s --start-period=5s --retries=3 CMD ["/re-sacredgold-master", "-health"]
ENTRYPOINT ["/re-sacredgold-master"]
