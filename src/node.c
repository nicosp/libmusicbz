/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Nodes (node.h): made, freed and copied by their class, and filled from
 * MusicBrainz's JSON answers as gen/spec.py says.
 */
#include "classes.h"
#include "node.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"

mbz_node *mbz_node_new(const mbz_class *cls)
{
    size_t n = cls->n_props > 0 ? (size_t)cls->n_props : 0;
    mbz_node *node = calloc(1, sizeof(*node) + n * sizeof(mbz_value));
    if (node)
        node->cls = cls;
    return node;
}

static bool is_string(mbz_kind kind)
{
    return kind == MBZ_STR || kind == MBZ_FLAG || kind == MBZ_TARGET;
}

static bool is_node(mbz_kind kind)
{
    return kind == MBZ_OBJ || kind == MBZ_LIST || kind == MBZ_STRINGS ||
           kind == MBZ_OFFSETS || kind == MBZ_CREDIT || kind == MBZ_RELATIONS ||
           kind == MBZ_NONE;
}

static void free_pairs(mbz_pair *pairs, int n)
{
    for (int i = 0; i < n; i++) {
        free(pairs[i].name);
        free(pairs[i].value);
    }
    free(pairs);
}

void mbz_node_free(mbz_node *node)
{
    if (!node)
        return;
    for (int i = 0; i < node->cls->n_props; i++) {
        mbz_kind kind = node->cls->props[i].kind;
        if (is_string(kind))
            free(node->values[i].s);
        else if (is_node(kind))
            mbz_node_free(node->values[i].node);
    }
    for (int i = 0; i < node->n_items; i++)
        mbz_node_free(node->items[i]);
    free(node->items);
    free_pairs(node->ext_attributes, node->n_ext_attributes);
    free_pairs(node->ext_elements, node->n_ext_elements);
    free(node);
}

static bool copy_pairs(mbz_pair **to, const mbz_pair *from, int n)
{
    if (n == 0)
        return true;
    *to = calloc((size_t)n, sizeof(**to));
    if (!*to)
        return false;
    for (int i = 0; i < n; i++) {
        (*to)[i].name = mbz_strdup(from[i].name);
        (*to)[i].value = mbz_strdup(from[i].value);
        if (!(*to)[i].name || !(*to)[i].value)
            return false;
    }
    return true;
}

mbz_node *mbz_node_clone(const mbz_node *node)
{
    if (!node)
        return NULL;
    mbz_node *copy = mbz_node_new(node->cls);
    if (!copy)
        return NULL;
    copy->count = node->count;
    copy->offset = node->offset;
    bool ok = true;
    for (int i = 0; ok && i < node->cls->n_props; i++) {
        mbz_kind kind = node->cls->props[i].kind;
        if (is_string(kind)) {
            if (node->values[i].s)
                ok =
                    (copy->values[i].s = mbz_strdup(node->values[i].s)) != NULL;
        } else if (is_node(kind)) {
            if (node->values[i].node)
                ok = (copy->values[i].node =
                          mbz_node_clone(node->values[i].node)) != NULL;
        } else {
            copy->values[i] = node->values[i];
        }
    }
    if (ok && node->n_items) {
        copy->items = calloc((size_t)node->n_items, sizeof(*copy->items));
        ok = copy->items != NULL;
        for (int i = 0; ok && i < node->n_items; i++) {
            ok = (copy->items[i] = mbz_node_clone(node->items[i])) != NULL;
            copy->n_items = i + 1;
        }
    }
    if (ok) {
        copy->n_ext_attributes = node->n_ext_attributes;
        ok = copy_pairs(&copy->ext_attributes, node->ext_attributes,
                        node->n_ext_attributes);
    }
    if (ok) {
        copy->n_ext_elements = node->n_ext_elements;
        ok = copy_pairs(&copy->ext_elements, node->ext_elements,
                        node->n_ext_elements);
    }
    if (!ok) {
        mbz_node_free(copy);
        return NULL;
    }
    return copy;
}

bool mbz_node_append(mbz_node *list, mbz_node *item)
{
    if (list->n_items == INT_MAX) {
        mbz_node_free(item);
        return false;
    }
    mbz_node **items =
        realloc(list->items, ((size_t)list->n_items + 1) * sizeof(*items));
    if (!items) {
        mbz_node_free(item);
        return false;
    }
    list->items = items;
    list->items[list->n_items++] = item;
    return true;
}

void mbz_node_set_child(mbz_node *node, int index, mbz_node *child)
{
    mbz_node_free(node->values[index].node);
    node->values[index].node = child;
}

/* JSON */

static const cJSON *member(const cJSON *json, const char *key)
{
    if (!key || !*key || !cJSON_IsObject(json))
        return NULL;
    return cJSON_GetObjectItemCaseSensitive(json, key);
}

/* A JSON number as an int, bounded; not a number is 0. */
static int json_int(const cJSON *v)
{
    if (!cJSON_IsNumber(v))
        return 0;
    double d = v->valuedouble;
    if (d >= (double)INT_MAX)
        return INT_MAX;
    if (d <= (double)INT_MIN)
        return INT_MIN;
    return (int)d;
}

/* A JSON string, or a number as libmusicbrainz5 had it in XML's text;
   anything else is "" (NULL). *ok false without memory. */
static char *json_str(const cJSON *v, bool *ok)
{
    char *s = NULL;
    if (cJSON_IsString(v) && v->valuestring && *v->valuestring) {
        s = mbz_strdup(v->valuestring);
    } else if (cJSON_IsNumber(v)) {
        char buf[32];
        mbz_format_number(buf, sizeof(buf), v->valuedouble);
        s = mbz_strdup(buf);
    } else {
        return NULL;
    }
    if (!s)
        *ok = false;
    return s;
}

/* The first of @keys @json has as a number, or @fallback. */
static int first_int(const cJSON *json, const char *const *keys, int fallback)
{
    for (; keys && *keys; keys++) {
        const cJSON *v = member(json, *keys);
        if (cJSON_IsNumber(v))
            return json_int(v);
    }
    return fallback;
}

/* The score of a search's result, as libmusicbrainz5's ext:score. */
static bool add_score(mbz_node *node, const cJSON *json)
{
    const cJSON *score = member(json, "score");
    if (!cJSON_IsNumber(score))
        return true;
    char buf[32];
    mbz_format_number(buf, sizeof(buf), score->valuedouble);
    node->ext_attributes = calloc(1, sizeof(*node->ext_attributes));
    if (!node->ext_attributes)
        return false;
    node->n_ext_attributes = 1;
    node->ext_attributes[0].name = mbz_strdup("ext:score");
    node->ext_attributes[0].value = mbz_strdup(buf);
    return node->ext_attributes[0].name && node->ext_attributes[0].value;
}

/* A list of @cls from an array of strings, each an item whose first
   property is the string. */
static mbz_node *strings_list(const mbz_class *cls, const cJSON *array)
{
    mbz_node *list = mbz_node_new(cls);
    if (!list)
        return NULL;
    const cJSON *v;
    cJSON_ArrayForEach(v, array)
    {
        if (!cJSON_IsString(v))
            continue;
        mbz_node *item = mbz_node_new(cls->item);
        if (!item || !(item->values[0].s = mbz_strdup(v->valuestring))) {
            mbz_node_free(item);
            mbz_node_free(list);
            return NULL;
        }
        if (!mbz_node_append(list, item)) {
            mbz_node_free(list);
            return NULL;
        }
    }
    list->count = list->n_items;
    return list;
}

/* A disc's offsets: positions from 1. */
static mbz_node *offsets_list(const mbz_class *cls, const cJSON *array)
{
    mbz_node *list = mbz_node_new(cls);
    if (!list)
        return NULL;
    const cJSON *v;
    int position = 0;
    cJSON_ArrayForEach(v, array)
    {
        mbz_node *item = mbz_node_new(cls->item);
        if (!item) {
            mbz_node_free(list);
            return NULL;
        }
        item->values[0].i = ++position;
        item->values[1].i = json_int(v);
        if (!mbz_node_append(list, item)) {
            mbz_node_free(list);
            return NULL;
        }
    }
    list->count = list->n_items;
    return list;
}

/* An artist credit: its name credits. */
static mbz_node *credit(const mbz_class *cls, const cJSON *array)
{
    mbz_node *ac = mbz_node_new(cls);
    if (!ac)
        return NULL;
    mbz_node *list = mbz_node_new(cls->props[0].child);
    if (!list) {
        mbz_node_free(ac);
        return NULL;
    }
    ac->values[0].node = list;
    const cJSON *v;
    cJSON_ArrayForEach(v, array)
    {
        mbz_node *nc = mbz_node_from_json(list->cls->item, v);
        if (!nc || !mbz_node_append(list, nc)) {
            mbz_node_free(ac);
            return NULL;
        }
    }
    list->count = list->n_items;
    return ac;
}

/* Relation lists, one for each target type, in the order of the first
   relation to each. */
static mbz_node *relations(const mbz_class *cls, const cJSON *array)
{
    mbz_node *lists = mbz_node_new(cls);
    if (!lists)
        return NULL;
    const cJSON *v;
    cJSON_ArrayForEach(v, array)
    {
        const cJSON *tt = member(v, "target-type");
        const char *type = cJSON_IsString(tt) ? tt->valuestring : "";
        mbz_node *list = NULL;
        for (int i = 0; i < lists->n_items && !list; i++) {
            const char *t = lists->items[i]->values[0].s;
            if (strcmp(t ? t : "", type) == 0)
                list = lists->items[i];
        }
        if (!list) {
            list = mbz_node_new(cls->item);
            if (list && *type && !(list->values[0].s = mbz_strdup(type))) {
                mbz_node_free(list);
                list = NULL;
            }
            /* (mbz_node_append() frees the list if it fails.) */
            if (!list || !mbz_node_append(lists, list)) {
                mbz_node_free(lists);
                return NULL;
            }
        }
        mbz_node *rel = mbz_node_from_json(list->cls->item, v);
        if (!rel || !mbz_node_append(list, rel)) {
            mbz_node_free(lists);
            return NULL;
        }
        list->count = list->n_items;
    }
    lists->count = lists->n_items;
    return lists;
}

/* A relation's target: its URL, or the id of what it is to. */
static char *target(const cJSON *json, bool *ok)
{
    const cJSON *tt = member(json, "target-type");
    if (!cJSON_IsString(tt))
        return NULL;
    /* What it is to is under its target type: "artist", "release_group",
       "url" and so on. */
    const char *type = tt->valuestring;
    const cJSON *to = member(json, type);
    if (strcmp(type, "url") == 0)
        return json_str(member(to, "resource"), ok);
    return json_str(member(to, "id"), ok);
}

mbz_node *mbz_list_from_json(const mbz_prop *prop, const cJSON *parent,
                             const cJSON *array)
{
    const mbz_class *cls = prop->child;
    mbz_node *list = mbz_node_new(cls);
    if (!list)
        return NULL;
    const cJSON *v;
    cJSON_ArrayForEach(v, array)
    {
        mbz_node *item = mbz_node_from_json(cls->item, v);
        if (!item || !mbz_node_append(list, item)) {
            mbz_node_free(list);
            return NULL;
        }
    }
    list->count = first_int(parent, prop->count_keys, list->n_items);
    list->offset = first_int(parent, prop->offset_keys, 0);
    /* The list's own properties, from the object the array is in. */
    for (int i = 0; i < cls->n_props; i++) {
        if (!mbz_node_set_from_json(list, i, parent)) {
            mbz_node_free(list);
            return NULL;
        }
    }
    return list;
}

/* Whether array @v of @json makes a list of @node: an empty one does only
   when it is the metadata's (a search with no results) or the JSON gives
   its count (a medium with no tracks), as then the XML has an empty list
   where it otherwise has none, and libmusicbrainz5 gives NULL. */
static bool keeps_empty(const mbz_node *node, const mbz_prop *p,
                        const cJSON *json, const cJSON *v)
{
    if (cJSON_GetArraySize(v) > 0 || node->cls == &mbz_class_metadata)
        return true;
    for (const char *const *k = p->count_keys; k && *k; k++)
        if (cJSON_IsNumber(member(json, *k)))
            return true;
    return false;
}

bool mbz_node_set_from_json(mbz_node *node, int index, const cJSON *json)
{
    const mbz_prop *p = &node->cls->props[index];
    const cJSON *v = member(json, p->key);
    bool ok = true;
    mbz_node *child = NULL;

    switch (p->kind) {
    case MBZ_STR:
        free(node->values[index].s);
        node->values[index].s = json_str(v, &ok);
        return ok;
    case MBZ_INT:
        node->values[index].i = json_int(v);
        return true;
    case MBZ_DBL:
        node->values[index].d = cJSON_IsNumber(v) ? v->valuedouble : 0.0;
        return true;
    case MBZ_FLAG:
        free(node->values[index].s);
        node->values[index].s = NULL;
        if (cJSON_IsTrue(v))
            return (node->values[index].s = mbz_strdup(p->extra)) != NULL;
        return true;
    case MBZ_TARGET:
        free(node->values[index].s);
        node->values[index].s = target(json, &ok);
        return ok;
    case MBZ_NONE:
        return true;
    case MBZ_OBJ:
        if (!cJSON_IsObject(v))
            return true;
        child = mbz_node_from_json(p->child, v);
        break;
    case MBZ_LIST:
        if (!cJSON_IsArray(v) || !keeps_empty(node, p, json, v))
            return true;
        child = mbz_list_from_json(p, json, v);
        break;
    case MBZ_STRINGS:
        if (!cJSON_IsArray(v) || !keeps_empty(node, p, json, v))
            return true;
        child = strings_list(p->child, v);
        break;
    case MBZ_OFFSETS:
        if (!cJSON_IsArray(v))
            return true;
        child = offsets_list(p->child, v);
        break;
    case MBZ_CREDIT:
        if (!cJSON_IsArray(v))
            return true;
        child = credit(p->child, v);
        break;
    case MBZ_RELATIONS:
        if (!cJSON_IsArray(v))
            return true;
        child = relations(p->child, v);
        break;
    }
    if (!child)
        return false;
    mbz_node_set_child(node, index, child);
    return true;
}

mbz_node *mbz_node_from_json(const mbz_class *cls, const cJSON *json)
{
    mbz_node *node = mbz_node_new(cls);
    if (!node)
        return NULL;
    for (int i = 0; i < cls->n_props; i++) {
        if (!mbz_node_set_from_json(node, i, json)) {
            mbz_node_free(node);
            return NULL;
        }
    }
    if (!add_score(node, json)) {
        mbz_node_free(node);
        return NULL;
    }
    return node;
}

/* Getters */

int mbz_copy_str(const char *s, char *str, int len)
{
    if (!s)
        s = "";
    size_t n = strlen(s);
    if (str && len > 0) {
        size_t copy = n < (size_t)len ? n : (size_t)len - 1;
        memcpy(str, s, copy);
        str[copy] = '\0';
    }
    return n > (size_t)INT_MAX ? INT_MAX : (int)n;
}

static bool valid(const mbz_node *node, int index)
{
    return node && index >= 0 && index < node->cls->n_props;
}

int mbz_node_str(const mbz_node *node, int index, char *str, int len)
{
    if (!valid(node, index)) {
        if (str && len > 0)
            *str = '\0';
        return 0;
    }
    return mbz_copy_str(node->values[index].s, str, len);
}

int mbz_node_int(const mbz_node *node, int index)
{
    return valid(node, index) ? node->values[index].i : 0;
}

double mbz_node_dbl(const mbz_node *node, int index)
{
    return valid(node, index) ? node->values[index].d : 0.0;
}

const mbz_node *mbz_node_child(const mbz_node *node, int index)
{
    return valid(node, index) ? node->values[index].node : NULL;
}

int mbz_node_size(const mbz_node *list)
{
    return list ? list->n_items : 0;
}

const mbz_node *mbz_node_item(const mbz_node *list, int item)
{
    if (!list || item < 0 || item >= list->n_items)
        return NULL;
    return list->items[item];
}

int mbz_node_count(const mbz_node *list)
{
    return list ? list->count : 0;
}

int mbz_node_offset(const mbz_node *list)
{
    return list ? list->offset : 0;
}
