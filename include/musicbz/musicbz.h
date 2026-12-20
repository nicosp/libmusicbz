/* SPDX-License-Identifier: LGPL-2.1-or-later */
/**
 * @file musicbz.h
 *
 * libmusicbz: MusicBrainz's web service (version 2) from C, with the C
 * interface of libmusicbrainz5 under the mbz_ prefix, for lookups and
 * searches. It is an independent library, not MetaBrainz's.
 *
 * What to free, each with its mbz_..._delete():
 *   - a query, from mbz_query_new();
 *   - what a query gives: mbz_query_query(), mbz_query_lookup_discid(),
 *     mbz_query_lookup_release();
 *   - what mbz_release_media_matching_discid() gives;
 *   - what a clone gives.
 * Everything else, what a getter gives, belongs to the object it came
 * from, and is const: it lasts as long as that object.
 *
 * String getters copy the string into the caller's @p str, at most @p len
 * bytes with its NUL, and return its whole length (as strlen()): called
 * with @p str NULL, they say how big a buffer it needs, less its NUL.
 * What MusicBrainz didn't give is "", 0 or NULL.
 *
 * MusicBrainz asks for a request a second at most from each client, and
 * answers more with 429 or 503. Each server has a time before which no
 * request is sent to it: each request moves it a query's interval on
 * (mbz_query_set_interval()), and a 429 or 503 to the time its
 * Retry-After gives, or 2 seconds on. By default libmusicbz never sleeps
 * for it: a request before that time is not sent, and fails with
 * MBZ_QUERY_THROTTLED. mbz_query_get_wait() says how long is left, and
 * mbz_query_wait() sleeps it, for a caller that will. A query given
 * mbz_query_set_retry() waits itself, and sends again after a 429 or 503.
 *
 * libmusicbz is thread-safe as long as each query is used by one thread
 * at a time; the time of the next request to each server is the
 * process's, shared by all queries.
 */
#ifndef MUSICBZ_MUSICBZ_H
#define MUSICBZ_MUSICBZ_H

#include <stdbool.h>

#include <musicbz/entities.h>
#include <musicbz/export.h>
#include <musicbz/version.h>

#ifdef __cplusplus
extern "C" {
#endif

/** A connection's settings, and what its last request gave. */
typedef struct mbz_query mbz_query;

/** What the last request of a query gave. */
typedef enum {
    MBZ_QUERY_SUCCESS = 0,
    /** The server could not be reached. */
    MBZ_QUERY_CONNECTION_ERROR,
    MBZ_QUERY_TIMEOUT,
    /** The user name and password were refused (401, 407). */
    MBZ_QUERY_AUTHENTICATION_ERROR,
    /** Any other failure, the answer's included. */
    MBZ_QUERY_FETCH_ERROR,
    /** The server found the request wrong (400). */
    MBZ_QUERY_REQUEST_ERROR,
    /** There is no such entity (404). */
    MBZ_QUERY_RESOURCE_NOT_FOUND,
    /** Too soon: the server said so (429, 503), or the request was not
        sent, as it would have been too soon after the last one or before
        the time the server gave. mbz_query_get_wait() says how long to
        wait. */
    MBZ_QUERY_THROTTLED,
    /** The cancel callback of mbz_query_set_retry() said to stop while
        the query waited. */
    MBZ_QUERY_CANCELLED
} mbz_query_result;

/** Whether to stop waiting: called with the @p data given with it. */
typedef bool (*mbz_cancel_callback)(void *data);

/**
 * A query of @p server (NULL: "musicbrainz.org") on @p port (0: 80;
 * 443 is HTTPS), as @p user_agent: the program's name and version, as
 * "name/version" or "name-version" (made "name/version"), to which
 * libmusicbz adds its own.
 *
 * @p server may be a URL instead: "http://" or "https://", the host (an
 * IPv6 address in brackets), a port if not the scheme's own, and the
 * path the web service's /ws/2 is under, if any, as
 * "https://musicbrainz.org" or "http://[::1]:5000/mb". @p port is not
 * used then.
 *
 * NULL without memory, or if @p server is a URL of another scheme, or
 * with a user name, a query or a fragment.
 */
MBZ_API mbz_query *mbz_query_new(const char *user_agent, const char *server,
                                 int port);
MBZ_API void mbz_query_delete(mbz_query *query);
/** A copy of @p query, with its settings and its last result; NULL
    without memory. */
MBZ_API mbz_query *mbz_query_clone(const mbz_query *query);

/** The user name and password, for what needs them (user-tags,
    user-ratings, a private collection). */
MBZ_API void mbz_query_set_username(mbz_query *query, const char *user_name);
MBZ_API void mbz_query_set_password(mbz_query *query, const char *password);
/** A proxy, its port, and its user name and password. */
MBZ_API void mbz_query_set_proxyhost(mbz_query *query, const char *host);
MBZ_API void mbz_query_set_proxyport(mbz_query *query, int port);
MBZ_API void mbz_query_set_proxyusername(mbz_query *query,
                                         const char *user_name);
MBZ_API void mbz_query_set_proxypassword(mbz_query *query,
                                         const char *password);

/**
 * GET /ws/2/@p entity[/@p id[/@p resource]], with @p num_params
 * parameters, @p names and @p values ("inc", "query", "limit" and so on;
 * a pair with either NULL is skipped). A lookup (with @p id) gives the
 * entity in the metadata's object of its kind ("discid" gives its disc,
 * or a CD stub); a search or browse gives its lists. NULL if it failed:
 * mbz_query_get_lastresult() says why. The caller frees it.
 */
MBZ_API mbz_metadata *mbz_query_query(mbz_query *query, const char *entity,
                                      const char *id, const char *resource,
                                      int num_params, const char *const *names,
                                      const char *const *values);
/** The releases of disc ID @p discid, as libmusicbrainz5 gives them
    (without inc); an empty list if there are none, NULL if it failed. */
MBZ_API mbz_release_list *mbz_query_lookup_discid(mbz_query *query,
                                                  const char *discid);
/** Release @p release, with its artists, labels, recordings, release
    group, URL relations, disc IDs and artist credits; NULL if it failed.
 */
MBZ_API mbz_release *mbz_query_lookup_release(mbz_query *query,
                                              const char *release);

/**
 * The metadata of @p json, an answer of the web service (with fmt=json)
 * to a request of @p entity, @p id and @p resource, as mbz_query_query()
 * would make it: for an answer saved, or fetched by other means. NULL if
 * it is not a JSON object, or without memory. The caller frees it.
 */
MBZ_API mbz_metadata *mbz_metadata_parse(const char *entity, const char *id,
                                         const char *resource,
                                         const char *json);

MBZ_API mbz_query_result mbz_query_get_lastresult(const mbz_query *query);
/** The HTTP status of the last answer, or 0 if there was none: 0 for a
    request libmusicbz did not send as too soon. */
MBZ_API int mbz_query_get_lasthttpcode(const mbz_query *query);
/** Why the last request failed (a string getter), "" if it didn't. */
MBZ_API int mbz_query_get_lasterrormessage(const mbz_query *query, char *str,
                                           int len);
/** libmusicbz's name and version, as "libmusicbz-v0.1.0" (a string
    getter). */
MBZ_API int mbz_query_get_version(const mbz_query *query, char *str, int len);

/** Milliseconds before a request of @p query may be sent to its server:
    0 if now. */
MBZ_API long long mbz_query_get_wait(const mbz_query *query);
/** Sleeps until a request of @p query may be sent, if it needs to. */
MBZ_API void mbz_query_wait(const mbz_query *query);

/** The least milliseconds between two requests of @p query to its
    server; less than 0, the default: 1000 for MusicBrainz's own servers
    (a server name with "musicbrainz.org"), 0 for others. */
MBZ_API void mbz_query_set_interval(mbz_query *query, int interval_ms);
/**
 * Has @p query wait itself, rather than fail with MBZ_QUERY_THROTTLED:
 * before each request it sleeps until the request may be sent, and after
 * a 429 or 503 it sends it again, @p attempts times in all. It does not
 * wait if the wait would be more than @p max_wait_ms, and fails with
 * MBZ_QUERY_THROTTLED then (or when it has made all its attempts). While
 * it waits it calls @p cancel, if not NULL, with @p data, every 100 ms
 * at most, and fails with MBZ_QUERY_CANCELLED if that returns true.
 * @p attempts 0, the default, is not to wait.
 */
MBZ_API void mbz_query_set_retry(mbz_query *query, int attempts,
                                 long long max_wait_ms,
                                 mbz_cancel_callback cancel, void *data);

/** The media of @p release with disc ID @p discid among their discs: a
    list of copies, the caller's, to free. */
MBZ_API mbz_medium_list *
mbz_release_media_matching_discid(const mbz_release *release,
                                  const char *discid);
/** Whether @p medium has disc ID @p discid among its discs. */
MBZ_API bool mbz_medium_contains_discid(const mbz_medium *medium,
                                        const char *discid);

/** An entity's extension attributes, by number from 0: a search's
    results have "ext:score". Names and values are string getters. */
MBZ_API int mbz_entity_ext_attributes_size(const mbz_entity *entity);
MBZ_API int mbz_entity_ext_attribute_name(const mbz_entity *entity, int item,
                                          char *str, int len);
MBZ_API int mbz_entity_ext_attribute_value(const mbz_entity *entity, int item,
                                           char *str, int len);
/** Its extension elements: none from the JSON answers, which have no
    extensions; kept for libmusicbrainz5's interface. */
MBZ_API int mbz_entity_ext_elements_size(const mbz_entity *entity);
MBZ_API int mbz_entity_ext_element_name(const mbz_entity *entity, int item,
                                        char *str, int len);
MBZ_API int mbz_entity_ext_element_value(const mbz_entity *entity, int item,
                                         char *str, int len);

#ifdef __cplusplus
}
#endif

#endif
