FROM ubuntu:24.04
ARG VERSION
COPY dist/csv2json_${VERSION}_amd64.deb /tmp/app.deb
RUN apt-get update \
    && apt-get install -y --no-install-recommends /tmp/app.deb curl \
    && rm -rf /var/lib/apt/lists/* /tmp/app.deb
USER 10001:10001
ENV APP_PORT=8080
EXPOSE 8080
HEALTHCHECK --interval=10s --timeout=3s --start-period=3s \
    CMD curl -fs http://localhost:${APP_PORT}/health || exit 1
CMD ["csv2json", "serve"]
