#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
#
# Makes, from spec.py:
#   entities.h    the classes' types and getters (included by musicbz.h)
#   entities.c    their tables, which node.c reads, and the getters
#   classes.h     the tables' declarations
#   mb5_compat.h  libmusicbrainz5's mb5_ names for them
#
#   generate.py entities.h|entities.c|mb5_compat.h OUTPUT

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import spec  # noqa: E402

HEADER = '''/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Made by gen/generate.py from gen/spec.py: change those, not this.
 */
'''

# What each kind of property is, for its getter: a string, an integer, a
# double, an object, or a list.
SCALAR = {'str': 'str', 'flag': 'str', 'target': 'str', 'int': 'int',
          'dbl': 'dbl'}


def list_class(prop):
    '''The list class of a list property, or None.'''
    kind = prop[1]
    if kind in ('list', 'strings'):
        return prop[3][0] if kind == 'list' else prop[3]
    if kind == 'none':
        return None
    return {'offsets': 'offset', 'relations': 'relationlist'}.get(kind)


def obj_class(prop):
    kind = prop[1]
    if kind == 'obj':
        return prop[3]
    if kind == 'credit':
        return 'artistcredit'
    return None


def is_list_prop(cls_name, prop):
    '''A property that is a list, by libmusicbrainz5's name for it.'''
    return prop[1] in ('list', 'strings', 'offsets', 'relations') or (
        prop[1] == 'none' and prop[0].endswith('list'))


def none_type(prop):
    '''The type of a property never filled in: a list or an object.'''
    if prop[0].endswith('list'):
        return 'list', prop[3]
    return 'obj', prop[3]


def getter_type(prop):
    '''(kind, C type) of a property's getter: kind is str, int, dbl, obj or
    list, the C type the object's or list's.'''
    kind = prop[1]
    if kind in SCALAR:
        return SCALAR[kind], None
    if kind == 'none':
        what, cls = none_type(prop)
        return what, ('mbz_%s_list' % cls) if what == 'list' else 'mbz_%s' % cls
    lc = list_class(prop)
    if lc:
        return 'list', 'mbz_%s_list' % lc
    return 'obj', 'mbz_%s' % obj_class(prop)


def lists():
    return [(name, cpp, props) for name, cpp, props in spec.LISTS]


def item_type(item):
    '''The type of a list's items, by the list's name: a relation list
    list's are relation lists.'''
    return 'relation_list' if item == 'relationlist' else item


def doc_name(name):
    return name.replace('list', ' list') if name.endswith('list') else name


def gen_header():
    out = [HEADER, '#ifndef MUSICBZ_ENTITIES_H\n#define MUSICBZ_ENTITIES_H\n',
           '#include <musicbz/export.h>\n',
           '#ifdef __cplusplus\nextern "C" {\n#endif\n',
           '/* The classes, each opaque: mbz_entity is any of them, as the',
           ' * mbz_..._entity() functions give it. */',
           'typedef struct mbz_entity mbz_entity;']
    for name, _, _ in spec.CLASSES:
        out.append('typedef struct mbz_%s mbz_%s;' % (name, name))
    for name, _, _ in lists():
        out.append('typedef struct mbz_%s_list mbz_%s_list;' % (name, name))
    out.append('')
    for name, cpp, props in spec.CLASSES:
        out += gen_class_decls(name, props, False)
    for name, cpp, props in lists():
        out += gen_class_decls(name + '_list', props, True, name)
    out.append('#ifdef __cplusplus\n}\n#endif\n\n#endif')
    return '\n'.join(out) + '\n'


def gen_class_decls(name, props, is_list, item=None):
    t = 'mbz_%s' % name
    v = 'list' if is_list else name
    out = ['/* %s */' % name.replace('_', ' '), '',
           '/** Frees @p %s, one a query or a clone gave, and all it holds. */'
           % v,
           'MBZ_API void mbz_%s_delete(%s *%s);' % (name, t, v),
           '/** A copy of @p %s that is the caller\'s, to free with'
           ' mbz_%s_delete(). */' % (v, name),
           'MBZ_API %s *mbz_%s_clone(const %s *%s);' % (t, name, t, v),
           '/** @p %s as an entity, for its extension attributes and'
           ' elements. */' % v,
           'MBZ_API const mbz_entity *mbz_%s_entity(const %s *%s);'
           % (name, t, v)]
    if is_list:
        it = 'mbz_%s' % item_type(item)
        out += [
            '/** The items in @p list. */',
            'MBZ_API int mbz_%s_size(const %s *list);' % (name, t),
            '/** Item @p item of @p list (from 0), or NULL; the list\'s. */',
            'MBZ_API const %s *mbz_%s_item(const %s *list, int item);'
            % (it, name, t),
            '/** How many there are in all, of which @p list holds those'
            ' from mbz_%s_get_offset() (a search or browse gives a page'
            ' of them). */' % name,
            'MBZ_API int mbz_%s_get_count(const %s *list);' % (name, t),
            '/** Where @p list\'s items begin among them all. */',
            'MBZ_API int mbz_%s_get_offset(const %s *list);' % (name, t)]
    for prop in props:
        out += prop_decl(name, t, v, prop)
    out.append('')
    return out


def prop_decl(name, t, v, prop):
    kind, ct = getter_type(prop)
    pn = prop[0]
    f = 'mbz_%s_get_%s' % (name, pn)
    what = doc_name(pn)
    if kind == 'str':
        return ['/** @p %s\'s %s, copied into @p str (at most @p len bytes,'
                ' its NUL included); returns its length, as strlen(),'
                ' whatever @p len is. */' % (v, what),
                'MBZ_API int %s(const %s *%s, char *str, int len);'
                % (f, t, v)]
    if kind == 'int':
        return ['/** @p %s\'s %s, or 0. */' % (v, what),
                'MBZ_API int %s(const %s *%s);' % (f, t, v)]
    if kind == 'dbl':
        return ['/** @p %s\'s %s, or 0. */' % (v, what),
                'MBZ_API double %s(const %s *%s);' % (f, t, v)]
    return ['/** @p %s\'s %s, or NULL; @p %s\'s. */' % (v, what, v),
            'MBZ_API const %s *%s(const %s *%s);' % (ct, f, t, v)]


# The tables: each class is an mbz_class (node.h) of mbz_prop, in the order
# of its properties, which the getters index.
KIND = {'str': 'MBZ_STR', 'int': 'MBZ_INT', 'dbl': 'MBZ_DBL',
        'flag': 'MBZ_FLAG', 'obj': 'MBZ_OBJ', 'list': 'MBZ_LIST',
        'strings': 'MBZ_STRINGS', 'offsets': 'MBZ_OFFSETS',
        'credit': 'MBZ_CREDIT', 'relations': 'MBZ_RELATIONS',
        'target': 'MBZ_TARGET', 'none': 'MBZ_NONE'}


def c_str(s):
    return 'NULL' if s is None else '"%s"' % s


def keys_array(keys):
    if keys is None:
        return []
    return keys if isinstance(keys, list) else [keys]


def gen_source():
    out = [HEADER, '#include "classes.h"', '#include "node.h"\n',
           '#include <musicbz/musicbz.h>\n']
    for name, cpp, props in spec.CLASSES:
        out += gen_table(name, props, None)
    for name, cpp, props in lists():
        out += gen_table(name + '_list', props, name)
    for name, cpp, props in spec.CLASSES:
        out += gen_getters(name, props, False)
    for name, cpp, props in lists():
        out += gen_getters(name + '_list', props, True, name)
    return '\n'.join(out) + '\n'


def gen_table(name, props, item):
    out = []
    keyvars = []
    for i, p in enumerate(props):
        if p[1] == 'list':
            cls, count, offset = p[3]
            for what, ks in (('count', count), ('offset', offset)):
                arr = keys_array(ks)
                var = 'keys_%s_%d_%s' % (name, i, what)
                out.append('static const char *const %s[] = {%s};'
                           % (var, ', '.join([c_str(k) for k in arr]
                                             + ['NULL'])))
                keyvars.append(var)
    rows = []
    for i, p in enumerate(props):
        pn, kind, key, more = p
        child = 'NULL'
        extra = 'NULL'
        count = offset = 'NULL'
        if kind == 'flag':
            extra = c_str(more)
        lc = list_class(p)
        oc = obj_class(p)
        if kind == 'none':
            what, cls = none_type(p)
            child = '&mbz_class_%s%s' % (cls, '_list' if what == 'list' else '')
        elif lc:
            child = '&mbz_class_%s_list' % lc
        elif oc:
            child = '&mbz_class_%s' % oc
        if kind == 'list':
            count = 'keys_%s_%d_count' % (name, i)
            offset = 'keys_%s_%d_offset' % (name, i)
        rows.append('    {%s, %s, %s, %s, %s, %s, %s},'
                    % (c_str(pn), KIND[kind], c_str(key), child, extra,
                       count, offset))
    pvar = 'props_%s' % name
    if rows:
        out.append('static const mbz_prop %s[] = {' % pvar)
        out += rows
        out.append('};')
    item_cls = '&mbz_class_%s' % item_type(item) if item else 'NULL'
    out.append('const mbz_class mbz_class_%s = {"%s", %d, %s, %s};'
               % (name, name, len(props), pvar if rows else 'NULL',
                  item_cls))
    out.append('')
    return out


def gen_getters(name, props, is_list, item=None):
    t = 'mbz_%s' % name
    v = 'o'
    out = ['void mbz_%s_delete(%s *o)' % (name, t),
           '{\n    mbz_node_free((mbz_node *) o);\n}\n',
           '%s *mbz_%s_clone(const %s *o)' % (t, name, t),
           '{\n    return (%s *) mbz_node_clone((const mbz_node *) o);\n}\n'
           % t,
           'const mbz_entity *mbz_%s_entity(const %s *o)' % (name, t),
           '{\n    return (const mbz_entity *) o;\n}\n']
    if is_list:
        it = 'mbz_%s' % item_type(item)
        out += ['int mbz_%s_size(const %s *list)' % (name, t),
                '{\n    return mbz_node_size((const mbz_node *) list);\n}\n',
                'const %s *mbz_%s_item(const %s *list, int item)'
                % (it, name, t),
                '{\n    return (const %s *) mbz_node_item('
                '(const mbz_node *) list, item);\n}\n' % it,
                'int mbz_%s_get_count(const %s *list)' % (name, t),
                '{\n    return mbz_node_count((const mbz_node *) list);\n}\n',
                'int mbz_%s_get_offset(const %s *list)' % (name, t),
                '{\n    return mbz_node_offset((const mbz_node *) list);'
                '\n}\n']
    for i, p in enumerate(props):
        kind, ct = getter_type(p)
        f = 'mbz_%s_get_%s' % (name, p[0])
        if kind == 'str':
            out += ['int %s(const %s *%s, char *str, int len)' % (f, t, v),
                    '{\n    return mbz_node_str((const mbz_node *) o, %d, '
                    'str, len);\n}\n' % i]
        elif kind == 'int':
            out += ['int %s(const %s *%s)' % (f, t, v),
                    '{\n    return mbz_node_int((const mbz_node *) o, %d);'
                    '\n}\n' % i]
        elif kind == 'dbl':
            out += ['double %s(const %s *%s)' % (f, t, v),
                    '{\n    return mbz_node_dbl((const mbz_node *) o, %d);'
                    '\n}\n' % i]
        else:
            out += ['const %s *%s(const %s *%s)' % (ct, f, t, v),
                    '{\n    return (const %s *) mbz_node_child('
                    '(const mbz_node *) o, %d);\n}\n' % (ct, i)]
    return out


def gen_classes():
    out = [HEADER, '/* Every class\'s table, in entities.c. */',
           '#ifndef MUSICBZ_CLASSES_H\n#define MUSICBZ_CLASSES_H\n',
           '#include "node.h"\n']
    for n in [c for c, _, _ in spec.CLASSES] + \
            [n + '_list' for n, _, _ in lists()]:
        out.append('extern const mbz_class mbz_class_%s;' % n)
    out.append('\n#endif')
    return '\n'.join(out) + '\n'


# mb5_compat.h: libmusicbrainz5's C interface, each function an inline one
# calling libmusicbz's, its handles void * as there.
def gen_compat():
    out = [HEADER, '''/* libmusicbrainz5's C interface (mb5_c.h) over libmusicbz: its mb5_
 * names, its Mb5 handle types (void *, as there) and its tQueryResult,
 * for a program written for it to build with libmusicbz.  Only what
 * libmusicbz has: lookups and searches, not the collections' changes.
 * MBZ_QUERY_THROTTLED and MBZ_QUERY_CANCELLED are eQuery_FetchError here,
 * as libmusicbrainz5 has no others.  A request libmusicbz did not send,
 * as too soon, has HTTP code 503 here, as if MusicBrainz had answered it,
 * so that a program's retry on 503 goes on working. */
#ifndef MUSICBZ_MB5_COMPAT_H
#define MUSICBZ_MB5_COMPAT_H

#include <stdint.h>

#include <musicbz/musicbz.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A const pointer libmusicbz gives, as the void * handle mb5_c.h has. */
#define MB5_COMPAT_HANDLE(p) ((void *) (uintptr_t) (p))
''']
    out.append('typedef void *Mb5Entity;')
    out.append('typedef void *Mb5Query;')
    for name, cpp, _ in spec.CLASSES:
        out.append('typedef void *Mb5%s;' % cpp)
    for name, cpp, _ in lists():
        out.append('typedef void *Mb5%sList;' % cpp)
    out.append('')
    cpp_of = {n: c for n, c, _ in spec.CLASSES}
    cpp_of.update({n + '_list': c + 'List' for n, c, _ in lists()})
    for name, cpp, props in spec.CLASSES:
        out += compat_class(name, cpp_of, props, False)
    for name, cpp, props in lists():
        out += compat_class(name + '_list', cpp_of, props, True, name)
    out.append('''static inline int mb5_entity_ext_attributes_size(Mb5Entity e)
{
    return mbz_entity_ext_attributes_size((const mbz_entity *) e);
}

static inline int mb5_entity_ext_attribute_name(Mb5Entity e, int item,
                                                char *str, int len)
{
    return mbz_entity_ext_attribute_name((const mbz_entity *) e, item, str,
                                         len);
}

static inline int mb5_entity_ext_attribute_value(Mb5Entity e, int item,
                                                 char *str, int len)
{
    return mbz_entity_ext_attribute_value((const mbz_entity *) e, item, str,
                                          len);
}

static inline int mb5_entity_ext_elements_size(Mb5Entity e)
{
    return mbz_entity_ext_elements_size((const mbz_entity *) e);
}

static inline int mb5_entity_ext_element_name(Mb5Entity e, int item,
                                              char *str, int len)
{
    return mbz_entity_ext_element_name((const mbz_entity *) e, item, str,
                                       len);
}

static inline int mb5_entity_ext_element_value(Mb5Entity e, int item,
                                               char *str, int len)
{
    return mbz_entity_ext_element_value((const mbz_entity *) e, item, str,
                                        len);
}

typedef enum {
    eQuery_Success = 0,
    eQuery_ConnectionError,
    eQuery_Timeout,
    eQuery_AuthenticationError,
    eQuery_FetchError,
    eQuery_RequestError,
    eQuery_ResourceNotFound
} tQueryResult;

static inline Mb5Query mb5_query_new(const char *user_agent,
                                     const char *server, int port)
{
    return mbz_query_new(user_agent, server, port);
}

static inline void mb5_query_delete(Mb5Query q)
{
    mbz_query_delete((mbz_query *) q);
}

static inline Mb5Query mb5_query_clone(Mb5Query q)
{
    return mbz_query_clone((const mbz_query *) q);
}

static inline void mb5_query_set_username(Mb5Query q, const char *s)
{
    mbz_query_set_username((mbz_query *) q, s);
}

static inline void mb5_query_set_password(Mb5Query q, const char *s)
{
    mbz_query_set_password((mbz_query *) q, s);
}

static inline void mb5_query_set_proxyhost(Mb5Query q, const char *s)
{
    mbz_query_set_proxyhost((mbz_query *) q, s);
}

static inline void mb5_query_set_proxyport(Mb5Query q, int port)
{
    mbz_query_set_proxyport((mbz_query *) q, port);
}

static inline void mb5_query_set_proxyusername(Mb5Query q, const char *s)
{
    mbz_query_set_proxyusername((mbz_query *) q, s);
}

static inline void mb5_query_set_proxypassword(Mb5Query q, const char *s)
{
    mbz_query_set_proxypassword((mbz_query *) q, s);
}

static inline Mb5ReleaseList mb5_query_lookup_discid(Mb5Query q,
                                                     const char *discid)
{
    return mbz_query_lookup_discid((mbz_query *) q, discid);
}

static inline Mb5Release mb5_query_lookup_release(Mb5Query q,
                                                  const char *release)
{
    return mbz_query_lookup_release((mbz_query *) q, release);
}

static inline Mb5Metadata mb5_query_query(Mb5Query q, const char *entity,
                                          const char *id,
                                          const char *resource,
                                          int num_params, char **names,
                                          char **values)
{
    return mbz_query_query((mbz_query *) q, entity, id, resource,
                           num_params, (const char *const *) names,
                           (const char *const *) values);
}

static inline tQueryResult mb5_query_get_lastresult(Mb5Query q)
{
    mbz_query_result r = mbz_query_get_lastresult((const mbz_query *) q);
    return r >= MBZ_QUERY_THROTTLED ? eQuery_FetchError : (tQueryResult) r;
}

static inline int mb5_query_get_lasthttpcode(Mb5Query q)
{
    const mbz_query *query = (const mbz_query *) q;
    int code = mbz_query_get_lasthttpcode(query);
    if (code == 0 &&
        mbz_query_get_lastresult(query) == MBZ_QUERY_THROTTLED)
        return 503;
    return code;
}

static inline int mb5_query_get_lasterrormessage(Mb5Query q, char *str,
                                                 int len)
{
    return mbz_query_get_lasterrormessage((const mbz_query *) q, str, len);
}

static inline int mb5_query_get_version(Mb5Query q, char *str, int len)
{
    return mbz_query_get_version((const mbz_query *) q, str, len);
}

static inline Mb5MediumList
mb5_release_media_matching_discid(Mb5Release r, const char *discid)
{
    return mbz_release_media_matching_discid((const mbz_release *) r,
                                             discid);
}

static inline unsigned char mb5_medium_contains_discid(Mb5Medium m,
                                                       const char *discid)
{
    return mbz_medium_contains_discid((const mbz_medium *) m, discid);
}

#ifdef __cplusplus
}
#endif

#endif''')
    return '\n'.join(out) + '\n'


def compat_class(name, cpp_of, props, is_list, item=None):
    T = 'Mb5' + cpp_of[name]
    t = 'mbz_%s' % name
    ln = name if not is_list else item + '_list'
    out = ['static inline void mb5_%s_delete(%s o)' % (ln, T),
           '{\n    mbz_%s_delete((%s *) o);\n}\n' % (name, t),
           'static inline %s mb5_%s_clone(%s o)' % (T, ln, T),
           '{\n    return mbz_%s_clone((const %s *) o);\n}\n' % (name, t)]
    if is_list:
        it = 'Mb5' + cpp_of[item_type(item)]
        out += ['static inline int mb5_%s_size(%s o)' % (ln, T),
                '{\n    return mbz_%s_size((const %s *) o);\n}\n'
                % (name, t),
                'static inline %s mb5_%s_item(%s o, int item)' % (it, ln, T),
                '{\n    return MB5_COMPAT_HANDLE(mbz_%s_item((const %s *) o,'
                ' item));\n}\n' % (name, t),
                'static inline int mb5_%s_get_count(%s o)' % (ln, T),
                '{\n    return mbz_%s_get_count((const %s *) o);\n}\n'
                % (name, t),
                'static inline int mb5_%s_get_offset(%s o)' % (ln, T),
                '{\n    return mbz_%s_get_offset((const %s *) o);\n}\n'
                % (name, t)]
    for p in props:
        if (name, p[0]) in spec.MBZ_ONLY:
            continue
        kind, ct = getter_type(p)
        f = '%s_get_%s' % (ln, p[0])
        g = 'mbz_%s_get_%s' % (name, p[0])
        if kind == 'str':
            out += ['static inline int mb5_%s(%s o, char *str, int len)'
                    % (f, T),
                    '{\n    return %s((const %s *) o, str, len);\n}\n'
                    % (g, t)]
        elif kind == 'int':
            out += ['static inline int mb5_%s(%s o)' % (f, T),
                    '{\n    return %s((const %s *) o);\n}\n' % (g, t)]
        elif kind == 'dbl':
            out += ['static inline double mb5_%s(%s o)' % (f, T),
                    '{\n    return %s((const %s *) o);\n}\n' % (g, t)]
        else:
            cpp_child = ct[len('mbz_'):]
            R = 'Mb5' + cpp_of[cpp_child]
            out += ['static inline %s mb5_%s(%s o)' % (R, f, T),
                    '{\n    return MB5_COMPAT_HANDLE(%s((const %s *) o));'
                    '\n}\n' % (g, t)]
    return out


# mb5_dump.c: every getter of what a query gives, through the mb5_ names,
# so that the same program built with libmusicbrainz5 and with libmusicbz
# shows what each makes of the same answer.
def gen_dump():
    cpp_of = {n: c for n, c, _ in spec.CLASSES}
    cpp_of.update({n + '_list': c + 'List' for n, c, _ in lists()})
    out = [HEADER, '''#include <stdio.h>

#ifdef MB5_DUMP_LIBMUSICBRAINZ5
#include <musicbrainz5/mb5_c.h>
#else
#include <musicbz/mb5_compat.h>
#endif

static FILE *out;

static void indent(int depth)
{
    for (int i = 0; i < depth; i++)
        fputs("  ", out);
}

static void ext(Mb5Entity e, int depth)
{
    char name[256], value[1024];
    for (int i = 0; i < mb5_entity_ext_attributes_size(e); i++) {
        mb5_entity_ext_attribute_name(e, i, name, sizeof(name));
        mb5_entity_ext_attribute_value(e, i, value, sizeof(value));
        indent(depth);
        fprintf(out, "@%s = %s\\n", name, value);
    }
}
''']
    names = [n for n, _, _ in spec.CLASSES] + [n + '_list' for n, _, _ in lists()]
    for n in names:
        out.append('static void dump_%s(void *o, int depth);' % n)
    out.append('')
    for name, cpp, props in spec.CLASSES:
        out += dump_fn(name, name, props, None)
    for name, cpp, props in lists():
        out += dump_fn(name + '_list', name + '_list', props, item_type(name))
    out.append('''void mb5_dump_metadata(FILE *to, void *metadata);

/* Every getter of @metadata, each on a line of @to. */
void mb5_dump_metadata(FILE *to, void *metadata)
{
    out = to;
    dump_metadata(metadata, 0);
}''')
    return '\n'.join(out) + '\n'


def dump_fn(name, mb5name, props, item):
    out = ['static void dump_%s(void *o, int depth)' % name, '{',
           '    char buf[4096];', '    (void) buf;',
           '    if (!o)', '        return;',
           '    ext(o, depth);']
    if item:
        out += ['    indent(depth);',
                '    fprintf(out, "size %%d count %%d offset %%d\\n", '
                'mb5_%s_size(o), mb5_%s_get_count(o), mb5_%s_get_offset(o));'
                % (mb5name, mb5name, mb5name)]
    for p in props:
        if (name, p[0]) in spec.MBZ_ONLY:
            continue
        kind, ct = getter_type(p)
        g = 'mb5_%s_get_%s' % (mb5name, p[0])
        if kind == 'str':
            out += ['    %s(o, buf, sizeof(buf));' % g,
                    '    indent(depth);',
                    '    fprintf(out, "%s: \\"%%s\\"\\n", buf);' % p[0]]
        elif kind == 'int':
            out += ['    indent(depth);',
                    '    fprintf(out, "%s: %%d\\n", %s(o));' % (p[0], g)]
        elif kind == 'dbl':
            out += ['    indent(depth);',
                    '    fprintf(out, "%s: %%.2f\\n", %s(o));' % (p[0], g)]
        else:
            child = ct[len('mbz_'):]
            out += ['    if (%s(o)) {' % g,
                    '        indent(depth);',
                    '        fprintf(out, "%s:\\n");' % p[0],
                    '        dump_%s(%s(o), depth + 1);' % (child, g),
                    '    }']
    if item:
        out += ['    for (int i = 0; i < mb5_%s_size(o); i++) {' % mb5name,
                '        indent(depth);',
                '        fprintf(out, "[%d]\\n", i);',
                '        dump_%s(mb5_%s_item(o, i), depth + 1);'
                % (item, mb5name),
                '    }']
    out += ['}', '']
    return out


def main():
    what, output = sys.argv[1], sys.argv[2]
    text = {'entities.h': gen_header, 'entities.c': gen_source,
            'classes.h': gen_classes, 'mb5_compat.h': gen_compat,
            'mb5_dump.c': gen_dump}[what]()
    with open(output, 'w', newline='\n') as f:
        f.write(text)


if __name__ == '__main__':
    main()
