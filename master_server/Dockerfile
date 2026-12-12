# re-sacredgold-master als Container (docs/module-net.md "Als Container"). Baukontext ist die Wurzel des Repos
# (Dockerfile im Repo, Dienst und Grenzen in der compose.yaml des Game-Master-Servers), gebraucht werden nur master_server/, engine/net/ und CMakeLists.txt (.dockerignore lässt nur das durch).
# Der Lobby-Kern kommt aus anvil, auf demselben Tag wie im CMake-Bau.
#
# Laufstufe: das gemeinsame Basisimage der Spiel-Master (Projekt game-master-server, Vertrag im Playbook, Abschnitt 40):
# game-master-base:1 ist FROM scratch mit Benutzer 65534. Der ARG heißt genau BASE. Bauen und Starten macht der Server
# (deploy.sh bzw. der Push-Hook, Dienst in dessen compose.yaml); von Hand: docker build -f master_server/Dockerfile .
ARG BASE=game-master-base:1

# Baustufe: Alpine (musl), der Master wird vollständig statisch gelinkt (kein libc, kein libstdc++ im Image) und
# gestrippt. In die Laufstufe kommt nur diese eine Datei.
FROM alpine:3.21 AS build
RUN apk add --no-cache g++ make git
WORKDIR /src
COPY engine/net engine/net
COPY CMakeLists.txt ./
RUN tag=$(sed -n 's/^FetchContent_Declare(anvil .*GIT_TAG \(v[0-9.]*\)).*/\1/p' CMakeLists.txt) && test -n "$tag" \
 && git clone -q --depth 1 --branch "$tag" https://github.com/maluramichael/anvil.git /anvil
COPY master_server master_server
RUN make -C master_server ANVIL=/anvil CXXFLAGS="-Os -ffunction-sections -fdata-sections" LDFLAGS="-static -Wl,--gc-sections -s" \
 && ./master_server/re-sacredgold-master -help > /dev/null

FROM ${BASE}
COPY --from=build /src/master_server/re-sacredgold-master /re-sacredgold-master
USER 65534:65534
EXPOSE 26181/udp
# Einstellung per Umgebung (alles optional, Vorgaben stehen in master_server/main.cpp): SACRED_MASTER_PORT, _BIND,
# _EXPIRY, _MAX_SESSIONS, _MAX_PER_ADDRESS, _RATE, _BURST, _STATUS, _LOG_ADDRESSES.
ENV SACRED_MASTER_PORT=26181 SACRED_MASTER_STATUS=300
# Ohne Shell: der Master prüft sich selbst (eine Listenanfrage an 127.0.0.1, Antwort binnen 2 s).
HEALTHCHECK --interval=30s --timeout=5s --start-period=5s --retries=3 CMD ["/re-sacredgold-master", "-health"]
ENTRYPOINT ["/re-sacredgold-master"]
