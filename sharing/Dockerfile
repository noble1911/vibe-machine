FROM python:3-alpine AS build
WORKDIR /build
RUN apk add --no-cache build-base
COPY source/ source/
COPY sharing/build-check.sh sharing/check.c sharing/
RUN sh sharing/build-check.sh /vm-check

FROM python:3-alpine
RUN pip install --no-cache-dir waitress==3.0.2 && mkdir /data && chown 10001:10001 /data
WORKDIR /app
COPY --from=build /vm-check .
COPY sharing/server.py .
USER 10001:10001
CMD ["python","-B","server.py"]
