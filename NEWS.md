# libmusicbz news

## 0.1.0 (not released)

The first version: libmusicbrainz5's C interface, under the `mbz_`
prefix and through `mb5_compat.h` under its own names, for lookups and
searches with MusicBrainz's JSON web service.

It keeps MusicBrainz's pace and `Retry-After` without sleeping, or, with
`mbz_query_set_retry()`, waits itself, cancellably, and sends again after
a 429 or 503. `mbz_query_set_interval()` sets the least time between
requests.
