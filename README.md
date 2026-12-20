# libmusicbz

A C library for [MusicBrainz](https://musicbrainz.org)'s web service
(version 2), with the C interface of
[libmusicbrainz5](https://github.com/metabrainz/libmusicbrainz) under its
own `mbz_` prefix. It is a fork in its interface only: written again in C,
reading the web service's JSON with [cJSON](https://github.com/DaveGamble/cJSON)
and fetching it with [libcurl](https://curl.se/libcurl/).

libmusicbz is independent: it is not MetaBrainz's, nor endorsed by them.

```c
#include <musicbz/musicbz.h>

mbz_query *q = mbz_query_new("myripper/1.0", NULL, 0);
mbz_release_list *releases = mbz_query_lookup_discid(q, disc_id);
if (!releases && mbz_query_get_lastresult(q) == MBZ_QUERY_THROTTLED)
    ; /* too soon: mbz_query_get_wait(q) says how long, in ms */
for (int i = 0; i < mbz_release_list_size(releases); i++) {
    char title[256];
    mbz_release_get_title(mbz_release_list_item(releases, i), title,
                          sizeof(title));
}
mbz_release_list_delete(releases);
mbz_query_delete(q);
```

## What it has

- Every class, list and getter of libmusicbrainz5's C interface (35
  classes, their lists, about 470 functions), as `mbz_<class>_get_<prop>`.
  The handles are typed (`mbz_release *`, not `void *`), and what a getter
  gives is `const`: it belongs to the object it came from.
- Queries: `mbz_query_query()` for any lookup, browse or search,
  `mbz_query_lookup_discid()` and `mbz_query_lookup_release()`, with a
  user name and password and a proxy. The server is a host name and a
  port, or a URL (`https://mb.example:8443/mirror`).
- `mbz_metadata_parse()`: the metadata of an answer's JSON fetched or
  saved by other means, as a query would make it.
- What libmusicbrainz5 has no getter for: `mbz_track_get_id()`, a track's
  MBID (MUSICBRAINZ_RELEASETRACKID).
- `<musicbz/mb5_compat.h>`: libmusicbrainz5's own names, `Mb5` handle
  types and `tQueryResult`, so that a program written for it builds with
  libmusicbz unchanged, but for the next point.

What it has not: the collections' changes
(`mb5_query_add_collection_entries`, `_delete_collection_entries`).

## Too many requests

MusicBrainz takes a request a second at most from each client, and answers
more with 429 or 503 (with a `Retry-After`). By default libmusicbz never
sleeps on its own:

- A request to musicbrainz.org less than a second after the last one is not
  sent. It fails with `MBZ_QUERY_THROTTLED` and no HTTP code (0), as no
  answer came: the message says "not sent: wait 600 ms".
  `mbz_query_set_interval()` sets that least time between requests, for
  any server (by default a second for musicbrainz.org, none for others).
- A 429 or 503 answer fails with `MBZ_QUERY_THROTTLED`. No request goes to
  that server before its `Retry-After` (in seconds, or as a date) is up, or
  two seconds if it gave none. A request before then is not sent: it fails
  with `MBZ_QUERY_THROTTLED` and no HTTP code, and its message has the time
  left and the answer that set it ("not sent: wait 3000 ms, after 503
  Service Unavailable").
- `mbz_query_get_wait()` says how many milliseconds are left before a
  request may go (0: now), and `mbz_query_wait()` sleeps them, if any.

A query given `mbz_query_set_retry(q, attempts, max_wait_ms, cancel, data)`
waits itself instead: before each request it sleeps until it may go, and
after a 429 or 503 it sends it again, `attempts` times in all. It does not
wait more than `max_wait_ms`, and fails with `MBZ_QUERY_THROTTLED` then.
While it waits it asks `cancel(data)` every 100 ms, and fails with
`MBZ_QUERY_CANCELLED` if that says to stop.

The time is the process's for each server, shared by every query and every
thread. With `mb5_compat.h`, `MBZ_QUERY_THROTTLED` and
`MBZ_QUERY_CANCELLED` are `eQuery_FetchError`, as libmusicbrainz5 has no
others. A request libmusicbz did not send has HTTP code 503 there, as if
MusicBrainz had answered it, and a 429 or 503 answer its own code, so a
program's retry on `mb5_query_get_lasthttpcode()` (as cyanrip's) goes on
working unchanged.

## How it differs from libmusicbrainz5

The answers are JSON, and the JSON has a little less and a little more
than the XML libmusicbrainz5 reads. `tests/compare` gives both libraries
the same recorded answers, as XML to libmusicbrainz5 and JSON to
libmusicbz, and dumps every getter of what each makes of them. They give
the same, but for these:

- **Counts.** A list's `get_count()` is the size of the list when the JSON
  gives no count. libmusicbrainz5 gives the XML's `count` attribute, or 0
  where the XML has none (tags, name credits, relations), and the total of
  a sub-list capped at 25 (a recording's releases), which the JSON leaves
  out.
- **Ratings of entities within others** (a credited artist's, a release
  group's within an artist): the JSON leaves them out. An entity's own
  rating is there.
- **What the XML leaves out and the JSON has**: libmusicbz gives a
  track's title and artist credit, and a name credit's name, even when they
  are the same as the recording's or the artist's. libmusicbrainz5 gives
  `""` or NULL for those.
- Extension elements: none (the JSON has no extensions). The extension
  attribute a search's results have, `ext:score`, is there.

The interface itself:

- `mbz_medium_contains_discid()` gives a `bool`.
- `mbz_query_get_version()` gives `libmusicbz-v<version>`, and the user
  agent sent is the caller's (its `name-version` made `name/version`) then
  `libmusicbz/v<version>`.
- A server given as a host name is reached on its port with HTTP, or
  with HTTPS on port 443, as libmusicbrainz5 does. One given as a URL is
  reached as the URL says.
- `mbz_track_get_id()`, `mbz_metadata_parse()`, `mbz_query_set_interval()`
  and `mbz_query_set_retry()` are libmusicbz's own: `mb5_compat.h` has no
  `mb5_` names for them.

## Building

With [Meson](https://mesonbuild.com) 1.3 or later and a C11 compiler. It
builds on Linux (GCC, Clang), macOS, and Windows (MSVC, MinGW):

```sh
meson setup build
meson compile -C build
meson test -C build
meson install -C build
```

It needs libcurl 7.84 or later and cJSON 1.7.10 or later, from the system
or, without them, from the wraps in `subprojects/`. On macOS it takes the
system's libcurl. On Windows the wrap's libcurl uses Schannel, the system's
TLS. A static libmusicbz needs `MBZ_STATIC` defined where it is used; its
pkg-config file and Meson dependency define it.

- `-Dtests=false`: no tests.
- `-Dstrict=true`: libmusicbz's own warnings are errors (not those of the
  libraries in `subprojects/`).

The getters, their tables and `mb5_compat.h` are generated at build time
(`gen/generate.py`) from `gen/spec.py`, which describes each class: its
properties, their types, and where each is in the JSON.

## Licence

LGPL-2.1-or-later, as libmusicbrainz5 is: see `COPYING`.
