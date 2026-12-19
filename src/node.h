/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Every object and list of libmusicbz is a node: its class (one of the
 * tables gen/generate.py makes from gen/spec.py), the values of its
 * properties in the class's order, its items if it is a list, and the
 * extension attributes and elements every entity has.
 */
#ifndef MUSICBZ_NODE_H
#define MUSICBZ_NODE_H

#include <stdbool.h>

#include <cjson/cJSON.h>

typedef enum {
    MBZ_STR,       /* a string */
    MBZ_INT,       /* an integer */
    MBZ_DBL,       /* a double */
    MBZ_FLAG,      /* a JSON true, as the string the property's extra */
    MBZ_OBJ,       /* an object of the child class */
    MBZ_LIST,      /* a list (the child class) of objects */
    MBZ_STRINGS,   /* a list from an array of strings */
    MBZ_OFFSETS,   /* a disc's offsets, from an array of integers */
    MBZ_CREDIT,    /* an artist credit, from an array of name credits */
    MBZ_RELATIONS, /* relation lists, by target type, from relations */
    MBZ_TARGET,    /* a relation's target */
    MBZ_NONE       /* never filled: an object or list that is NULL */
} mbz_kind;

typedef struct mbz_class mbz_class;

typedef struct {
    const char *name;                /* libmusicbrainz5's */
    mbz_kind kind;
    const char *key;                 /* in the JSON object, or NULL */
    const mbz_class *child;          /* of an object or a list */
    const char *extra;               /* a flag's string */
    const char *const *count_keys;   /* a list's count, the first there */
    const char *const *offset_keys;  /* a list's offset */
} mbz_prop;

struct mbz_class {
    const char *name;
    int n_props;
    const mbz_prop *props;
    const mbz_class *item; /* a list's items' class; NULL if not a list */
};

typedef struct mbz_node mbz_node;

typedef union {
    char *s; /* NULL is "" */
    int i;
    double d;
    mbz_node *node;
} mbz_value;

/* A name and value: an extension attribute or element. */
typedef struct {
    char *name;
    char *value;
} mbz_pair;

struct mbz_node {
    const mbz_class *cls;
    /* A list's items, and how many there are in all and where these
       begin (a search's or a browse's page). */
    mbz_node **items;
    int n_items;
    int count;
    int offset;
    mbz_pair *ext_attributes;
    int n_ext_attributes;
    mbz_pair *ext_elements;
    int n_ext_elements;
    mbz_value values[];
};

/* A node of @cls with nothing in it, or NULL without memory. */
mbz_node *mbz_node_new(const mbz_class *cls);
void mbz_node_free(mbz_node *node);
mbz_node *mbz_node_clone(const mbz_node *node);
/* Adds @item to the list @list, which then owns it; false (and @item
   freed) without memory. */
bool mbz_node_append(mbz_node *list, mbz_node *item);

/* @cls from the JSON object @json; NULL without memory. A list's own
   properties are read from @json, the object holding its array, @array. */
mbz_node *mbz_node_from_json(const mbz_class *cls, const cJSON *json);
mbz_node *mbz_list_from_json(const mbz_prop *prop, const cJSON *parent,
                             const cJSON *array);
/* Sets property @index of @node (an object or list) from @json, as its
   class says; false without memory. */
bool mbz_node_set_from_json(mbz_node *node, int index, const cJSON *json);
/* Sets object property @index of @node to @child, which it then owns. */
void mbz_node_set_child(mbz_node *node, int index, mbz_node *child);

/* The getters' work: what @node, which may be NULL, has at @index. */
int mbz_node_str(const mbz_node *node, int index, char *str, int len);
int mbz_node_int(const mbz_node *node, int index);
double mbz_node_dbl(const mbz_node *node, int index);
const mbz_node *mbz_node_child(const mbz_node *node, int index);
int mbz_node_size(const mbz_node *list);
const mbz_node *mbz_node_item(const mbz_node *list, int item);
int mbz_node_count(const mbz_node *list);
int mbz_node_offset(const mbz_node *list);

/* A copy of @s as the string getters give it: into @str, at most @len
   bytes with its NUL; returns strlen(@s). @s NULL is "". */
int mbz_copy_str(const char *s, char *str, int len);

#endif
