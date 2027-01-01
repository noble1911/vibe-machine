# Online songs

The library is an anonymous public API used by Vibe Machine. There is no web
gallery, login, tracking SDK or shared publishing password in the app.
Someone with another client can call the protocol too. Validation checks the
files. It cannot check consent, ownership or the content of recordings.

## Operating the service

The Mac mini runs the Compose service in `~/vm-songs`. Copy the files
listed below from this repository with their relative paths. The app's
source tree supplies the exact same VIBE and WAV checks as the clients.
No song collection, SDK, AMY checkout, signing keys or user files are needed.

```sh
# From the repository root on the development machine
tar czf vm-backend.tar.gz source sharing/Dockerfile sharing/compose.yaml sharing/server.py sharing/check.c sharing/build-check.sh
scp vm-backend.tar.gz homeserver:vm-songs/

# On the Mac mini
cd ~/vm-songs
tar xzf vm-backend.tar.gz
docker compose -f sharing/compose.yaml up -d --build --wait
docker exec games-gateway wget -qO- http://vm-songs:8000/v1/songs
```

The games gateway strips `/vibe-machine`, caps requests at 16 MiB and
overwrites X-VM-Client with Cloudflare's connecting IP. See the home-server
games Caddyfile and registry. The service joins the existing homeserver
network with no published host port. Caddy reloads use the existing tunnel.
The client only contacts `https://games.noblehaus.uk/vibe-machine/v1/songs`
and its subpaths. Android uses system roots. The 3DS CA bundle ships in
RomFS. Check certificate rollover and device time before diagnosing Wi-Fi.

SQLite volume `vm-songs_library` holds song bodies, metadata and hashes
of removal keys. Keep private backups of it. Run these commands on the Mac
to make and verify a consistent snapshot, including during use.

```sh
umask 077
file="library-$(date +%Y%m%d-%H%M%S).sqlite"
docker exec vm-songs python -c 'import sqlite3,sys; c=sqlite3.connect("/data/library.sqlite"); c.backup(sqlite3.connect("/data/snapshot")); sys.stdout.buffer.write(open("/data/snapshot","rb").read())' > "$file"
sqlite3 "$file" 'pragma integrity_check'
```

For reports, ask for the online song number and title. Users can contact
the project maintainer via the project's GitHub Issues page. Never post
a removal key, SD backup or a private recording. Check the number before
removing anything. The operator command below deletes that entry and
blocks an identical re-upload. A device unpublish allows later republication.
The original server-seeded Run It Back is operator-managed.

```sh
docker exec vm-songs python -c 'import sqlite3; print(sqlite3.connect("/data/library.sqlite").execute("SELECT id,title FROM songs ORDER BY id DESC LIMIT 20").fetchall())'
# Replace NUMBER with the verified ID only when a takedown is intended.
docker exec vm-songs python -B server.py remove NUMBER
```

For an outage, remove only the /vibe-machine route in the gateway,
validate and reload Caddy, then stop the service with
`docker compose -f sharing/compose.yaml stop`. Keep its volume.
The app's local workflow works offline.

## Protocol and limits

- GET the collection with optional `?offset=N` for a VMS1 header then
  tab-separated ID, BPM, byte size and title. The sixth row indicates
  another page. A GET with `/ID` returns that one VMX1 project.
- POST one application/octet-stream body to the collection. A 201 reply
  gives the ID and a random 256-bit removal key once. A 200 duplicate reply
  returns only the existing ID. The app stores receipts outside the songs
  directory. A POST of the 64 ASCII hex characters to `/ID/unpublish`
  removes only the matching entry. Keys never travel in the URL.
- VMX1 is a four-byte signature and 24 little-endian 32-bit lengths, then the
  non-empty files in the fixed order in `source/share_pack.c`. Current VIBE
  v18 state, three sampler takes, four tapes, eight drum samples, eight shots.
  No archive paths, compression, external references or autosaves. The server
  validates in a temporary directory with a time limit. Clients repeat the
  checks in staging before renaming into a new song folder.
- The initial cap is 10,000 songs or 1 GiB of song data. In-memory request
  limits are six writes per ten minutes and 120 reads per minute per client
  IP or IPv6 /64. The counter resets on restart. The 1 GiB is a content cap,
  so allow additional disk space for SQLite, journaling and snapshots.

## Offline checks

Run `make -C tests sharing` from the repository root with Python 3.11+
and a C compiler. The tests use disposable stores and a stub app transport.
They cover consent, cancellation, local file isolation, audio slots, name
collisions, duplicates, ownership, removal, pagination and corrupt bodies.
To check a saved folder manually, use `tests/build/vm-check pack "path/SONG NAME" song.vmx`
then `tests/build/vm-check check song.vmx` in a scratch directory.
