# re-sacredgold-master als Container. Baukontext ist die Wurzel des Repos (siehe compose.yaml), gebraucht werden
# nur master_server/ und engine/net/.
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ make && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY engine/net engine/net
COPY master_server master_server
RUN make -C master_server

FROM debian:bookworm-slim
COPY --from=build /src/master_server/re-sacredgold-master /usr/local/bin/re-sacredgold-master
USER 65534:65534
EXPOSE 26181/udp
ENTRYPOINT ["re-sacredgold-master"]
CMD ["-port", "26181", "-status", "300"]
